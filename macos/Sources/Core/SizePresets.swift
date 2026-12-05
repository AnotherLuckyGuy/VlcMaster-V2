import Foundation

/**
 * Tailles prédéfinies de l'image (bouton Taille, touche Z) : « 1080p » = 1920×1080 (16:9, largeur paire),
 * ou « 1280x720 » / « 1280×720 ».  Séparateurs : virgule, point-virgule, espace.  (↔ ParseSizes de src/vlcmaster.c)
 */
public struct SizePreset: Equatable {
    public let label: String
    public let width: Int
    public let height: Int
}

public enum SizePresets {
    public static let defaultText = "1080p, 720p, 480p, 240p"

    public static func parse(_ text: String) -> [SizePreset] {
        var out: [SizePreset] = []
        let seps = CharacterSet(charactersIn: ",; \t")
        for raw in text.components(separatedBy: seps) where !raw.isEmpty && out.count < 16 {
            let t = raw.replacingOccurrences(of: "×", with: "x").replacingOccurrences(of: "X", with: "x")
            var w = 0, h = 0, label = ""
            if t.count > 1, t.last == "p" || t.last == "P" {
                guard let v = Int(t.dropLast()) else { continue }
                h = v
                w = ((h * 16) / 9 + 1) & ~1
                label = "\(h)p"
            } else {
                let p = t.split(separator: "x")
                guard p.count == 2, let a = Int(p[0]), let b = Int(p[1]) else { continue }
                w = a; h = b
                label = "\(w)×\(h)"
            }
            guard (64...8192).contains(w), (64...8192).contains(h) else { continue }
            out.append(SizePreset(label: label, width: w, height: h))
        }
        return out
    }
}

/** Avancement de l'émission en cours (0…1), pour la barre sous chaque chaîne de la liste. */
public func progFraction(start: Int, end: Int, now: Int) -> Double {
    guard end > start else { return 0 }
    return min(1, max(0, Double(now - start) / Double(end - start)))
}
