import XCTest
@testable import HomeRunCore

final class SizePresetsTests: XCTestCase {
    func testParse() {
        let p = SizePresets.parse(SizePresets.defaultText)
        XCTAssertEqual(p.map { $0.label }, ["1080p", "720p", "480p", "240p"])
        XCTAssertEqual(p[0].width, 1920)
        XCTAssertEqual(p[0].height, 1080)
        XCTAssertEqual(p[2].width, 854)      // 480 × 16/9 = 853,3 → largeur paire
        let q = SizePresets.parse("1280x720; 800×600,abc, 10x10 640X360 9999p")
        XCTAssertEqual(q, [SizePreset(label: "1280×720", width: 1280, height: 720),
                           SizePreset(label: "800×600", width: 800, height: 600),
                           SizePreset(label: "640×360", width: 640, height: 360)])
        XCTAssertEqual(SizePresets.parse(""), [])
    }

    func testProgFraction() {
        XCTAssertEqual(progFraction(start: 100, end: 200, now: 150), 0.5)
        XCTAssertEqual(progFraction(start: 100, end: 200, now: 50), 0)
        XCTAssertEqual(progFraction(start: 100, end: 200, now: 500), 1)
        XCTAssertEqual(progFraction(start: 100, end: 100, now: 100), 0)
    }

    func testUpdaterPage() {
        let j: [String: Any] = ["tag_name": "v9.1", "html_url": "https://github.com/x/y/releases/tag/v9.1",
                                "assets": [["name": "HomeRun.dmg", "browser_download_url": "https://d/HomeRun.dmg"]]]
        let i = Updater.parse(j, current: "9.0")
        XCTAssertEqual(i?.page, "https://github.com/x/y/releases/tag/v9.1")
        XCTAssertEqual(i?.newer, true)
        XCTAssertEqual(Updater.parse(["tag_name": "v1"], current: "2")?.page, Updater.page)
    }
}
