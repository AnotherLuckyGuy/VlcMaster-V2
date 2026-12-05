import XCTest
@testable import HomeRunCore

/** Format de l'heure (automatique / 24 h / 12 h) et ordre jour/mois. */
final class TimeFormatTests: XCTestCase {
    private let utc = TimeZone(identifier: "UTC")!
    private let us = Locale(identifier: "en_US")
    private let fr = Locale(identifier: "fr_FR")
    // 2 décembre 2026, 20:30 UTC
    private let t = 1_796_243_400

    func testForcedFormats() {
        XCTAssertEqual(TimeFormat.time(epoch: t, mode: 1, locale: us, timeZone: utc), "20:30")
        XCTAssertEqual(TimeFormat.time(epoch: t, mode: 2, locale: fr, timeZone: utc), "8:30 PM")
        XCTAssertEqual(TimeFormat.time(epoch: t - 12 * 3600 - 30 * 60, mode: 2, locale: fr, timeZone: utc), "8:00 AM")
        XCTAssertEqual(TimeFormat.time(epoch: t - 20 * 3600 - 30 * 60, mode: 2, locale: us, timeZone: utc), "12:00 AM")
        XCTAssertEqual(TimeFormat.time(epoch: t + 30 * 60, mode: 1, locale: us, timeZone: utc), "21:00")
    }

    func testSystemFormat() {
        XCTAssertTrue(TimeFormat.systemUses12h(us))
        XCTAssertFalse(TimeFormat.systemUses12h(fr))
        XCTAssertTrue(TimeFormat.uses12h(mode: 0, locale: us))
        XCTAssertFalse(TimeFormat.uses12h(mode: 1, locale: us))
        XCTAssertTrue(TimeFormat.uses12h(mode: 2, locale: fr))
        let a = TimeFormat.time(epoch: t, mode: 0, locale: us, timeZone: utc)
        XCTAssertTrue(a.contains("8:30") && a.contains("PM"), a)
        XCTAssertEqual(TimeFormat.time(epoch: t, mode: 0, locale: fr, timeZone: utc), "20:30")
    }

    func testDayMonth() {
        let d = Date(timeIntervalSince1970: TimeInterval(t))
        XCTAssertTrue(TimeFormat.monthFirst(us))
        XCTAssertFalse(TimeFormat.monthFirst(fr))
        XCTAssertEqual(TimeFormat.dayMonth(d, locale: us, timeZone: utc), "12/02")
        XCTAssertEqual(TimeFormat.dayMonth(d, locale: fr, timeZone: utc), "02/12")
        XCTAssertTrue(TimeFormat.dateTime(d, mode: 1, locale: fr, timeZone: utc).hasSuffix("  20:30"))
    }

    func testHmUsesMode() {
        let old = TimeFormat.mode
        defer { TimeFormat.mode = old }
        TimeFormat.mode = 2
        XCTAssertTrue(hm(t).hasSuffix("M"), hm(t))   // AM / PM selon le fuseau de la machine
        TimeFormat.mode = 1
        XCTAssertFalse(hm(t).contains("M"))
    }
}
