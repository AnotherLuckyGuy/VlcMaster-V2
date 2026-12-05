import Foundation

public enum XmltvError: Error, LocalizedError {
    case damaged          // archive endommagée
    case empty            // archive vide
    case method           // compression non prise en charge
    case tooBig           // > 512 Mo décompressés
    case notXmltv         // ce n'est pas un guide XMLTV
    case noProgrammes     // aucun programme pour les prochains jours

    public var errorDescription: String? {
        switch self {
        case .damaged: return "XMLTV: damaged archive"
        case .empty: return "XMLTV: empty archive"
        case .method: return "XMLTV: unsupported compression"
        case .tooBig: return "XMLTV: too big"
        case .notXmltv: return "not an XMLTV guide"
        case .noProgrammes: return "no programmes"
        }
    }
}

/**
 * Guide TV au format XMLTV (↔ src/xmltv.h) : adresse http(s) ou fichier local, .xml brut, .xml.gz ou .zip.
 * Décompression par le système (Compression, « zlib » = deflate brut RFC 1951), analyse des balises <channel>
 * et <programme>, programmes gardés de 6 h avant à 4 jours après maintenant.
 */
public enum Xmltv {
    static let maxBytes = 512 << 20

    // MARK: décompression

    static func le16(_ b: [UInt8], _ p: Int) -> Int { Int(b[p]) | Int(b[p + 1]) << 8 }
    static func le32(_ b: [UInt8], _ p: Int) -> Int { le16(b, p) | le16(b, p + 2) << 16 }

    /** Deflate brut → octets. */
    static func inflate(_ b: ArraySlice<UInt8>) throws -> Data {
        guard let d = try? (Data(b) as NSData).decompressed(using: .zlib) as Data else { throw XmltvError.damaged }
        if d.count > maxBytes { throw XmltvError.tooBig }
        return d
    }

    /** Contenu XML : brut, .gz ou .zip (premier fichier .xml de l'archive, sinon le premier).  (↔ XmlUnpack) */
    public static func unpack(_ data: Data) throws -> Data {
        let b = [UInt8](data)
        let len = b.count
        if len > 18 && b[0] == 0x1F && b[1] == 0x8B && b[2] == 8 {                         // gzip
            let fl = Int(b[3])
            var p = 10
            if fl & 4 != 0 { guard p + 2 <= len else { throw XmltvError.damaged }; p += 2 + le16(b, p) }
            if fl & 8 != 0 { while p < len && b[p] != 0 { p += 1 }; p += 1 }
            if fl & 16 != 0 { while p < len && b[p] != 0 { p += 1 }; p += 1 }
            if fl & 2 != 0 { p += 2 }
            guard p + 8 <= len else { throw XmltvError.damaged }
            return try inflate(b[p..<(len - 8)])
        }
        if len > 22 && b[0] == 0x50 && b[1] == 0x4B && b[2] == 3 && b[3] == 4 {             // zip
            var e = len - 22
            let stop = len > 65557 ? len - 65557 : 0
            while e > stop && le32(b, e) != 0x0605_4B50 { e -= 1 }
            guard le32(b, e) == 0x0605_4B50 else { throw XmltvError.damaged }
            let nent = le16(b, e + 10)
            var cd = le32(b, e + 16)
            var pick = -1
            for _ in 0..<nent {
                guard cd + 46 <= len, le32(b, cd) == 0x0201_4B50 else { break }
                let nl = le16(b, cd + 28), xl = le16(b, cd + 30), cl = le16(b, cd + 32)
                if nl >= 4, cd + 46 + nl <= len,
                   String(decoding: b[(cd + 46 + nl - 4)..<(cd + 46 + nl)], as: UTF8.self).lowercased() == ".xml" {
                    pick = cd
                    break
                }
                if pick < 0 { pick = cd }
                cd += 46 + nl + xl + cl
            }
            guard pick >= 0 else { throw XmltvError.empty }
            let meth = le16(b, pick + 10)
            let csz = le32(b, pick + 20), loc = le32(b, pick + 42)
            guard loc + 30 <= len, le32(b, loc) == 0x0403_4B50 else { throw XmltvError.damaged }
            let data = loc + 30 + le16(b, loc + 26) + le16(b, loc + 28)
            guard data + csz <= len else { throw XmltvError.damaged }
            if meth == 0 { return Data(b[data..<(data + csz)]) }
            guard meth == 8 else { throw XmltvError.method }
            return try inflate(b[data..<(data + csz)])
        }
        return data
    }

    // MARK: analyse

