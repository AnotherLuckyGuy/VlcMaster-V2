import Foundation

/** Un programme du guide (heures en secondes depuis 1970). */
public struct Prog: Equatable {
    public let start: Int
    public let end: Int
    public let title: String
    public let episode: String?
    public let synopsis: String?

    public init(start: Int, end: Int, title: String, episode: String?, synopsis: String?) {
        self.start = start
        self.end = end
        self.title = title
        self.episode = episode
        self.synopsis = synopsis
    }
}

public struct GuideCh {
    /** Numéro de chaîne (SiliconDust) ou identifiant XMLTV. */
    public let num: String
    public var name: String
    public var progs: [Prog] = []
    /** XMLTV : noms normalisés (Xmltv.normKey) des display-name, pour relier les chaînes de la playlist. */
    public var keys: [String] = []
}

public func nowEpoch() -> Int { Int(Date().timeIntervalSince1970) }

/** Heure epoch au format choisi (TimeFormat.mode). */
public func hm(_ t: Int) -> String { TimeFormat.time(epoch: t) }

public enum GuideError: Error {
    case noTuner(String)     // discover.json illisible ou sans DeviceAuth
    case service(String)     // api.hdhomerun.com en erreur
    case empty               // aucune donnée
}

/**
 * Guide chargé : programmes par numéro de chaîne (SiliconDust) ou par identifiant XMLTV ;
 * pour XMLTV, `links` relie chaque chaîne de la playlist (adresse) à son identifiant.
 */
public struct GuideData {
    public var channels: [String: GuideCh] = [:]
    public var order: [String] = []
    public var maxEnd = 0
    public var loadedAt = Date.distantPast
    public var xml = false
    public var links: [String: String] = [:]
    /** Source du guide (« X:adresse » ou « H:tuner ») : un autre guide n'est pas mélangé à celui-ci. */
    public var source = ""

    public init() {}

    /** Chaîne du guide d'une chaîne de la playlist. */
    public func guideCh(_ ch: Channel) -> GuideCh? {
        if xml { return links[ch.url].flatMap { channels[$0] } }
        return channels[ch.num]
    }

    public func progs(_ ch: Channel) -> [Prog] { guideCh(ch)?.progs ?? [] }

    public func at(_ ch: Channel, _ t: Int = nowEpoch()) -> Prog? {
        guideCh(ch)?.progs.first { t >= $0.start && t < $0.end }
    }

    public func next(_ ch: Channel, _ t: Int = nowEpoch()) -> Prog? {
        guideCh(ch)?.progs.first { $0.start >= t }
    }

    /** XMLTV : relie les chaînes de la playlist ; renvoie le nombre de chaînes reliées. */
    @discardableResult
    public mutating func link(_ chs: [Channel]) -> Int {
        guard xml else { return chs.filter { channels[$0.num] != nil }.count }
        links = Xmltv.link(chs, to: self)
        return links.count
    }

    /**
     * À rafraîchir : SiliconDust (environ 24 h) : jamais chargé, plus de 3 h, ou fin proche ;
     * XMLTV (plusieurs jours) : retéléchargé au plus toutes les 6 h.
     */
    public var stale: Bool {
        if xml { return Date().timeIntervalSince(loadedAt) > 6 * 3600 }
        return Date().timeIntervalSince(loadedAt) > 3 * 3600 || maxEnd < nowEpoch() + 6 * 3600
    }

    /**
     * Ajoute une page de programmes (réponse de guide.php), sans doublons ;
     * renvoie la fin la plus tardive de la page.
     */
    @discardableResult
    public mutating func merge(_ arr: [[String: Any]]) -> Int {
        var maxE = 0
        for c in arr {
            let num = c.str("GuideNumber")
            guard !num.isEmpty, let progs = c["Guide"] as? [[String: Any]] else { continue }
            if channels[num] == nil {
                channels[num] = GuideCh(num: num, name: c.str("GuideName"))
                order.append(num)
            }
            for p in progs {
                let st = p.int("StartTime")
                let en = p.int("EndTime")
                if en <= st { continue }
                if let last = channels[num]!.progs.last, st < last.end { continue } // chevauchement entre pages
                let et = p.str("EpisodeTitle")
                let enr = p.str("EpisodeNumber")
                let ep: String?
                if !et.isEmpty && !enr.isEmpty { ep = "\(et) (\(enr))" } else { ep = !et.isEmpty ? et : (!enr.isEmpty ? enr : nil) }
                let syn = p.str("Synopsis")
                channels[num]!.progs.append(Prog(start: st, end: en, title: p.str("Title"), episode: ep,
                                                 synopsis: syn.isEmpty ? nil : syn))
                maxE = max(maxE, en)
            }
        }
        if maxE > maxEnd { maxEnd = maxE }
        return maxE
    }
}

/**
 * Guide TV — service guide de SiliconDust (api.hdhomerun.com), interrogé avec le
 * DeviceAuth publié par le tuner (http://<tuner>/discover.json).  Chaque requête
 * renvoie quelques heures de programmes ; on enchaîne (&Start=) jusqu'à ~24 h.
 */
public enum Guide {
    public static var apiBase = "https://api.hdhomerun.com/api/guide.php"

    /** Service guide de SiliconDust en IPv4 (voir NetIPv4) ; autre adresse, ou IPv4 injoignable : URLSession. */
    static func fetch(_ url: String) async throws -> Data {
        if url.contains("://api.hdhomerun.com/") {
            do {
                return try await NetIPv4.get(url, timeout: 15)
            } catch let e as NetError {
                throw e                              // réponse HTTP reçue : pas de nouvel essai
            } catch {
                // pas d'IPv4 utilisable : requête ordinaire
            }
        }
        return try await Net.request(url, timeout: 15)
    }

    public static func load(base: String) async throws -> GuideData {
        let auth: String
        do {
            auth = try await Net.getObject("\(base)/discover.json").str("DeviceAuth")
        } catch {
            throw GuideError.noTuner(base)
        }
        if auth.isEmpty { throw GuideError.noTuner(base) }
        var g = GuideData()
        let now = nowEpoch()
        var start = 0
        var end = 0
        var firstError: Error?
        let enc = auth.addingPercentEncoding(withAllowedCharacters: .alphanumerics) ?? auth
        for _ in 0..<8 {
            var url = "\(apiBase)?DeviceAuth=\(enc)"
            if start > 0 { url += "&Start=\(start)" }
            let arr: [[String: Any]]
            do {
                let d = try await fetch(url)
                guard let a = (try? JSONSerialization.jsonObject(with: d)) as? [[String: Any]] else {
                    throw NetError.unexpectedReply(d)   // ce n'est pas un guide : son début est affiché
                }
                arr = a
            } catch {
                if g.channels.isEmpty { firstError = error }
                break
            }
            let before = end
            end = max(end, g.merge(arr))
            if end <= before { break }
            start = end
            if end >= now + 24 * 3600 { break }
        }
        if g.channels.isEmpty {
            if let e = firstError { throw GuideError.service(Net.describe(e)) }
            throw GuideError.empty
        }
        g.loadedAt = Date()
        return g
    }
}
