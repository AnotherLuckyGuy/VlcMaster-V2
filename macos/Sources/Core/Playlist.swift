import Foundation

/** Une chaîne de la playlist. */
public struct Channel: Equatable {
    public let num: String
    /** Nom affiché (peut être renommé par l'utilisateur) ; orig = nom donné par la playlist. */
    public var name: String
    public let url: String
    public let orig: String
    /** Masquée de la liste (Chaînes…, clic droit › Masquer de la liste). */
    public var hidden = false
    /** Attributs des playlists IPTV (#EXTINF) : group-title, tvg-id, tvg-name, tvg-country. */
    public var group = ""
    public var tvgId = ""
    public var tvgName = ""
    public var country = ""

    public init(num: String, name: String, url: String, group: String = "", tvgId: String = "",
                tvgName: String = "", country: String = "") {
        self.num = num
        self.name = name
        self.orig = name
        self.url = url
        self.group = group
        self.tvgId = tvgId
        self.tvgName = tvgName
        self.country = country
    }

    public var label: String { num.isEmpty ? name : "\(num)  \(name)" }

    /** Lien vers une page YouTube / Dailymotion / Twitch (pas un flux : VLC ne sait souvent pas le lire). */
    public var isWebLink: Bool { Playlist.isWebLink(url) }

    /** Chaîne d'un tuner HDHomeRun (http://ip:5004/auto/v…) ; sinon chaîne IPTV. */
    public var isTuner: Bool { url.contains(":5004/auto/") }
}

/** Playlist analysée : chaînes et guide XMLTV annoncé par #EXTM3U (url-tvg / x-tvg-url). */
public struct PlaylistResult {
    public var channels: [Channel] = []
    public var tvg = ""
}

/** Lecture des playlists M3U : lineup du HDHomeRun (http://<ip>/lineup.m3u) ou playlist IPTV.  (↔ ParseM3U) */
public enum Playlist {
    /** Valeur d'un attribut d'une ligne #EXTINF / #EXTM3U (ex. tvg-chno="5"). */
    static func attr(_ name: String, in line: String) -> String {
        guard let r = line.range(of: name + "=\"") else { return "" }
        let rest = line[r.upperBound...]
        return String(rest.prefix { $0 != "\"" })
    }

    public static func isWebLink(_ url: String) -> Bool {
        let l = url.lowercased()
        return ["youtube.com", "youtu.be", "dailymotion.com", "dai.ly", "twitch.tv"].contains { l.contains($0) }
    }

    /** Pays de l'utilisateur (code ISO à deux lettres, réglages régionaux de macOS). */
    public static var userCountry: String {
        if #available(macOS 13, *) { return Locale.current.region?.identifier ?? "" }
        return Locale.current.regionCode ?? ""
    }

    /**
     * Guide annoncé : une adresse, ou une liste séparée par des virgules (Free-TV en annonce une par pays).
     * Dans une liste : celle du pays de l'utilisateur (« …_FR1.xml.gz »), sinon la première.   (↔ PickTvg)
     */
    public static func pickTvg(_ list: String, country: String = userCountry) -> String {
        let items = list.split(separator: ",").map { $0.trimmingCharacters(in: .whitespaces) }.filter { !$0.isEmpty }
        guard items.count > 1 else { return items.first ?? "" }
        let cc = country.uppercased()
        if cc.count == 2 {
            for it in items {
                let u = Array(it.uppercased())
                for i in 0..<max(0, u.count - 2) where "_-/".contains(u[i]) && String(u[i + 1...i + 2]) == cc
                    && (i + 3 >= u.count || !u[i + 3].isLetter) {
                    return it
                }
            }
        }
        return items[0]
    }

