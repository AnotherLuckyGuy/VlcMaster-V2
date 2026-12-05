import AppKit

/*
 * HomeRun Player pour macOS — lecteur TV pour tuners HDHomeRun (Swift + AppKit + VLCKit 3).
 *
 * Fichiers de l'appli (Sources/App) :
 *   AppDelegate.swift       démarrage, menus, fenêtres, sortie
 *   L10n.swift              textes (6 langues, dossiers Resources/xx.lproj) et réglages (UserDefaults)
 *   TVPlayer.swift          un lecteur VLCKit (image principale, encart, enregistrement lu)
 *   MainWindow.swift        lecture, liste, zapping, volume, PIP, bandeau, clavier ↔ src/vlcmaster.c, pip.h
 *   TracksMenu.swift        langues audio / sous-titres                         ↔ src/tracks.h
 *   GuideWindow.swift       grille du guide TV                                 ↔ src/guide_ui.h
 *   Recorder.swift          enregistrements (copie du flux .ts) et programmation ↔ src/record.h, sched.h
 *   RecordingsWindow.swift  liste des enregistrements et lecteur avec reprise
 *   TunerWindow.swift       infos tuner, firmware, scan des chaînes             ↔ src/tuner.h
 *   SettingsWindow.swift    Paramètres
 * Cœur sans interface : Sources/Core (testé par `swift test`).
 */

/** Textes localisés ; la langue peut être forcée dans Paramètres (au prochain démarrage). */
enum L10n {
    static var bundle: Bundle = .main
    static var lang = "en"

    static func setup() {
        let forced = Prefs.uiLang
        if !forced.isEmpty, let p = Bundle.main.path(forResource: forced, ofType: "lproj"), let b = Bundle(path: p) {
            bundle = b
            lang = forced
        } else {
            bundle = .main
            lang = Bundle.main.preferredLocalizations.first ?? "en"
        }
        if lang.count > 2 { lang = String(lang.prefix(2)) }
        TimeFormat.mode = Prefs.timeFormat
        NetError.unexpectedFormat = L("net_unexpected")
    }
}

/** Texte localisé, avec arguments éventuels (%@, %1$@, %ld). */
func L(_ key: String, _ args: CVarArg...) -> String {
    let fmt = L10n.bundle.localizedString(forKey: key, value: nil, table: nil)
    if args.isEmpty { return fmt.replacingOccurrences(of: "%%", with: "%") }
    return String(format: fmt, locale: Locale(identifier: L10n.lang), arguments: args)
}

/** Singulier / pluriel (clés _one / _other). */
func Lplural(_ key: String, _ n: Int) -> String {
    L(n == 1 ? key + "_one" : key + "_other", n)
}

/** Réglages (UserDefaults). */
enum Prefs {
    static let d = UserDefaults.standard
    static let defaultURL = "http://192.168.1.90/lineup.m3u"

    private static func s(_ k: String, _ def: String) -> String { d.string(forKey: k) ?? def }
    private static func b(_ k: String, _ def: Bool) -> Bool { d.object(forKey: k) == nil ? def : d.bool(forKey: k) }
    private static func i(_ k: String, _ def: Int) -> Int { d.object(forKey: k) == nil ? def : d.integer(forKey: k) }

    /**
     * 5 playlists mémorisées (nom, adresse, guide XMLTV, dernière chaîne) et celle en cours.
     * Première ouverture : l'ancienne adresse unique (« playlist_url ») devient la playlist 1.
     */
    static var slots: [PlaylistSlot] {
        get {
            if let data = d.data(forKey: "playlists"), let v = try? JSONDecoder().decode([PlaylistSlot].self, from: data) {
                return PlaylistSlot.padded(v)
            }
            var v = PlaylistSlot.padded([])
            v[0].url = s("playlist_url", "")
            v[0].last = s("last_channel", "")
            return v
        }
        set { d.set(try? JSONEncoder().encode(PlaylistSlot.padded(newValue)), forKey: "playlists") }
    }
    static var plCur: Int {
        get { max(0, min(PlaylistSlot.count - 1, i("pl_cur", 0))) }
        set { d.set(newValue, forKey: "pl_cur") }
    }
    private static func editSlot(_ f: (inout PlaylistSlot) -> Void) {
        var v = slots
        f(&v[plCur])
        slots = v
    }
    /** Adresse saisie pour la playlist en cours (vide = jamais saisie). */
    static var rawPlaylistURL: String {
        get { slots[plCur].url }
        set { editSlot { $0.url = newValue } }
    }
    static var playlistURL: String {
        get {
            let v = rawPlaylistURL.trimmingCharacters(in: .whitespaces)
            return v.isEmpty ? defaultURL : v
        }
        set { rawPlaylistURL = newValue }
    }
    /** Guide XMLTV choisi pour la playlist en cours (vide = annoncé par la playlist, sinon SiliconDust). */
    static var xmltvURL: String { slots[plCur].xmltv }
    static var tunerBaseURL: String { tunerBase(of: playlistURL) }

