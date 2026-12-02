import Foundation
import CommonCrypto

/*
 * Son des chaînes ATSC 3.0 (États-Unis) : VLC 3 ne décode pas le Dolby AC-4 (image sans son).
 * Option « Son ATSC 3.0 » : l'appli télécharge ffmpeg-ac4-macos-universal.zip (ffmpeg compilé depuis
 * librempeg, qui contient un décodeur AC-4 ; workflow .github/workflows/ffmpeg-ac4-macos.yml), vérifie
 * son SHA-256 et l'installe dans Application Support.  Une chaîne dont VLC ne trouve aucune piste son
 * lisible (image présente) est notée, puis relue par un relais : ffmpeg lit le flux du tuner, copie
 * l'image et convertit le son en AC-3 ; un petit serveur HTTP local (127.0.0.1) passe le résultat à VLC.
 *                                                                              (↔ src/ac4.h)
 */
public enum Ac4 {
    public static let zipName = "ffmpeg-ac4-macos-universal.zip"
    public static let zipURL = "https://github.com/Popov2026/VlcMaster-V2/releases/download/ffmpeg-ac4-1/" + zipName
    /** Empreinte du zip produit par le workflow ffmpeg-ac4-macos.yml, exécution 46781864630 : c'est ce zip-là
     *  qui doit être publié (publish + from_run=46781864630), une nouvelle compilation donnerait une autre empreinte. */
    public static let zipSHA = "18b514e78459bb0aad466f39563f5ce9d43c483054751f2271da43ad4ce51e7d"
    public static let files = ["ffmpeg", "LICENSE.txt", "SOURCE.txt"]

    /** Codecs audio que VLC 3 sait décoder (fourcc libVLC). */
    static let okCodecs: Set<String> = ["mp4a", "a52 ", "eac3", "mpga", "mp3 ", "mp2 ", "lpcm", "araw", "dts ",
                                        "opus", "vorb", "flac", "alac", "mlp ", "trhd", "s16l", "s16b", "f32l"]

    /** fourcc libVLC (VLC_FOURCC : 1ᵉʳ caractère dans l'octet de poids faible) → texte. */
    public static func fourcc(_ f: UInt32) -> String {
        let b = [UInt8(f & 0xff), UInt8((f >> 8) & 0xff), UInt8((f >> 16) & 0xff), UInt8(f >> 24)]
        return String(decoding: b, as: UTF8.self)
    }

    public static func audioCodecOK(_ f: UInt32) -> Bool { okCodecs.contains(fourcc(f)) }

    /** Image présente et aucune piste son lisible par VLC : son AC-4 (ou inconnu). */
    public static func needsRelay(videoTracks: Int, audioCodecs: [UInt32]) -> Bool {
        videoTracks > 0 && !audioCodecs.contains(where: audioCodecOK)
    }

    /** Arguments de ffmpeg : image copiée, son converti en AC-3, sortie MPEG-TS sur stdout. */
    public static func ffmpegArgs(src: String) -> [String] {
        ["-hide_banner", "-nostdin", "-loglevel", "warning", "-fflags", "+genpts+discardcorrupt",
         "-probesize", "5000000", "-analyzeduration", "3000000", "-i", src,
         "-map", "0:v:0?", "-map", "0:a?", "-c:v", "copy", "-c:a", "ac3", "-b:a", "384k", "-f", "mpegts", "pipe:1"]
    }

    public static func sha256Hex(_ d: Data) -> String {
        var h = [UInt8](repeating: 0, count: Int(CC_SHA256_DIGEST_LENGTH))
        d.withUnsafeBytes { p in _ = CC_SHA256(p.baseAddress, CC_LONG(d.count), &h) }
        return h.map { String(format: "%02x", $0) }.joined()
    }

    public enum InstallError: Error, Equatable {
        case badSHA
        case cannotInstall(String)
    }

    /**
     * Vérifie le zip (SHA-256) et installe ffmpeg, LICENSE.txt et SOURCE.txt dans dir.
     * Le zip est décompressé par ditto ; ffmpeg rendu exécutable, sans attribut de quarantaine.
     */
    public static func install(zip: Data, sha: String = zipSHA, into dir: URL) throws {
        guard sha256Hex(zip).lowercased() == sha.lowercased() else { throw InstallError.badSHA }
        let fm = FileManager.default
        let tmp = fm.temporaryDirectory.appendingPathComponent("hrp-ac4-\(UUID().uuidString)")
        defer { try? fm.removeItem(at: tmp) }
        do {
            try fm.createDirectory(at: tmp, withIntermediateDirectories: true)
            let z = tmp.appendingPathComponent("a.zip")
            try zip.write(to: z)
            let x = tmp.appendingPathComponent("x")
            let p = Process()
            p.executableURL = URL(fileURLWithPath: "/usr/bin/ditto")
            p.arguments = ["-x", "-k", z.path, x.path]
            try p.run()
            p.waitUntilExit()
            guard p.terminationStatus == 0 else { throw InstallError.cannotInstall("ditto") }
            try fm.createDirectory(at: dir, withIntermediateDirectories: true)
            for f in files {
                let s = x.appendingPathComponent(f)
                guard fm.fileExists(atPath: s.path) else { throw InstallError.cannotInstall(f) }
                let part = dir.appendingPathComponent(f + ".part")
                try? fm.removeItem(at: part)
                try fm.copyItem(at: s, to: part)
                removexattr(part.path, "com.apple.quarantine", 0)
                if f == "ffmpeg" { try fm.setAttributes([.posixPermissions: 0o755], ofItemAtPath: part.path) }
                _ = try fm.replaceItemAt(dir.appendingPathComponent(f), withItemAt: part)
            }
        } catch let e as InstallError {
            throw e
        } catch {
            throw InstallError.cannotInstall(error.localizedDescription)
        }
    }
}

