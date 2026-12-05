import AppKit

/** Fenêtre principale : intercepte les touches simples (zapping, volume…) avant la liste. */
final class KeyWindow: NSWindow {
    var keyHandler: ((NSEvent) -> Bool)?
    var mouseMovedHandler: (() -> Void)?

    // Bordure fine : une fenêtre sans barre de titre doit pouvoir rester active
    override var canBecomeKey: Bool { true }
    override var canBecomeMain: Bool { true }

    override func sendEvent(_ event: NSEvent) {
        if event.type == .keyDown, !(firstResponder is NSText), let h = keyHandler, h(event) { return }
        if event.type == .mouseMoved { mouseMovedHandler?() }
        super.sendEvent(event)
    }
}

/** Zone vidéo : l'image principale en plein, l'encart (PIP) dans un coin. */
final class VideoContainer: NSView {
    var onLayout: (() -> Void)?

    override init(frame: NSRect) {
        super.init(frame: frame)
        wantsLayer = true
        layer?.backgroundColor = NSColor.black.cgColor
    }

    required init?(coder: NSCoder) { fatalError() }

    override func layout() {
        super.layout()
        onLayout?()
    }
}

/** Fine barre d'avancement de l'émission en cours (sous chaque chaîne de la liste). */
final class ProgressLine: NSView {
    var fraction: Double = 0 { didSet { needsDisplay = true } }
    override func draw(_ dirtyRect: NSRect) {
        NSColor.separatorColor.setFill()
        bounds.fill()
        NSColor.controlAccentColor.setFill()
        NSRect(x: 0, y: 0, width: bounds.width * CGFloat(fraction), height: bounds.height).fill()
    }
}

/** Case de la liste : nom de la chaîne + programme en cours, avancement, badge TV / PIP (♪ = a le son). */
final class ChannelCell: NSTableCellView {
    let title = UI.label("", size: 13, bold: true)
    let sub = UI.label("", size: 11)
    let badge = UI.label("", size: 10, bold: true)
    let progress = ProgressLine(frame: .zero)

    override init(frame: NSRect) {
        super.init(frame: frame)
        sub.textColor = .secondaryLabelColor
        title.lineBreakMode = .byTruncatingTail
        sub.lineBreakMode = .byTruncatingTail
        badge.textColor = .white
        badge.alignment = .center
        badge.wantsLayer = true
        badge.layer?.cornerRadius = 4
        badge.drawsBackground = false
        progress.translatesAutoresizingMaskIntoConstraints = false
        addSubview(title)
        addSubview(sub)
        addSubview(badge)
        addSubview(progress)
        NSLayoutConstraint.activate([
            title.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 6),
            title.trailingAnchor.constraint(lessThanOrEqualTo: badge.leadingAnchor, constant: -4),
            title.topAnchor.constraint(equalTo: topAnchor, constant: 3),
            badge.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -6),
            badge.centerYAnchor.constraint(equalTo: title.centerYAnchor),
            sub.leadingAnchor.constraint(equalTo: title.leadingAnchor),
            sub.trailingAnchor.constraint(lessThanOrEqualTo: trailingAnchor, constant: -4),
            sub.topAnchor.constraint(equalTo: title.bottomAnchor, constant: 1),
            progress.leadingAnchor.constraint(equalTo: title.leadingAnchor),
            progress.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -6),
            progress.bottomAnchor.constraint(equalTo: bottomAnchor, constant: -2),
            progress.heightAnchor.constraint(equalToConstant: 2),
        ])
        badge.setContentCompressionResistancePriority(.required, for: .horizontal)
        title.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        sub.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
    }

    required init?(coder: NSCoder) { fatalError() }
}

/**
 * Lecture : liste des chaînes, zapping (boutons, clavier, numéros), volume, plein écran,
 * reprise de la dernière chaîne, PIP (encart + fenêtre flottante), bandeau de mise à jour,
 * indicateur d'enregistrement.                              (↔ src/vlcmaster.c, src/pip.h)
 */