    static var caching: Int { get { i("caching", 1000) } set { d.set(newValue, forKey: "caching") } }
    static var hwDecoding: Bool { get { b("hw_decoding", true) } set { d.set(newValue, forKey: "hw_decoding") } }
    static var deinterlace: String { get { s("deinterlace", "yadif") } set { d.set(newValue, forKey: "deinterlace") } }
    static var aspect: String { get { s("aspect", "") } set { d.set(newValue, forKey: "aspect") } }
    static var resume: Bool { get { b("resume", true) } set { d.set(newValue, forKey: "resume") } }
    static var showGuide: Bool { get { b("show_guide", true) } set { d.set(newValue, forKey: "show_guide") } }
    static var recMargin: Int { get { i("rec_margin", 10) } set { d.set(newValue, forKey: "rec_margin") } }
    /** Lancer la lecture au démarrage (sinon la chaîne est seulement sélectionnée). */
    static var autoplay: Bool { get { b("autoplay", true) } set { d.set(newValue, forKey: "autoplay") } }
    /** Synchro audio en ms (positif = son retardé), −10000…10000. */
    static var audioDelay: Int {
        get { min(10000, max(-10000, i("audio_delay", 0))) }
        set { d.set(min(10000, max(-10000, newValue)), forKey: "audio_delay") }
    }
    static var topmost: Bool { get { b("topmost", false) } set { d.set(newValue, forKey: "topmost") } }
    static var thinBorder: Bool { get { b("thin_border", false) } set { d.set(newValue, forKey: "thin_border") } }
    /** PIP : coin (0 bas droite, 1 bas gauche, 2 haut gauche, 3 haut droite) et taille (% de la largeur). */
    static var pipCorner: Int { get { min(3, max(0, i("pip_corner", 0))) } set { d.set(newValue, forKey: "pip_corner") } }
    static var pipSize: Int { get { min(50, max(15, i("pip_size", 30))) } set { d.set(min(50, max(15, newValue)), forKey: "pip_size") } }
    /** Tailles prédéfinies de l'image (« 1080p, 720p, 1280x720 »), et la dernière choisie. */
    static var sizes: String { get { s("sizes", SizePresets.defaultText) } set { d.set(newValue, forKey: "sizes") } }
    static var sizeIndex: Int { get { i("size_index", -1) } set { d.set(newValue, forKey: "size_index") } }
    static var checkUpdates: Bool { get { b("check_updates", true) } set { d.set(newValue, forKey: "check_updates") } }
    static var lastChannel: String {
        get { slots[plCur].last }
        set { if newValue != slots[plCur].last { editSlot { $0.last = newValue } } }
    }
    static var volume: Int { get { i("volume", 100) } set { d.set(newValue, forKey: "volume") } }
    static var muted: Bool { get { b("muted", false) } set { d.set(newValue, forKey: "muted") } }
    static var showList: Bool { get { b("show_list", true) } set { d.set(newValue, forKey: "show_list") } }
    /** Chaînes renommées, masquées, réordonnées (toutes playlists : clés = hash de l'adresse du flux). */
    static var channelPrefs: ChannelPrefs {
        get { d.data(forKey: "channel_prefs").flatMap { try? JSONDecoder().decode(ChannelPrefs.self, from: $0) } ?? ChannelPrefs() }
        set { d.set(try? JSONEncoder().encode(newValue), forKey: "channel_prefs") }
    }
    /** Liens YouTube / Dailymotion / Twitch affichés dans la liste (masqués par défaut). */
    static var showWeb: Bool { get { b("show_web", false) } set { d.set(newValue, forKey: "show_web") } }
    /** Groupe choisi, par playlist (adresse → clé de groupe ; « * » = toutes les chaînes). */
    static func group(for playlist: String) -> String {
        (d.dictionary(forKey: "groups") as? [String: String])?[playlist] ?? ""
    }
    static func setGroup(_ g: String, for playlist: String) {
        var m = (d.dictionary(forKey: "groups") as? [String: String]) ?? [:]
        m[playlist] = g
        d.set(m, forKey: "groups")
    }
    /** Langue audio / sous-titres choisie (clé TrackNames.key ; « off » = sous-titres désactivés). */
    static var audioPref: String { get { s("audio_pref", "") } set { d.set(newValue, forKey: "audio_pref") } }
    static var spuPref: String { get { s("spu_pref", "") } set { d.set(newValue, forKey: "spu_pref") } }
    static var skippedVersion: String { get { s("skipped_version", "") } set { d.set(newValue, forKey: "skipped_version") } }
    static var uiLang: String { get { s("ui_lang", "") } set { d.set(newValue, forKey: "ui_lang") } }
    /** Format de l'heure : 0 = celui du système, 1 = 24 h, 2 = 12 h (voir TimeFormat). */
    static var timeFormat: Int {
        get { min(2, max(0, i("time_format", 0))) }
        set { d.set(newValue, forKey: "time_format"); TimeFormat.mode = newValue }
    }
    /** Son ATSC 3.0 : chaînes AC-4 relues par ffmpeg (voir Ac4Support.swift). */
    static var ac4: Bool { get { b("ac4", false) } set { d.set(newValue, forKey: "ac4") } }
    /** Durée de l'incrustation au zapping et au volume (0 = aucune ; la touche I l'affiche quand même). */
    static var hudSeconds: Int { get { i("hud_seconds", 4) } set { d.set(newValue, forKey: "hud_seconds") } }
    /** Pause en différé (désactivée par défaut). */
    static var timeshift: Bool { get { b("timeshift", false) } set { d.set(newValue, forKey: "timeshift") } }
    /** Chaînes repérées comme AC-4 (adresses du flux). */
    static var ac4Channels: Set<String> {
        get { Set(d.stringArray(forKey: "ac4_channels") ?? []) }
        set { d.set(Array(newValue).sorted(), forKey: "ac4_channels") }
    }