    /** Heure XMLTV « AAAAMMJJhhmmss +hhmm » en secondes depuis 1970 (UTC) ; 0 si illisible.  (↔ XmltvTime) */
    public static func time(_ s: String) -> Int {
        let c = Array(s.utf8)
        var i = 0
        var v = [0, 0, 0, 0, 0, 0]
        let w = [4, 2, 2, 2, 2, 2]
        for k in 0..<6 {
            if k >= 4 && (i >= c.count || c[i] < 48 || c[i] > 57) { break }
            for _ in 0..<w[k] {
                guard i < c.count, c[i] >= 48, c[i] <= 57 else { return 0 }
                v[k] = v[k] * 10 + Int(c[i] - 48)
                i += 1
            }
        }
        var t = daysFromCivil(v[0], v[1], v[2]) * 86400 + v[3] * 3600 + v[4] * 60 + v[5]
        while i < c.count && c[i] == 32 { i += 1 }
        if i + 4 < c.count, c[i] == 43 || c[i] == 45 {
            let d = c[(i + 1)...(i + 4)].map { Int($0) - 48 }
            if d.allSatisfy({ (0...9).contains($0) }) {
                let off = (d[0] * 10 + d[1]) * 3600 + (d[2] * 10 + d[3]) * 60
                t -= c[i] == 43 ? off : -off
            }
        }
        return t
    }

    static func daysFromCivil(_ y0: Int, _ m: Int, _ d: Int) -> Int {
        let y = m <= 2 ? y0 - 1 : y0
        let era = (y >= 0 ? y : y - 399) / 400
        let yoe = y - era * 400
        let doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1
        let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy
        return era * 146_097 + doe - 719_468
    }

    /** Texte XML : entités (&amp; &#233; &#xE9;…) et sections CDATA.  (↔ XmlDecode) */
    public static func decode(_ s: Substring) -> String {
        if !s.contains("&") && !s.contains("<") { return String(s) }
        var out = ""
        var i = s.startIndex
        while i < s.endIndex {
            if s[i] == "<", s[i...].hasPrefix("<![CDATA[") {
                let st = s.index(i, offsetBy: 9)
                if let r = s[st...].range(of: "]]>") {
                    out += s[st..<r.lowerBound]
                    i = r.upperBound
                } else {
                    out += s[st...]
                    i = s.endIndex
                }
                continue
            }
            if s[i] == "&", let sc = s[i...].prefix(12).firstIndex(of: ";") {
                let nm = s[s.index(after: i)..<sc]
                var rep: String?
                switch nm {
                case "amp": rep = "&"
                case "lt": rep = "<"
                case "gt": rep = ">"
                case "quot": rep = "\""
                case "apos": rep = "'"
                default:
                    if nm.hasPrefix("#") {
                        let num = nm.dropFirst()
                        let v = num.hasPrefix("x") || num.hasPrefix("X") ? UInt32(num.dropFirst(), radix: 16) : UInt32(num)
                        if let v = v, let u = Unicode.Scalar(v) { rep = String(Character(u)) }
                    }
                }
                if let r = rep {
                    out += r
                    i = s.index(after: sc)
                    continue
                }
            }
            out.append(s[i])
            i = s.index(after: i)
        }
        return out
    }

    // Recherche dans les octets (un guide décompressé peut dépasser 100 Mo : pas de String entière découpée).

    static func find(_ pat: [UInt8], _ b: [UInt8], _ from: Int, _ to: Int) -> Int? {
        guard let f = pat.first, pat.count <= to - from else { return nil }
        var i = from
        let last = to - pat.count
        while i <= last {
            if b[i] == f {
                var k = 1
                while k < pat.count && b[i + k] == pat[k] { k += 1 }
                if k == pat.count { return i }
            }
            i += 1
        }
        return nil
    }

    static func str(_ b: [UInt8], _ from: Int, _ to: Int) -> String {
        from < to ? decode(Substring(String(decoding: b[from..<to], as: UTF8.self))) : ""
    }

    static func isSpace(_ c: UInt8) -> Bool { c == 32 || c == 9 || c == 10 || c == 13 }

    /** Attribut de la balise ouvrante [from, to). */
    static func attr(_ b: [UInt8], _ from: Int, _ to: Int, _ name: String) -> String {
        let pat = Array((name + "=").utf8)
        var p = from
        while let r = find(pat, b, p, to) {
            p = r + 1
            guard r > from, isSpace(b[r - 1]), r + pat.count < to else { continue }
            let q = b[r + pat.count]
            guard q == 34 || q == 39 else { continue }
            let vs = r + pat.count + 1
            var ve = vs
            while ve < to && b[ve] != q { ve += 1 }
            return str(b, vs, ve)
        }
        return ""
    }

