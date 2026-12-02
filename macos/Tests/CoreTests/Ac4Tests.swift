import XCTest
@testable import HomeRunCore

/** Son AC-4 : détection, installation du zip, relais local (faux ffmpeg ; vrai ffmpeg si FFMPEG_AC4). */
final class Ac4Tests: XCTestCase {

    private func fcc(_ s: String) -> UInt32 {
        let b = Array(s.utf8)
        return UInt32(b[0]) | UInt32(b[1]) << 8 | UInt32(b[2]) << 16 | UInt32(b[3]) << 24
    }

    func testDetection() {
        XCTAssertEqual(Ac4.fourcc(fcc("mp4a")), "mp4a")
        XCTAssertTrue(Ac4.audioCodecOK(fcc("a52 ")))
        XCTAssertFalse(Ac4.audioCodecOK(fcc("ac-4")))
        XCTAssertTrue(Ac4.needsRelay(videoTracks: 1, audioCodecs: []))
        XCTAssertTrue(Ac4.needsRelay(videoTracks: 1, audioCodecs: [fcc("undf")]))
        XCTAssertFalse(Ac4.needsRelay(videoTracks: 1, audioCodecs: [fcc("undf"), fcc("eac3")]))
        XCTAssertFalse(Ac4.needsRelay(videoTracks: 0, audioCodecs: []))
        let a = Ac4.ffmpegArgs(src: "http://t/auto/v5.1")
        XCTAssertEqual(a[a.firstIndex(of: "-i")! + 1], "http://t/auto/v5.1")
        XCTAssertTrue(a.joined(separator: " ").contains("-c:v copy -c:a ac3 -b:a 384k -f mpegts pipe:1"))
    }

    private func tempDir() throws -> URL {
        let d = FileManager.default.temporaryDirectory.appendingPathComponent("ac4test-\(UUID().uuidString)")
        try FileManager.default.createDirectory(at: d, withIntermediateDirectories: true)
        return d
    }

    private func run(_ exe: String, _ args: [String]) throws {
        let p = Process()
        p.executableURL = URL(fileURLWithPath: exe)
        p.arguments = args
        try p.run()
        p.waitUntilExit()
        XCTAssertEqual(p.terminationStatus, 0, "\(exe) \(args)")
    }

    func testInstall() throws {
        let d = try tempDir()
        defer { try? FileManager.default.removeItem(at: d) }
        let src = d.appendingPathComponent("src")
        try FileManager.default.createDirectory(at: src, withIntermediateDirectories: true)
        try "#!/bin/sh\necho ok\n".write(to: src.appendingPathComponent("ffmpeg"), atomically: true, encoding: .utf8)
        try "AGPL".write(to: src.appendingPathComponent("LICENSE.txt"), atomically: true, encoding: .utf8)
        try "librempeg".write(to: src.appendingPathComponent("SOURCE.txt"), atomically: true, encoding: .utf8)
        let zip = d.appendingPathComponent("t.zip")
        try run("/usr/bin/ditto", ["-c", "-k", src.path, zip.path])
        let data = try Data(contentsOf: zip)
        let dest = d.appendingPathComponent("installed")

        XCTAssertThrowsError(try Ac4.install(zip: data, sha: String(repeating: "0", count: 64), into: dest)) {
            XCTAssertEqual($0 as? Ac4.InstallError, .badSHA)
        }
        XCTAssertFalse(FileManager.default.fileExists(atPath: dest.appendingPathComponent("ffmpeg").path))

        try Ac4.install(zip: data, sha: Ac4.sha256Hex(data).uppercased(), into: dest)
        let ff = dest.appendingPathComponent("ffmpeg").path
        XCTAssertTrue(FileManager.default.isExecutableFile(atPath: ff))
        XCTAssertEqual(try String(contentsOfFile: dest.appendingPathComponent("SOURCE.txt").path), "librempeg")
        // réinstallation par-dessus
        try Ac4.install(zip: data, sha: Ac4.sha256Hex(data), into: dest)
        XCTAssertTrue(FileManager.default.isExecutableFile(atPath: ff))
    }

    // MARK: relais

