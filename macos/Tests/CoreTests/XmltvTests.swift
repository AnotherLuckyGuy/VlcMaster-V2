import XCTest
@testable import HomeRunCore

/** Guide XMLTV : heures, entités, analyse, gzip / zip (décompression du système), noms normalisés, liaison. */
final class XmltvTests: XCTestCase {
    // 2 décembre 2026, 20:30 UTC
    private let now = 1_796_243_400

    private let xml = """
    <?xml version="1.0" encoding="UTF-8"?>
    <!DOCTYPE tv SYSTEM "xmltv.dtd">
    <tv generator-info-name="test">
      <channel id="TF1.fr">
        <display-name>TF1 HD</display-name>
        <display-name>TF1</display-name>
      </channel>
      <channel id="C1.fr"><display-name lang="fr">Canal+</display-name></channel>
      <channel id="TFS.fr"><display-name>TF1 Séries Films</display-name></channel>
      <channel id="Empty.fr"><display-name>Vide</display-name></channel>
      <programme start="20261202210000 +0100" stop="20261202220000 +0100" channel="TF1.fr">
        <title lang="fr">Film &amp; débat</title>
        <sub-title>Épisode &#233;tonnant</sub-title>
        <episode-num system="xmltv_ns">1.4.0/1</episode-num>
        <desc><![CDATA[Résumé <b>gras</b>]]></desc>
      </programme>
      <programme start="20261202200000 +0100" stop="20261202210000 +0100" channel="TF1.fr">
        <title>Journal</title>
      </programme>
      <programme start="20261202203000 +0100" stop="20261202204500 +0100" channel="TF1.fr">
        <title>Chevauche</title>
      </programme>
      <programme start="20261202190000" stop="20261202200000" channel="C1.fr">
        <title>Info</title><episode-num system="onscreen">S2 E3</episode-num>
      </programme>
      <programme start="20261202200000 +0000" stop="20261202210000 +0000" channel="TFS.fr"><title>Série</title></programme>
      <programme start="20261120200000 +0000" stop="20261120210000 +0000" channel="Empty.fr"><title>Trop vieux</title></programme>
      <programme start="20261220200000 +0000" stop="20261220210000 +0000" channel="Empty.fr"><title>Trop loin</title></programme>
    </tv>
    """

    func testTime() {
        XCTAssertEqual(Xmltv.time("20261202203000 +0000"), now)
        XCTAssertEqual(Xmltv.time("20261202213000 +0100"), now)
        XCTAssertEqual(Xmltv.time("20261202153000 -0500"), now)
        XCTAssertEqual(Xmltv.time("202612022030"), now)               // secondes facultatives
        XCTAssertEqual(Xmltv.time("2026120220"), now - 30 * 60)       // minutes aussi
        XCTAssertEqual(Xmltv.time("2026x"), 0)
        XCTAssertEqual(Xmltv.time(""), 0)
    }

    func testDecode() {
        XCTAssertEqual(Xmltv.decode("a &amp; b &lt;c&gt; &quot;d&quot; &apos;e&apos;"), "a & b <c> \"d\" 'e'")
        XCTAssertEqual(Xmltv.decode("&#233;t&#xE9; &unknown; &"), "été &unknown; &")
        XCTAssertEqual(Xmltv.decode("x<![CDATA[<b>&amp;</b>]]>y"), "x<b>&amp;</b>y")
    }

    func testParse() {
        let g = Xmltv.parse(xml, now: now)
        XCTAssertTrue(g.xml)
        XCTAssertEqual(g.order, ["TF1.fr", "C1.fr", "TFS.fr"])      // chaîne sans programme utile retirée
        let tf1 = g.channels["TF1.fr"]!
        XCTAssertEqual(tf1.name, "TF1 HD")
        XCTAssertEqual(tf1.keys, ["tf1"])                            // « TF1 HD » et « TF1 » : même clé
        XCTAssertEqual(tf1.progs.map(\.title), ["Journal", "Film & débat"])   // triés, chevauchement retiré
        let film = tf1.progs[1]
        XCTAssertEqual(film.start, now - 30 * 60)                    // 21:00 +0100 = 20:00 UTC
        XCTAssertEqual(film.end, now + 30 * 60)
        XCTAssertEqual(film.episode, "Épisode étonnant (S02E05)")
        XCTAssertEqual(film.synopsis, "Résumé <b>gras</b>")
        XCTAssertEqual(g.channels["C1.fr"]!.keys, ["canalplus"])
        XCTAssertEqual(g.channels["C1.fr"]!.progs.first?.episode, "S2 E3")
        XCTAssertEqual(g.maxEnd, now + 30 * 60)
    }

