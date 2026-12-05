import Foundation
import Network

/**
 * Requête GET en IPv4 seulement (framework Network), pour le service guide de SiliconDust :
 * api.hdhomerun.com reconnaît le tuner à son adresse IPv4 publique ; en IPv6 (que URLSession
 * préfère quand elle existe) la réponse n'est pas le guide.  (↔ CURLOPT_IPRESOLVE_V4 de linux/src/net.c)
 * HTTP/1.1 minimal : « Connection: close », corps lu jusqu'à la fermeture, « chunked » géré.
 */
public enum NetIPv4 {
    public static func get(_ url: String, timeout: TimeInterval = 15) async throws -> Data {
        guard let u = URL(string: url), let host = u.host, let scheme = u.scheme?.lowercased(),
              scheme == "http" || scheme == "https" else { throw NetError.badURL(url) }
        let tls = scheme == "https"
        let port = u.port ?? (tls ? 443 : 80)
        var path = u.path.isEmpty ? "/" : u.path
        if let q = u.query { path += "?" + q }
        let params = tls ? NWParameters(tls: NWProtocolTLS.Options(), tcp: NWProtocolTCP.Options()) : NWParameters.tcp
        if let ip = params.defaultProtocolStack.internetProtocol as? NWProtocolIP.Options { ip.version = .v4 }
        let conn = NWConnection(host: NWEndpoint.Host(host), port: NWEndpoint.Port(rawValue: UInt16(port))!, using: params)
        let req = "GET \(path) HTTP/1.1\r\nHost: \(host)\r\nUser-Agent: \(Net.userAgent)\r\n"
            + "Accept-Encoding: identity\r\nConnection: close\r\n\r\n"
        let raw: Data = try await withCheckedThrowingContinuation { c in
            let box = Box(c)
            let q = DispatchQueue(label: "NetIPv4")
            q.asyncAfter(deadline: .now() + timeout) {
                conn.cancel()
                box.finish(.failure(URLError(.timedOut)))
            }
            var acc = Data()
            func receive() {
                conn.receive(minimumIncompleteLength: 1, maximumLength: 1 << 16) { d, _, done, err in
                    if let d = d { acc.append(d) }
                    if acc.count > 64 << 20 { conn.cancel(); box.finish(.failure(URLError(.dataLengthExceedsMaximum))); return }
                    if let err = err, acc.isEmpty { conn.cancel(); box.finish(.failure(err)); return }
                    if done || err != nil { conn.cancel(); box.finish(.success(acc)); return }
                    receive()
                }
            }
            conn.stateUpdateHandler = { st in
                switch st {
                case .ready:
                    conn.send(content: Data(req.utf8), completion: .contentProcessed { e in
                        if let e = e { conn.cancel(); box.finish(.failure(e)) } else { receive() }
                    })
                case .failed(let e):
                    conn.cancel()
                    box.finish(.failure(e))
                case .waiting(let e):
                    conn.cancel()
                    box.finish(.failure(e))
                default: break
                }
            }
            conn.start(queue: q)
        }
        let r = try parse(raw)
        guard (200..<300).contains(r.status) else { throw NetError.http(r.status) }
        return r.body
    }

    /** Une seule reprise de la continuation (fin, erreur ou délai dépassé). */
    private final class Box: @unchecked Sendable {   // verrou interne
        private var c: CheckedContinuation<Data, Error>?
        private let lock = NSLock()
        init(_ c: CheckedContinuation<Data, Error>) { self.c = c }
        func finish(_ r: Result<Data, Error>) {
            lock.lock()
            let k = c
            c = nil
            lock.unlock()
            k?.resume(with: r)
        }
    }

    /** Réponse HTTP/1.x brute → code et corps (Transfer-Encoding: chunked décodé). */
    public static func parse(_ raw: Data) throws -> (status: Int, body: Data) {
        let b = [UInt8](raw)
        let sep: [UInt8] = [13, 10, 13, 10]
        guard let he = Xmltv.find(sep, b, 0, b.count) else { throw NetError.badResponse }
        let head = String(decoding: b[0..<he], as: UTF8.self)
        let lines = head.components(separatedBy: "\r\n")
        let parts = lines.first?.split(separator: " ") ?? []
        guard parts.count >= 2, parts[0].hasPrefix("HTTP/"), let status = Int(parts[1]) else { throw NetError.badResponse }
        let chunked = lines.dropFirst().contains {
            let l = $0.lowercased()
            return l.hasPrefix("transfer-encoding:") && l.contains("chunked")
        }
        var body = Array(b[(he + 4)...])
        if chunked { body = try dechunk(body) }
        return (status, Data(body))
    }

    static func dechunk(_ b: [UInt8]) throws -> [UInt8] {
        var out: [UInt8] = []
        var p = 0
        while p < b.count {
            guard let le = Xmltv.find([13, 10], b, p, b.count) else { throw NetError.badResponse }
            let sizeText = String(decoding: b[p..<le], as: UTF8.self).split(separator: ";").first ?? ""
            guard let n = Int(sizeText.trimmingCharacters(in: .whitespaces), radix: 16) else { throw NetError.badResponse }
            p = le + 2
            if n == 0 { break }
            guard p + n <= b.count else { throw NetError.badResponse }
            out += b[p..<(p + n)]
            p += n + 2
        }
        return out
    }
}