    public static func parseFull(_ text: String, country: String = userCountry) -> PlaylistResult {
        var res = PlaylistResult()
        var name = "", num = "", grp = "", tid = "", tnm = "", cty = ""
        for raw in text.components(separatedBy: .newlines) {
            var line = raw.trimmingCharacters(in: .whitespaces)
            if line.hasPrefix("\u{FEFF}") { line.removeFirst() }
            if line.isEmpty { continue }
            let up = line.uppercased()
            if up.hasPrefix("#EXTM3U") {
                if res.tvg.isEmpty {
                    var l = attr("url-tvg", in: line)
                    if l.isEmpty { l = attr("x-tvg-url", in: line) }
                    res.tvg = pickTvg(l, country: country)
                }
            } else if up.hasPrefix("#EXTINF") {
                num = attr("channel-number", in: line)
                if num.isEmpty { num = attr("tvg-chno", in: line) }
                grp = attr("group-title", in: line)
                tid = attr("tvg-id", in: line)
                tnm = attr("tvg-name", in: line)
                cty = attr("tvg-country", in: line)
                // nom : après la première virgule hors guillemets
                name = ""
                var q = false
                var idx = line.index(line.startIndex, offsetBy: 7)
                while idx < line.endIndex {
                    let c = line[idx]
                    if c == "\"" { q.toggle() } else if c == "," && !q {
                        name = String(line[line.index(after: idx)...]).trimmingCharacters(in: .whitespaces)
                        break
                    }
                    idx = line.index(after: idx)
                }
                if name.isEmpty { name = tnm }
            } else if !line.hasPrefix("#") {
                if num.isEmpty { num = capture("/v(\\d+(?:\\.\\d+)?)$", in: line) ?? "" }
                if name.isEmpty { name = line.components(separatedBy: "/").last ?? line }
                // « 1 TF1 » : numéro en tête du nom (format HDHomeRun)
                if !num.isEmpty, name.hasPrefix(num + " ") {
                    name = String(name.dropFirst(num.count + 1)).trimmingCharacters(in: .whitespaces)
                }
                res.channels.append(Channel(num: num, name: name, url: line, group: grp, tvgId: tid,
                                            tvgName: tnm, country: cty))
                name = ""; num = ""; grp = ""; tid = ""; tnm = ""; cty = ""
            }
        }
        return res
    }

    public static func parse(_ text: String) -> [Channel] { parseFull(text).channels }

    private static func capture(_ pattern: String, in s: String) -> String? {
        guard let re = try? NSRegularExpression(pattern: pattern) else { return nil }
        let ns = s as NSString
        guard let m = re.firstMatch(in: s, range: NSRange(location: 0, length: ns.length)), m.numberOfRanges > 1,
              m.range(at: 1).location != NSNotFound else { return nil }
        return ns.substring(with: m.range(at: 1))
    }

    public static func loadFull(_ url: String) async throws -> PlaylistResult {
        if url.hasPrefix("/") || url.hasPrefix("file://") {
            let path = url.hasPrefix("file://") ? (URL(string: url)?.path ?? url) : url
            let d = try Data(contentsOf: URL(fileURLWithPath: path))
            return parseFull(String(decoding: d, as: UTF8.self))
        }
        return parseFull(try await Net.getString(url, timeout: 15))
    }

    public static func load(_ url: String) async throws -> [Channel] { try await loadFull(url).channels }
}

/**
 * Filtre par groupe des playlists IPTV (group-title).  Le menu des groupes n'apparaît que si la
 * playlist a au moins deux groupes dont un nommé (jamais avec la lineup d'un HDHomeRun).
 * Les liens YouTube / Dailymotion / Twitch sont masqués sauf demande.    (↔ BuildGroups, RebuildVisible)
 */
public enum ChannelGroups {
    /** Clé des chaînes sans groupe. */
    public static let none = "\u{1}"
    /** Clé « toutes les chaînes » (choix explicite de l'utilisateur). */
    public static let all = "*"

    public static func key(_ c: Channel) -> String { c.group.isEmpty ? none : c.group }

    public static func listed(_ c: Channel, showWeb: Bool) -> Bool { !c.hidden && (showWeb || !c.isWebLink) }

    /** Groupes dans l'ordre d'apparition ; vide = pas de filtre. */
    public static func groups(_ chs: [Channel], showWeb: Bool) -> [String] {
        var out: [String] = []
        var named = false
        for c in chs where listed(c, showWeb: showWeb) {
            if !c.group.isEmpty { named = true }
            let k = key(c)
            if !out.contains(k) { out.append(k) }
        }
        return named && out.count >= 2 ? out : []
    }