    /** GET brut sur 127.0.0.1 : renvoie (statut, corps), corps lu jusqu'à want octets (ou fin, ou 10 s). */
    private func get(_ url: String, want: Int) -> (String, [UInt8]) {
        guard let u = URL(string: url), let port = u.port else { return ("", []) }
        let fd = socket(AF_INET, SOCK_STREAM, 0)
        defer { close(fd) }
        var tv = timeval(tv_sec: 10, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, socklen_t(MemoryLayout<timeval>.size))
        var a = sockaddr_in()
        a.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        a.sin_family = sa_family_t(AF_INET)
        a.sin_addr.s_addr = inet_addr("127.0.0.1")
        a.sin_port = UInt16(port).bigEndian
        let ok = withUnsafePointer(to: &a) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) == 0 }
        }
        guard ok else { return ("connect", []) }
        let req = Array("GET \(u.path) HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n".utf8)
        _ = req.withUnsafeBytes { send(fd, $0.baseAddress, req.count, 0) }
        var all = [UInt8]()
        var buf = [UInt8](repeating: 0, count: 65536)
        var headEnd = -1
        while true {
            let n = recv(fd, &buf, buf.count, 0)
            if n <= 0 { break }
            all += buf[0..<n]
            if headEnd < 0, let r = all.indices.dropLast(3).first(where: { all[$0] == 13 && all[$0 + 1] == 10 && all[$0 + 2] == 13 && all[$0 + 3] == 10 }) {
                headEnd = r + 4
            }
            if headEnd >= 0 && all.count - headEnd >= want { break }
        }
        guard headEnd >= 0 else { return (String(decoding: all, as: UTF8.self), []) }
        let head = String(decoding: all[0..<headEnd], as: UTF8.self)
        return (head.components(separatedBy: "\r\n").first ?? "", Array(all[headEnd...]))
    }

    private func waitFor(_ cond: () -> Bool) -> Bool {
        for _ in 0..<40 { if cond() { return true }; usleep(100_000) }
        return cond()
    }

    func testRelayWithFakeFfmpeg() throws {
        let d = try tempDir()
        defer { try? FileManager.default.removeItem(at: d) }
        let fake = d.appendingPathComponent("ffmpeg")
        // faux ffmpeg : note ses arguments, envoie 2000 paquets TS de 188 octets (« G » = 0x47), puis attend
        try """
        #!/bin/sh
        echo "$@" >&2
        i=0
        while [ $i -lt 2000 ]; do printf 'G%0187d' 0; i=$((i+1)); done
        exec sleep 30
        """.write(to: fake, atomically: true, encoding: .utf8)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: fake.path)
        let log = d.appendingPathComponent("ffmpeg.log").path

        let relay = Ac4Relay(ffmpegPath: fake.path, logPath: log)
        defer { relay.shutdown() }
        let u1 = try XCTUnwrap(relay.url(for: "http://192.0.2.1:5004/auto/v7"))
        XCTAssertTrue(u1.hasPrefix("http://127.0.0.1:"))

        let (st, body) = get(u1, want: 188 * 1000)
        XCTAssertEqual(st, "HTTP/1.0 200 OK")
        XCTAssertGreaterThanOrEqual(body.count, 188 * 1000)
        XCTAssertEqual(body.first, 0x47)
        XCTAssertEqual(body[188], 0x47)
        let args = try String(contentsOfFile: log)
        XCTAssertTrue(args.contains("-i http://192.0.2.1:5004/auto/v7"), args)
        XCTAssertTrue(args.contains("-c:a ac3"), args)

        // zapping vers une autre chaîne AC-4 : l'ancienne adresse ne sert plus
        let u2 = try XCTUnwrap(relay.url(for: "http://192.0.2.1:5004/auto/v8"))
        XCTAssertNotEqual(u1, u2)
        XCTAssertTrue(waitFor { !relay.running }, "ffmpeg arrêté au zapping")
        XCTAssertEqual(get(u1, want: 1).0, "HTTP/1.0 404 Not Found")
        XCTAssertEqual(get("http://127.0.0.1:\(relay.port)/autre", want: 1).0, "HTTP/1.0 404 Not Found")

        // arrêt (chaîne normale) : ffmpeg arrêté
        XCTAssertEqual(get(u2, want: 188).0, "HTTP/1.0 200 OK")
        relay.stopRelay()
        XCTAssertTrue(waitFor { !relay.running }, "ffmpeg arrêté avec le relais")
        XCTAssertEqual(get(u2, want: 1).0, "HTTP/1.0 404 Not Found")
    }

    /**
     * Relais avec le vrai ffmpeg AC-4 (workflow ffmpeg-ac4-macos.yml) : FFMPEG_AC4 = chemin de ffmpeg,
     * AC4_SRC = adresse HTTP d'un flux MPEG-TS ; AC4_OUT (facultatif) = fichier où écrire le résultat.
     */
    func testRelayWithRealFfmpeg() throws {
        let env = ProcessInfo.processInfo.environment
        guard let ff = env["FFMPEG_AC4"], let src = env["AC4_SRC"] else { throw XCTSkip("FFMPEG_AC4 / AC4_SRC non définis") }
        let log = FileManager.default.temporaryDirectory.appendingPathComponent("ac4-real.log").path
        let relay = Ac4Relay(ffmpegPath: ff, logPath: log)
        defer { relay.shutdown() }
        let u = try XCTUnwrap(relay.url(for: src))
        let (st, body) = get(u, want: 1 << 30)   // jusqu'à la fin du flux
        XCTAssertEqual(st, "HTTP/1.0 200 OK", (try? String(contentsOfFile: log)) ?? "")
        XCTAssertGreaterThan(body.count, 188 * 50)
        XCTAssertEqual(body.first, 0x47)
        XCTAssertEqual(body.count % 188, 0)
        if let out = env["AC4_OUT"] { try Data(body).write(to: URL(fileURLWithPath: out)) }
        XCTAssertTrue(waitFor { !relay.running })
    }
}
