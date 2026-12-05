import Foundation

/**
 * Pause en différé (↔ src/timeshift.h).  Avec l'option, l'image principale ne lit plus le tuner
 * directement mais http://127.0.0.1:<port>/live/<génération>, servi ici.  Pour chaque connexion de VLC :
 *   - une session (TimeshiftSession) lit le flux du tuner sans s'arrêter et l'écrit dans des segments
 *     temporaires de 32 Mo ($TMPDIR/HomeRunPlayer-timeshift) ;
 *   - le fil de la connexion renvoie ces segments à VLC à son rythme et efface chaque segment dès qu'il est lu.
 * En pause, VLC ne lit plus : le tuner continue d'être mis en mémoire et, à la reprise, l'émission repart
 * là où elle s'était arrêtée.  Un seul tuner est utilisé, comme sans l'option.
 */
public final class Timeshift: @unchecked Sendable {
    public static let defaultSegment = 32 << 20
    public static let maxUnread: Int64 = 8 << 30                 // garde-fou disque (non lu)

    public let dir: URL
    public let segmentSize: Int
    public private(set) var port = 0

    private let lock = NSLock()
    private var listenFD: Int32 = -1
    private var gen = 0
    private var src = ""
    private var sessN = 0

    public init(dir: URL = Timeshift.defaultDir, segmentSize: Int = Timeshift.defaultSegment) {
        self.dir = dir
        self.segmentSize = segmentSize
    }

    public static var defaultDir: URL {
        FileManager.default.temporaryDirectory.appendingPathComponent("HomeRunPlayer-timeshift", isDirectory: true)
    }

    /** Génération courante (tests). */
    public var generation: Int { lock.lock(); defer { lock.unlock() }; return gen }

    /** Segments présents sur le disque (tests, nettoyage). */
    public func segmentFiles() -> [URL] {
        ((try? FileManager.default.contentsOfDirectory(at: dir, includingPropertiesForKeys: nil)) ?? [])
            .filter { $0.pathExtension == "ts" }
    }

    /** Efface les segments laissés par une session précédente (appli fermée brutalement). */
    public func cleanOld() {
        for f in segmentFiles() { try? FileManager.default.removeItem(at: f) }
    }

    /** Adresse locale à donner à VLC pour lire source en différé ; nil si le serveur ne démarre pas. */
    public func url(for source: String) -> String? {
        guard serverUp() else { return nil }
        lock.lock()
        src = source
        gen += 1
        let g = gen
        lock.unlock()
        return "http://127.0.0.1:\(port)/live/\(g)"
    }

    /** Retour au direct, zapping, option décochée : les sessions en cours s'arrêtent (tuner libéré). */
    public func stop() {
        lock.lock()
        gen += 1
        src = ""
        lock.unlock()
    }

    /** Fermeture de l'appli. */
    public func shutdown() {
        stop()
        lock.lock()
        if listenFD >= 0 { Darwin.close(listenFD); listenFD = -1 }
        lock.unlock()
        cleanOld()
    }

    // MARK: serveur

    private func serverUp() -> Bool {
        lock.lock(); defer { lock.unlock() }
        if listenFD >= 0 { return true }
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let fd = Darwin.socket(AF_INET, SOCK_STREAM, 0)
        guard fd >= 0 else { return false }
        var a = sockaddr_in()
        a.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        a.sin_family = sa_family_t(AF_INET)
        a.sin_addr.s_addr = inet_addr("127.0.0.1")
        a.sin_port = 0
        var len = socklen_t(MemoryLayout<sockaddr_in>.size)
        let ok = withUnsafeMutablePointer(to: &a) { p -> Bool in
            p.withMemoryRebound(to: sockaddr.self, capacity: 1) { sp in
                Darwin.bind(fd, sp, len) == 0 && Darwin.listen(fd, 8) == 0 && Darwin.getsockname(fd, sp, &len) == 0
            }
        }
        guard ok else { Darwin.close(fd); return false }
        port = Int(UInt16(bigEndian: a.sin_port))
        listenFD = fd
        let t = Thread { [self] in acceptLoop(fd) }
        t.name = "timeshift"
        t.start()
        return true
    }

    private func acceptLoop(_ fd: Int32) {
        while true {
            let c = Darwin.accept(fd, nil, nil)
            if c < 0 {
                if errno == EINTR { continue }
                return
            }
            let t = Thread { [self] in client(c) }
            t.start()
        }
    }

    private static func sendAll(_ fd: Int32, _ p: UnsafeRawPointer, _ n: Int) -> Bool {
        var k = 0
        while k < n {
            let r = Darwin.send(fd, p + k, n - k, 0)
            if r <= 0 { if r < 0 && errno == EINTR { continue }; return false }
            k += r
        }
        return true
    }