    // Même petit guide : gzip (gzip.compress) et zip (zipfile, un readme.txt avant guide.xml)
    private let gz = "H4sIAAAAAAAC/1WOzQrCMBCE732KsFdpk/QgHjbpRYp4rg8Q2qiB/JQkFn17Ixape1jYGXbmw+7pLFl0TCZ4AbxhQLQfw2T8TcBl6OsDdLLCvEgc78p7bYmZBAw9b64RJE4mzVa9aq+clkUlpyPSPxHp+lhi5hhuUTmnScoqZgEta/e8rJZ9huwYZ4Ug5TBvPL711rANQjbZankOj+iVRfo9kf66Si8t/NUbcr3nz+wAAAA="
    private let zip = "UEsDBBQAAAAIADZahV2GphA2BwAAAAUAAAAKAAAAcmVhZG1lLnR4dMtIzcnJBwBQSwMEFAAAAAgANlqFXXK958+fAAAA7AAAAAkAAABndWlkZS54bWxVTksKwjAU3OcUIVtp81mIi5fXjRRxXQ8Q2qiBfEoSi95exCJ1djPDfKB7Bk8Xm4tLUTPZCkZtHNPk4k2zy9A3B9YhgbogjHcTo/XUTZoNvWyvmSFMrszevJpogsWhl/R0BP4nAl+DSGDO6ZZNCJaWanLVTAm1l0ooJT6gOyGFYLTUNG88ufXWss2F6qq3eE6PHI0H/qXAf1tIgNcFyRtQSwECFAAUAAAACAA2WoVdhqYQNgcAAAAFAAAACgAAAAAAAAAAAAAAgAEAAAAAcmVhZG1lLnR4dFBLAQIUABQAAAAIADZahV1yvefPnwAAAOwAAAAJAAAAAAAAAAAAAACAAS8AAABndWlkZS54bWxQSwUGAAAAAAIAAgBvAAAA9QAAAAAA"

    func testGzipAndZip() throws {
        for b64 in [gz, zip] {
            let g = try Xmltv.parse(data: Data(base64Encoded: b64)!, now: now)
            XCTAssertEqual(g.order, ["TF1.fr"])
            XCTAssertEqual(g.channels["TF1.fr"]!.progs.first?.title, "Journal")
            XCTAssertEqual(g.channels["TF1.fr"]!.progs.first?.start, now - 90 * 60)
        }
        let raw = Data(xml.utf8)
        XCTAssertEqual(try Xmltv.unpack(raw), raw)                    // .xml brut : inchangé
    }

    func testBadFiles() {
        XCTAssertThrowsError(try Xmltv.parse(data: Data("hello".utf8), now: now)) {
            XCTAssertEqual($0 as? XmltvError, .notXmltv)
        }
        XCTAssertThrowsError(try Xmltv.parse(data: Data("<tv></tv>".utf8), now: now)) {
            XCTAssertEqual($0 as? XmltvError, .noProgrammes)
        }
        var bad = [UInt8](Data(base64Encoded: gz)!)
        for i in 10..<40 { bad[i] = 0xFF }   // bloc deflate de type 3 : invalide
        XCTAssertThrowsError(try Xmltv.unpack(Data(bad)))
        XCTAssertThrowsError(try Xmltv.unpack(Data([0x50, 0x4B, 3, 4] + [UInt8](repeating: 0, count: 30))))
    }

