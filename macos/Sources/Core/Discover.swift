import Foundation

/** Un HDHomeRun trouvé sur le réseau local. */
public struct FoundTuner: Equatable {
    public var ip: String
    public var model = ""
    public var name = ""
    public var id = ""

    public init(ip: String, model: String = "", name: String = "", id: String = "") {
        self.ip = ip; self.model = model; self.name = name; self.id = id
    }

    public var playlistURL: String { "http://\(ip)/lineup.m3u" }
    /** Nom à afficher (nom, sinon modèle, sinon « HDHomeRun »). */
    public var displayName: String { !name.isEmpty ? name : (!model.isEmpty ? model : "HDHomeRun") }
}

/**
 * Détection des HDHomeRun du réseau local (bouton « Détecter le HDHomeRun » de Paramètres,
 * et au démarrage si l'adresse par défaut ne répond pas).                 (↔ src/discover.h)
 *
 * Protocole de découverte de SiliconDust : paquet UDP diffusé sur le port 65001 (« qui est là ? »,
 * type 0x0002, tous types d'appareils), auquel chaque HDHomeRun répond (type 0x0003) depuis son
 * adresse IP.  Envoyé à 255.255.255.255 et à l'adresse de diffusion de chaque interface, deux fois
 * (paquet UDP perdu).  Chaque réponse est confirmée par http://IP/discover.json.
 */
public enum Discover {
    public static let udpPort: UInt16 = 65001

    /** CRC32 (polynôme 0xEDB88320), comme libhdhomerun. */
    public static func crc32(_ b: [UInt8]) -> UInt32 {
        var c: UInt32 = 0xFFFF_FFFF
        for x in b {
            c ^= UInt32(x)
            for _ in 0..<8 { c = (c >> 1) ^ (0xEDB8_8320 & (0 &- (c & 1))) }
        }
        return c ^ 0xFFFF_FFFF
    }

    private static func withCRC(_ b: [UInt8]) -> [UInt8] {
        let c = crc32(b)
        return b + [UInt8(c & 0xff), UInt8((c >> 8) & 0xff), UInt8((c >> 16) & 0xff), UInt8(c >> 24)]
    }

    /** Paquet « découverte » : type 0x0002, longueur, type d'appareil = tous, identifiant = tous, CRC32. */
    public static func packet() -> [UInt8] {
        withCRC([0x00, 0x02, 0x00, 0x0C,
                 0x01, 0x04, 0xFF, 0xFF, 0xFF, 0xFF,
                 0x02, 0x04, 0xFF, 0xFF, 0xFF, 0xFF])
    }

    /** Réponse valide d'un HDHomeRun ? (type 0x0003 et CRC correct) */
    public static func replyOK(_ b: [UInt8]) -> Bool {
        guard b.count >= 8, b[0] == 0x00, b[1] == 0x03 else { return false }
        let len = Int(b[2]) << 8 | Int(b[3])
        guard 4 + len + 4 <= b.count else { return false }
        let c = crc32(Array(b[0..<(4 + len)]))
        let t = 4 + len
        return b[t] == UInt8(c & 0xff) && b[t + 1] == UInt8((c >> 8) & 0xff)
            && b[t + 2] == UInt8((c >> 16) & 0xff) && b[t + 3] == UInt8(c >> 24)
    }

    /** Réponse type (tests) : balises appareil = tuner, identifiant donné. */
    public static func makeReply(deviceID: UInt32) -> [UInt8] {
        withCRC([0x00, 0x03, 0x00, 0x0C,
                 0x01, 0x04, 0x00, 0x00, 0x00, 0x01,
                 0x02, 0x04, UInt8(deviceID >> 24), UInt8((deviceID >> 16) & 0xff),
                 UInt8((deviceID >> 8) & 0xff), UInt8(deviceID & 0xff)])
    }

    /** Adresses de diffusion IPv4 des interfaces actives (hors boucle locale). */
    public static func broadcastAddresses() -> [String] {
        var out: [String] = []
        var head: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&head) == 0, let first = head else { return out }
        defer { freeifaddrs(head) }
        var p: UnsafeMutablePointer<ifaddrs>? = first
        while let i = p {
            defer { p = i.pointee.ifa_next }
            let f = Int32(i.pointee.ifa_flags)
            guard let a = i.pointee.ifa_addr, a.pointee.sa_family == sa_family_t(AF_INET),
                  f & IFF_UP != 0, f & IFF_LOOPBACK == 0, let m = i.pointee.ifa_netmask else { continue }
            let addr = a.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { $0.pointee.sin_addr.s_addr }
            let mask = m.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { $0.pointee.sin_addr.s_addr }
            guard addr != 0, mask != 0 else { continue }
            var b = in_addr(s_addr: addr | ~mask)
            var buf = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
            inet_ntop(AF_INET, &b, &buf, socklen_t(INET_ADDRSTRLEN))
            let s = String(cString: buf)
            if !out.contains(s) { out.append(s) }
        }
        return out
    }

    /**
     * Envoie la découverte (2 envois, ~1 s d'attente chacun) et renvoie les adresses IP qui ont répondu.
     * Bloquant.  targets : adresses supplémentaires (tests) ; port : 65001 sauf en test.
     */
    public static func findIPs(port: UInt16 = udpPort, targets: [String] = [], rounds: Int = 2, wait: TimeInterval = 1.0) -> [String] {
        let s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard s >= 0 else { return [] }
        defer { close(s) }
        var on: Int32 = 1
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, socklen_t(MemoryLayout<Int32>.size))
        var me = sockaddr_in()
        me.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        me.sin_family = sa_family_t(AF_INET)
        _ = withUnsafePointer(to: &me) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(s, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) }
        }
        let pk = packet()
        let dests = ["255.255.255.255"] + broadcastAddresses() + targets
        var found: [String] = []
        for _ in 0..<rounds {
            for d in dests {
                var to = sockaddr_in()
                to.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
                to.sin_family = sa_family_t(AF_INET)
                to.sin_port = port.bigEndian
                to.sin_addr.s_addr = inet_addr(d)
                _ = pk.withUnsafeBytes { b in
                    withUnsafePointer(to: &to) {
                        $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                            sendto(s, b.baseAddress, pk.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
                        }
                    }
                }
            }
            let end = Date().addingTimeInterval(wait)
            while true {
                let left = end.timeIntervalSinceNow
                if left <= 0 { break }
                var pfd = pollfd(fd: s, events: Int16(POLLIN), revents: 0)
                if poll(&pfd, 1, Int32(left * 1000)) <= 0 { break }
                var buf = [UInt8](repeating: 0, count: 2048)
                var from = sockaddr_in()
                var fl = socklen_t(MemoryLayout<sockaddr_in>.size)
                let n = withUnsafeMutablePointer(to: &from) {
                    $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { recvfrom(s, &buf, buf.count, 0, $0, &fl) }
                }
                guard n > 0, replyOK(Array(buf[0..<n])) else { continue }
                let ip = String(cString: inet_ntoa(from.sin_addr))
                if !found.contains(ip) && found.count < 8 { found.append(ip) }
            }
        }
        return found
    }

    /** Détection complète : adresses qui répondent, confirmées et nommées par discover.json. */
    public static func find() async -> [FoundTuner] {
        let ips = await Task.detached { findIPs() }.value
        var out: [FoundTuner] = []
        for ip in ips {
            var t = FoundTuner(ip: ip)
            if let i = try? await Tuner.info(base: "http://\(ip)") {
                t.model = i.model
                t.name = i.friendlyName
                t.id = i.deviceID
            }
            out.append(t)
        }
        return out
    }
}