/**
 * Relais local : http://127.0.0.1:<port>/ac4/<génération>.  Chaque connexion de VLC dont la
 * génération est la courante lance ffmpeg sur la source et lui renvoie sa sortie ; zapper ou
 * arrêter change de génération et arrête ffmpeg (les vieilles connexions reçoivent 404).
 */
public final class Ac4Relay: @unchecked Sendable {
    public let ffmpegPath: String
    public let logPath: String
    public private(set) var port = 0

    private let lock = NSLock()
    private var listenFD: Int32 = -1
    private var gen = 0
    private var src = ""
    private var proc: Process?

    public init(ffmpegPath: String, logPath: String) {
        self.ffmpegPath = ffmpegPath
        self.logPath = logPath
    }

    /** Génération courante (tests). */
    public var generation: Int { lock.lock(); defer { lock.unlock() }; return gen }

    /** ffmpeg en cours (tests). */
    public var running: Bool { lock.lock(); defer { lock.unlock() }; return proc?.isRunning ?? false }

    /** Adresse locale à donner à VLC pour lire src par ffmpeg ; nil si le serveur ne démarre pas. */
    public func url(for source: String) -> String? {
        guard serverUp() else { return nil }
        lock.lock()
        src = source
        gen += 1
        let g = gen
        killLocked()
        lock.unlock()
        return "http://127.0.0.1:\(port)/ac4/\(g)"
    }

    /** Zapping vers une chaîne normale, arrêt : plus de relais. */
    public func stopRelay() {
        lock.lock()
        gen += 1
        killLocked()
        lock.unlock()
    }

    /** Fermeture de l'appli. */
    public func shutdown() {
        stopRelay()
        lock.lock()
        if listenFD >= 0 { Darwin.close(listenFD); listenFD = -1 }
        lock.unlock()
    }

    private func killLocked() {
        if let p = proc, p.isRunning { p.terminate() }
        proc = nil
    }

    private func serverUp() -> Bool {
        lock.lock(); defer { lock.unlock() }
        if listenFD >= 0 { return true }
        let fd = socket(AF_INET, SOCK_STREAM, 0)
        guard fd >= 0 else { return false }
        var a = sockaddr_in()
        a.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        a.sin_family = sa_family_t(AF_INET)
        a.sin_addr.s_addr = inet_addr("127.0.0.1")
        a.sin_port = 0
        var len = socklen_t(MemoryLayout<sockaddr_in>.size)
        let ok = withUnsafeMutablePointer(to: &a) { p -> Bool in
            p.withMemoryRebound(to: sockaddr.self, capacity: 1) { sp in
                bind(fd, sp, len) == 0 && Darwin.listen(fd, 8) == 0 && getsockname(fd, sp, &len) == 0
            }
        }
        guard ok else { Darwin.close(fd); return false }
        port = Int(UInt16(bigEndian: a.sin_port))
        listenFD = fd
        let t = Thread { [self] in acceptLoop(fd) }
        t.name = "ac4-relay"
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

    private func client(_ c: Int32) {
        defer { Darwin.close(c) }
        var one: Int32 = 1
        setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &one, socklen_t(MemoryLayout<Int32>.size))
        // requête
        var req = [UInt8]()
        var buf = [UInt8](repeating: 0, count: 2048)
        while req.count < 8192 {
            let r = Darwin.recv(c, &buf, buf.count, 0)
            if r <= 0 { break }
            req += buf[0..<r]
            if req.count >= 4, String(decoding: req, as: UTF8.self).contains("\r\n\r\n") { break }
        }
        let line = String(decoding: req, as: UTF8.self).split(separator: "\r\n").first.map(String.init) ?? ""
        let parts = line.split(separator: " ")
        var g = -1
        if parts.count >= 2, parts[0] == "GET", parts[1].hasPrefix("/ac4/") { g = Int(parts[1].dropFirst(5)) ?? -1 }

        lock.lock()
        guard g == gen, !src.isEmpty else {
            lock.unlock()
            Ac4Relay.reply(c, "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n")
            return
        }
        let source = src
        lock.unlock()

        // ffmpeg
        let p = Process()
        p.executableURL = URL(fileURLWithPath: ffmpegPath)
        p.arguments = Ac4.ffmpegArgs(src: source)
        let out = Pipe()
        p.standardOutput = out
        p.standardInput = FileHandle.nullDevice
        FileManager.default.createFile(atPath: logPath, contents: nil)
        p.standardError = FileHandle(forWritingAtPath: logPath) ?? FileHandle.nullDevice
        lock.lock()
        guard g == gen else { lock.unlock(); Ac4Relay.reply(c, "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n"); return }
        killLocked()
        do { try p.run() } catch {
            lock.unlock()
            Ac4Relay.reply(c, "HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\n\r\n")
            return
        }
        proc = p
        lock.unlock()
        try? out.fileHandleForWriting.close()

        // flux converti, jusqu'à la fin, la déconnexion de VLC ou le zapping
        Ac4Relay.reply(c, "HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\nCache-Control: no-cache\r\n\r\n")
        let rd = out.fileHandleForReading.fileDescriptor
        var data = [UInt8](repeating: 0, count: 188 * 1024)
        while generation == g {
            let n = Darwin.read(rd, &data, data.count)
            if n < 0 && errno == EINTR { continue }
            if n <= 0 { break }
            if !Ac4Relay.sendAll(c, &data, n) { break }
        }
        try? out.fileHandleForReading.close()
        lock.lock()
        if proc === p { killLocked() } else if p.isRunning { p.terminate() }
        lock.unlock()
    }
}