    /** Dossier des enregistrements (par défaut ~/Movies/HomeRun Player). */
    static var recDir: URL {
        get {
            if let p = d.string(forKey: "rec_dir"), !p.isEmpty { return URL(fileURLWithPath: p, isDirectory: true) }
            let movies = FileManager.default.urls(for: .moviesDirectory, in: .userDomainMask).first
                ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Movies")
            return movies.appendingPathComponent("HomeRun Player", isDirectory: true)
        }
        set { d.set(newValue.path, forKey: "rec_dir") }
    }

    /** Positions de reprise des enregistrements (ms), par chemin. */
    static func position(_ path: String) -> Int {
        (d.dictionary(forKey: "positions")?[path] as? Int) ?? 0
    }
    static func setPosition(_ path: String, _ ms: Int) {
        var m = d.dictionary(forKey: "positions") ?? [:]
        if ms <= 0 { m.removeValue(forKey: path) } else { m[path] = ms }
        d.set(m, forKey: "positions")
    }

    /** Clé des options qui imposent de recréer les lecteurs VLC. */
    static var playbackKey: String { "\(hwDecoding)|\(deinterlace)|\(caching)" }

    static var appVersion: String {
        Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "0"
    }
}

/** Petites aides d'interface. */
enum UI {
    static func label(_ text: String = "", size: CGFloat = 13, bold: Bool = false) -> NSTextField {
        let l = NSTextField(labelWithString: text)
        l.font = bold ? .boldSystemFont(ofSize: size) : .systemFont(ofSize: size)
        l.translatesAutoresizingMaskIntoConstraints = false
        return l
    }

    static func button(_ title: String, _ target: AnyObject?, _ action: Selector) -> NSButton {
        let b = NSButton(title: title, target: target, action: action)
        b.bezelStyle = .rounded
        b.translatesAutoresizingMaskIntoConstraints = false
        return b
    }

    @discardableResult
    static func alert(_ title: String, _ text: String = "", buttons: [String] = [], style: NSAlert.Style = .informational) -> Int {
        let a = NSAlert()
        a.messageText = title
        a.informativeText = text
        a.alertStyle = style
        for b in buttons { a.addButton(withTitle: b) }
        if buttons.isEmpty { a.addButton(withTitle: L("ok")) }
        let r = a.runModal()
        return r.rawValue - NSApplication.ModalResponse.alertFirstButtonReturn.rawValue
    }

    static func fileSize(_ n: Int64) -> String {
        ByteCountFormatter.string(fromByteCount: n, countStyle: .file)
    }
}