    /** Enfants <tag …>texte</tag> de [from, to) : bornes des attributs et texte décodé. */
    static func children(_ b: [UInt8], _ from: Int, _ to: Int, _ tag: String) -> [(a0: Int, a1: Int, text: String)] {
        var out: [(a0: Int, a1: Int, text: String)] = []
        let open = Array(("<" + tag).utf8), close = Array(("</" + tag + ">").utf8)
        var p = from
        while let r = find(open, b, p, to) {
            let ae = r + open.count
            guard ae < to else { break }
            let nx = b[ae]
            guard nx == 62 || nx == 47 || isSpace(nx) else { p = ae; continue }
            var gt = ae
            while gt < to && b[gt] != 62 { gt += 1 }
            guard gt < to else { break }
            if b[gt - 1] == 47 {
                out.append((ae, gt - 1, ""))
                p = gt + 1
                continue
            }
            guard let c = find(close, b, gt + 1, to) else { break }
            out.append((ae, gt, str(b, gt + 1, c)))
            p = c + close.count
        }
        return out
    }

    /** Épisode : sous-titre et numéro (« onscreen », sinon xmltv_ns « s.e.p » compté depuis 0). */
    static func episode(_ b: [UInt8], _ from: Int, _ to: Int) -> String? {
        let sub = children(b, from, to, "sub-title").first?.text.trimmingCharacters(in: .whitespacesAndNewlines) ?? ""
        var num = ""
        for c in children(b, from, to, "episode-num") {
            let sys = attr(b, c.a0, c.a1, "system")
            let v = c.text.trimmingCharacters(in: .whitespacesAndNewlines)
            if sys == "onscreen" { num = v; break }
            if sys == "xmltv_ns" && num.isEmpty {
                let parts = v.replacingOccurrences(of: " ", with: "").split(separator: ".", omittingEmptySubsequences: false)
                let se = parts.count > 0 ? Int(parts[0].split(separator: "/").first ?? "") : nil
                let ep = parts.count > 1 ? Int(parts[1].split(separator: "/").first ?? "") : nil
                if let s = se, let e = ep { num = String(format: "S%02ldE%02ld", s + 1, e + 1) }
                else if let e = ep { num = String(format: "E%02ld", e + 1) }
            }
        }
        if !sub.isEmpty && !num.isEmpty { return "\(sub) (\(num))" }
        if !sub.isEmpty { return sub }
        return num.isEmpty ? nil : num
    }

    /** Analyse un document XMLTV : chaînes (identifiant, noms) et programmes de la fenêtre utile.  (↔ ParseXmltv) */
    public static func parse(_ xml: String, now: Int = nowEpoch()) -> GuideData { parse(bytes: Array(xml.utf8), now: now) }

    public static func parse(bytes b: [UInt8], now: Int = nowEpoch()) -> GuideData {
        let lo = now - 6 * 3600, hi = now + 4 * 86400
        var g = GuideData()
        g.xml = true
        let n = b.count
        let chOpen = Array("<channel".utf8), prOpen = Array("<programme".utf8)
        let chClose = Array("</channel>".utf8), prClose = Array("</programme>".utf8)
        func ensure(_ id: String) {
            if g.channels[id] == nil {
                g.channels[id] = GuideCh(num: id, name: "")
                g.order.append(id)
            }
        }
        func starts(_ pat: [UInt8], _ i: Int) -> Bool {
            guard i + pat.count < n else { return false }
            for k in 0..<pat.count where b[i + k] != pat[k] { return false }
            return isSpace(b[i + pat.count])
        }
        var p = 0
        while p < n {
            guard b[p] == 60 else { p += 1; continue }
            let isCh = starts(chOpen, p)
            let isPr = !isCh && starts(prOpen, p)
            if !isCh && !isPr { p += 1; continue }
            let a0 = p + (isCh ? chOpen.count : prOpen.count)
            var gt = a0
            while gt < n && b[gt] != 62 { gt += 1 }
            guard gt < n else { break }
            var b0 = gt, b1 = gt, next = gt + 1
            if b[gt - 1] != 47 {
                guard let c = find(isCh ? chClose : prClose, b, gt + 1, n) else { break }
                b0 = gt + 1
                b1 = c
                next = c + (isCh ? chClose.count : prClose.count)
            }
            let id = attr(b, a0, gt, isCh ? "id" : "channel")
            if isCh && !id.isEmpty {
                ensure(id)
                for c in children(b, b0, b1, "display-name").prefix(8) {
                    let name = c.text.trimmingCharacters(in: .whitespacesAndNewlines)
                    if g.channels[id]!.name.isEmpty { g.channels[id]!.name = name }
                    let k = normKey(name)
                    if !k.isEmpty && g.channels[id]!.keys.count < 4 && !g.channels[id]!.keys.contains(k) {
                        g.channels[id]!.keys.append(k)
                    }
                }
            } else if isPr && !id.isEmpty {
                let st = time(attr(b, a0, gt, "start")), en = time(attr(b, a0, gt, "stop"))
                if st != 0 && en > st && en > lo && st < hi {
                    ensure(id)
                    let title = children(b, b0, b1, "title").first?.text ?? ""
                    let desc = children(b, b0, b1, "desc").first?.text ?? ""
                    g.channels[id]!.progs.append(Prog(start: st, end: en,
                                                      title: title.trimmingCharacters(in: .whitespacesAndNewlines),
                                                      episode: episode(b, b0, b1),
                                                      synopsis: desc.isEmpty ? nil : desc))
                }
            }
            p = next
        }
        // Tri par heure, chevauchements retirés, chaînes sans programme supprimées
        for id in g.order {
            var c = g.channels[id]!
            c.progs.sort { $0.start < $1.start }
            var kept: [Prog] = []
            for x in c.progs where kept.last.map({ x.start >= $0.end }) ?? true { kept.append(x) }
            c.progs = kept
            if c.name.isEmpty { c.name = id }
            g.channels[id] = c
            if let l = kept.last { g.maxEnd = max(g.maxEnd, l.end) }
        }
        // (copie : g.order.removeAll { g.channels… } lirait g pendant sa modification → conflit d'accès)
        let kept = g.channels.filter { !$0.value.progs.isEmpty }
        g.order = g.order.filter { kept[$0] != nil }
        g.channels = kept
        return g
    }