    private static func reply(_ fd: Int32, _ s: String) {
        var b = Array(s.utf8)
        _ = sendAll(fd, &b, b.count)
    }

    /** Une connexion de VLC : lance la copie du tuner, puis envoie les segments dans l'ordre. */
    private func client(_ c: Int32) {
        defer { Darwin.close(c) }
        var one: Int32 = 1
        Darwin.setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, socklen_t(MemoryLayout<Int32>.size))
        var req = [UInt8]()
        var buf = [UInt8](repeating: 0, count: 2048)
        while req.count < 8192 {
            let r = Darwin.recv(c, &buf, buf.count, 0)
            if r <= 0 { break }
            req += buf[0..<r]
            if String(decoding: req, as: UTF8.self).contains("\r\n\r\n") { break }
        }
        let line = String(decoding: req, as: UTF8.self).components(separatedBy: "\r\n").first ?? ""
        let parts = line.split(separator: " ")
        var g = -1
        if parts.count >= 2, parts[0] == "GET", parts[1].hasPrefix("/live/") { g = Int(parts[1].dropFirst(6)) ?? -1 }
        lock.lock()
        guard g == gen, !src.isEmpty else {
            lock.unlock()
            Timeshift.reply(c, "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
            return
        }
        let source = src
        sessN += 1
        let base = dir.appendingPathComponent("\(getpid())-\(sessN)").path
        lock.unlock()

        let s = TimeshiftSession(url: source, base: base, segmentSize: segmentSize)
        s.start()
        defer { s.stopAndClean() }
        // Premières données du tuner (20 s au plus) : sans elles (aucun tuner libre…), erreur 503
        guard s.waitFirstData(timeout: 20), generation == g else {
            Timeshift.reply(c, "HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
            return
        }
        Timeshift.reply(c, "HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n")
        var data = [UInt8](repeating: 0, count: 256 * 1024)
        while generation == g {
            switch s.read(into: &data) {
            case .data(let n):
                if !Timeshift.sendAll(c, &data, n) { return }       // VLC a fermé (zapping, arrêt)
                s.markSent(n)
            case .wait:
                continue
            case .end:
                return
            }
        }
    }
}

/** Copie du flux du tuner dans des segments, et lecture de ces segments dans l'ordre (effacés une fois lus). */
final class TimeshiftSession: NSObject, URLSessionDataDelegate, @unchecked Sendable {
    enum ReadResult { case data(Int), wait, end }

    let url: String
    let base: String
    let segmentSize: Int
    private let cond = NSCondition()
    private var wseg = 0, segBytes = 0
    private var written: Int64 = 0, sent: Int64 = 0
    private var wdone = false, stopped = false
    private var out: FileHandle?
    private var session: URLSession?
    // côté lecture (un seul fil)
    private var rseg = 0
    private var rf: FileHandle?

    init(url: String, base: String, segmentSize: Int) {
        self.url = url
        self.base = base
        self.segmentSize = segmentSize
    }

    func segPath(_ i: Int) -> String { "\(base)-\(i).ts" }

    func start() {
        guard let u = URL(string: url) else { finish(); return }
        let cfg = URLSessionConfiguration.ephemeral
        cfg.timeoutIntervalForRequest = 15
        cfg.timeoutIntervalForResource = 24 * 3600
        let q = OperationQueue()
        q.maxConcurrentOperationCount = 1
        let ses = URLSession(configuration: cfg, delegate: self, delegateQueue: q)
        session = ses
        ses.dataTask(with: u).resume()
    }

    private func finish() {
        cond.lock()
        wdone = true
        try? out?.close()
        out = nil
        cond.broadcast()
        cond.unlock()
    }

    func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive response: URLResponse,
                    completionHandler: @escaping (URLSession.ResponseDisposition) -> Void) {
        let code = (response as? HTTPURLResponse)?.statusCode ?? 200
        completionHandler((200..<300).contains(code) ? .allow : .cancel)
    }

    func urlSession(_ session: URLSession, dataTask: URLSessionDataTask, didReceive data: Data) {
        cond.lock()
        defer { cond.unlock() }
        if stopped || wdone { return }
        var d = data[...]
        while !d.isEmpty {
            if out == nil {
                FileManager.default.createFile(atPath: segPath(wseg), contents: nil)
                out = FileHandle(forWritingAtPath: segPath(wseg))
                if out == nil { wdone = true; cond.broadcast(); dataTask.cancel(); return }
            }
            let n = min(d.count, segmentSize - segBytes)
            out?.write(Data(d.prefix(n)))
            d = d.dropFirst(n)
            segBytes += n
            written += Int64(n)
            if segBytes >= segmentSize {                 // segment plein : le suivant
                try? out?.close()
                out = nil
                wseg += 1
                segBytes = 0
            }
        }
        if written - sent > Timeshift.maxUnread {        // disque : on arrête là
            wdone = true
            dataTask.cancel()
        }
        cond.broadcast()
    }

