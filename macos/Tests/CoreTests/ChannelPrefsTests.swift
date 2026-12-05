import XCTest
@testable import HomeRunCore

/** Chaînes renommées, masquées, réordonnées ; les réglages des autres playlists mémorisées sont gardés. */
final class ChannelPrefsTests: XCTestCase {
    private let m3u = """
    #EXTM3U
    #EXTINF:-1,2 France 2
    http://t/auto/v2
    #EXTINF:-1,3 France 3
    http://t/auto/v3
    #EXTINF:-1,5 France 5
    http://t/auto/v5
    #EXTINF:-1,6 M6
    http://t/auto/v6
    """

    func testKey() {
        // Même base que Fnv() de Windows et url_key() de Linux
        XCTAssertEqual(ChannelPrefs.key(""), String(format: "%016llx", UInt64(1_469_598_103_934_665_603)))
        XCTAssertEqual(ChannelPrefs.key("a"), "44bd8ad473cd9906")
    }

    func testRename() {
        var c = Playlist.parse(m3u)[1]
        XCTAssertEqual(c.orig, "France 3")
        ChannelPrefs.rename(&c, "  Ma Trois  ")
        XCTAssertEqual(c.name, "Ma Trois")
        XCTAssertEqual(c.label, "3  Ma Trois")
        ChannelPrefs.rename(&c, "   ")
        XCTAssertEqual(c.name, "France 3")
    }

    func testApplyOrderHiddenNames() {
        let l = Playlist.parse(m3u)
        var p = ChannelPrefs()
        p.order[ChannelPrefs.key("http://t/auto/v6")] = 0        // M6 en tête, France 5 ensuite, le reste dans l'ordre
        p.order[ChannelPrefs.key("http://t/auto/v5")] = 1
        p.hidden.insert(ChannelPrefs.key("http://t/auto/v3"))
        p.names[ChannelPrefs.key("http://t/auto/v2")] = "Deux"
        let v = p.apply(l)
        XCTAssertEqual(v.map(\.url), ["http://t/auto/v6", "http://t/auto/v5", "http://t/auto/v2", "http://t/auto/v3"])
        XCTAssertEqual(v[2].name, "Deux")
        XCTAssertEqual(v[2].orig, "France 2")
        XCTAssertTrue(v[3].hidden)
        XCTAssertFalse(ChannelGroups.listed(v[3], showWeb: true))
        XCTAssertEqual(ChannelGroups.visible(v, group: "", groups: [], showWeb: false).count, 3)
    }

    /** Le défaut corrigé sous Windows par a1ac9d4 : enregistrer une playlist ne doit rien effacer des autres. */
    func testSaveKeepsOtherPlaylists() throws {
        let iptv = [Channel(num: "", name: "Arte", url: "https://iptv/arte.m3u8"),
                    Channel(num: "", name: "TV5", url: "https://iptv/tv5.m3u8")]
        var p = ChannelPrefs()
        var a = iptv
        ChannelPrefs.rename(&a[0], "Arte FR")
        a[1].hidden = true
        p.save([a[1], a[0]])                                       // réordonnée aussi

        // Autre playlist (le tuner) : renommage, masquage, réordonnancement
        var t = p.apply(Playlist.parse(m3u))
        ChannelPrefs.rename(&t[0], "Deux")
        t[1].hidden = true
        t.swapAt(2, 3)
        p.save(t)
        // Retour sur la playlist IPTV : rien n'a été perdu
        let back = p.apply(iptv)
        XCTAssertEqual(back.map(\.name), ["TV5", "Arte FR"])
        XCTAssertTrue(back[0].hidden)
        XCTAssertFalse(back[1].hidden)

        // Encore une modification de la playlist IPTV : celles du tuner restent
        var b = back
        b[0].hidden = false
        p.save(b)
        let t2 = p.apply(Playlist.parse(m3u))
        XCTAssertEqual(t2.map(\.name), ["Deux", "France 3", "M6", "France 5"])
        XCTAssertTrue(t2[1].hidden)

        // Nom remis à l'origine : entrée retirée ; enregistrement JSON aller-retour
        var t3 = t2
        ChannelPrefs.rename(&t3[0], "")
        p.save(t3)
        XCTAssertNil(p.names[ChannelPrefs.key("http://t/auto/v2")])
        XCTAssertEqual(p.names[ChannelPrefs.key("https://iptv/arte.m3u8")], "Arte FR")
        let d = try JSONEncoder().encode(p)
        XCTAssertEqual(try JSONDecoder().decode(ChannelPrefs.self, from: d), p)
    }

    func testGuideLinkUsesOriginalName() {
        let xml = """
        <tv><channel id="F2"><display-name>France 2</display-name></channel>
        <programme start="20261202200000 +0000" stop="20261202210000 +0000" channel="F2"><title>JT</title></programme></tv>
        """
        let g = Xmltv.parse(xml, now: 1_796_243_400)
        var c = Playlist.parse(m3u)[0]
        ChannelPrefs.rename(&c, "Ma chaîne")
        XCTAssertEqual(Xmltv.link([c], to: g), [c.url: "F2"])
    }
}