final class MainWindowController: NSWindowController, NSWindowDelegate, NSTableViewDataSource,
                                  NSTableViewDelegate, NSMenuDelegate {
    /** Chaînes affichées (filtre de groupe, liens web masqués) ; allChannels = toute la playlist. */
    private(set) var channels: [Channel] = []
    private(set) var allChannels: [Channel] = []
    private var groupKeys: [String] = []
    private var curGroup = ""
    /** Guide annoncé par la playlist (#EXTM3U url-tvg / x-tvg-url). */
    private var plTvg = ""
    private(set) var guide = GuideData()
    private var guideLoading = false

    let main = TVPlayer()
    private(set) var pip: TVPlayer?
    private(set) var current: Channel?
    private(set) var pipChannel: Channel?
    private var soundOnPip = false
    private var pipCorner = Prefs.pipCorner
    private var volume = Prefs.volume
    private var muted = Prefs.muted
    private var digits = ""
    private var floatPanel: NSPanel?
    private var fullScreen = false
    private var ac4Timer: Timer?
    private var autoDiscoverTried = false
    private var afterLoadOSD: String?
    private var ac4URL = ""
    // Pause en différé (↔ src/timeshift.h)
    let timeshift = Timeshift()
    private var tsOn = false                   // l'image principale lit via le différé
    private var tsClock = TimeshiftClock()
    private let tsBadge = NSButton(title: "", target: nil, action: nil)

    // vues
    private let root = NSStackView()
    private let middle = NSStackView()
    private let listBox = NSStackView()
    private let groupPopup = NSPopUpButton(frame: .zero, pullsDown: false)
    private let plPopup = NSPopUpButton(frame: .zero, pullsDown: false)
    private let listScroll = NSScrollView()
    private let table = NSTableView()
    private let video = VideoContainer(frame: .zero)
    private let osd = UI.label("", size: 15)
    private let recBadge = UI.label("", size: 13, bold: true)
    private let bar = NSStackView()
    private let banner = NSStackView()
    private let bannerText = UI.label("", size: 13, bold: true)
    private var bannerURL = ""
    private var bannerVersion = ""
    private let volSlider = NSSlider(value: 100, minValue: 0, maxValue: 200, target: nil, action: nil)
    private var muteBtn: NSButton!
    private var recBtn: NSButton!
    private var pipBtn: NSButton!
    private var langBtn: NSButton!
    private var sizeBtn: NSButton!
    private var topBtn: NSButton!
    private var bannerPage = ""

    init() {
        let w = KeyWindow(contentRect: NSRect(x: 0, y: 0, width: 1180, height: 700),
                          styleMask: [.titled, .closable, .miniaturizable, .resizable],
                          backing: .buffered, defer: false)
        w.title = "HomeRun Player"
        w.minSize = NSSize(width: 640, height: 400)
        w.collectionBehavior = [.fullScreenPrimary]
        w.acceptsMouseMovedEvents = true
        super.init(window: w)
        w.delegate = self
        w.keyHandler = { [weak self] e in self?.handleKey(e) ?? false }
        w.mouseMovedHandler = { [weak self] in self?.mouseMoved() }
        buildUI()
        setupPlayers()
        Recorder.shared.onChange.append { [weak self] in self?.updateRecBadge() }
        Recorder.shared.onEvent = { [weak self] msg in self?.showOSD(msg, seconds: 8) }
        Timer.scheduledTimer(timeInterval: 60, target: self, selector: #selector(minuteTick), userInfo: nil, repeats: true)
        // Nouvelle version : vérifiée au démarrage (AppDelegate) puis toutes les 12 h   (↔ TMR_UPDCHECK)
        Timer.scheduledTimer(withTimeInterval: 12 * 3600, repeats: true) { [weak self] _ in
            if Prefs.checkUpdates { self?.checkUpdates() }
        }
        if !w.setFrameUsingName("MainWindow") { w.center() }
        w.setFrameAutosaveName("MainWindow")
        applyTopmost()
        applyThin()
    }

    required init?(coder: NSCoder) { fatalError() }

    // MARK: interface

    private func buildUI() {
        guard let cv = window?.contentView else { return }
        root.orientation = .vertical
        root.spacing = 0
        root.alignment = .leading
        root.distribution = .fill
        root.translatesAutoresizingMaskIntoConstraints = false
        cv.addSubview(root)
        NSLayoutConstraint.activate([
            root.leadingAnchor.constraint(equalTo: cv.leadingAnchor),
            root.trailingAnchor.constraint(equalTo: cv.trailingAnchor),
            root.topAnchor.constraint(equalTo: cv.topAnchor),
            root.bottomAnchor.constraint(equalTo: cv.bottomAnchor),
        ])

        // Bandeau de mise à jour
        banner.orientation = .horizontal
        banner.spacing = 10
        banner.edgeInsets = NSEdgeInsets(top: 6, left: 12, bottom: 6, right: 12)
        banner.wantsLayer = true
        banner.layer?.backgroundColor = NSColor.systemYellow.withAlphaComponent(0.85).cgColor
        bannerText.textColor = .black
        banner.addArrangedSubview(bannerText)
        banner.addArrangedSubview(NSView())
        banner.addArrangedSubview(UI.button(L("update_download"), self, #selector(bannerDownload)))
        banner.addArrangedSubview(UI.button(L("update_notes"), self, #selector(bannerNotes)))
        banner.addArrangedSubview(UI.button(L("update_ignore"), self, #selector(bannerIgnore)))
        banner.isHidden = true

        // Liste des chaînes
        let col = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("ch"))
        col.title = L("channels")
        table.addTableColumn(col)
        table.headerView = nil
        table.rowHeight = 38
        table.dataSource = self
        table.delegate = self
        table.target = self
        table.action = #selector(tableClicked)
        table.doubleAction = #selector(tableClicked)
        let tm = NSMenu()
        tm.delegate = self
        table.menu = tm
        listScroll.documentView = table
        listScroll.hasVerticalScroller = true
        listScroll.translatesAutoresizingMaskIntoConstraints = false
        // Menu des groupes (playlists IPTV) au-dessus de la liste
        groupPopup.target = self
        groupPopup.action = #selector(groupChosen)
        groupPopup.isHidden = true
        groupPopup.translatesAutoresizingMaskIntoConstraints = false
        listBox.orientation = .vertical
        listBox.spacing = 4
        listBox.alignment = .leading
        // Playlists mémorisées (dès qu'il y en a deux)
        plPopup.target = self
        plPopup.action = #selector(playlistChosen)
        plPopup.translatesAutoresizingMaskIntoConstraints = false
        listBox.addArrangedSubview(plPopup)
        listBox.addArrangedSubview(groupPopup)
        listBox.addArrangedSubview(listScroll)
        listBox.translatesAutoresizingMaskIntoConstraints = false
        listBox.widthAnchor.constraint(equalToConstant: 270).isActive = true
        groupPopup.widthAnchor.constraint(equalTo: listBox.widthAnchor).isActive = true
        plPopup.widthAnchor.constraint(equalTo: listBox.widthAnchor).isActive = true
        fillPlaylistPopup()
        listScroll.widthAnchor.constraint(equalTo: listBox.widthAnchor).isActive = true
        listScroll.setContentHuggingPriority(.defaultLow, for: .vertical)

        // Vidéo
        video.translatesAutoresizingMaskIntoConstraints = false
        video.onLayout = { [weak self] in self?.layoutVideo() }
        video.addSubview(main.view)
        osd.textColor = .white
        osd.maximumNumberOfLines = 6
        osd.wantsLayer = true
        osd.drawsBackground = true
        osd.backgroundColor = NSColor.black.withAlphaComponent(0.65)
        osd.isHidden = true
        recBadge.textColor = .systemRed
        recBadge.isHidden = true
        // Compteur du différé (clic = retour au direct)
        tsBadge.isBordered = false
        tsBadge.wantsLayer = true
        tsBadge.layer?.backgroundColor = NSColor.black.withAlphaComponent(0.7).cgColor
        tsBadge.layer?.cornerRadius = 11
        tsBadge.contentTintColor = .white
        tsBadge.font = .systemFont(ofSize: 13, weight: .semibold)
        tsBadge.target = self
        tsBadge.action = #selector(backToLive)
        tsBadge.isHidden = true
        tsBadge.translatesAutoresizingMaskIntoConstraints = false

        middle.orientation = .horizontal
        middle.spacing = 0
        middle.distribution = .fill
        middle.alignment = .height
        middle.addArrangedSubview(listBox)
        middle.addArrangedSubview(video)
        video.setContentHuggingPriority(.defaultLow, for: .horizontal)
        listBox.isHidden = !Prefs.showList

        // Barre de commandes
        bar.orientation = .horizontal
        bar.spacing = 6
        bar.edgeInsets = NSEdgeInsets(top: 6, left: 8, bottom: 6, right: 8)
        func add(_ t: String, _ a: Selector, _ tip: String? = nil) -> NSButton {
            let b = UI.button(t, self, a)
            b.toolTip = tip
            bar.addArrangedSubview(b)
            return b
        }
        _ = add(L("btn_list"), #selector(toggleList), L("menu_list") + " (C)")
        _ = add("◀", #selector(prevChannel), L("menu_prev") + " (↑)")
        _ = add("▶", #selector(nextChannel), L("menu_next") + " (↓)")
        muteBtn = add("🔊", #selector(toggleMute), L("menu_mute") + " (M)")
        volSlider.target = self
        volSlider.action = #selector(volumeChanged)
        volSlider.translatesAutoresizingMaskIntoConstraints = false
        volSlider.widthAnchor.constraint(equalToConstant: 110).isActive = true
        bar.addArrangedSubview(volSlider)
        _ = add(L("btn_guide"), #selector(openGuide), "G")
        langBtn = add(L("btn_lang"), #selector(showLangMenu), "L · V · U")
        recBtn = add(L("btn_rec"), #selector(recordClicked), "R")
        pipBtn = add(L("btn_pip"), #selector(pipClicked), "P")
        _ = add(L("btn_recs"), #selector(openRecordings), "E")
        _ = add(L("btn_full"), #selector(toggleFullScreen), "F")
        sizeBtn = add(L("btn_size"), #selector(sizeClicked), L("size_menu") + " (Z · ⌥ = " + L("size_list") + ")")
        topBtn = add(L("btn_top_off"), #selector(toggleTopmost), "A")
        updateSizeButton()
        _ = add(L("btn_settings"), #selector(openSettings), "S")

        for v in [banner, middle, bar] as [NSView] {
            root.addArrangedSubview(v)
            v.translatesAutoresizingMaskIntoConstraints = false
            v.leadingAnchor.constraint(equalTo: root.leadingAnchor).isActive = true
            v.trailingAnchor.constraint(equalTo: root.trailingAnchor).isActive = true
        }
        middle.setContentHuggingPriority(.defaultLow, for: .vertical)
        bar.setContentHuggingPriority(.required, for: .vertical)
        banner.setContentHuggingPriority(.required, for: .vertical)

        video.addSubview(osd)
        video.addSubview(recBadge)
        video.addSubview(tsBadge)
        NSLayoutConstraint.activate([
            osd.leadingAnchor.constraint(equalTo: video.leadingAnchor, constant: 20),
            osd.topAnchor.constraint(equalTo: video.topAnchor, constant: 20),
            osd.trailingAnchor.constraint(lessThanOrEqualTo: video.trailingAnchor, constant: -20),
            recBadge.trailingAnchor.constraint(equalTo: video.trailingAnchor, constant: -16),
            recBadge.topAnchor.constraint(equalTo: video.topAnchor, constant: 16),
            tsBadge.trailingAnchor.constraint(equalTo: video.trailingAnchor, constant: -16),
            tsBadge.topAnchor.constraint(equalTo: video.topAnchor, constant: 40),
            tsBadge.heightAnchor.constraint(equalToConstant: 22),
        ])
        volSlider.integerValue = volume
        updateMuteButton()
    }

    private func setupPlayers() {
        main.view.onClick = { [weak self] e in
            self?.setSound(pip: false)
            // Bordure fine : glisser l'image déplace la fenêtre
            if let w = self?.window, !w.styleMask.contains(.titled), !(self?.fullScreen ?? true) { w.performDrag(with: e) }
        }
        main.view.onDoubleClick = { [weak self] in self?.toggleFullScreen() }
        main.view.onRightClick = { [weak self] e in
            guard let self = self else { return }
            NSMenu.popUpContextMenu(self.videoMenu(), with: e, for: self.main.view)
        }
        main.view.onWheel = { [weak self] d in self?.changeVolume(5 * d) }
        timeshift.cleanOld()
        Timer.scheduledTimer(timeInterval: 0.5, target: self, selector: #selector(tsTick), userInfo: nil, repeats: true)
        main.onRetry = { [weak self] n in self?.showOSD(L("retrying", n)) }
        main.onFailed = { [weak self] in
            guard let self = self else { return }
            self.showOSD(L("cannot_play", self.current?.name ?? ""), seconds: 30)
        }
        main.onDead = { [weak self] in self?.showOSD(L("dead_iptv"), seconds: 30) }
        main.onTracksChanged = { [weak self] in
            guard let self = self, !self.soundOnPip else { return }
            Tracks.applyPrefs(self.main)
        }
        applyVolumes()
    }

    private func layoutVideo() {
        let b = video.bounds
        if main.view.superview === video { main.view.frame = b }
        guard let p = pip else { return }
        let w = max(120, b.width * CGFloat(Prefs.pipSize) / 100), h = w * 9 / 16, m: CGFloat = 16
        var r = NSRect(x: b.maxX - w - m, y: m, width: w, height: h)          // bas droite
        switch pipCorner {
        case 1: r.origin.x = m                                                 // bas gauche
        case 2: r.origin = NSPoint(x: m, y: b.maxY - h - m)                    // haut gauche
        case 3: r.origin.y = b.maxY - h - m                                    // haut droite
        default: break
        }
        p.view.frame = r
    }

    // MARK: playlist et guide

    func loadPlaylist() {
        showOSD(L("loading_playlist"), seconds: 30)
        let url = Prefs.playlistURL
        Task {
            do {
                let res = try await Playlist.loadFull(url)
                guard url == Prefs.playlistURL else { return }   // autre playlist choisie entre-temps
                self.plTvg = res.tvg
                let all = res.channels
                self.setPlaylist(all, url: url)
                let l = self.channels
                if l.isEmpty {
                    self.showOSD(L("playlist_empty"), seconds: 30)
                    return
                }
                if let m = self.afterLoadOSD { self.showOSD(m, seconds: 6) } else { self.hideOSD() }
                self.afterLoadOSD = nil
                if self.current == nil || !l.contains(where: { $0.url == self.current?.url }) {
                    let last = Prefs.lastChannel
                    let found = Prefs.resume ? l.first(where: { $0.url == last || $0.label == last }) : nil
                    let ch = found ?? l[0]
                    if Prefs.autoplay {
                        self.play(ch)
                    } else if let i = l.firstIndex(where: { $0.url == ch.url }) {   // sélectionnée, pas lancée
                        self.table.selectRowIndexes(IndexSet(integer: i), byExtendingSelection: false)
                        self.table.scrollRowToVisible(i)
                    }
                } else {
                    self.selectCurrentRow()
                }
                if Prefs.showGuide { self.loadGuide(force: true) }
            } catch {
                // Adresse jamais saisie et tuner par défaut muet : détection automatique, une fois
                if !self.autoDiscoverTried && Prefs.rawPlaylistURL.trimmingCharacters(in: .whitespaces).isEmpty {
                    self.autoDiscoverTried = true
                    let msg = L("playlist_error", Net.describe(error))
                    Task {
                        let r = await Discover.find()
                        if r.count == 1 { self.adoptTuner(r[0]) } else { self.showOSD(msg, seconds: 60) }
                    }
                    return
                }
                self.showOSD(L("playlist_error", Net.describe(error)), seconds: 60)
            }
        }
    }

    /** Tuner détecté : sa lineup devient la playlist, rechargée tout de suite (avec le guide). */
    // MARK: groupes (playlists IPTV)

    /** Nouvelle playlist : groupes, groupe mémorisé (ou celui du pays au premier chargement), liste visible. */
    private func setPlaylist(_ list: [Channel], url: String) {
        let all = Prefs.channelPrefs.apply(list)      // noms, masquage et ordre choisis
        allChannels = all
        groupKeys = ChannelGroups.groups(all, showWeb: Prefs.showWeb)
        curGroup = ChannelGroups.resolve(saved: Prefs.group(for: url), groups: groupKeys, channels: all,
                                         showWeb: Prefs.showWeb)
        if !guide.channels.isEmpty {
            guide.link(all)
            updateGuideInfo()
        }
        rebuildVisible()
    }

    private func rebuildVisible() {
        channels = ChannelGroups.visible(allChannels, group: curGroup, groups: groupKeys, showWeb: Prefs.showWeb)
        if channels.isEmpty && !allChannels.isEmpty && !groupKeys.isEmpty {   // groupe vide : toutes
            curGroup = ChannelGroups.all
            channels = ChannelGroups.visible(allChannels, group: curGroup, groups: groupKeys, showWeb: Prefs.showWeb)
        }
        fillGroupPopup()
        table.reloadData()
        selectCurrentRow()
        AppDelegate.shared?.channelsChanged()
    }

    /**
     * Chaînes renommées, masquées ou déplacées (fenêtre Chaînes, clic droit) : enregistré (les réglages
     * des chaînes des autres playlists sont gardés), groupes, liste, titre et guide refaits.
     */
    func channelsEdited(_ v: [Channel]) {
        var p = Prefs.channelPrefs
        p.save(v)
        Prefs.channelPrefs = p
        allChannels = v
        if let c = current, let n = v.first(where: { $0.url == c.url }) { current = n }
        groupKeys = ChannelGroups.groups(v, showWeb: Prefs.showWeb)
        curGroup = ChannelGroups.resolve(saved: curGroup, groups: groupKeys, channels: v, showWeb: Prefs.showWeb)
        rebuildVisible()
        updateTitle()
    }

    /** « Toutes les chaînes (2190) », « France (33) »…, caché s'il n'y a pas de groupes.  (↔ FillGroupCombo) */
    private func fillGroupPopup() {
        groupPopup.removeAllItems()
        groupPopup.isHidden = groupKeys.isEmpty
        guard !groupKeys.isEmpty else { return }
        let n = ChannelGroups.counts(allChannels, showWeb: Prefs.showWeb)
        groupPopup.addItem(withTitle: L("grp_all", n.all))
        groupPopup.lastItem?.representedObject = ChannelGroups.all
        for g in groupKeys {
            let name = g == ChannelGroups.none ? L("grp_none") : g
            groupPopup.addItem(withTitle: "\(name) (\(n.by[g] ?? 0))")
            groupPopup.lastItem?.representedObject = g
        }
        let sel = groupKeys.contains(curGroup) ? curGroup : ChannelGroups.all
        if let i = groupPopup.itemArray.firstIndex(where: { ($0.representedObject as? String) == sel }) {
            groupPopup.selectItem(at: i)
        }
    }

    @objc private func groupChosen() {
        guard let g = groupPopup.selectedItem?.representedObject as? String else { return }
        curGroup = g
        Prefs.setGroup(g, for: Prefs.playlistURL)
        rebuildVisible()
        table.scrollRowToVisible(0)
        selectCurrentRow()
    }

    @objc private func toggleShowWeb() {
        Prefs.showWeb.toggle()
        groupKeys = ChannelGroups.groups(allChannels, showWeb: Prefs.showWeb)
        curGroup = ChannelGroups.resolve(saved: curGroup, groups: groupKeys, channels: allChannels,
                                         showWeb: Prefs.showWeb)
        rebuildVisible()
    }

    // MARK: playlists mémorisées

    /** Menu des playlists au-dessus de la liste (affiché dès qu'il y en a deux).  (↔ PlFillCombo) */
    func fillPlaylistPopup() {
        let v = Prefs.slots
        let used = PlaylistSlot.used(v)
        plPopup.removeAllItems()
        for i in used {
            plPopup.addItem(withTitle: PlaylistSlot.title(v[i], fallback: L("pl_n", i + 1)))
            plPopup.lastItem?.tag = i
        }
        plPopup.selectItem(withTag: Prefs.plCur)
        plPopup.isHidden = used.count < 2
    }

    @objc private func playlistChosen() {
        switchPlaylist(plPopup.selectedTag())
        AppDelegate.shared.refreshPlaylistMenu()
    }

    /** Passe à la playlist i (0…4) : sa liste, son guide, sa dernière chaîne.  (↔ PlSwitch) */
    func switchPlaylist(_ i: Int) {
        guard i >= 0, i < PlaylistSlot.count, PlaylistSlot.used(Prefs.slots).contains(i) else { return }
        fillPlaylistPopup()
        guard i != Prefs.plCur else { return }
        Prefs.plCur = i
        fillPlaylistPopup()
        playlistReset()
        loadPlaylist()
    }

    /** Oublie la liste et le guide de l'ancienne playlist (la dernière chaîne de la nouvelle sera reprise). */
    private func playlistReset() {
        current = nil
        plTvg = ""
        allChannels = []
        groupKeys = []
        curGroup = ""
        guide = GuideData()
        guideInfo = ""
        guideError = nil
        rebuildVisible()
    }

    func adoptTuner(_ t: FoundTuner) {
        Prefs.playlistURL = t.playlistURL
        guide = GuideData()
        afterLoadOSD = L("disc_found", t.displayName, t.ip)
        loadPlaylist()
    }

    /** Source du guide de la playlist en cours (« X:… » XMLTV, « H:… » SiliconDust, "" aucune). */
    var guideSource: String {
        GuideSource.key(xmltv: Prefs.xmltvURL, announced: plTvg, playlistURL: Prefs.playlistURL)
    }

    /**
     * Charge (ou recharge) le guide : XMLTV choisi ou annoncé par la playlist, sinon service SiliconDust.
     * Une autre source remplace l'ancien guide.  (↔ GuideLoad, OnGuide, GuideMap)
     */
    func loadGuide(force: Bool = false, then: (() -> Void)? = nil) {
        let src = guideSource
        if src != guide.source {
            guide = GuideData()
            guide.source = src
            guideInfo = ""
        }
        if guideLoading || (!force && !guide.stale) { then?(); return }
        if src.isEmpty {
            guideError = L("guide_need_xmltv")
            then?()
            return
        }
        guideLoading = true
        Task {
            defer { self.guideLoading = false }
            do {
                var g: GuideData
                if src.hasPrefix("X:") {
                    g = try await Xmltv.load(String(src.dropFirst(2)))
                } else {
                    g = try await Guide.load(base: String(src.dropFirst(2)))
                }
                guard src == self.guideSource else { then?(); return }   // playlist changée pendant le chargement
                g.source = src
                g.link(self.allChannels)
                self.guide = g
                self.guideError = nil
                self.updateGuideInfo()
                self.table.reloadData()
                self.selectCurrentRow()
                self.updateTitle()
            } catch let e as GuideError {
                switch e {
                case .noTuner(let b): self.guideError = L("guide_err_no_tuner", b)
                case .service(let m): self.guideError = L("guide_err_service", m)
                case .empty: self.guideError = L("guide_err_empty")
                }
            } catch let e as XmltvError {
                self.guideError = L("guide_unavailable", Self.xmltvMessage(e))
            } catch {
                self.guideError = L("guide_unavailable", Net.describe(error))
            }
            then?()
        }
    }

    static func xmltvMessage(_ e: XmltvError) -> String {
        switch e {
        case .damaged: return L("xmltv_damaged")
        case .empty: return L("xmltv_empty")
        case .method: return L("xmltv_method")
        case .tooBig: return L("xmltv_big")
        case .notXmltv: return L("xmltv_not")
        case .noProgrammes: return L("xmltv_noprog")
        }
    }

    /** XMLTV : « Guide XMLTV : 42 chaînes de la liste reliées, jusqu'à vendredi 04/12 20:30 ». */
    private func updateGuideInfo() {
        guard guide.xml, !guide.channels.isEmpty else { guideInfo = ""; return }
        let d = Date(timeIntervalSince1970: TimeInterval(guide.maxEnd))
        let f = DateFormatter()
        f.locale = Locale(identifier: L10n.lang)
        f.dateFormat = "EEEE"
        let when = f.string(from: d) + " " + TimeFormat.dayMonth(d) + " " + hm(guide.maxEnd)
        guideInfo = L("guide_xml_linked", guide.links.count, when)
    }

    /** Nombre de chaînes reliées au guide XMLTV (affiché dans Paramètres et la fenêtre Guide). */
    private(set) var guideInfo = ""

    /** Dernière erreur du guide (affichée par la fenêtre Guide). */
    var guideError: String?

    var guideData: GuideData { guide }

    @objc private func minuteTick() {
        table.reloadData()
        selectCurrentRow()
        updateTitle()
        if Prefs.showGuide && guide.stale { loadGuide() }
    }

    func checkFirmware() {
        let base = Prefs.tunerBaseURL
        Task {
            if let i = try? await Tuner.info(base: base), !i.upgradeAvailable.isEmpty {
                self.showOSD(L("firmware_available", i.upgradeAvailable), seconds: 8)
            }
        }
    }

    // MARK: lecture

    func play(_ ch: Channel) {
        current = ch
        main.rebuildIfNeeded()
        playMain(ch.url)
        Prefs.lastChannel = ch.url
        selectCurrentRow()
        updateTitle()
        updateRecBadge()
        if pip != nil { pipListChanged() }
        showChannelOSD(ch)
    }

    /** Image principale : flux direct, ou relais ffmpeg pour une chaîne AC-4 ; détection 4 s plus tard. */
    private func playMain(_ url: String) {
        var u = Ac4Manager.shared.playURL(for: url)
        // Pause en différé : chaînes du tuner, hors relais AC-4
        tsClock.reset()
        if Prefs.timeshift && u == url && url.contains(":5004/auto/"), let t = timeshift.url(for: url) {
            u = t
            tsOn = true
        } else {
            timeshift.stop()
            tsOn = false
        }
        updateTsBadge()
        main.play(u)
        ac4Timer?.invalidate()
        ac4URL = url
        ac4Timer = Timer.scheduledTimer(timeInterval: 4, target: self, selector: #selector(ac4Check),
                                        userInfo: nil, repeats: false)
    }

    /** Image sans aucune piste son lisible par VLC : chaîne notée AC-4, relue par ffmpeg si possible. */
    @objc private func ac4Check() {
        ac4Timer = nil
        let a = Ac4Manager.shared
        guard !a.active, let ch = current, ch.url == ac4URL, main.isPlaying else { return }
        let t = main.trackCodecs()
        guard Ac4.needsRelay(videoTracks: t.video, audioCodecs: t.audio) else { return }
        a.remember(ch.url)
        if a.wants(ch.url) {
            showOSD(L("ac4_converting"))
            play(ch)
        } else {
            showOSD(L("ac4_unplayable"), seconds: 8)
        }
    }

    /** Option AC-4 changée (Paramètres, téléchargement) : la chaîne en cours change de mode si besoin. */
    func ac4SettingsChanged() {
        guard let ch = current, Ac4Manager.shared.wants(ch.url) != Ac4Manager.shared.active else { return }
        play(ch)
    }

    private func showChannelOSD(_ ch: Channel, force: Bool = false) {
        var s = ch.label
        if let p = guide.at(ch) {
            s += "\n\(p.title)  \(hm(p.start)) – \(hm(p.end))"
            if let n = guide.next(ch) { s += "\n" + L("next_prog", hm(n.start), n.title) }
        } else if !force {
            s = L("opening", ch.label)
        }
        if force {   // touche I : heure, résolution, volume
            var st = hm(nowEpoch())
            if !main.resolution.isEmpty { st += "  ·  " + main.resolution }
            st += "  ·  " + (muted ? L("muted") : L("volume_pct", volume))
            s += "\n" + st
            showOSD(s, seconds: TimeInterval(max(4, Prefs.hudSeconds)))
        } else {
            showHUD(s)
        }
    }

    /** Incrustation d'information (zapping, volume) : durée réglable, 0 = aucune. */
    private func showHUD(_ s: String) {
        if Prefs.hudSeconds > 0 { showOSD(s, seconds: TimeInterval(Prefs.hudSeconds)) }
    }

    @objc func showInfo() {
        if let ch = current { showChannelOSD(ch, force: true) }
    }

    /** Format de l'heure changé : heures de la liste et du titre. */
    func refreshTimes() {
        table.reloadData()
        selectCurrentRow()
        updateTitle()
    }

    private func updateTitle() {
        guard let ch = current else { window?.title = "HomeRun Player"; return }
        var t = "HomeRun Player — \(ch.label)"
        if let p = guide.at(ch) { t += " — \(p.title) (\(hm(p.start)) – \(hm(p.end)))" }
        window?.title = t
    }

    private func selectCurrentRow() {
        guard let c = current, let i = channels.firstIndex(where: { $0.url == c.url }) else { return }
        table.selectRowIndexes(IndexSet(integer: i), byExtendingSelection: false)
        table.scrollRowToVisible(i)
    }

    private func zap(_ d: Int) {
        guard !channels.isEmpty else { return }
        let i = current.flatMap { c in channels.firstIndex { $0.url == c.url } } ?? -1
        play(channels[((i + d) % channels.count + channels.count) % channels.count])
    }

    @objc func nextChannel() { zap(1) }
    @objc func prevChannel() { zap(-1) }

    @objc private func tableClicked() {
        let r = table.clickedRow >= 0 ? table.clickedRow : table.selectedRow
        guard r >= 0, r < channels.count, channels[r].url != current?.url else { return }
        play(channels[r])
    }

    private func zapToNumber(_ n: String) {
        let find = { (l: [Channel]) in l.first(where: { $0.num == n }) ?? l.first(where: { $0.num.hasPrefix(n + ".") }) }
        if let ch = find(channels) ?? find(allChannels.filter { !$0.hidden }) {
            play(ch)
        } else {
            showOSD(L("no_channel_num", n))
        }
    }

    @objc private func digitsTimeout() {
        let d = digits
        digits = ""
        if !d.isEmpty { zapToNumber(d) }
    }

    // MARK: pause, pause en différé

    /** Espace : pause / lecture ; avec le différé, l'émission reprend là où elle s'était arrêtée. */
    @objc func togglePause() {
        guard current != nil else { return }
        if tsOn {
            if tsClock.paused { tsClock.resume() } else { tsClock.pause() }
            updateTsBadge()
        }
        main.togglePause()
    }

    /** D, clic sur le compteur, clic droit › Retour au direct. */
    @objc func backToLive() {
        guard let ch = current, tsOn, tsClock.active() else { return }
        play(ch)
        showOSD(L("ts_live"))
    }

    /** Compteur (toutes les 500 ms) ; différé maximal atteint : la lecture reprend. */
    @objc private func tsTick() {
        guard tsOn else { if !tsBadge.isHidden { tsBadge.isHidden = true }; return }
        if tsClock.mustResume() {
            tsClock.resume()
            if !main.isPlaying { main.togglePause() }
            showOSD(L("ts_max"), seconds: 6)
        }
        updateTsBadge()
    }

    private func updateTsBadge() {
        guard tsOn, tsClock.active() else { tsBadge.isHidden = true; return }
        let t = TimeshiftClock.format(tsClock.delay())
        tsBadge.title = "  " + (tsClock.paused ? L("ts_paused", t) : L("ts_delay", t)) + "  "
        tsBadge.toolTip = L("ts_live") + " (D)"
        tsBadge.isHidden = false
    }

    /** Option changée dans les Paramètres : la chaîne en cours repart avec ou sans le différé. */
    func timeshiftSettingChanged() {
        guard let ch = current, tsOn != (Prefs.timeshift && ch.isTuner) else { return }
        play(ch)
    }

    /** Clic droit sur l'image : retour au direct, langues, plein écran, PIP. */
    private func videoMenu() -> NSMenu {
        let m = NSMenu()
        let live = ClosureMenuItem(L("ts_live") + "  (D)", enabled: tsOn && tsClock.active()) { [weak self] in
            self?.backToLive()
        }
        m.autoenablesItems = false
        m.addItem(live)
        m.addItem(.separator())
        let lang = NSMenuItem(title: L("lang_title"), action: nil, keyEquivalent: "")
        lang.submenu = Tracks.menu(soundPlayer) { [weak self] name in self?.showOSD(name) }
        m.addItem(lang)
        // Format d'image et désentrelacement (aussi dans ⚙ Paramètres)
        let asp = NSMenuItem(title: L("set_aspect"), action: nil, keyEquivalent: "")
        let am = NSMenu()
        for (k, a) in ["", "16:9", "4:3", "16:10", "21:9", "235:100"].enumerated() {
            let t = k == 0 ? L("aspect_default_0") : (a == "235:100" ? "2.35:1" : a)
            am.addItem(ClosureMenuItem(t, checked: Prefs.aspect == a) { [weak self] in
                Prefs.aspect = a
                self?.main.applyAspect()
                self?.pip?.applyAspect()
            })
        }
        asp.submenu = am
        m.addItem(asp)
        let dei = NSMenuItem(title: L("set_deint"), action: nil, keyEquivalent: "")
        let dm = NSMenu()
        for (k, v) in ["off", "yadif", "yadif2x", "bob", "linear", "blend"].enumerated() {
            dm.addItem(ClosureMenuItem(L("deint_labels_\(k)"), checked: Prefs.deinterlace == v) { [weak self] in
                Prefs.deinterlace = v
                self?.main.rebuildIfNeeded()
                self?.pip?.rebuildIfNeeded()
            })
        }
        dei.submenu = dm
        m.addItem(dei)
        m.addItem(.separator())
        m.addItem(ClosureMenuItem(L("btn_pip")) { [weak self] in self?.pipClicked() })
        m.addItem(ClosureMenuItem(L("btn_full")) { [weak self] in self?.toggleFullScreen() })
        let szi = NSMenuItem(title: L("size_menu"), action: nil, keyEquivalent: "")
        szi.submenu = sizeMenu()
        m.addItem(szi)
        m.addItem(ClosureMenuItem(L("thin_border") + "  (B)", checked: Prefs.thinBorder) { [weak self] in self?.toggleThin() })
        m.addItem(ClosureMenuItem(L("top_on") + "  (A)", checked: Prefs.topmost) { [weak self] in self?.toggleTopmost() })
        return m
    }

    // MARK: volume

    private func applyVolumes() {
        let v = muted ? 0 : volume
        main.setVolume(soundOnPip ? 0 : v)
        pip?.setVolume(soundOnPip ? v : 0)
        pip?.view.layer?.borderColor = (soundOnPip ? NSColor.systemOrange : NSColor.white.withAlphaComponent(0.7)).cgColor
        pip?.view.layer?.borderWidth = soundOnPip ? 3 : 1
    }

    /** Badges TV / PIP de la liste à refaire (PIP ouvert, fermé, son déplacé, chaîne changée). */
    private func pipListChanged() {
        table.reloadData()
        selectCurrentRow()
    }

    private func updateMuteButton() {
        muteBtn?.title = muted ? "🔇" : "🔊"
    }

    @objc private func volumeChanged() {
        volume = volSlider.integerValue
        muted = false
        Prefs.volume = volume
        Prefs.muted = false
        updateMuteButton()
        applyVolumes()
    }

    func changeVolume(_ d: Int) {
        volume = max(0, min(200, volume + d))
        muted = false
        volSlider.integerValue = volume
        Prefs.volume = volume
        Prefs.muted = false
        updateMuteButton()
        applyVolumes()
        showHUD(L("volume_pct", volume))
    }

    @objc func toggleMute() {
        muted.toggle()
        Prefs.muted = muted
        updateMuteButton()
        applyVolumes()
        showHUD(muted ? L("muted") : L("unmuted"))
    }

    // MARK: OSD

    func showOSD(_ text: String, seconds: TimeInterval = 4) {
        osd.stringValue = " " + text.replacingOccurrences(of: "\n", with: " \n ") + " "
        osd.isHidden = false
        NSObject.cancelPreviousPerformRequests(withTarget: self, selector: #selector(hideOSD), object: nil)
        perform(#selector(hideOSD), with: nil, afterDelay: seconds)
    }

    @objc private func hideOSD() { osd.isHidden = true }

    private func updateRecBadge() {
        let n = Recorder.shared.active.count
        let here = current.map { Recorder.shared.isRecording($0.url) } ?? false
        recBadge.stringValue = here ? L("rec_indicator") : (n > 0 ? "● \(n)" : "")
        recBadge.isHidden = n == 0
        recBtn?.contentTintColor = here ? .systemRed : nil
    }

    // MARK: liste (NSTableView)

    func numberOfRows(in tableView: NSTableView) -> Int { channels.count }

    func tableView(_ tableView: NSTableView, viewFor tableColumn: NSTableColumn?, row: Int) -> NSView? {
        let id = NSUserInterfaceItemIdentifier("cell")
        let c = (tableView.makeView(withIdentifier: id, owner: nil) as? ChannelCell) ?? {
            let n = ChannelCell(frame: .zero)
            n.identifier = id
            return n
        }()
        let ch = channels[row]
        let rec = Recorder.shared.isRecording(ch.url) ? "● " : ""
        c.title.stringValue = rec + ch.label
        if Prefs.showGuide, let p = guide.at(ch) {
            c.sub.stringValue = "\(hm(p.start))  \(p.title)"
            c.progress.fraction = progFraction(start: p.start, end: p.end, now: nowEpoch())
            c.progress.isHidden = false
        } else {
            c.sub.stringValue = ""
            c.progress.isHidden = true
        }
        // PIP actif : « TV » (image principale) et « PIP » ; ♪ = celle qui a le son   (↔ badges de src/vlcmaster.c)
        var b = "", col = NSColor.clear
        if pip != nil, let pc = pipChannel, ch.url == pc.url {
            b = "PIP"; col = .systemOrange
        } else if pip != nil, ch.url == current?.url {
            b = L("badge_tv"); col = .systemBlue
        }
        if !b.isEmpty && (ch.url == pipChannel?.url) == soundOnPip { b = "♪ " + b }
        c.badge.stringValue = b.isEmpty ? "" : " \(b) "
        c.badge.layer?.backgroundColor = col.cgColor
        c.badge.isHidden = b.isEmpty
        return c
    }

    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        let r = table.clickedRow
        if r >= 0, r < channels.count {
            let ch = channels[r]
            menu.addItem(ClosureMenuItem(L("ctx_play")) { [weak self] in self?.play(ch) })
            menu.addItem(ClosureMenuItem(L("ctx_pip")) { [weak self] in self?.openPip(ch) })
            menu.addItem(ClosureMenuItem(L("ctx_rec")) { [weak self] in
                guard let self = self else { return }
                self.recordMenu(for: ch).popUp(positioning: nil, at: NSEvent.mouseLocation, in: nil)
            })
            menu.addItem(.separator())
            menu.addItem(ClosureMenuItem(L("ch_menu_rename")) { AppDelegate.shared.showChannels(select: ch.url, rename: true) })
            menu.addItem(ClosureMenuItem(L("ch_menu_hide")) { [weak self] in
                guard let self = self else { return }
                var v = self.allChannels
                if let i = v.firstIndex(where: { $0.url == ch.url }) { v[i].hidden = true }
                self.channelsEdited(v)
            })
        }
        // Liens YouTube / Dailymotion / Twitch : option proposée seulement si la playlist en a
        if allChannels.contains(where: { $0.isWebLink }) {
            if !menu.items.isEmpty { menu.addItem(.separator()) }
            menu.addItem(ClosureMenuItem(L("ctx_show_web"), checked: Prefs.showWeb) { [weak self] in
                self?.toggleShowWeb()
            })
        }
    }

    @objc func toggleList() {
        listBox.isHidden.toggle()
        if !fullScreen { Prefs.showList = !listBox.isHidden }
    }

    // MARK: enregistrement

    /** Menu des durées d'enregistrement d'une chaîne (ou arrêt si elle est déjà enregistrée). */
    func recordMenu(for ch: Channel) -> NSMenu {
        let m = NSMenu(title: L("rec_title", ch.name))
        if let r = Recorder.shared.active.first(where: { $0.url == ch.url }) {
            m.addItem(ClosureMenuItem(L("rec_stop_one", ch.name)) { Recorder.shared.stop(r) })
            return m
        }
        let now = nowEpoch()
        if let p = guide.at(ch) {
            let end = p.end + Prefs.recMargin * 60
            m.addItem(ClosureMenuItem(L("rec_until_end", p.title, hm(end))) { [weak self] in
                self?.startRecording(ch, title: p.title, endAt: end)
            })
        }
        for min in [30, 60, 120, 180] {
            m.addItem(ClosureMenuItem(L("rec_for", Naming.duration(min * 60))) { [weak self] in
                self?.startRecording(ch, title: self?.guide.at(ch)?.title, endAt: now + min * 60)
            })
        }
        m.addItem(ClosureMenuItem(L("rec_unlimited")) { [weak self] in
            self?.startRecording(ch, title: self?.guide.at(ch)?.title, endAt: 0)
        })
        return m
    }

    func startRecording(_ ch: Channel, title: String?, endAt: Int) {
        Recorder.shared.start(channel: ch, title: title, endAt: endAt)
        showOSD(endAt > 0 ? L("rec_started_until", ch.name, hm(endAt)) : L("rec_started", ch.name))
        table.reloadData()
        selectCurrentRow()
    }

    @objc func recordClicked() {
        guard let ch = current else { return }
        if let r = Recorder.shared.active.first(where: { $0.url == ch.url }) {
            if UI.alert(L("rec_stop_confirm"), r.chName, buttons: [L("rec_stop"), L("cancel")]) == 0 {
                Recorder.shared.stop(r)
            }
            return
        }
        recordMenu(for: ch).popUp(positioning: nil, at: NSPoint(x: 0, y: recBtn.bounds.height + 4), in: recBtn)
    }

    // MARK: langues

    var soundPlayer: TVPlayer { soundOnPip ? (pip ?? main) : main }

    @objc func showLangMenu() {
        let m = Tracks.menu(soundPlayer) { [weak self] name in self?.showOSD(name) }
        m.popUp(positioning: nil, at: NSPoint(x: 0, y: langBtn.bounds.height + 4), in: langBtn)
    }

    @objc func cycleAudio() {
        showOSD(Tracks.cycleAudio(soundPlayer) ?? L("trk_none"))
    }

    @objc func cycleSpu() {
        showOSD(Tracks.cycleSpu(soundPlayer) ?? L("trk_none"))
    }

    // MARK: PIP

    func openPip(_ ch: Channel) {
        if pip == nil {
            let p = TVPlayer()
            p.view.onClick = { [weak self] _ in self?.setSound(pip: true) }
            p.view.onDoubleClick = { [weak self] in self?.swapPip() }
            p.view.onRightClick = { [weak self] e in
                guard let self = self else { return }
                NSMenu.popUpContextMenu(self.pipMenu(), with: e, for: p.view)
            }
            p.onRetry = { [weak self] n in self?.showOSD(L("pip_title") + " — " + L("retrying", n)) }
            p.onFailed = { [weak self] in self?.showOSD(L("cannot_play", self?.pipChannel?.name ?? ""), seconds: 10) }
            p.onTracksChanged = { [weak self, weak p] in
                guard let self = self, let p = p, self.soundOnPip else { return }
                Tracks.applyPrefs(p)
            }
            p.view.wantsLayer = true
            p.view.layer?.borderColor = NSColor.white.withAlphaComponent(0.7).cgColor
            p.view.layer?.borderWidth = 1
            video.addSubview(p.view, positioned: .below, relativeTo: osd)
            pip = p
        }
        pipChannel = ch
        pip?.rebuildIfNeeded()
        pip?.play(ch.url)
        applyVolumes()
        layoutVideo()
        pipListChanged()
    }

    func closePip() {
        pip?.close()
        pip?.view.removeFromSuperview()
        pip = nil
        pipChannel = nil
        soundOnPip = false
        applyVolumes()
        pipListChanged()
    }

    func setSound(pip toPip: Bool) {
        guard toPip != soundOnPip, toPip == false || pip != nil else { return }
        soundOnPip = toPip
        applyVolumes()
        pipListChanged()
        showOSD(toPip ? L("pip_sound_pip") : L("pip_sound_main"))
    }

    /** Inverse les chaînes de l'image principale et de l'encart. */
    func swapPip() {
        guard let p = pip, let pc = pipChannel, let mc = current else { return }
        p.play(mc.url)
        pipChannel = mc
        current = pc
        playMain(pc.url)
        Prefs.lastChannel = pc.url
        soundOnPip = false
        applyVolumes()
        pipListChanged()
        updateTitle()
        updateRecBadge()
    }

    private func channelsMenu(_ pick: @escaping (Channel) -> Void) -> NSMenu {
        let m = NSMenu()
        for ch in channels {
            m.addItem(ClosureMenuItem(ch.label, checked: ch.url == pipChannel?.url) { pick(ch) })
        }
        return m
    }

    private func pipMenu() -> NSMenu {
        let m = NSMenu(title: L("pip_title"))
        if pip == nil {
            let h = NSMenuItem(title: L("pip_choose"), action: nil, keyEquivalent: "")
            h.isEnabled = false
            m.autoenablesItems = false
            m.addItem(h)
            for ch in channels {
                m.addItem(ClosureMenuItem("   " + ch.label) { [weak self] in self?.openPip(ch) })
            }
        } else {
            m.addItem(ClosureMenuItem(soundOnPip ? L("pip_sound_to_main") : L("pip_sound_to_pip")) { [weak self] in
                guard let self = self else { return }
                self.setSound(pip: !self.soundOnPip)
            })
            m.addItem(.separator())
            let change = NSMenuItem(title: L("pip_change"), action: nil, keyEquivalent: "")
            change.submenu = channelsMenu { [weak self] ch in self?.openPip(ch) }
            m.addItem(change)
            m.addItem(ClosureMenuItem(L("pip_swap")) { [weak self] in self?.swapPip() })
            m.addItem(ClosureMenuItem(L("pip_move")) { [weak self] in
                guard let self = self else { return }
                self.pipCorner = (self.pipCorner + 1) % 4
                Prefs.pipCorner = self.pipCorner
                self.layoutVideo()
            })
            let sz = NSMenuItem(title: L("pip_size_menu"), action: nil, keyEquivalent: "")
            let sm = NSMenu()
            for v in stride(from: 15, through: 50, by: 5) {
                sm.addItem(ClosureMenuItem("\(v) %", checked: Prefs.pipSize == v) { [weak self] in
                    Prefs.pipSize = v
                    self?.layoutVideo()
                })
            }
            sz.submenu = sm
            m.addItem(sz)
            m.addItem(ClosureMenuItem(L("pip_close")) { [weak self] in self?.closePip() })
        }
        m.addItem(.separator())
        m.addItem(ClosureMenuItem(floatPanel == nil ? L("pip_float") : L("pip_float_back")) { [weak self] in
            self?.toggleFloating()
        })
        return m
    }

    @objc func pipClicked() {
        pipMenu().popUp(positioning: nil, at: NSPoint(x: 0, y: pipBtn.bounds.height + 4), in: pipBtn)
    }

    /**
     * « PIP système » : VLCKit 3 ne gère pas le PIP de macOS (AVKit) ; l'image principale
     * passe dans une petite fenêtre flottante, au-dessus des autres applis et des espaces.
     */
    @objc func toggleFloating() {
        if let p = floatPanel {
            p.close()   // windowWillClose remet l'image en place
            return
        }
        let p = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 480, height: 270),
                        styleMask: [.titled, .closable, .resizable, .utilityWindow, .nonactivatingPanel],
                        backing: .buffered, defer: false)
        p.title = current?.label ?? "HomeRun Player"
        p.level = .floating
        p.isFloatingPanel = true
        p.hidesOnDeactivate = false
        p.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        p.isReleasedWhenClosed = false
        p.delegate = self
        p.contentAspectRatio = NSSize(width: 16, height: 9)
        if let scr = NSScreen.main?.visibleFrame {
            p.setFrameOrigin(NSPoint(x: scr.maxX - 500, y: scr.minY + 20))
        }
        main.view.removeFromSuperview()
        main.view.frame = p.contentView?.bounds ?? .zero
        main.view.autoresizingMask = [.width, .height]
        p.contentView?.addSubview(main.view)
        floatPanel = p
        p.orderFrontRegardless()
    }

    /** Fermer la fenêtre principale quitte l'appli (avec confirmation si enregistrements). */
    func windowShouldClose(_ sender: NSWindow) -> Bool {
        if sender === window {
            NSApp.terminate(nil)
            return false
        }
        return true
    }

    func windowWillClose(_ notification: Notification) {
        guard let p = notification.object as? NSPanel, p === floatPanel else { return }
        main.view.removeFromSuperview()
        main.view.autoresizingMask = []
        video.addSubview(main.view, positioned: .below, relativeTo: nil)
        floatPanel = nil
        layoutVideo()
    }

    // MARK: plein écran

    @objc func toggleFullScreen() {
        if !fullScreen, let w = window, !w.styleMask.contains(.titled) { setTitled(true) }   // bordure fine suspendue
        window?.toggleFullScreen(nil)
    }

    func windowWillEnterFullScreen(_ notification: Notification) {
        fullScreen = true
        listBox.isHidden = true
        bar.isHidden = true
    }

    func windowDidExitFullScreen(_ notification: Notification) {
        fullScreen = false
        listBox.isHidden = !Prefs.showList
        bar.isHidden = false
        applyThin()
    }

    // MARK: premier plan, bordure fine, tailles prédéfinies   (↔ SetTopmost, SetThin, ApplySizePreset)

    private func applyTopmost() {
        window?.level = Prefs.topmost ? .floating : .normal
        topBtn?.title = Prefs.topmost ? L("btn_top_on") : L("btn_top_off")
        topBtn?.state = Prefs.topmost ? .on : .off
    }

    @objc func toggleTopmost() {
        Prefs.topmost.toggle()
        applyTopmost()
        showOSD(Prefs.topmost ? L("top_on") : L("top_off"), seconds: 3)
    }

    /** Fenêtre sans barre de titre (liseré de 2 px) ou normale ; l'image garde sa taille. */
    private func setTitled(_ on: Bool) {
        guard let w = window, w.styleMask.contains(.titled) != on else { return }
        let cr = w.contentRect(forFrameRect: w.frame)
        w.styleMask = on ? [.titled, .closable, .miniaturizable, .resizable] : [.borderless, .miniaturizable, .resizable]
        w.setFrame(w.frameRect(forContentRect: cr), display: true)
        w.contentView?.wantsLayer = true
        w.contentView?.layer?.borderWidth = on ? 0 : 2
        w.contentView?.layer?.borderColor = NSColor.gray.cgColor
        w.hasShadow = true
        if w.isVisible { w.makeKeyAndOrderFront(nil) }
    }

    private func applyThin() {
        if !fullScreen { setTitled(!Prefs.thinBorder) }
    }

    @objc func toggleThin() {
        Prefs.thinBorder.toggle()
        if fullScreen { return }   // appliquée en sortant du plein écran
        applyThin()
        if Prefs.thinBorder { showOSD(L("thin_on"), seconds: 4) }
    }

    private func updateSizeButton() {
        let ps = SizePresets.parse(Prefs.sizes)
        let i = Prefs.sizeIndex
        sizeBtn?.title = i >= 0 && i < ps.count ? "▣ " + ps[i].label : L("btn_size")
    }

    /** Taille suivante (clic, touche Z) ; ⌥-clic : la liste. */
    @objc func sizeClicked() {
        if let e = NSApp.currentEvent, e.modifierFlags.contains(.option) || e.type == .rightMouseUp {
            sizeMenu().popUp(positioning: nil, at: NSPoint(x: 0, y: sizeBtn.bounds.height + 4), in: sizeBtn)
        } else {
            nextSize()
        }
    }

    @objc func nextSize() {
        let n = SizePresets.parse(Prefs.sizes).count
        applySize(n == 0 ? 0 : (Prefs.sizeIndex + 1) % n)
    }

    func sizeMenu() -> NSMenu {
        let m = NSMenu()
        let ps = SizePresets.parse(Prefs.sizes)
        for (i, p) in ps.enumerated() {
            m.addItem(ClosureMenuItem("\(p.label)   \(p.width)×\(p.height)", checked: Prefs.sizeIndex == i) { [weak self] in
                self?.applySize(i)
            })
        }
        if ps.isEmpty { m.addItem(ClosureMenuItem(L("size_none")) { [weak self] in self?.openSettings() }) }
        return m
    }

    /** L'image (zone vidéo) prend exactement la taille choisie, en pixels de l'écran, dans la limite de l'écran. */
    func applySize(_ idx: Int) {
        let ps = SizePresets.parse(Prefs.sizes)
        guard !ps.isEmpty, let w = window else { showOSD(L("size_none"), seconds: 4); return }
        let i = idx >= 0 && idx < ps.count ? idx : 0
        if fullScreen {
            toggleFullScreen()
            DispatchQueue.main.asyncAfter(deadline: .now() + 1.2) { [weak self] in self?.applySize(i) }
            return
        }
        if w.isZoomed { w.zoom(nil) }
        let p = ps[i]
        let scale = w.backingScaleFactor
        let want = NSSize(width: CGFloat(p.width) / scale, height: CGFloat(p.height) / scale)
        let cr = w.contentRect(forFrameRect: w.frame)
        let vs = video.bounds.size
        var f = w.frameRect(forContentRect: NSRect(x: 0, y: 0, width: cr.width + want.width - vs.width,
                                                    height: cr.height + want.height - vs.height))
        var clipped = false
        if let sc = (w.screen ?? NSScreen.main)?.visibleFrame {
            if f.width > sc.width { f.size.width = sc.width; clipped = true }
            if f.height > sc.height { f.size.height = sc.height; clipped = true }
            f.origin = NSPoint(x: w.frame.midX - f.width / 2, y: w.frame.midY - f.height / 2)
            f.origin.x = min(max(f.minX, sc.minX), sc.maxX - f.width)
            f.origin.y = min(max(f.minY, sc.minY), sc.maxY - f.height)
        }
        w.setFrame(f, display: true, animate: false)
        Prefs.sizeIndex = i
        updateSizeButton()
        showOSD(clipped ? L("size_clipped", p.width, p.height) : L("size_osd", p.width, p.height), seconds: 3)
    }

    private func mouseMoved() {
        guard fullScreen else { return }
        bar.isHidden = false
        NSObject.cancelPreviousPerformRequests(withTarget: self, selector: #selector(autoHideBar), object: nil)
        perform(#selector(autoHideBar), with: nil, afterDelay: 3)
    }

    @objc private func autoHideBar() {
        if fullScreen { bar.isHidden = true }
    }

    // MARK: bandeau de mise à jour

    func checkUpdates(manual: Bool = false) {
        Task {
            do {
                let i = try await Updater.check(current: Prefs.appVersion)
                if i.newer, let dmg = i.dmgURL, manual || i.version != Prefs.skippedVersion {
                    self.bannerURL = dmg
                    self.bannerVersion = i.version
                    self.bannerPage = i.page
                    self.bannerText.stringValue = L("update_banner_mac", i.version)
                    self.banner.isHidden = false
                } else if manual {
                    UI.alert(L("update_none", Prefs.appVersion, i.version))
                }
            } catch {
                if manual { UI.alert(L("update_failed", Net.describe(error))) }
            }
        }
    }

    @objc private func bannerDownload() {
        if let u = URL(string: bannerURL) { NSWorkspace.shared.open(u) }
        banner.isHidden = true
    }

    @objc private func bannerNotes() {
        if let u = URL(string: bannerPage.isEmpty ? Updater.page : bannerPage) { NSWorkspace.shared.open(u) }
    }

    @objc private func bannerIgnore() {
        Prefs.skippedVersion = bannerVersion
        banner.isHidden = true
    }

    // MARK: fenêtres

    @objc func openGuide() { AppDelegate.shared.showGuide() }
    @objc func openRecordings() { AppDelegate.shared.showRecordings() }
    @objc func openSettings() { AppDelegate.shared.showSettings() }

    /** Après Paramètres : recrée les lecteurs si besoin, recharge la playlist si l'adresse a changé. */
    func settingsChanged(playlistChanged: Bool) {
        main.rebuildIfNeeded()
        ac4SettingsChanged()
        pip?.rebuildIfNeeded()
        main.applyAspect()
        pip?.applyAspect()
        main.applyAudioDelay()
        pip?.applyAudioDelay()
        applyTopmost()
        updateSizeButton()
        pipCorner = Prefs.pipCorner
        layoutVideo()
        table.reloadData()
        selectCurrentRow()
        fillPlaylistPopup()
        if playlistChanged {
            playlistReset()
            loadPlaylist()
        } else if Prefs.showGuide && guide.channels.isEmpty {
            loadGuide(force: true)
        }
    }

    // MARK: clavier

    /** Touches simples (sans ⌘) ; renvoie true si la touche est traitée. */
    private func handleKey(_ e: NSEvent) -> Bool {
        let mods = e.modifierFlags.intersection([.command, .control, .option])
        if !mods.isEmpty { return false }
        switch e.keyCode {
        case 126, 116: zap(-1); return true          // ↑, Page préc.
        case 125, 121: zap(1); return true           // ↓, Page suiv.
        case 123: changeVolume(-5); return true      // ←
        case 124: changeVolume(5); return true       // →
        case 53:                                     // Échap
            if fullScreen { toggleFullScreen(); return true }
            return false
        case 36, 76:                                 // Entrée
            if !digits.isEmpty { digitsTimeout(); return true }
            return false
        default: break
        }
        guard let c = e.charactersIgnoringModifiers?.lowercased(), c.count == 1 else { return false }
        if let ch = c.first, ch.isNumber {
            digits += c
            NSObject.cancelPreviousPerformRequests(withTarget: self, selector: #selector(digitsTimeout), object: nil)
            perform(#selector(digitsTimeout), with: nil, afterDelay: 1.5)
            showOSD(digits + "_", seconds: 2)
            return true
        }
        switch c {
        case "+", "=": changeVolume(5)
        case "-": changeVolume(-5)
        case "m": toggleMute()
        case " ": togglePause()
        case "d": backToLive()
        case "i": showInfo()
        case "f": toggleFullScreen()
        case "a": toggleTopmost()
        case "b": toggleThin()
        case "z": nextSize()
        case "c": toggleList()
        case "g": openGuide()
        case "l": showLangMenu()
        case "v": cycleAudio()
        case "u": cycleSpu()
        case "r": recordClicked()
        case "e": openRecordings()
        case "p": pipClicked()
        case "t": AppDelegate.shared.showTuner()
        case "s": openSettings()
        default: return false
        }
        return true
    }
}