    func urlSession(_ session: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        finish()
    }

    /** Attend les premiers octets ; false si le flux du tuner se termine avant (ou délai dépassé). */
    func waitFirstData(timeout: TimeInterval) -> Bool {
        let limit = Date().addingTimeInterval(timeout)
        cond.lock()
        defer { cond.unlock() }
        while written == 0 && !wdone {
            if !cond.wait(until: limit) { break }
        }
        return written > 0
    }

    /** Lecture suivante : octets disponibles, attente (rien de nouveau pour l'instant) ou fin du flux. */
    func read(into buf: inout [UInt8]) -> ReadResult {
        if rf == nil {
            rf = FileHandle(forReadingAtPath: segPath(rseg))
            if rf == nil {
                cond.lock()
                defer { cond.unlock() }
                if wdone && rseg >= wseg && !FileManager.default.fileExists(atPath: segPath(rseg)) { return .end }
                _ = cond.wait(until: Date().addingTimeInterval(0.2))
                return .wait
            }
        }
        if let n = readSome(&buf), n > 0 { return .data(n) }
        cond.lock()
        let complete = rseg < wseg, done = wdone
        cond.unlock()
        if complete || done {
            // Le segment est fini : une dernière lecture récupère ce qui a pu arriver entre-temps
            if let n = readSome(&buf), n > 0 { return .data(n) }
            if !complete { return .end }               // flux du tuner terminé
            try? rf?.close()
            rf = nil
            try? FileManager.default.removeItem(atPath: segPath(rseg))
            rseg += 1
            return .wait
        }
        cond.lock()
        _ = cond.wait(until: Date().addingTimeInterval(0.3))
        cond.unlock()
        return .wait
    }

    private func readSome(_ buf: inout [UInt8]) -> Int? {
        guard let fd = rf?.fileDescriptor else { return nil }
        let n = buf.withUnsafeMutableBytes { Darwin.read(fd, $0.baseAddress, $0.count) }
        return n < 0 ? nil : n
    }

    func markSent(_ n: Int) {
        cond.lock()
        sent += Int64(n)
        cond.unlock()
    }

    /** Fin de la connexion : arrête la copie du tuner (libère le tuner), efface les segments restants. */
    func stopAndClean() {
        cond.lock()
        stopped = true
        cond.unlock()
        session?.invalidateAndCancel()
        session = nil
        finish()
        try? rf?.close()
        rf = nil
        cond.lock()
        let last = wseg
        cond.unlock()
        for i in rseg...max(rseg, last) { try? FileManager.default.removeItem(atPath: segPath(i)) }
    }
}

/**
 * Retard sur le direct, côté interface : somme des durées de pause, 30 min au plus (la lecture reprend
 * alors toute seule).  (↔ TsDelayMs, TsOnPause, TsTick)
 */
public struct TimeshiftClock: Equatable {
    public static let maxDelay: TimeInterval = 30 * 60
    public private(set) var base: TimeInterval = 0
    public private(set) var pausedAt: Date?

    public init() {}

    public var paused: Bool { pausedAt != nil }

    public func delay(_ now: Date = Date()) -> TimeInterval {
        min(TimeshiftClock.maxDelay, base + (pausedAt.map { now.timeIntervalSince($0) } ?? 0))
    }

    /** En différé (en pause ou en retard sur le direct) : le compteur s'affiche. */
    public func active(_ now: Date = Date()) -> Bool { paused || delay(now) >= 1 }

    public mutating func pause(_ now: Date = Date()) {
        if pausedAt == nil { pausedAt = now }
    }

    public mutating func resume(_ now: Date = Date()) {
        guard pausedAt != nil else { return }
        base = delay(now)
        pausedAt = nil
    }

    /** Pause trop longue : à reprendre tout de suite. */
    public func mustResume(_ now: Date = Date()) -> Bool { paused && delay(now) >= TimeshiftClock.maxDelay }

    public mutating func reset() {
        base = 0
        pausedAt = nil
    }

    /** « 05:12 », « 1:05:12 ». */
    public static func format(_ t: TimeInterval) -> String {
        let s = max(0, Int(t))
        return s >= 3600 ? String(format: "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60)
                         : String(format: "%02ld:%02ld", s / 60, s % 60)
    }
}