    /** Nombre de chaînes affichables par groupe, et en tout. */
    public static func counts(_ chs: [Channel], showWeb: Bool) -> (all: Int, by: [String: Int]) {
        var by: [String: Int] = [:]
        var all = 0
        for c in chs where listed(c, showWeb: showWeb) {
            all += 1
            by[key(c), default: 0] += 1
        }
        return (all, by)
    }

    /**
     * Groupe à utiliser : le groupe mémorisé s'il existe ; sinon (premier chargement, groupe disparu)
     * celui des chaînes du pays de l'utilisateur (tvg-country), sinon toutes les chaînes ("").
     */
    public static func resolve(saved: String, groups gs: [String], channels: [Channel], showWeb: Bool,
                               country: String = Playlist.userCountry) -> String {
        if gs.isEmpty { return "" }
        if saved == all || gs.contains(saved) { return saved }
        let cc = country.uppercased()
        guard cc.count == 2 else { return "" }
        for c in channels where listed(c, showWeb: showWeb) && !c.group.isEmpty {
            let codes = c.country.uppercased().split(whereSeparator: { ";, ".contains($0) })
            if codes.contains(where: { $0.prefix(2) == cc && ($0.count == 2 || !$0.dropFirst(2).first!.isLetter) }) {
                return c.group
            }
        }
        return ""
    }

    /** Chaînes affichées : liens web masqués, filtre de groupe ("" ou "*" = toutes). */
    public static func visible(_ chs: [Channel], group: String, groups gs: [String], showWeb: Bool) -> [Channel] {
        let filter = !gs.isEmpty && !group.isEmpty && group != all
        return chs.filter { listed($0, showWeb: showWeb) && (!filter || key($0) == group) }
    }
}

/**
 * Chaînes renommées, masquées et réordonnées par l'utilisateur.  (↔ [Noms] [Masquees] [Ordre] de Windows,
 * channels.ini de Linux)  Clé = hash FNV-1a de l'adresse du flux (même base que Fnv() de Windows), donc
 * valable quelle que soit la playlist : enregistrer la liste en cours ne touche pas aux entrées des autres
 * playlists mémorisées (défaut corrigé sous Windows par a1ac9d4).
 */
public struct ChannelPrefs: Codable, Equatable {
    public var names: [String: String] = [:]
    public var hidden: Set<String> = []
    public var order: [String: Int] = [:]

    public init() {}

    /** Même base que Fnv() de Windows (1469598103934665603, un chiffre de moins que la base FNV standard). */
    public static func key(_ url: String) -> String {
        var h: UInt64 = 1_469_598_103_934_665_603
        for b in url.utf8 {
            h ^= UInt64(b)
            h = h &* 1_099_511_628_211
        }
        return String(format: "%016llx", h)
    }

    /** Nouveau nom (espaces retirés) ; vide = nom d'origine. */
    public static func rename(_ c: inout Channel, _ name: String) {
        let n = name.trimmingCharacters(in: .whitespacesAndNewlines)
        c.name = n.isEmpty ? c.orig : n
    }

    /** Noms, masquage et ordre appliqués à une playlist chargée ; tri stable (ordre choisi, sinon celui de la playlist). */
    public func apply(_ chs: [Channel]) -> [Channel] {
        var out: [(k: Int, c: Channel)] = []
        for (i, c0) in chs.enumerated() {
            var c = c0
            let k = ChannelPrefs.key(c.url)
            if let n = names[k] { ChannelPrefs.rename(&c, n) }
            c.hidden = hidden.contains(k)
            out.append((order[k] ?? 1_000_000 + i, c))
        }
        return out.enumerated().sorted { a, b in
            a.element.k != b.element.k ? a.element.k < b.element.k : a.offset < b.offset
        }.map { $0.element.c }
    }

    /** Enregistre la playlist en cours, dans l'ordre affiché ; les entrées des autres playlists sont gardées. */
    public mutating func save(_ chs: [Channel]) {
        for (i, c) in chs.enumerated() {
            let k = ChannelPrefs.key(c.url)
            if c.name != c.orig { names[k] = c.name } else { names.removeValue(forKey: k) }
            if c.hidden { hidden.insert(k) } else { hidden.remove(k) }
            order[k] = i
        }
    }
}
