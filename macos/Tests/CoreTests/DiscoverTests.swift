import XCTest
@testable import HomeRunCore

/** Détection des HDHomeRun : paquet, CRC32, analyse des réponses, échange UDP avec un faux tuner local. */
final class DiscoverTests: XCTestCase {

    func testPacket() {
        // CRC de référence : zlib.crc32 (même polynôme 0xEDB88320), octets en little-endian
        XCTAssertEqual(Discover.packet(), [0x00, 0x02, 0x00, 0x0C,
                                           0x01, 0x04, 0xFF, 0xFF, 0xFF, 0xFF,
                                           0x02, 0x04, 0xFF, 0xFF, 0xFF, 0xFF,
                                           0x73, 0xCC, 0x7D, 0x8F])
        XCTAssertEqual(Discover.crc32(Array("123456789".utf8)), 0xCBF4_3926)   // valeur de contrôle CRC-32
    }

    func testReply() {
        let r = Discover.makeReply(deviceID: 0x102A_3B4C)
        XCTAssertEqual(Array(r.suffix(4)), [0x6F, 0xDD, 0x24, 0x74])
        XCTAssertTrue(Discover.replyOK(r))
        XCTAssertTrue(Discover.replyOK(r + [0, 0]))            // octets en trop ignorés
        var bad = r; bad[9] ^= 1
        XCTAssertFalse(Discover.replyOK(bad))                   // CRC faux
        XCTAssertFalse(Discover.replyOK(Discover.packet()))     // une requête n'est pas une réponse
        XCTAssertFalse(Discover.replyOK(Array(r.prefix(10))))   // tronquée
        XCTAssertFalse(Discover.replyOK([]))
    }

    func testFoundTuner() {
        XCTAssertEqual(FoundTuner(ip: "10.0.0.5").playlistURL, "http://10.0.0.5/lineup.m3u")
        XCTAssertEqual(FoundTuner(ip: "x").displayName, "HDHomeRun")
        XCTAssertEqual(FoundTuner(ip: "x", model: "HDHR5-4K").displayName, "HDHR5-4K")
        XCTAssertEqual(FoundTuner(ip: "x", model: "HDHR5-4K", name: "Salon").displayName, "Salon")
    }

    /** Faux tuner UDP sur 127.0.0.1 : répond à la découverte (et ignore les paquets incorrects). */
    func testFindIPsWithFakeTuner() throws {
        let s = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        XCTAssertGreaterThanOrEqual(s, 0)
        defer { Darwin.close(s) }
        var a = sockaddr_in()
        a.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        a.sin_family = sa_family_t(AF_INET)
        a.sin_addr.s_addr = inet_addr("127.0.0.1")
        var len = socklen_t(MemoryLayout<sockaddr_in>.size)
        let ok = withUnsafeMutablePointer(to: &a) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { Darwin.bind(s, $0, len) == 0 && Darwin.getsockname(s, $0, &len) == 0 }
        }
        XCTAssertTrue(ok)
        let port = UInt16(bigEndian: a.sin_port)
        var tv = timeval(tv_sec: 5, tv_usec: 0)
        Darwin.setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, socklen_t(MemoryLayout<timeval>.size))
        let got = expectation(description: "requête reçue")
        got.assertForOverFulfill = false
        let t = Thread {
            var buf = [UInt8](repeating: 0, count: 512)
            for _ in 0..<4 {
                var from = sockaddr_in()
                var fl = socklen_t(MemoryLayout<sockaddr_in>.size)
                let n = withUnsafeMutablePointer(to: &from) {
                    $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { Darwin.recvfrom(s, &buf, buf.count, 0, $0, &fl) }
                }
                if n <= 0 { return }
                guard Array(buf[0..<n]) == Discover.packet() else { continue }
                got.fulfill()
                let r = Discover.makeReply(deviceID: 0x1234_5678)
                _ = withUnsafePointer(to: &from) {
                    $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { Darwin.sendto(s, r, r.count, 0, $0, fl) }
                }
            }
        }
        t.start()
        let ips = Discover.findIPs(port: port, targets: ["127.0.0.1"], rounds: 2, wait: 1.0)
        wait(for: [got], timeout: 5)
        XCTAssertEqual(ips, ["127.0.0.1"])   // réponse en double (2 envois) comptée une fois
    }
}
