import Foundation

/**
 * Format de l'heure et des dates courtes (⚙ Paramètres › Interface).   (↔ FmtTimeST, MonthFirst, DmA/DmB,
 * FmtDateTimeST de src/vlcmaster.c)
 *   0 = celui du système (macOS : réglage 12/24 h de Réglages Système › Général › Langue et région),
 *   1 = 24 heures (20:30), 2 = 12 heures (8:30 PM).
 * Dates jour/mois dans l'ordre du système (mois d'abord aux États-Unis).
 */
public enum TimeFormat {
    /** Réglage courant (mis à jour par l'appli depuis Prefs). */
    public static var mode = 0

    /** Le système affiche-t-il l'heure sur 12 h ? (modèle « j » qui contient « a ») */
    public static func systemUses12h(_ locale: Locale = .current) -> Bool {
        (DateFormatter.dateFormat(fromTemplate: "j", options: 0, locale: locale) ?? "").contains("a")
    }

    public static func uses12h(mode: Int = mode, locale: Locale = .current) -> Bool {
        mode == 2 || (mode == 0 && systemUses12h(locale))
    }

    /** Heure « 20:30 » ou « 8:30 PM » selon le réglage. */
    public static func time(_ d: Date, mode: Int = mode, locale: Locale = .current, timeZone: TimeZone = .current) -> String {
        let f = DateFormatter()
        f.timeZone = timeZone
        switch mode {
        case 1:
            f.locale = Locale(identifier: "en_US_POSIX")
            f.dateFormat = "HH:mm"
        case 2:
            f.locale = Locale(identifier: "en_US_POSIX")
            f.dateFormat = "h:mm a"
        default:
            f.locale = locale
            f.setLocalizedDateFormatFromTemplate("jmm")
        }
        return f.string(from: d)
    }

    public static func time(epoch t: Int, mode: Int = mode, locale: Locale = .current, timeZone: TimeZone = .current) -> String {
        time(Date(timeIntervalSince1970: TimeInterval(t)), mode: mode, locale: locale, timeZone: timeZone)
    }

    /** Le format de date du système met-il le mois avant le jour ? */
    public static func monthFirst(_ locale: Locale = .current) -> Bool {
        let f = DateFormatter.dateFormat(fromTemplate: "ddMM", options: 0, locale: locale) ?? "dd/MM"
        guard let m = f.firstIndex(of: "M"), let d = f.firstIndex(of: "d") else { return false }
        return m < d
    }

    /** Jour et mois courts dans l'ordre du système : « 02/12 » (France), « 12/02 » (États-Unis). */
    public static func dayMonth(_ d: Date, locale: Locale = .current, timeZone: TimeZone = .current) -> String {
        var c = Calendar(identifier: .gregorian)
        c.timeZone = timeZone
        let x = c.dateComponents([.day, .month], from: d)
        let dd = String(format: "%02ld", x.day ?? 0), mm = String(format: "%02ld", x.month ?? 0)
        return monthFirst(locale) ? "\(mm)/\(dd)" : "\(dd)/\(mm)"
    }

    /** Date courte du système suivie de l'heure au format choisi (liste des enregistrements). */
    public static func dateTime(_ d: Date, mode: Int = mode, locale: Locale = .current, timeZone: TimeZone = .current) -> String {
        let f = DateFormatter()
        f.locale = locale
        f.timeZone = timeZone
        f.dateStyle = .short
        f.timeStyle = .none
        return f.string(from: d) + "  " + time(d, mode: mode, locale: locale, timeZone: timeZone)
    }
}
