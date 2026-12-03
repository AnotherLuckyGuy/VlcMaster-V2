import XCTest
@testable import HomeRunCore

/** Playlists IPTV : attributs #EXTINF, guide annoncé (PickTvg), groupes, liens web, groupe du pays. */
final class GroupTests: XCTestCase {
    private let m3u = """
    #EXTM3U x-tvg-url="https://ex.org/epg_DE1.xml.gz, https://ex.org/epg_FR1.xml.gz,https://ex.org/epg_US1.xml.gz"
    #EXTINF:-1 tvg-id="CNN.us" tvg-country="US" group-title="USA",CNN
    http://ex.org/cnn.m3u8
    #EXTINF:-1 tvg-id="TF1.fr" tvg-name="TF1 HD" tvg-country="FR" group-title="France, Belgique",TF1
    http://ex.org/tf1.m3u8
    #EXTINF:-1 tvg-country="FR" group-title="France, Belgique",France 24
    https://www.youtube.com/watch?v=abc
    #EXTINF:-1 tvg-name="Sans Nom",
    http://ex.org/x.ts
    #EXTINF:-1 group-title="USA",Twitch
    https://twitch.tv/foo
    """

    func testParseAttributes() {
        let r = Playlist.parseFull(m3u, country: "FR")
        XCTAssertEqual(r.channels.count, 5)
        let tf1 = r.channels[1]
        XCTAssertEqual(tf1.name, "TF1")                      // virgule entre guillemets ignorée
        XCTAssertEqual(tf1.group, "France, Belgique")
        XCTAssertEqual(tf1.tvgId, "TF1.fr")
        XCTAssertEqual(tf1.tvgName, "TF1 HD")
        XCTAssertEqual(tf1.country, "FR")
        XCTAssertEqual(r.channels[3].name, "Sans Nom")       // nom vide : tvg-name
        XCTAssertTrue(r.channels[2].isWebLink)
        XCTAssertTrue(r.channels[4].isWebLink)
        XCTAssertFalse(tf1.isWebLink)
        XCTAssertEqual(r.tvg, "https://ex.org/epg_FR1.xml.gz")
    }

    func testPickTvg() {
        let l = "https://a/epg_DE1.xml.gz,https://a/epg_FR1.xml.gz"
        XCTAssertEqual(Playlist.pickTvg(l, country: "fr"), "https://a/epg_FR1.xml.gz")
        XCTAssertEqual(Playlist.pickTvg(l, country: "IT"), "https://a/epg_DE1.xml.gz")
        XCTAssertEqual(Playlist.pickTvg("https://a/FR/guide.xml,https://a/US/guide.xml", country: "US"),
                       "https://a/US/guide.xml")
        XCTAssertEqual(Playlist.pickTvg("https://a/frog.xml,https://a/x-fr.xml", country: "FR"), "https://a/x-fr.xml")
        XCTAssertEqual(Playlist.pickTvg(" https://one/guide.xml ", country: "FR"), "https://one/guide.xml")
        XCTAssertEqual(Playlist.pickTvg("", country: "FR"), "")
    }

    func testHDHomeRunLineupHasNoGroups() {
        let l = Playlist.parse("""
        #EXTM3U
        #EXTINF:-1 channel-number="1" tvg-chno="1",1 TF1
        http://192.168.1.20:5004/auto/v1
        #EXTINF:-1 channel-number="2",2 France 2
        http://192.168.1.20:5004/auto/v2
        """)
        XCTAssertEqual(l.map(\.name), ["TF1", "France 2"])
        XCTAssertTrue(l[0].isTuner)
        XCTAssertTrue(ChannelGroups.groups(l, showWeb: false).isEmpty)
        XCTAssertEqual(ChannelGroups.visible(l, group: "", groups: [], showWeb: false).count, 2)
    }

    func testGroupsAndVisible() {
        let chs = Playlist.parse(m3u)
        let gs = ChannelGroups.groups(chs, showWeb: false)
        XCTAssertEqual(gs, ["USA", "France, Belgique", ChannelGroups.none])
        let c = ChannelGroups.counts(chs, showWeb: false)
        XCTAssertEqual(c.all, 3)
        XCTAssertEqual(c.by["USA"], 1)
        XCTAssertEqual(ChannelGroups.counts(chs, showWeb: true).all, 5)
        XCTAssertEqual(ChannelGroups.visible(chs, group: "France, Belgique", groups: gs, showWeb: false).map(\.name), ["TF1"])
        XCTAssertEqual(ChannelGroups.visible(chs, group: "France, Belgique", groups: gs, showWeb: true).map(\.name),
                       ["TF1", "France 24"])
        XCTAssertEqual(ChannelGroups.visible(chs, group: ChannelGroups.all, groups: gs, showWeb: false).count, 3)
        XCTAssertEqual(ChannelGroups.visible(chs, group: ChannelGroups.none, groups: gs, showWeb: false).map(\.name),
                       ["Sans Nom"])
    }

    func testOnlyOneGroupMeansNoMenu() {
        let chs = [Channel(num: "", name: "A", url: "http://a", group: "News"),
                   Channel(num: "", name: "B", url: "http://b", group: "News")]
        XCTAssertTrue(ChannelGroups.groups(chs, showWeb: false).isEmpty)
        // un groupe fait seulement de liens web masqués ne compte pas
        let w = chs + [Channel(num: "", name: "Y", url: "https://youtu.be/x", group: "Web")]
        XCTAssertTrue(ChannelGroups.groups(w, showWeb: false).isEmpty)
        XCTAssertEqual(ChannelGroups.groups(w, showWeb: true), ["News", "Web"])
    }

    func testResolveGroup() {
        let chs = Playlist.parse(m3u)
        let gs = ChannelGroups.groups(chs, showWeb: false)
        // premier chargement : groupe du pays
        XCTAssertEqual(ChannelGroups.resolve(saved: "", groups: gs, channels: chs, showWeb: false, country: "FR"),
                       "France, Belgique")
        XCTAssertEqual(ChannelGroups.resolve(saved: "", groups: gs, channels: chs, showWeb: false, country: "US"), "USA")
        XCTAssertEqual(ChannelGroups.resolve(saved: "", groups: gs, channels: chs, showWeb: false, country: "JP"), "")
        // choix mémorisé conservé, groupe disparu remplacé
        XCTAssertEqual(ChannelGroups.resolve(saved: "USA", groups: gs, channels: chs, showWeb: false, country: "FR"), "USA")
        XCTAssertEqual(ChannelGroups.resolve(saved: "*", groups: gs, channels: chs, showWeb: false, country: "FR"), "*")
        XCTAssertEqual(ChannelGroups.resolve(saved: "Old", groups: gs, channels: chs, showWeb: false, country: "FR"),
                       "France, Belgique")
        // plusieurs pays « FR;BE »
        let multi = [Channel(num: "", name: "A", url: "http://a", group: "Euro", country: "fr;be"),
                     Channel(num: "", name: "B", url: "http://b", group: "Other", country: "FRA")]
        let g2 = ChannelGroups.groups(multi, showWeb: false)
        XCTAssertEqual(ChannelGroups.resolve(saved: "", groups: g2, channels: multi, showWeb: false, country: "BE"), "Euro")
    }
}