    /** Octets téléchargés ou lus → guide.  */
    public static func parse(data: Data, now: Int = nowEpoch()) throws -> GuideData {
        let x = [UInt8](try unpack(data))
        guard find(Array("<tv".utf8), x, 0, x.count) != nil else { throw XmltvError.notXmltv }
        let g = parse(bytes: x, now: now)
        if g.channels.isEmpty { throw XmltvError.noProgrammes }
        return g
    }

    /** Télécharge (http/https) ou lit (chemin, file://) puis analyse. */
    public static func load(_ src: String) async throws -> GuideData {
        let s = src.trimmingCharacters(in: .whitespaces)
        let data: Data
        if s.contains("://") && !s.hasPrefix("file://") {
            data = try await Net.request(s, timeout: 60)
        } else {
            let path = s.hasPrefix("file://") ? (URL(string: s)?.path ?? s) : (s as NSString).expandingTildeInPath
            data = try Data(contentsOf: URL(fileURLWithPath: path))
        }
        var g = try parse(data: data)
        g.loadedAt = Date()
        return g
    }

    // MARK: rapprochement des chaînes

    /**
     * Clé de comparaison d'un nom de chaîne : minuscules, sans accents ni ponctuation, « + » → « plus »,
     * suffixe HD / FHD / UHD / 4K / SD retiré (« TF1 HD » = « tf1 », « Canal+ » = « canalplus »).  (↔ NormKey)
     */
    public static func normKey(_ s: String) -> String {
        let f = s.folding(options: [.diacriticInsensitive, .caseInsensitive], locale: Locale(identifier: "en_US_POSIX"))
        var o = ""
        for ch in f {
            if ch == "+" { o += "plus"; continue }
            if ch.isLetter || ch.isNumber { o += ch.lowercased() }
        }
        for suf in ["fhd", "uhd", "hd", "4k", "sd"] where o.count > suf.count + 1 && o.hasSuffix(suf) {
            o.removeLast(suf.count)
            break
        }
        return o
    }

    /**
     * Chaîne du guide de chaque chaîne de la playlist (adresse → identifiant XMLTV) : tvg-id, sinon nom
     * normalisé (tvg-name, nom), sinon début d'un nom du guide d'au moins 6 caractères (nom tronqué par le tuner).
     * (↔ GuideMap)
     */
    public static func link(_ chs: [Channel], to g: GuideData) -> [String: String] {
        var byId: [String: String] = [:]
        for id in g.order { byId[id.lowercased()] = id }
        var out: [String: String] = [:]
        for c in chs {
            if !c.tvgId.isEmpty, let id = byId[c.tvgId.lowercased()] { out[c.url] = id; continue }
            var nk: [String] = []
            if !c.tvgName.isEmpty { nk.append(normKey(c.tvgName)) }
            nk.append(normKey(c.orig))
            if c.name != c.orig { nk.append(normKey(c.name)) }
            nk = nk.filter { !$0.isEmpty }
            if let id = g.order.first(where: { id in g.channels[id]!.keys.contains { nk.contains($0) } }) {
                out[c.url] = id
                continue
            }
            if let id = g.order.first(where: { id in
                g.channels[id]!.keys.contains { k in nk.contains { $0.count >= 6 && k.hasPrefix($0) } }
            }) {
                out[c.url] = id
            }
        }
        return out
    }
}
