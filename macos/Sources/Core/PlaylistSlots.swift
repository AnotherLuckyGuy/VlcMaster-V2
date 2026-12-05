import Foundation

/**
 * Une des 5 playlists mémorisées : nom, adresse, guide XMLTV (adresse ou fichier) et dernière chaîne.
 * (↔ C.plName / C.plUrl / C.plEpg / C.plLast, PlSwitch, PlFillCombo de src/vlcmaster.c)
 */
public struct PlaylistSlot: Codable, Equatable {
    public var name = ""
    public var url = ""
    public var xmltv = ""
    public var last = ""

    public init(name: String = "", url: String = "", xmltv: String = "", last: String = "") {
        self.name = name
        self.url = url
        self.xmltv = xmltv
        self.last = last
    }

    public static let count = 5

    /** Toujours 5 emplacements. */
    public static func padded(_ v: [PlaylistSlot]) -> [PlaylistSlot] {
        var o = Array(v.prefix(count))
        while o.count < count { o.append(PlaylistSlot()) }
        return o
    }

    /** Emplacements utilisés (la première playlist l'est toujours : adresse par défaut du tuner). */
    public static func used(_ v: [PlaylistSlot]) -> [Int] {
        v.indices.filter { $0 == 0 || !v[$0].url.trimmingCharacters(in: .whitespaces).isEmpty }
    }

    /**
     * Titre affiché : le nom, sinon l'hôte de l'adresse ou le nom du fichier, sinon fallback
     * (« Playlist 2 »).
     */
    public static func title(_ s: PlaylistSlot, fallback: String) -> String {
        let n = s.name.trimmingCharacters(in: .whitespaces)
        if !n.isEmpty { return n }
        let u = s.url.trimmingCharacters(in: .whitespaces)
        if u.isEmpty { return fallback }
        if u.hasPrefix("/") || u.hasPrefix("file://") {
            return (u as NSString).lastPathComponent
        }
        if let h = URL(string: u)?.host, !h.isEmpty { return h }
        return u
    }
}

/** Choix de la source du guide d'une playlist.  (↔ GuideXmlSrc, GuideKey) */
public enum GuideSource {
    /**
     * « X:adresse » : XMLTV choisi dans les paramètres, sinon annoncé par la playlist (url-tvg / x-tvg-url) ;
     * « H:http://tuner » : service SiliconDust du tuner de la playlist (adresse http) ; "" : aucun guide possible.
     */
    public static func key(xmltv: String, announced: String, playlistURL: String) -> String {
        let x = xmltv.trimmingCharacters(in: .whitespaces)
        if !x.isEmpty { return "X:" + x }
        let a = announced.trimmingCharacters(in: .whitespaces)
        if !a.isEmpty { return "X:" + a }
        let p = playlistURL.trimmingCharacters(in: .whitespaces)
        if p.lowercased().hasPrefix("http") { return "H:" + tunerBase(of: p) }
        return ""
    }
}
