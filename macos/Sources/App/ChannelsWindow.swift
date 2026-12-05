import AppKit

/** Liste des chaînes : F2 = renommer, ⌥↑ / ⌥↓ = déplacer. */
final class ChannelsTable: NSTableView {
    var onRename: (() -> Void)?
    var onMove: ((Int) -> Void)?

    override func keyDown(with e: NSEvent) {
        if e.keyCode == 120 { onRename?(); return }                                    // F2
        if e.modifierFlags.contains(.option) && (e.keyCode == 126 || e.keyCode == 125) {
            onMove?(e.keyCode == 126 ? -1 : 1)
            return
        }
        super.keyDown(with: e)
    }
}

/**
 * Chaînes à son goût (↔ onglet « Chaînes » des Paramètres de Windows, Paramètres › Chaînes de Linux) :
 * toutes les chaînes de la playlist avec une case (décochée = masquée de la liste), ▲ ▼ (⌥↑ / ⌥↓),
 * Renommer (F2, ou double-clic sur le nom), Nom d'origine, Tout afficher.  Appliqué tout de suite.
 */
final class ChannelsWindowController: NSWindowController, NSTableViewDataSource, NSTableViewDelegate,
                                      NSTextFieldDelegate {
    private let table = ChannelsTable()
    private let count = UI.label("", size: 13, bold: true)
    private var mw: MainWindowController { AppDelegate.shared.mainWC }
    private var chs: [Channel] { mw.allChannels }

    init() {
        let w = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 520, height: 560),
                         styleMask: [.titled, .closable, .resizable], backing: .buffered, defer: false)
        w.title = L("ch_title")
        w.isReleasedWhenClosed = false
        w.minSize = NSSize(width: 420, height: 300)
        super.init(window: w)
        build()
        w.center()
    }

    required init?(coder: NSCoder) { fatalError() }

    private func build() {
        guard let cv = window?.contentView else { return }
        let show = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("show"))
        show.width = 28
        show.title = ""
        let name = NSTableColumn(identifier: NSUserInterfaceItemIdentifier("name"))
        name.title = L("channels")
        name.width = 440
        table.addTableColumn(show)
        table.addTableColumn(name)
        table.headerView = nil
        table.rowHeight = 22
        table.dataSource = self
        table.delegate = self
        table.target = self
        table.doubleAction = #selector(watch)
        table.onRename = { [weak self] in self?.rename() }
        table.onMove = { [weak self] d in self?.move(d) }
        let scroll = NSScrollView()
        scroll.documentView = table
        scroll.hasVerticalScroller = true
        let help = UI.label(L("ch_help_mac"), size: 11)
        help.textColor = .secondaryLabelColor
        help.maximumNumberOfLines = 0
        help.preferredMaxLayoutWidth = 480
        let buttons = NSStackView(views: [
            UI.button(L("ch_up"), self, #selector(up)),
            UI.button(L("ch_down"), self, #selector(down)),
            UI.button(L("ch_rename_mac"), self, #selector(renameClicked)),
            UI.button(L("ch_orig"), self, #selector(original)),
            UI.button(L("ch_showall"), self, #selector(showAll)),
        ])
        buttons.spacing = 6
        let st = NSStackView(views: [count, scroll, buttons, help])
        st.orientation = .vertical
        st.alignment = .leading
        st.spacing = 8
        st.edgeInsets = NSEdgeInsets(top: 12, left: 14, bottom: 12, right: 14)
        st.translatesAutoresizingMaskIntoConstraints = false
        cv.addSubview(st)
        scroll.translatesAutoresizingMaskIntoConstraints = false
        NSLayoutConstraint.activate([
            st.leadingAnchor.constraint(equalTo: cv.leadingAnchor),
            st.trailingAnchor.constraint(equalTo: cv.trailingAnchor),
            st.topAnchor.constraint(equalTo: cv.topAnchor),
            st.bottomAnchor.constraint(equalTo: cv.bottomAnchor),
            scroll.widthAnchor.constraint(equalTo: st.widthAnchor, constant: -28),
        ])
        scroll.setContentHuggingPriority(.defaultLow, for: .vertical)
    }

    /** Ouvre la fenêtre, éventuellement sur une chaîne (url), en renommage si rename. */
    func show(select url: String? = nil, rename: Bool = false) {
        reload()
        showWindow(nil)
        window?.makeKeyAndOrderFront(nil)
        if let u = url, let i = chs.firstIndex(where: { $0.url == u }) {
            table.selectRowIndexes(IndexSet(integer: i), byExtendingSelection: false)
            table.scrollRowToVisible(i)
            if rename { self.rename() }
        }
    }

    /** Playlist rechargée ou modifiée ailleurs (clic droit sur la liste). */
    func reload() {
        guard isWindowLoaded else { return }
        let sel = table.selectedRow
        table.reloadData()
        if sel >= 0 && sel < chs.count { table.selectRowIndexes(IndexSet(integer: sel), byExtendingSelection: false) }
        count.stringValue = L("ch_count", chs.count, chs.filter { !$0.hidden }.count)
    }

    private func commit(_ v: [Channel], select: Int? = nil) {
        mw.channelsEdited(v)
        reload()
        if let s = select, s >= 0, s < v.count {
            table.selectRowIndexes(IndexSet(integer: s), byExtendingSelection: false)
            table.scrollRowToVisible(s)
        }
    }

    // MARK: table

    func numberOfRows(in tableView: NSTableView) -> Int { chs.count }

    func tableView(_ tableView: NSTableView, viewFor tableColumn: NSTableColumn?, row: Int) -> NSView? {
        let c = chs[row]
        if tableColumn?.identifier.rawValue == "show" {
            let b = NSButton(checkboxWithTitle: "", target: self, action: #selector(toggled(_:)))
            b.state = c.hidden ? .off : .on
            b.tag = row
            return b
        }
        let t = NSTextField(string: c.num.isEmpty ? c.name : "\(c.num)  \(c.name)")
        t.isBordered = false
        t.drawsBackground = false
        t.isEditable = false
        t.lineBreakMode = .byTruncatingTail
        t.textColor = c.hidden ? .secondaryLabelColor : .labelColor
        if c.name != c.orig { t.toolTip = L("ch_orig") + " : " + c.orig }
        return t
    }

    @objc private func toggled(_ b: NSButton) {
        var v = chs
        guard b.tag < v.count else { return }
        v[b.tag].hidden = b.state == .off
        commit(v, select: b.tag)
    }

    // MARK: actions

    @objc private func up() { move(-1) }
    @objc private func down() { move(1) }

    private func move(_ d: Int) {
        let i = table.selectedRow, j = i + d
        guard i >= 0, j >= 0, j < chs.count else { return }
        var v = chs
        v.swapAt(i, j)
        commit(v, select: j)
    }

    @objc private func renameClicked() { rename() }

    /** Renommer la chaîne choisie (vide = nom d'origine). */
    private func rename() {
        let i = table.selectedRow
        guard i >= 0, i < chs.count else { return }
        let a = NSAlert()
        a.messageText = L("ch_menu_rename")
        a.informativeText = L("ch_orig") + " : " + chs[i].orig
        let f = NSTextField(string: chs[i].name)
        f.frame = NSRect(x: 0, y: 0, width: 300, height: 24)
        a.accessoryView = f
        a.addButton(withTitle: "OK")
        a.addButton(withTitle: L("cancel"))
        a.window.initialFirstResponder = f
        guard let w = window else { return }
        a.beginSheetModal(for: w) { [weak self] r in
            guard let self = self, r == .alertFirstButtonReturn, i < self.chs.count else { return }
            var v = self.chs
            ChannelPrefs.rename(&v[i], f.stringValue)
            self.commit(v, select: i)
        }
    }

    @objc private func original() {
        let i = table.selectedRow
        guard i >= 0, i < chs.count else { return }
        var v = chs
        ChannelPrefs.rename(&v[i], "")
        commit(v, select: i)
    }

    @objc private func showAll() {
        var v = chs
        for k in v.indices { v[k].hidden = false }
        commit(v, select: table.selectedRow)
    }

    @objc private func watch() {
        let i = table.clickedRow
        guard i >= 0, i < chs.count else { return }
        mw.play(chs[i])
    }
}
