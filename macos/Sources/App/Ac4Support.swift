import AppKit

/**
 * Son des chaînes ATSC 3.0 (AC-4) dans l'appli : ffmpeg installé dans Application Support,
 * chaînes repérées, relais (Ac4Relay, cœur) et téléchargement.  Image principale seulement.
 *                                                                              (↔ src/ac4.h)
 */
@MainActor
final class Ac4Manager {
    static let shared = Ac4Manager()

    /** ~/Library/Application Support/HomeRun Player/ffmpeg-ac4 */
    let dir: URL
    let relay: Ac4Relay
    /** L'image principale passe par le relais. */
    private(set) var active = false
    /** Téléchargement en cours. */
    private(set) var busy = false

    static let changed = Notification.Name("HomeRunAc4Changed")

    private init() {
        let sup = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory()).appendingPathComponent("Library/Application Support")
        dir = sup.appendingPathComponent("HomeRun Player/ffmpeg-ac4", isDirectory: true)
        let log = FileManager.default.temporaryDirectory.appendingPathComponent("HomeRunPlayer-ffmpeg.log").path
        relay = Ac4Relay(ffmpegPath: dir.appendingPathComponent("ffmpeg").path, logPath: log)
    }

    var installed: Bool { FileManager.default.isExecutableFile(atPath: relay.ffmpegPath) }

    func isKnown(_ url: String) -> Bool { Prefs.ac4Channels.contains(url) }

    func remember(_ url: String) {
        var s = Prefs.ac4Channels
        s.insert(url)
        Prefs.ac4Channels = s
    }

    /** Cette chaîne doit-elle passer par le relais ? */
    func wants(_ url: String) -> Bool { Prefs.ac4 && installed && isKnown(url) }

    /** Adresse à donner au lecteur principal pour la chaîne url (relais ou flux direct). */
    func playURL(for url: String) -> String {
        if wants(url), let r = relay.url(for: url) {
            active = true
            return r
        }
        stop()
        return url
    }

    func stop() {
        guard active else { return }
        active = false
        relay.stopRelay()
    }

    func shutdown() {
        active = false
        relay.shutdown()
    }

    /** Télécharge ffmpeg-ac4-macos-universal.zip, vérifie son SHA-256, l'installe et active l'option. */
    func download() {
        guard !busy else { return }
        busy = true
        NotificationCenter.default.post(name: Ac4Manager.changed, object: nil)
        let dest = dir
        Task {
            var err: String?
            do {
                let data = try await Net.request(Ac4.zipURL, timeout: 120)
                try await Task.detached { try Ac4.install(zip: data, into: dest) }.value
            } catch Ac4.InstallError.badSHA {
                err = L("ac4_bad_sha")
            } catch Ac4.InstallError.cannotInstall(let what) {
                err = L("ac4_cannot_install", what, dest.path)
            } catch {
                err = Net.describe(error)
            }
            self.busy = false
            if let e = err {
                NotificationCenter.default.post(name: Ac4Manager.changed, object: nil)
                UI.alert(L("ac4_dl_failed", e), style: .warning)
            } else {
                Prefs.ac4 = true
                NotificationCenter.default.post(name: Ac4Manager.changed, object: nil)
                AppDelegate.shared.mainWC.ac4SettingsChanged()
            }
        }
    }
}