    func testNormKey() {
        XCTAssertEqual(Xmltv.normKey("TF1 HD"), "tf1")
        XCTAssertEqual(Xmltv.normKey("Canal+"), "canalplus")
        XCTAssertEqual(Xmltv.normKey("France 2 FHD"), "france2")
        XCTAssertEqual(Xmltv.normKey("Arte 4K"), "arte")
        XCTAssertEqual(Xmltv.normKey("Télé-Québec"), "telequebec")
        XCTAssertEqual(Xmltv.normKey("RMC Découverte"), "rmcdecouverte")
        XCTAssertEqual(Xmltv.normKey("HD"), "hd")                       // jamais vidé
        XCTAssertEqual(Xmltv.normKey("M6 SD"), "m6")
    }

    func testLink() {
        var g = Xmltv.parse(xml, now: now)
        let chs = [
            Channel(num: "", name: "Inconnue", url: "u1", tvgId: "tf1.FR"),            // tvg-id (casse ignorée)
            Channel(num: "4", name: "CANAL+ HD", url: "u2"),                           // nom normalisé
            Channel(num: "20", name: "TF1 Séries Fil", url: "u3"),                     // nom tronqué ≥ 6
            Channel(num: "", name: "X", url: "u4", tvgName: "TF1"),                    // tvg-name
            Channel(num: "", name: "TF1 S", url: "u5"),                                // trop court pour le préfixe
            Channel(num: "", name: "Rien", url: "u6"),
        ]
        XCTAssertEqual(g.link(chs), 4)
        XCTAssertEqual(g.links, ["u1": "TF1.fr", "u2": "C1.fr", "u3": "TFS.fr", "u4": "TF1.fr"])
        XCTAssertEqual(g.at(chs[1], now - 3600)?.title, "Info")   // 19:00–20:00 UTC
        XCTAssertNil(g.at(chs[5], now))
        XCTAssertEqual(g.at(chs[0], now)?.title, "Film & débat")
        XCTAssertEqual(g.next(chs[2], now - 3600)?.title, "Série")
    }

    func testStale() {
        var g = GuideData()
        g.xml = true
        g.loadedAt = Date().addingTimeInterval(-5 * 3600)
        XCTAssertFalse(g.stale)                                       // XMLTV : 6 h
        g.loadedAt = Date().addingTimeInterval(-7 * 3600)
        XCTAssertTrue(g.stale)
    }

    func testPlaylistSlots() {
        let v = PlaylistSlot.padded([PlaylistSlot(url: "http://192.168.1.20/lineup.m3u"),
                                     PlaylistSlot(), PlaylistSlot(name: "Free-TV", url: "https://ex.org/free.m3u8")])
        XCTAssertEqual(v.count, 5)
        XCTAssertEqual(PlaylistSlot.used(v), [0, 2])
        XCTAssertEqual(PlaylistSlot.title(v[0], fallback: "P1"), "192.168.1.20")
        XCTAssertEqual(PlaylistSlot.title(v[1], fallback: "P2"), "P2")
        XCTAssertEqual(PlaylistSlot.title(v[2], fallback: "P3"), "Free-TV")
        XCTAssertEqual(PlaylistSlot.title(PlaylistSlot(url: "/Users/x/tv.m3u"), fallback: ""), "tv.m3u")
        let data = try! JSONEncoder().encode(v)
        XCTAssertEqual(try! JSONDecoder().decode([PlaylistSlot].self, from: data), v)
    }

    func testGuideSource() {
        XCTAssertEqual(GuideSource.key(xmltv: " /a/g.xml ", announced: "http://x", playlistURL: "http://t/lineup.m3u"),
                       "X:/a/g.xml")
        XCTAssertEqual(GuideSource.key(xmltv: "", announced: "https://e/g.xml.gz", playlistURL: "http://t/lineup.m3u"),
                       "X:https://e/g.xml.gz")
        XCTAssertEqual(GuideSource.key(xmltv: "", announced: "", playlistURL: "http://10.0.0.5:80/lineup.m3u"),
                       "H:http://10.0.0.5:80")
        XCTAssertEqual(GuideSource.key(xmltv: "", announced: "", playlistURL: "/Users/x/tv.m3u"), "")
    }
}
