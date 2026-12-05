import XCTest
import Network
@testable import HomeRunCore

/** Pause en différé : compteur, et relais local tuner → segments → lecteur avec un faux tuner local. */
final class TimeshiftTests: XCTestCase {

    func testClock() {
        var c = TimeshiftClock()
        let t0 = Date(timeIntervalSince1970: 1_000_000)
        XCTAssertFalse(c.active(t0))
        c.pause(t0)
        XCTAssertTrue(c.paused)
        XCTAssertEqual(c.delay(t0.addingTimeInterval(312)), 312)
        c.resume(t0.addingTimeInterval(312))
        XCTAssertFalse(c.paused)
        XCTAssertTrue(c.active(t0.addingTimeInterval(400)))
        XCTAssertEqual(c.delay(t0.addingTimeInterval(400)), 312)          // le retard reste pendant la lecture
        c.pause(t0.addingTimeInterval(500))
        XCTAssertEqual(c.delay(t0.addingTimeInterval(560)), 372)          // pauses cumulées
        XCTAssertFalse(c.mustResume(t0.addingTimeInterval(560)))
        XCTAssertTrue(c.mustResume(t0.addingTimeInterval(500 + 1800)))     // 30 min au plus
        XCTAssertEqual(c.delay(t0.addingTimeInterval(9999)), TimeshiftClock.maxDelay)
        c.reset()
        XCTAssertFalse(c.active(t0))
        XCTAssertEqual(TimeshiftClock.format(312), "05:12")
        XCTAssertEqual(TimeshiftClock.format(3912), "1:05:12")
        XCTAssertEqual(TimeshiftClock.format(-3), "00:00")
    }

    /** Faux tuner : envoie `payload` puis ferme ; nil = répond 503. */
    private func fakeTuner(_ payload: Data?) throws -> (NWListener, UInt16) {
        let l = try NWListener(using: .tcp, on: .any)
        let q = DispatchQueue(label: "fake-tuner")
        l.newConnectionHandler = { c in
            c.start(queue: q)
            c.receive(minimumIncompleteLength: 1, maximumLength: 4096) { _, _, _, _ in
                var r = Data(((payload == nil ? "HTTP/1.1 503 Busy\r\nContent-Length: 0\r\n"
                                              : "HTTP/1.1 200 OK\r\nContent-Type: video/mp2t\r\n")
                              + "Connection: close\r\n\r\n").utf8)
                if let p = payload { r += p }
                c.send(content: r, contentContext: .finalMessage, isComplete: true,
                       completion: .contentProcessed { _ in c.cancel() })
            }
        }
        let ready = expectation(description: "faux tuner prêt")
        ready.assertForOverFulfill = false
        l.stateUpdateHandler = { if case .ready = $0 { ready.fulfill() } }
        l.start(queue: q)
        wait(for: [ready], timeout: 5)
        return (l, l.port!.rawValue)
    }

    private func tempDir() -> URL {
        FileManager.default.temporaryDirectory.appendingPathComponent("ts-test-\(UUID().uuidString)", isDirectory: true)
    }

    private func get(_ url: String) -> (Data?, Error?) {
        let done = expectation(description: "GET")
        var out: (Data?, Error?) = (nil, nil)
        Task {
            do { out = (try await Net.request(url, timeout: 20), nil) } catch { out = (nil, error) }
            done.fulfill()
        }
        wait(for: [done], timeout: 30)
        return out
    }

    func testRelayThroughSegments() throws {
        let payload = Data((0..<50_000).map { UInt8($0 % 251) })
        let (tuner, port) = try fakeTuner(payload)
        defer { tuner.cancel() }
        let dir = tempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let ts = Timeshift(dir: dir, segmentSize: 1000)               // 50 segments
        defer { ts.shutdown() }
        guard let live = ts.url(for: "http://127.0.0.1:\(port)/auto/v5") else { return XCTFail("serveur") }
        XCTAssertTrue(live.hasPrefix("http://127.0.0.1:"))
        XCTAssertTrue(live.hasSuffix("/live/\(ts.generation)"))
        let (d, e) = get(live)
        XCTAssertNil(e)
        XCTAssertEqual(d?.count, payload.count)
        XCTAssertEqual(d, payload)                                     // octets identiques, dans l'ordre
        // Segments effacés une fois lus (et à la fin de la connexion)
        let gone = expectation(description: "segments effacés")
        DispatchQueue.global().async {
            for _ in 0..<50 where !ts.segmentFiles().isEmpty { Thread.sleep(forTimeInterval: 0.1) }
            gone.fulfill()
        }
        wait(for: [gone], timeout: 10)
        XCTAssertEqual(ts.segmentFiles(), [])
    }

    func testOldGenerationAndBusyTuner() throws {
        let (tuner, port) = try fakeTuner(nil)
        defer { tuner.cancel() }
        let dir = tempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        let ts = Timeshift(dir: dir, segmentSize: 1000)
        defer { ts.shutdown() }
        let old = ts.url(for: "http://127.0.0.1:\(port)/auto/v1")!
        let cur = ts.url(for: "http://127.0.0.1:\(port)/auto/v2")!
        XCTAssertNotEqual(old, cur)
        if case .http(let c)? = get(old).1 as? NetError { XCTAssertEqual(c, 404) } else { XCTFail("404 attendu") }
        // Tuner occupé (503 du tuner) : le relais répond 503
        if case .http(let c)? = get(cur).1 as? NetError { XCTAssertEqual(c, 503) } else { XCTFail("503 attendu") }
        ts.stop()
        if case .http(let c)? = get(cur).1 as? NetError { XCTAssertEqual(c, 404) } else { XCTFail("404 après stop") }
    }

    func testCleanOld() throws {
        let dir = tempDir()
        defer { try? FileManager.default.removeItem(at: dir) }
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        FileManager.default.createFile(atPath: dir.appendingPathComponent("123-1-0.ts").path, contents: Data([1]))
        FileManager.default.createFile(atPath: dir.appendingPathComponent("autre.txt").path, contents: Data([1]))
        let ts = Timeshift(dir: dir)
        XCTAssertEqual(ts.segmentFiles().count, 1)
        ts.cleanOld()
        XCTAssertEqual(ts.segmentFiles().count, 0)
        XCTAssertTrue(FileManager.default.fileExists(atPath: dir.appendingPathComponent("autre.txt").path))
    }
}
