import XCTest
import Network
@testable import HomeRunCore

/** Guide en IPv4 : réponse HTTP brute, « chunked », réponse inattendue, requête vers un petit serveur local. */
final class NetIPv4Tests: XCTestCase {

    func testParsePlain() throws {
        let r = try NetIPv4.parse(Data("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n\r\n[1,2]".utf8))
        XCTAssertEqual(r.status, 200)
        XCTAssertEqual(String(decoding: r.body, as: UTF8.self), "[1,2]")
    }

    func testParseChunked() throws {
        let raw = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\n[1,2\r\n3;x=y\r\n,3]\r\n0\r\n\r\n"
        let r = try NetIPv4.parse(Data(raw.utf8))
        XCTAssertEqual(String(decoding: r.body, as: UTF8.self), "[1,2,3]")
        XCTAssertEqual(try NetIPv4.parse(Data("HTTP/1.0 404 Not Found\r\n\r\n".utf8)).status, 404)
        XCTAssertThrowsError(try NetIPv4.parse(Data("garbage".utf8)))
        XCTAssertThrowsError(try NetIPv4.parse(Data("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n".utf8)))
    }

    func testUnexpected() {
        let html = Data(("  <html>\n<head><title>Oops</title></head>\n\t<body>" + String(repeating: "x", count: 300) + "</body></html>").utf8)
        guard case let .unexpected(n, s) = NetError.unexpectedReply(html) else { return XCTFail() }
        XCTAssertEqual(n, html.count)
        XCTAssertTrue(s.hasPrefix("<html> <head><title>Oops</title></head> <body>xxx"), s)
        XCTAssertTrue(s.hasSuffix("..."))
        XCTAssertEqual(s.count, 123)
        let old = NetError.unexpectedFormat
        defer { NetError.unexpectedFormat = old }
        NetError.unexpectedFormat = "réponse inattendue (%1$ld octets) : %2$@"
        XCTAssertEqual(NetError.unexpectedReply(Data("{}".utf8)).errorDescription, "réponse inattendue (2 octets) : {}")
    }

    /** Petit serveur HTTP sur 127.0.0.1 (réponse « chunked ») : la requête IPv4 le lit en entier. */
    func testGetFromLocalServer() throws {
        let listener = try NWListener(using: .tcp, on: .any)
        let q = DispatchQueue(label: "srv")
        var got = ""
        let seen = expectation(description: "requête reçue")
        listener.newConnectionHandler = { c in
            c.start(queue: q)
            c.receive(minimumIncompleteLength: 1, maximumLength: 4096) { d, _, _, _ in
                got = String(decoding: d ?? Data(), as: UTF8.self)
                seen.fulfill()
                let resp = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n5\r\nhello\r\n0\r\n\r\n"
                c.send(content: Data(resp.utf8), completion: .contentProcessed { _ in c.cancel() })
            }
        }
        let ready = expectation(description: "serveur prêt")
        listener.stateUpdateHandler = { if case .ready = $0 { ready.fulfill() } }
        listener.start(queue: q)
        wait(for: [ready], timeout: 5)
        defer { listener.cancel() }
        let port = listener.port!.rawValue
        let done = expectation(description: "réponse")
        var body = ""
        Task {
            let d = try? await NetIPv4.get("http://127.0.0.1:\(port)/api/guide.php?DeviceAuth=x", timeout: 5)
            body = d.map { String(decoding: $0, as: UTF8.self) } ?? "ERREUR"
            done.fulfill()
        }
        wait(for: [seen, done], timeout: 10)
        XCTAssertEqual(body, "hello")
        XCTAssertTrue(got.hasPrefix("GET /api/guide.php?DeviceAuth=x HTTP/1.1\r\n"), got)
        XCTAssertTrue(got.contains("Host: 127.0.0.1\r\n"))
    }
}
