import AppKit
import Darwin
import Foundation
import ImageIO
import UniformTypeIdentifiers
import WebKit

private let gameTitles = ["mm6", "mm7", "mm8"]
private let artworkTitles = ["mm6", "mm7", "mm8"]
private let portraitMoods = ["normal", "talk", "smile", "sad", "hurt", "pain", "afraid", "cast",
                             "sleep", "unconscious", "weak", "cursed", "drunk", "insane", "sick",
                             "paralyzed", "stone", "zombie", "dead", "eradicated"]
final class AtlasApp: NSObject, NSApplicationDelegate, NSWindowDelegate, WKScriptMessageHandler, WKNavigationDelegate {
    private var window: NSWindow!
    private var webView: WKWebView!
    private var game: Process?
    private var gameBuild: GameBuild?
    private var recordingSession: URL?
    private var recordingStartedAt: Date?
    private var recordingMonitor: Timer?
    private var recordingFinalizing = false
    private var saveRepairRunning = false
    private var storageWarningShown = false
    private var recorderExitWarningShown = false
    private let preferences = UserDefaults.standard
    private var portraitPreviewCache: [URL: (Date, String)] = [:]

    private var supportPath: URL {
        FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/Enroth Continuum", isDirectory: true)
    }

    private func resolvedUserPath() -> URL? {
        MM7ProfilePath.resolve(environment: ProcessInfo.processInfo.environment, supportPath: supportPath)
    }

    private func setCreationBudget(_ action: String) {
        let parts = action.split(separator: ":")
        guard parts.count == 3, let build = GameBuild(rawValue: String(parts[1])), build != .upstream else { return }
        let choice = parts[2]
        switch choice {
        case "off":
            build.saveCreationPointPool(nil, in: preferences)
        case "on":
            build.saveCreationPointPool(build.defaultCreationPointPool, in: preferences)
        default:
            guard let points = Int(choice), build.savedCreationPointPool(in: preferences) != nil,
                  build.saveCreationPointPool(points, in: preferences) else { return }
        }
        sendState(message: "Character creation budget saved for the next \(build.helperName) launch.")
    }

    private func creationBudgetState() -> [String: [String: Any]] {
        Dictionary(uniqueKeysWithValues: [GameBuild.mm6, .fork, .mm8].map { build in
            let points = build.savedCreationPointPool(in: preferences)
            return (build.rawValue, ["enabled": points != nil, "pool": points ?? build.defaultCreationPointPool,
                                     "partySize": build.creationPartySize, "minimumPool": build.creationPointPoolRange.lowerBound,
                                     "maximumPool": build.creationPointPoolRange.upperBound])
        })
    }

    private var mm8ModRoot: URL {
        supportPath.appendingPathComponent("Mods/MM8", isDirectory: true)
    }

    private var modRoot: URL {
        supportPath.appendingPathComponent("Mods/MM7", isDirectory: true)
    }

    /**
     * Atlas profiles are isolated from the MM6 integration profile. Seed its config only when missing, so a
     * player-owned Atlas profile is never overwritten.
     */
    private func seedMM6Profile(_ profilePath: URL) throws {
        let fileManager = FileManager.default
        let source = supportPath.appendingPathComponent("Profiles/MM6", isDirectory: true)
        let sourceConfig = source.appendingPathComponent("openenroth.ini")
        let targetConfig = profilePath.appendingPathComponent("openenroth.ini")
        if fileManager.fileExists(atPath: sourceConfig.path), !fileManager.fileExists(atPath: targetConfig.path) {
            try fileManager.copyItem(at: sourceConfig, to: targetConfig)
        }
        try setMM6AtlasWindowDefaults(targetConfig)
    }

    /**
     * Starts the Atlas MM6 profile in a 640x480 window and keeps that window resizable. macOS greys out the
     * fullscreen button of a fixed-size window and reserves F11 for Show Desktop, so a resizable window is the
     * player's way into fullscreen. Each step applies once, afterwards the Atlas player owns the setting.
     *
     * @param configPath                The Atlas MM6 profile's `openenroth.ini`.
     */
    private func setMM6AtlasWindowDefaults(_ configPath: URL) throws {
        let versionKey = "mm6.profile.windowDefaults.version"
        let version = 3
        let previous = preferences.integer(forKey: versionKey)
        guard previous < version,
              FileManager.default.fileExists(atPath: configPath.path) else { return }
        var defaults = [("resizable", "true")]
        if previous < 2 { defaults.append(("mode", "windowed")) }
        let contents = try String(contentsOf: configPath, encoding: .utf8)
        var inWindowSection = false
        var replaced = false
        let updated = contents.split(separator: "\n", omittingEmptySubsequences: false).map { line -> String in
            let trimmed = line.trimmingCharacters(in: .whitespaces)
            if trimmed.hasPrefix("[") && trimmed.hasSuffix("]") {
                inWindowSection = trimmed == "[window]"
            }
            if inWindowSection {
                for (key, value) in defaults {
                    if trimmed.hasPrefix(key) && trimmed.dropFirst(key.count).trimmingCharacters(in: .whitespaces).hasPrefix("=") {
                        replaced = true
                        return "\(key) = \(value)"
                    }
                }
            }
            return String(line)
        }.joined(separator: "\n")
        if replaced {
            try updated.write(to: configPath, atomically: true, encoding: .utf8)
        }
        preferences.set(version, forKey: versionKey)
    }

    private var recordingBasePath: URL {
        if let chosen = preferences.string(forKey: "recording.path") {
            return URL(fileURLWithPath: chosen, isDirectory: true)
        }
        return supportPath.appendingPathComponent("Recordings", isDirectory: true)
    }

    private func recordingBasePath(for build: GameBuild) -> URL {
        DiagnosticRecording.baseDirectory(for: build, support: supportPath, preferences: preferences.dictionaryRepresentation())
    }

    private var recordDiagnostics: Bool { DiagnosticRecording.isEnabled(preferences.dictionaryRepresentation()) }
    private var recordingEnabled: Bool { recordDiagnostics }

    private func setRecording(_ enabled: Bool) {
        preferences.set(enabled, forKey: "recording.diagnostics.enabled")
        sendState(message: enabled ? "Rolling diagnostics will record the next MM6, MM7 or MM8 launch. Video is off."
                                  : "Gameplay recording is off for the next launch.")
    }

    private var recordingScript: URL? {
        Bundle.main.url(forResource: "engine_diagnostic_recording", withExtension: "py", subdirectory: "Atlas")
    }

    private func dataPath(for title: String) -> URL? {
        if let saved = preferences.string(forKey: "data.\(title)") {
            return URL(fileURLWithPath: saved, isDirectory: true)
        }
        if title == "mm7" {
            return supportPath.appendingPathComponent("Game Data/MM7", isDirectory: true)
        }
        if title == "mm6" {
            return FileManager.default.homeDirectoryForCurrentUser
                .appendingPathComponent("Library/Application Support/Enroth Continuum/Game Data/MM6/app", isDirectory: true)
        }
        if title == "mm8" {
            return FileManager.default.homeDirectoryForCurrentUser
                .appendingPathComponent("Library/Application Support/Enroth Continuum/Game Data/MM8", isDirectory: true)
        }
        return nil
    }

    private func dataReady(_ title: String, at selectedPath: URL? = nil) -> Bool {
        guard let url = selectedPath ?? dataPath(for: title) else { return false }
        let expected: [String]
        switch title {
        case "mm6": expected = ["anims/anims1.vid", "data/games.lod", "data/icons.lod", "sounds/audio.snd"]
        case "mm7": expected = ["anims/magic7.vid", "anims/might7.vid", "data/bitmaps.lod",
                                "data/events.lod", "data/games.lod", "data/icons.lod",
                                "data/sprites.lod", "sounds/audio.snd"]
        case "mm8": expected = ["anims/magicdod.vid", "anims/mightdod.vid", "data/games.lod", "data/icons.lod",
                                 "data/bitmaps.lod", "data/sprites.lod", "data/englisht.lod", "data/englishd.lod", "mm8-rel.exe"]
        default: return false
        }
        return expected.allSatisfy { component in
            var current = url
            let parts = component.split(separator: "/").map(String.init)
            for part in parts {
                guard let entries = try? FileManager.default.contentsOfDirectory(atPath: current.path),
                      let matched = entries.first(where: { $0.lowercased() == part }) else { return false }
                current.appendPathComponent(matched)
            }
            var isDirectory: ObjCBool = false
            return FileManager.default.fileExists(atPath: current.path, isDirectory: &isDirectory) && !isDirectory.boolValue
        }
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        installNativeMenus()
        for title in gameTitles where preferences.object(forKey: "recording.\(title).video") as? Bool != false {
            preferences.set(false, forKey: "recording.\(title).video")
        }
        let configuration = WKWebViewConfiguration()
        configuration.websiteDataStore = .nonPersistent()
        configuration.userContentController.add(self, name: "atlas")

        webView = WKWebView(frame: .zero, configuration: configuration)
        webView.navigationDelegate = self
        webView.setValue(false, forKey: "drawsBackground")

        window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 1180, height: 760),
                          styleMask: [.titled, .closable, .miniaturizable, .resizable],
                          backing: .buffered, defer: false)
        window.title = "Enroth Continuum · The Atlas"
        window.delegate = self
        window.isReleasedWhenClosed = false
        window.collectionBehavior.insert(.fullScreenPrimary)
        window.minSize = NSSize(width: 900, height: 620)
        window.contentView = webView
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)

        guard let page = Bundle.main.url(forResource: "index", withExtension: "html", subdirectory: "Atlas") else {
            showError("The Atlas interface is missing from this app.")
            return
        }
        webView.loadFileURL(page, allowingReadAccessTo: page.deletingLastPathComponent())
        DispatchQueue.main.async { [weak self] in self?.presentQuarantinedSaves() }
    }

    private var lifecyclePolicy: AtlasLifecyclePolicy {
        AtlasLifecyclePolicy(hasGameProcess: game != nil || saveRepairRunning, recordingFinalizing: recordingFinalizing,
                             recorderIsRunning: false)
    }

    @discardableResult private func activateRunningGame() -> Bool {
        guard let game, game.isRunning else { return false }
        var pid = game.processIdentifier
        if let session = recordingSession {
            let path = session.appendingPathComponent("process.json")
            guard let data = try? Data(contentsOf: path),
                  let value = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                  let child = value["realgame_pid"] as? Int32 else { return false }
            pid = child
        }
        guard let application = NSRunningApplication(processIdentifier: pid), let build = gameBuild,
              application.bundleURL?.resolvingSymlinksInPath() == build.helperExecutable(in: Bundle.main.bundleURL)
                .deletingLastPathComponent().deletingLastPathComponent().deletingLastPathComponent().resolvingSymlinksInPath() else { return false }
        return application.activate()
    }

    private func activateLaunchedGame(_ launched: Process, attempts: Int) {
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.8) { [weak self] in
            guard let self, self.game === launched, launched.isRunning else { return }
            if !self.activateRunningGame(), attempts > 1 {
                self.activateLaunchedGame(launched, attempts: attempts - 1)
            }
        }
    }

    private func showAtlas() {
        window.deminiaturize(nil)
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        if saveRepairRunning {
            showAtlas()
            sendState(message: "Wait for the save repair request to finish before quitting The Atlas.")
            return .terminateCancel
        }
        guard lifecyclePolicy.canQuit else {
            if game != nil {
                sendState(message: "Quit the running game first, then quit The Atlas after returning.")
                activateRunningGame()
            } else {
                showAtlas()
                sendState(message: "The recording is still finishing. Quit will be available when it finishes.")
            }
            return .terminateCancel
        }
        return .terminateNow
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        lifecyclePolicy.canQuit
    }

    func windowShouldClose(_ sender: NSWindow) -> Bool {
        if saveRepairRunning {
            sendState(message: "The save repair request is still running. You can close The Atlas when it finishes.")
            return false
        }
        guard lifecyclePolicy.canQuit else {
            if game != nil {
                sender.orderOut(nil)
                activateRunningGame()
            } else {
                sendState(message: "The recording is still finishing. You can close The Atlas when it finishes.")
            }
            return false
        }
        return true
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        if game != nil {
            activateRunningGame()
        } else {
            showAtlas()
        }
        return false
    }

    private func installNativeMenus() {
        let mainMenu = NSMenu()
        func submenu(_ title: String) -> NSMenu {
            let item = NSMenuItem(title: title, action: nil, keyEquivalent: "")
            let menu = NSMenu(title: title)
            item.submenu = menu
            mainMenu.addItem(item)
            return menu
        }
        func item(_ title: String, _ action: Selector, _ key: String = "",
                  modifiers: NSEvent.ModifierFlags = .command) -> NSMenuItem {
            let item = NSMenuItem(title: title, action: action, keyEquivalent: key)
            item.keyEquivalentModifierMask = modifiers
            return item
        }

        let appMenu = submenu("Enroth Continuum")
        appMenu.addItem(item("About Enroth Continuum", #selector(NSApplication.orderFrontStandardAboutPanel(_:))))
        appMenu.addItem(.separator())
        let services = NSMenu(title: "Services")
        let servicesItem = NSMenuItem(title: "Services", action: nil, keyEquivalent: "")
        servicesItem.submenu = services
        appMenu.addItem(servicesItem)
        NSApp.servicesMenu = services
        appMenu.addItem(.separator())
        appMenu.addItem(item("Hide Enroth Continuum", #selector(NSApplication.hide(_:)), "h"))
        appMenu.addItem(item("Hide Others", #selector(NSApplication.hideOtherApplications(_:)), "h",
                             modifiers: [.command, .option]))
        appMenu.addItem(item("Show All", #selector(NSApplication.unhideAllApplications(_:))))
        appMenu.addItem(.separator())
        appMenu.addItem(item("Quit Enroth Continuum", #selector(NSApplication.terminate(_:)), "q"))

        let fileMenu = submenu("File")
        fileMenu.addItem(item("Close Window", #selector(NSWindow.performClose(_:)), "w"))
        let repairItem = item("Review Retained Saves…", #selector(reviewRetainedSaves(_:)))
        repairItem.target = self
        fileMenu.addItem(repairItem)

        let editMenu = submenu("Edit")
        // WebKit supplies these standard responder-chain actions dynamically.
        editMenu.addItem(item("Undo", NSSelectorFromString("undo:"), "z"))
        editMenu.addItem(item("Redo", NSSelectorFromString("redo:"), "z", modifiers: [.command, .shift]))
        editMenu.addItem(.separator())
        editMenu.addItem(item("Cut", #selector(NSText.cut(_:)), "x"))
        editMenu.addItem(item("Copy", #selector(NSText.copy(_:)), "c"))
        editMenu.addItem(item("Paste", #selector(NSText.paste(_:)), "v"))
        editMenu.addItem(item("Select All", #selector(NSText.selectAll(_:)), "a"))

        let windowMenu = submenu("Window")
        windowMenu.addItem(item("Minimize", #selector(NSWindow.performMiniaturize(_:)), "m"))
        windowMenu.addItem(item("Zoom", #selector(NSWindow.performZoom(_:))))
        windowMenu.addItem(item("Toggle Full Screen", #selector(NSWindow.toggleFullScreen(_:)), "f",
                               modifiers: [.command, .control]))
        windowMenu.addItem(.separator())
        windowMenu.addItem(item("Bring All to Front", #selector(NSApplication.arrangeInFront(_:))))
        NSApp.windowsMenu = windowMenu
        NSApp.mainMenu = mainMenu
    }

    func webView(_ webView: WKWebView, didFinish navigation: WKNavigation!) { sendState() }

    func webView(_ webView: WKWebView, decidePolicyFor navigationAction: WKNavigationAction,
                 decisionHandler: @escaping (WKNavigationActionPolicy) -> Void) {
        if navigationAction.request.url?.isFileURL == true { decisionHandler(.allow) }
        else { decisionHandler(.cancel) }
    }

    func userContentController(_ userContentController: WKUserContentController,
                               didReceive message: WKScriptMessage) {
        guard let action = message.body as? String else { return }
        if action == "refresh" { sendState() }
        else if action.hasPrefix("creation-budget:") { setCreationBudget(action) }
        else if action == "play-mm6" { play(.mm6) }
        else if action == "play-mm7" { play(.fork) }
        else if action == "play-mm8" { play(.mm8) }
        else if action == "play-openenroth" { play(.upstream) }
        else if action == "record-video-on" || action == "record-video-off" {
            guard game == nil, !recordingFinalizing else { return }
            sendState(message: "Video recording is disabled. Use rolling diagnostics for MM6, MM7 and MM8.")
        }
        else if action == "record-diagnostics-on" || action == "record-diagnostics-off" {
            guard game == nil, !recordingFinalizing else { return }
            setRecording(action.hasSuffix("-on"))
        }
        else if action == "choose-record-folder" { chooseRecordingFolder() }
        else if action == "open-record-folder" {
            if FileManager.default.fileExists(atPath: recordingBasePath.path) {
                NSWorkspace.shared.open(recordingBasePath)
            } else {
                sendState(message: "The recording folder is unavailable. Reconnect the external drive or choose another folder.")
            }
        }
        else if action == "open-saves" { openSaves() }
        else if action == "open-mm7-mods" { openMM7Mods() }
        else if action == "backup-saves" { backupSaves() }
        else if action == "mods-on" { preferences.set(true, forKey: "mods.mm7.enabled"); sendState(message: "MM7 private mods will apply at the next launch.") }
        else if action == "mods-off" { preferences.set(false, forKey: "mods.mm7.enabled"); sendState(message: "Vanilla MM7 will run at the next launch.") }
        else if let title = artworkTitles.first(where: { action == "choose-\($0)-generated-art" }) { chooseGeneratedArtwork(for: title) }
        else if let title = artworkTitles.first(where: { action == "\($0)-generated-art-on" || action == "\($0)-generated-art-off" }) {
            guard game == nil, !recordingFinalizing else { return }
            let enabled = action.hasSuffix("-on")
            if enabled, (try? generatedArtworkPack(for: title)) == nil {
                sendState(message: "Choose a verified \(title.uppercased()) artwork pack first.")
                return
            }
            preferences.set(enabled, forKey: "mods.\(title).generatedArtwork.enabled")
            sendState(message: "\(enabled ? "Upscaled" : "Original") artwork will apply on the next \(title.uppercased()) launch. The improved renderer stays active.")
        }
        else if action == "mm6-horseshoe-on" || action == "mm6-horseshoe-off" ||
                    action == "mm7-horseshoe-on" || action == "mm7-horseshoe-off" {
            let title = action.hasPrefix("mm6-") ? "mm6" : "mm7"
            preferences.set(action.hasSuffix("-on"), forKey: "mods.\(title).horseshoeSkillPoints")
            sendState(message: "Horseshoe skill-point choice saved for the next \(title.uppercased()) launch.")
        }
        else if action == "vendor-refresh-on" { preferences.set(true, forKey: "mods.vendorRefreshOnEntry"); preferences.set(true, forKey: "mods.mm6.vendorRefreshOnEntry"); sendState(message: "Fresh vendor stock is saved for MM6 and MM7. MM6 applies on its next launch, MM7 on the next private-mods launch.") }
        else if action == "vendor-refresh-off" { preferences.set(false, forKey: "mods.vendorRefreshOnEntry"); preferences.set(false, forKey: "mods.mm6.vendorRefreshOnEntry"); sendState(message: "Vendor stock will use its normal refresh schedule on the next launch.") }
        else if action == "all-artifacts-storage-on" { preferences.set(true, forKey: "mods.mm7.allArtifactsStorage"); sendState(message: "All Artifacts + Storage will apply on the next private-mods MM7 launch.") }
        else if action == "mm6-all-artifacts-on" { preferences.set(true, forKey: "mods.mm6.allArtifacts"); sendState(message: "All Artifacts will apply on the next MM6 launch.") }
        else if action == "mm6-all-artifacts-off" { preferences.set(false, forKey: "mods.mm6.allArtifacts"); sendState(message: "MM6 will use its normal artifact cap on the next launch.") }
        else if action == "all-artifacts-storage-off" { preferences.set(false, forKey: "mods.mm7.allArtifactsStorage"); sendState(message: "MM7 will use its normal artifact cap and chest behavior on the next launch.") }
        else if action == "monster-loot-reroll-on" || action == "chest-reroll-on" { setFortunesTurn(true, title: "mm7") }
        else if action == "monster-loot-reroll-off" || action == "chest-reroll-off" { setFortunesTurn(false, title: "mm7") }
        else if action == "mm6-monster-loot-reroll-on" || action == "mm6-chest-reroll-on" { setFortunesTurn(true, title: "mm6") }
        else if action == "mm6-monster-loot-reroll-off" || action == "mm6-chest-reroll-off" { setFortunesTurn(false, title: "mm6") }
        else if action == "mm8-fortunes-turn-on" { setFortunesTurn(true, title: "mm8") }
        else if action == "mm8-fortunes-turn-off" { setFortunesTurn(false, title: "mm8") }
        else if action == "mm8-dragoon-on" || action == "mm8-dragoon-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.dragoonClass")
            sendState(message: "MM8 Dragoon is saved for its next launch. Saves using the class require this option.")
        }
        else if action == "mm8-all-artifacts-on" || action == "mm8-all-artifacts-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.allArtifacts")
            sendState(message: "MM8 artifact preference is saved for its next launch.")
        }
        else if action == "mm8-private-portraits-on" || action == "mm8-private-portraits-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.privatePortraits")
            sendState(message: "MM8 optional portraits updated for the next launch.")
        }
        else if action == "mm8-armor-overrides-on" || action == "mm8-armor-overrides-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.armorOverrides")
            sendState(message: "MM8 armor overrides updated for the next launch.")
        }
        else if action == "open-mm8-mods" {
            do {
                try FileManager.default.createDirectory(at: mm8ModRoot, withIntermediateDirectories: true)
                try seedMM8PrivateModGuide()
                if NSWorkspace.shared.open(mm8ModRoot) {
                    sendState(message: "Opened MM8 optional assets. README.md describes retained portrait identities and armor.tsv.")
                } else { sendState(message: "Could not open the MM8 optional assets folder.") }
            } catch { sendState(message: "Could not prepare the MM8 optional assets folder.") }
        }
        else if action == "mm8-storage-on" || action == "mm8-storage-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.storage")
            sendState(message: "MM8 storage preference is saved for its next launch. Stored items remain in your saves.")
        }
        else if action == "mm8-minotaur-default-light" || action == "mm8-minotaur-default-dark" {
            preferences.set(action.hasSuffix("-dark"), forKey: "mods.mm8.minotaurDefaultDark")
            sendState(message: "The default path for native MM8 Minotaurs is saved. Existing chosen paths stay unchanged.")
        }
        else if action == "mm8-enhanced-minotaur-on" || action == "mm8-enhanced-minotaur-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.enhancedMinotaur")
            sendState(message: "MM8 enhanced Minotaur choice is saved for its next launch.")
        }
        else if action == "mm8-vendor-refresh-on" || action == "mm8-vendor-refresh-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.vendorRefreshOnEntry")
            sendState(message: "MM8 vendor stock preference is saved for its next launch.")
        }
        else if action == "mm8-horseshoe-choice-on" || action == "mm8-horseshoe-choice-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.horseshoeSkillPointChoice")
            sendState(message: "MM8 horseshoe preference is saved for its next launch.")
        }
        else if action == "mm8-monsters-blocking-shots-on" || action == "mm8-monsters-blocking-shots-off" {
            preferences.set(action.hasSuffix("-on"), forKey: "mods.mm8.monstersBlockingShots")
            sendState(message: "MM8 indoor shot preference is saved for its next launch.")
        }
        else if action == "minotaur-cleric-on" { preferences.set(true, forKey: "mods.minotaurCleric"); sendState(message: "Minotaur Cleric is saved for MM6 and Private mods MM7. Select your MM8 data folder before launching.") }
        else if action == "minotaur-cleric-off" { preferences.set(false, forKey: "mods.minotaurCleric"); sendState(message: "Minotaur Cleric is off for the next launch. Its saves require this option.") }
        else if action == "dragoon-class-on" { preferences.set(true, forKey: "mods.mm7.dragoonClass"); sendState(message: "Dragoon will be available in MM7 party creation on the next private-mods launch.") }
        else if action == "dragoon-class-off" { preferences.set(false, forKey: "mods.mm7.dragoonClass"); sendState(message: "Dragoon is off for the next MM7 launch.") }
        else if action.hasPrefix("choose-portrait-") {
            if let slot = Int(action.dropFirst("choose-portrait-".count)), (1...4).contains(slot) { choosePortrait(slot) }
        }
        else if action.hasPrefix("clear-portrait-") {
            if let slot = Int(action.dropFirst("clear-portrait-".count)), (1...4).contains(slot) { clearPortrait(slot) }
        }
        else if action.hasPrefix("choose-mood-") || action.hasPrefix("clear-mood-") {
            let parts = action.split(separator: "-")
            if parts.count == 4, let slot = Int(parts[2]), (1...4).contains(slot) {
                let mood = String(parts[3])
                if portraitMoods.contains(mood) {
                    if parts[0] == "choose" { choosePortrait(slot, mood: mood) }
                    else { clearPortrait(slot, mood: mood) }
                }
            }
        }
        else if action.hasPrefix("import-moods-") {
            if let slot = Int(action.dropFirst("import-moods-".count)), (1...4).contains(slot) {
                importPortraitFolder(slot)
            }
        }
        else if action.hasPrefix("armor:") { saveArmor(action) }
        else if action == "clear-armor" { clearArmor() }
        else if action.hasPrefix("choose-data-") {
            let title = String(action.dropFirst("choose-data-".count))
            if gameTitles.contains(title) { chooseData(for: title) }
        }
    }

    private func saveNames() -> [[String: String]] {
        guard let profilePath = resolvedUserPath() else { return [] }
        let folder = profilePath.appendingPathComponent("saves", isDirectory: true)
        let files = (try? FileManager.default.contentsOfDirectory(at: folder,
            includingPropertiesForKeys: [.contentModificationDateKey], options: [.skipsHiddenFiles])) ?? []
        return files.filter { $0.pathExtension.lowercased() == "mm7" }
            .sorted { (try? $0.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate ?? .distantPast) ?? .distantPast >
                      (try? $1.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate ?? .distantPast) ?? .distantPast }
            .prefix(6).map { url in
                let date = (try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? nil
                return ["name": url.lastPathComponent,
                        "date": date.map { DateFormatter.localizedString(from: $0, dateStyle: .medium, timeStyle: .short) } ?? ""]
            }
    }

    private func sendState(message: String? = nil) {
        guard webView != nil else { return }
        let generatedArtwork = try? generatedArtworkPack(for: "mm6")
        let mm7Artwork = try? generatedArtworkPack(for: "mm7")
        let mm8Artwork = try? generatedArtworkPack(for: "mm8")
        var state: [String: Any] = [
            "data": Dictionary(uniqueKeysWithValues: gameTitles.map { ($0, dataReady($0)) }),
            "paths": Dictionary(uniqueKeysWithValues: gameTitles.map { ($0, dataPath(for: $0)?.path ?? "") }),
            "saves": saveNames(),
            "running": game != nil,
            "runningBuild": gameBuild?.rawValue ?? "",
            "mm6Available": GameBuild.mm6.isAvailable(in: Bundle.main.bundleURL),
            "mm8Available": GameBuild.mm8.isAvailable(in: Bundle.main.bundleURL),
            "upstreamAvailable": GameBuild.upstream.isAvailable(in: Bundle.main.bundleURL),
            "recordingFinalizing": recordingFinalizing,
            "recordingEnabled": recordingEnabled,
            "recordVideo": false,
            "recordDiagnostics": recordDiagnostics,
            "recordingPath": recordingBasePath.path,
            "recordingSession": recordingSession?.path ?? preferences.string(forKey: "recording.latestSession") ?? preferences.string(forKey: "recording.mm7.latestSession") ?? "",
            "recordingPaths": Dictionary(uniqueKeysWithValues: [GameBuild.mm6, .fork, .mm8].map { ($0.dataTitle.uppercased(), recordingBasePath(for: $0).path) }),
            "modSupport": true,
            "modsEnabled": preferences.bool(forKey: "mods.mm7.enabled"),
            "creationBudgets": creationBudgetState(),
            "mm6GeneratedArtEnabled": artworkEnabled("mm6"),
            "mm6GeneratedArtReady": generatedArtwork != nil,
            "mm6GeneratedArtSummary": generatedArtwork?.summary ?? "Choose a verified artwork pack when it is ready.",
            "mm7GeneratedArtEnabled": artworkEnabled("mm7"),
            "mm7GeneratedArtReady": mm7Artwork != nil,
            "mm7GeneratedArtSummary": mm7Artwork?.summary ?? "Choose a verified artwork pack when it is ready.",
            "mm8GeneratedArtEnabled": artworkEnabled("mm8"),
            "mm8GeneratedArtReady": mm8Artwork != nil,
            "mm8GeneratedArtSummary": artworkHelperReady("mm8") ? (mm8Artwork?.summary ?? "Choose a verified artwork pack when it is ready.") : "An updated MM8 helper is required for upscaled artwork. Original artwork remains available.",
            "vendorRefreshOnEntry": preferences.bool(forKey: "mods.vendorRefreshOnEntry"),
            "mm6VendorRefreshOnEntry": preferences.bool(forKey: "mods.mm6.vendorRefreshOnEntry"),
            "allArtifactsStorage": preferences.bool(forKey: "mods.mm7.allArtifactsStorage"),
            "chestReroll": fortunesTurnEnabled("mm7"),
            "monsterLootReroll": fortunesTurnEnabled("mm7"),
            "mm6AllArtifacts": preferences.bool(forKey: "mods.mm6.allArtifacts"),
            "mm6ChestReroll": fortunesTurnEnabled("mm6"),
            "mm6MonsterLootReroll": fortunesTurnEnabled("mm6"),
            "mm8FortunesTurn": fortunesTurnEnabled("mm8"),
            "mm8VendorRefreshOnEntry": preferences.bool(forKey: "mods.mm8.vendorRefreshOnEntry"),
            "mm8HorseshoeSkillPoints": mm8HorseshoeSkillPointsEnabled(),
            "mm8MonstersBlockingShots": preferences.bool(forKey: "mods.mm8.monstersBlockingShots"),
            "mm8DragoonClass": preferences.bool(forKey: "mods.mm8.dragoonClass"),
            "mm8AllArtifacts": preferences.bool(forKey: "mods.mm8.allArtifacts"),
            "mm8Storage": preferences.bool(forKey: "mods.mm8.storage"),
            "mm8PrivatePortraits": preferences.bool(forKey: "mods.mm8.privatePortraits"),
            "mm8ArmorOverrides": preferences.bool(forKey: "mods.mm8.armorOverrides"),
            "mm8PrivateAssetsStatus": mm8PrivateAssetsStatus(),
            "mm8EnhancedMinotaur": preferences.bool(forKey: "mods.mm8.enhancedMinotaur"),
            "mm8MinotaurDefaultDark": preferences.bool(forKey: "mods.mm8.minotaurDefaultDark"),
            "mm6HorseshoeSkillPoints": horseshoeSkillPointsEnabled("mm6"),
            "mm7HorseshoeSkillPoints": horseshoeSkillPointsEnabled("mm7"),
            "minotaurCleric": preferences.bool(forKey: "mods.minotaurCleric"),
            "dragoonClass": preferences.bool(forKey: "mods.mm7.dragoonClass"),
            "portraits": (1...4).map { validPortraitURL($0, mood: "normal") != nil },
            "portraitNormalFiles": (1...4).map { portraitExists($0, mood: "normal") },
            "legacyPortraits": (1...4).map { FileManager.default.fileExists(atPath: portraitURL($0).path) },
            "newNormalPortraits": (1...4).map { FileManager.default.fileExists(atPath: portraitURL($0, mood: "normal").path) },
            "portraitMoods": (1...4).map { slot in
                let normalReady = validPortraitURL(slot, mood: "normal") != nil
                return Dictionary(uniqueKeysWithValues: portraitMoods.map { mood in
                    let valid = validPortraitURL(slot, mood: mood) != nil
                    return (mood, ["ready": valid && normalReady,
                            "valid": valid,
                            "exists": portraitExists(slot, mood: mood),
                            "preview": portraitPreview(slot, mood: mood) ?? ""] as [String: Any])
                })
            },
            "armor": ["saved": preferences.bool(forKey: "mods.mm7.armor.saved") &&
                         FileManager.default.fileExists(atPath: modRoot.appendingPathComponent("armor.tsv").path),
                      "id": preferences.integer(forKey: "mods.mm7.armor.id"),
                      "base": preferences.integer(forKey: "mods.mm7.armor.base"),
                      "bonus": preferences.integer(forKey: "mods.mm7.armor.bonus")] as [String: Any]
        ]
        if let message { state["message"] = message }
        guard let json = try? JSONSerialization.data(withJSONObject: state),
              let source = String(data: json, encoding: .utf8) else { return }
        webView.evaluateJavaScript("window.Atlas.receive(\(source))", completionHandler: nil)
    }

    private func modWarnings(since startedAt: Date, profilePath: URL) -> [String] {
        let folder = profilePath.appendingPathComponent("logs", isDirectory: true)
        let files = (try? FileManager.default.contentsOfDirectory(at: folder,
            includingPropertiesForKeys: [.contentModificationDateKey, .fileSizeKey])) ?? []
        let recent = files.filter { file in
            guard file.lastPathComponent.hasPrefix("enroth-continuum-mm7_"), file.pathExtension == "log",
                  let values = try? file.resourceValues(forKeys: [.contentModificationDateKey, .fileSizeKey]),
                  let changed = values.contentModificationDate, changed >= startedAt.addingTimeInterval(-2),
                  let size = values.fileSize, size <= 4 * 1024 * 1024 else { return false }
            return true
        }.sorted { left, right in
            let a = (try? left.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            let b = (try? right.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast
            return a > b
        }
        guard let log = recent.first, let contents = try? String(contentsOf: log, encoding: .utf8) else { return [] }
        var warnings: [String] = []
        if contents.contains("Ignoring invalid MM7 portrait") {
            warnings.append("One or more portrait PNGs were ignored. Use PNG files 32–512 pixels wide and high, under 4 MB.")
        }
        if contents.contains("Ignoring private armor overrides") {
            warnings.append("The armor override was ignored. Check armor.tsv or clear it in the Atelier.")
        }
        return warnings
    }

    private func chooseRecordingFolder() {
        guard game == nil, !recordingFinalizing else { return }
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        panel.allowsMultipleSelection = false
        panel.prompt = "Use for recordings"
        panel.message = "Choose a folder for private MM6, MM7 and MM8 diagnostic recordings."
        if panel.runModal() == .OK, let folder = panel.url,
           let volumeID = recordingVolumeID(at: folder) {
            preferences.set(folder.standardizedFileURL.path, forKey: "recording.path")
            for title in gameTitles {
                let destination = folder.appendingPathComponent(title.uppercased(), isDirectory: true)
                preferences.set(destination.path, forKey: "recording.\(title).path")
                preferences.set(volumeID, forKey: "recording.\(title).volumeID")
            }
            sendState(message: "Diagnostics will use a separate folder for each game under the chosen folder.")
        }
    }

    private func recordingVolumeID(at folder: URL) -> String? {
        var metadata = stat()
        let result = folder.path.withCString { stat($0, &metadata) }
        return result == 0 ? String(metadata.st_dev) : nil
    }

    private func freeStorageMiB(at folder: URL) -> Int? {
        guard let attributes = try? FileManager.default.attributesOfFileSystem(forPath: folder.path),
              let bytes = attributes[.systemFreeSize] as? NSNumber else { return nil }
        return bytes.int64Value > 0 ? Int(bytes.int64Value / 1_048_576) : nil
    }

    private func recordingPreflight(build: GameBuild, profilePath: URL, dataPath: URL) -> String? {
        guard recordingScript != nil else { return "The bundled gameplay recorder is missing." }
        let folder = recordingBasePath(for: build)
        var ancestor = folder.resolvingSymlinksInPath().standardizedFileURL
        while ancestor.path != "/" {
            if FileManager.default.fileExists(atPath: ancestor.appendingPathComponent(".git").path) {
                return "Choose a recording folder outside a Git checkout."
            }
            ancestor.deleteLastPathComponent()
        }
        let chosen = preferences.string(forKey: "recording.\(build.dataTitle).path") != nil
        if !chosen || recordingVolumeID(at: folder.deletingLastPathComponent()) == preferences.string(forKey: "recording.\(build.dataTitle).volumeID") {
            do { try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true) }
            catch { return "Could not create the local recording folder: \(error.localizedDescription)" }
        }
        var isDirectory: ObjCBool = false
        guard FileManager.default.fileExists(atPath: folder.path, isDirectory: &isDirectory),
              isDirectory.boolValue, FileManager.default.isWritableFile(atPath: folder.path) else {
            return "The recording folder is unavailable or unwritable. Reconnect the external drive or choose another folder."
        }
        if chosen {
            guard let selectedVolume = preferences.string(forKey: "recording.\(build.dataTitle).volumeID"),
                  recordingVolumeID(at: folder) == selectedVolume else {
                return "The recording drive changed or was remounted. Choose its folder again before recording."
            }
        }
        let destination = folder.resolvingSymlinksInPath().standardizedFileURL.path + "/"
        for protected in [supportPath.appendingPathComponent("Profiles"), supportPath.appendingPathComponent("Game Data"),
                          supportPath.appendingPathComponent("Mods"), supportPath.appendingPathComponent("Backups"), profilePath, dataPath] {
            let path = protected.resolvingSymlinksInPath().standardizedFileURL.path + "/"
            if destination.hasPrefix(path) {
                return "Choose a recording folder outside profiles, game data, mods and backups."
            }
        }
        guard let free = freeStorageMiB(at: folder) else {
            return "Could not check free storage on the recording drive."
        }
        if free < 2_048 { return "The recording drive has less than 2 GB free. Choose another folder before recording." }
        return nil
    }

    private func showRecordingWarning(_ detail: String) {
        let alert = NSAlert()
        alert.messageText = "Gameplay recording warning"
        alert.informativeText = detail
        alert.alertStyle = .warning
        alert.addButton(withTitle: "OK")
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }

    private func recordingStatus(at session: URL) -> [String: Any]? {
        let path = session.appendingPathComponent("status.json")
        guard let data = try? Data(contentsOf: path),
              let value = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { return nil }
        return value
    }

    /** Prepares the opt-in destination before the supervised helper can produce its first output or input. */
    private func prepareRecordingSession(build: GameBuild, expectedVolumeID: String) throws -> URL {
        let folder = recordingBasePath(for: build).resolvingSymlinksInPath().standardizedFileURL
        guard recordingVolumeID(at: folder) == expectedVolumeID else {
            throw NSError(domain: "AtlasRecording", code: 1,
                          userInfo: [NSLocalizedDescriptionKey: "The recording destination changed before launch."])
        }
        let stamp = ISO8601DateFormatter().string(from: Date()).replacingOccurrences(of: ":", with: "-")
        let session = folder.appendingPathComponent("\(build.rawValue)-diagnostics-\(stamp)-\(UUID().uuidString)", isDirectory: true)
        try FileManager.default.createDirectory(at: session, withIntermediateDirectories: false,
                                                attributes: [.posixPermissions: 0o700])
        let marker = session.appendingPathComponent(DiagnosticRecording.markerName)
        try DiagnosticRecording.marker.write(to: marker, options: .withoutOverwriting)
        try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: marker.path)
        guard recordingVolumeID(at: session) == expectedVolumeID else {
            throw NSError(domain: "AtlasRecording", code: 2,
                          userInfo: [NSLocalizedDescriptionKey: "The recording drive changed while preparing the session."])
        }
        return session
    }

    @objc private func reviewRetainedSaves(_ sender: Any?) {
        presentQuarantinedSaves(includeAcknowledged: true)
    }

    /** Engine builds that write retention notices in their profiles. */
    private static let retainingBuilds: [GameBuild] = [.mm6, .fork, .mm8]

    /**
     * @param includeAcknowledged       Whether the player opened the review, which also lists acknowledged notices.
     * @param returning                 Build that just exited, whose notices are offered first.
     */
    private func presentQuarantinedSaves(includeAcknowledged: Bool = false, returning: GameBuild? = nil) {
        guard game == nil, !recordingFinalizing, !saveRepairRunning else { return }
        let environment = ProcessInfo.processInfo.environment
        let found = Self.retainingBuilds.flatMap { build -> [SaveQuarantineNotice] in
            guard let profile = build.profilePath(environment: environment, supportPath: supportPath) else { return [] }
            return SaveQuarantine.pending(in: profile, game: build.dataTitle, includeAcknowledged: includeAcknowledged)
        }
        let notices = SaveQuarantine.reviewOrder(found, returningGame: returning?.dataTitle).compactMap { notice in
            Self.retainingBuilds.first { $0.dataTitle == notice.game }.map { ($0, notice) }
        }
        guard !notices.isEmpty else {
            if includeAcknowledged { sendState(message: "There are no retained saves to review.") }
            return
        }
        var (build, notice) = notices[0]
        if notices.count > 1 {
            let selection = NSAlert()
            selection.messageText = includeAcknowledged ? "Choose one retained save" : "\(notices.count) retained saves are waiting for review"
            selection.informativeText = "Each send requires its own file and destination review."
            let picker = NSPopUpButton(frame: NSRect(x: 0, y: 0, width: 360, height: 28))
            picker.addItems(withTitles: notices.map { "\($0.0.displayName) \($0.1.originalName) · \($0.1.transaction.lastPathComponent)" })
            selection.accessoryView = picker
            selection.addButton(withTitle: "Review")
            selection.addButton(withTitle: includeAcknowledged ? "Cancel" : "Keep All for Later")
            guard selection.runModal() == .alertFirstButtonReturn else { return }
            (build, notice) = notices[picker.indexOfSelectedItem]
        }
        let repairable = notice.byteCount <= UInt64(SaveRepair.maximumSaveBytes)
        let alert = NSAlert()
        alert.messageText = "An unreadable \(build.displayName) save was moved aside"
        alert.informativeText = "\(notice.originalName) was removed from the Load list. Its original bytes are retained locally. Your other saves were kept." +
            (repairable ? "" : "\nAt \(notice.byteCount) bytes it is too large to send for repair and stays local.")
        if repairable { alert.addButton(withTitle: "Fix with Claude…") }
        alert.addButton(withTitle: "Show File")
        alert.addButton(withTitle: "Keep for Later")
        let result = alert.runModal()
        let showFile: NSApplication.ModalResponse = repairable ? .alertSecondButtonReturn : .alertFirstButtonReturn
        if repairable && result == .alertFirstButtonReturn {
            reviewSaveRepair(notice, build: build)
        } else if result == showFile {
            NSWorkspace.shared.activateFileViewerSelecting([notice.file])
            try? notice.acknowledge()
        }
    }

    private func reviewSaveRepair(_ notice: SaveQuarantineNotice, build: GameBuild) {
        do {
            let manifest = Bundle.main.bundleURL.appendingPathComponent("Contents/Resources/Helpers/\(build.helperName)-BUILD-INFO.txt")
            let identity = try SaveRepair.buildID(from: manifest)
            let configuration = supportPath.appendingPathComponent("MM8 Save Repair.json")
            let review = try SaveRepair.review(notice, buildID: identity, configurationFile: configuration)
            let alert = NSAlert()
            alert.messageText = "Send this one save to the configured model?"
            alert.informativeText = review.disclosure
            alert.addButton(withTitle: "Send this save")
            alert.addButton(withTitle: "Cancel")
            guard alert.runModal() == .alertFirstButtonReturn else { return }
            let consent = SaveRepairConsent.sendThisSave(review)
            saveRepairRunning = true
            sendState(message: "Sending the reviewed save. Its original remains retained locally.")
            DispatchQueue.global(qos: .utility).async { [weak self] in
                let result = Result { try SaveRepair.send(review, consent: consent, transport: ClaudeSaveRepairCLI()) }
                DispatchQueue.main.async {
                    guard let self else { return }
                    self.saveRepairRunning = false
                    switch result {
                    case .success(let candidate):
                        try? notice.acknowledge()
                        let completion = NSAlert()
                        completion.messageText = "An unvalidated candidate was retained separately"
                        completion.informativeText = "The model's candidate has not been checked by \(build.displayName) and may be unusable. The original was kept. Nothing was installed or loaded.\nCandidate SHA-256: \(candidate.sha256)"
                        completion.addButton(withTitle: "Show Candidate")
                        completion.addButton(withTitle: "OK")
                        if completion.runModal() == .alertFirstButtonReturn {
                            NSWorkspace.shared.activateFileViewerSelecting([candidate.file])
                        }
                        self.sendState(message: "A separate unvalidated candidate is retained. Original saves were kept.")
                    case .failure(let error):
                        self.showError(error.localizedDescription)
                        self.sendState(message: "Save repair did not complete. The original remains retained and another attempt requires a new review.")
                    }
                }
            }
        } catch {
            showError("Nothing was sent. " + error.localizedDescription + " Configure the local MM8 Save Repair.json only after verifying its CLI and destination. Atlas does not set up an account or choose a model identifier.")
        }
    }

    private func reportFinishedGame(_ finished: Process, build: GameBuild, session: URL?, warningText: String) {
        let normalExit = finished.terminationReason == .exit && finished.terminationStatus == 0
        var message = normalExit ? "Returned from \(build.displayName). Your saves remain on this Mac."
                                 : "\(build.displayName) exited unexpectedly. Check your latest save before continuing."
        if let session {
            let status = recordingStatus(at: session)
            if status?["state"] as? String == "final", status?["recording_state"] as? String == "complete" {
                message += " The rolling diagnostic window is retained in \(session.path)."
            } else {
                message += " Diagnostic recording is incomplete; inspect \(session.path)."
                if let error = status?["error"] as? String { message += " " + error }
            }
        }
        sendState(message: message + warningText)
        if Self.retainingBuilds.contains(build) { presentQuarantinedSaves(returning: build) }
    }

    private func checkRecordingHealth() {
        guard game?.isRunning == true, let session = recordingSession else { return }
        if !storageWarningShown, let free = freeStorageMiB(at: session), free < 2_048 {
            storageWarningShown = true
            showRecordingWarning("The recording drive is low on space. Diagnostics may stop; gameplay can continue.")
        }
        let status = recordingStatus(at: session)
        let runtimePath = session.appendingPathComponent("engine-diagnostics/status.json")
        let runtime = (try? Data(contentsOf: runtimePath)).flatMap { try? JSONSerialization.jsonObject(with: $0) as? [String: Any] }
        let modified = (try? FileManager.default.attributesOfItem(atPath: runtimePath.path)[.modificationDate]) as? Date
        let staleRuntime = (modified ?? recordingStartedAt).map { Date().timeIntervalSince($0) > 15 } ?? false
        let incomplete = status?["recording_state"] as? String == "incomplete"
            || runtime?["state"] as? String == "incomplete" || staleRuntime
        if !recorderExitWarningShown, incomplete || freeStorageMiB(at: session) == nil {
            recorderExitWarningShown = true
            showRecordingWarning("Diagnostic recording is incomplete, unavailable or not updating. Gameplay can continue; inspect the session before relying on it.")
        }
        if status?["state"] as? String == "finalizing", !recordingFinalizing {
            recordingFinalizing = true
            showAtlas()
            sendState(message: "The game closed. Finishing its diagnostic record…")
        }
    }

    private func play(_ build: GameBuild) {
        guard !saveRepairRunning else {
            sendState(message: "Wait for the current save repair request to finish before launching a game.")
            return
        }
        let name = build.displayName
        guard let profilePath = build.profilePath(environment: ProcessInfo.processInfo.environment,
                                                  supportPath: supportPath) else {
            sendState(message: "The \(name) profile is invalid; \(name) was not launched.")
            return
        }
        guard game == nil else {
            if let game, game.isRunning { NSRunningApplication(processIdentifier: game.processIdentifier)?.activate() }
            sendState(message: "\(gameBuild?.displayName ?? "MM7") is already running or finishing its exit.")
            return
        }
        guard !recordingFinalizing else {
            sendState(message: "The previous recording is still finalizing. Play will be available when it finishes.")
            return
        }
        guard dataReady(build.dataTitle), let dataPath = dataPath(for: build.dataTitle) else {
            sendState(message: "Choose a folder containing your \(build.dataTitle.uppercased()) ANIMS, DATA, MUSIC and SOUNDS directories.")
            return
        }
        let wantsMinotaur = preferences.bool(forKey: "mods.minotaurCleric") &&
            (build == .mm6 || build == .fork && preferences.bool(forKey: "mods.mm7.enabled"))
        if wantsMinotaur && !dataReady("mm8") {
            sendState(message: "Choose your MM8 game data folder to use Minotaur Cleric.")
            return
        }
        let engine = build.helperExecutable(in: Bundle.main.bundleURL)
        guard FileManager.default.isExecutableFile(atPath: engine.path) else {
            sendState(message: "The bundled \(name) engine is missing.")
            return
        }
        let shouldRecord = build.supportsRecording && recordingEnabled
        if shouldRecord, let issue = recordingPreflight(build: build, profilePath: profilePath, dataPath: dataPath) {
            sendState(message: issue)
            return
        }
        let expectedVolumeID = shouldRecord ? recordingVolumeID(at: recordingBasePath(for: build)) : nil
        if shouldRecord && expectedVolumeID == nil {
            sendState(message: "Could not verify the recording drive. Choose the folder again.")
            return
        }
        do {
            var artworkWarning = ""
            let title = build.dataTitle
            let wantsArtwork = build != .upstream && artworkTitles.contains(title) &&
                artworkEnabled(title)
            let artwork = GeneratedArtworkPack.forLaunch(nativeRoot: dataPath, enabled: wantsArtwork) {
                guard let pack = try generatedArtworkPack(for: title, verifyHashes: true), dataReady(title, at: pack.root) else {
                    throw GeneratedArtworkPack.InvalidPack("The selected artwork pack is unavailable.")
                }
                return pack
            }
            if artwork.fellBackToOriginal {
                preferences.set(false, forKey: "mods.\(title).generatedArtwork.enabled")
                artworkWarning = " Upscaled artwork is unavailable; using original artwork. Choose a verified pack in Mods to enable it again."
            }
            try FileManager.default.createDirectory(at: profilePath, withIntermediateDirectories: true)
            if build == .mm6 { try seedMM6Profile(profilePath) }
            if build == .mm8 { try writeMM8GameplayConfig(profilePath) }
            let process = Process()
            process.executableURL = engine
            let gameArguments = build.arguments(dataPath: artwork.root, profilePath: profilePath, worldTextureScale: artwork.worldTextureScale, spriteScale: artwork.spriteScale, renderScale: artwork.renderScale)
            process.arguments = gameArguments
            let modsEnabled = build == .fork && preferences.bool(forKey: "mods.mm7.enabled")
            if modsEnabled {
                try FileManager.default.createDirectory(at: modRoot, withIntermediateDirectories: true)
                if preferences.bool(forKey: "mods.mm7.dragoonClass") {
                    try seedDragoonClassIconIfNeeded()
                }
            }
            if build == .mm8 && (preferences.bool(forKey: "mods.mm8.privatePortraits") || preferences.bool(forKey: "mods.mm8.armorOverrides")) {
                try FileManager.default.createDirectory(at: mm8ModRoot, withIntermediateDirectories: true)
                try seedMM8PrivateModGuide()
            }
            process.environment = build.environment(base: ProcessInfo.processInfo.environment,
                                                    modRoot: modsEnabled ? modRoot : nil,
                                                    vendorRefresh: preferences.bool(forKey: build == .mm6 ? "mods.mm6.vendorRefreshOnEntry" : "mods.vendorRefreshOnEntry"),
                                                    allArtifactsStorage: preferences.bool(forKey: "mods.mm7.allArtifactsStorage"),
                                                    chestReroll: fortunesTurnEnabled("mm7"),
                                                    monsterLootReroll: fortunesTurnEnabled("mm7"),
                                                    dragoonClass: preferences.bool(forKey: "mods.mm7.dragoonClass"),
                                                    mm6AllArtifacts: preferences.bool(forKey: "mods.mm6.allArtifacts"),
                                                    mm6ChestReroll: fortunesTurnEnabled("mm6"),
                                                    mm6MonsterLootReroll: fortunesTurnEnabled("mm6"),
                                                    minotaurCleric: preferences.bool(forKey: "mods.minotaurCleric"),
                                                    mm8FortunesTurn: fortunesTurnEnabled("mm8"),
                                                    mm8VendorRefresh: preferences.bool(forKey: "mods.mm8.vendorRefreshOnEntry"),
                                                    mm8HorseshoeSkillPoints: mm8HorseshoeSkillPointsEnabled(),
                                                    mm8EnhancedMinotaur: preferences.bool(forKey: "mods.mm8.enhancedMinotaur"),
                                                    mm8MinotaurDefaultDark: preferences.bool(forKey: "mods.mm8.minotaurDefaultDark"),
                                                    mm8AllArtifacts: preferences.bool(forKey: "mods.mm8.allArtifacts"),
                                                    mm8Storage: preferences.bool(forKey: "mods.mm8.storage"),
                                                    mm8DragoonClass: preferences.bool(forKey: "mods.mm8.dragoonClass"),
                                                    mm8PrivatePortraits: preferences.bool(forKey: "mods.mm8.privatePortraits"),
                                                    mm8ArmorOverrides: preferences.bool(forKey: "mods.mm8.armorOverrides"),
                                                    mm8ModRoot: mm8ModRoot,
                                                    creationPointPool: build.savedCreationPointPool(in: preferences),
                                                    horseshoeSkillPoints: horseshoeSkillPointsEnabled(build.dataTitle))
            if (build == .mm6 || build == .fork), dataReady("mm8"), let source = self.dataPath(for: "mm8") {
                let iconsFlag = build == .mm6 ? "ENROTH_MM6_MINOTAUR_ICONS" : "ENROTH_MM7_MINOTAUR_ICONS"
                process.environment?[iconsFlag] = source.appendingPathComponent("data/icons.lod").path
                process.environment?["ENROTH_MINOTAUR_MM8_DATA"] = source.path
            } else {
                process.environment?.removeValue(forKey: "ENROTH_MM6_MINOTAUR_ICONS")
                process.environment?.removeValue(forKey: "ENROTH_MM7_MINOTAUR_ICONS")
                process.environment?.removeValue(forKey: "ENROTH_MINOTAUR_MM8_DATA")
            }
            if build == .mm6, dataReady("mm7"), let source = self.dataPath(for: "mm7") {
                process.environment?["ENROTH_MM6_ARCOMAGE_MM7_DATA"] = source.path
            }
            if build == .mm8, dataReady("mm7"), let source = self.dataPath(for: "mm7") {
                process.environment?["ENROTH_MM8_MM7_DATA"] = source.path // The Arena's wall torches.
            }
            let startedAt = Date()
            if shouldRecord, let expectedVolumeID, let script = recordingScript {
                let session = try prepareRecordingSession(build: build, expectedVolumeID: expectedVolumeID)
                recordingSession = session
                recordingStartedAt = Date()
                process.executableURL = URL(fileURLWithPath: "/usr/bin/python3")
                process.arguments = DiagnosticRecording.arguments(script: script, session: session, build: build,
                    profile: profilePath, app: Bundle.main.bundleURL, helper: engine, volumeID: expectedVolumeID,
                    gameArguments: gameArguments)
                process.environment?["ENROTH_RECORDING_PATH"] = session.path
            } else {
                recordingSession = nil
                recordingStartedAt = nil
            }
            let session = recordingSession
            process.terminationHandler = { [weak self] finished in
                DispatchQueue.main.async {
                    guard let self, self.game === finished else { return }
                    self.recordingMonitor?.invalidate()
                    self.recordingMonitor = nil
                    self.game = nil
                    self.gameBuild = nil
                    self.recordingSession = nil
                    self.recordingStartedAt = nil
                    self.recordingFinalizing = false
                    self.showAtlas()
                    let warnings = build == .fork ? self.modWarnings(since: startedAt, profilePath: profilePath) : []
                    self.reportFinishedGame(finished, build: build, session: session,
                                            warningText: warnings.isEmpty ? "" : "\n" + warnings.joined(separator: "\n"))
                }
            }
            try process.run()
            game = process
            gameBuild = build
            recordingMonitor?.invalidate()
            recordingMonitor = nil
            storageWarningShown = false
            recorderExitWarningShown = false
            if let session {
                preferences.set(session.path, forKey: "recording.latestSession")
                preferences.set(session.path, forKey: "recording.\(build.dataTitle).latestSession")
                recordingMonitor = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in
                    self?.checkRecordingHealth()
                }
            }
            sendState(message: (shouldRecord ? "Opening \(name) with rolling non-visual diagnostics…"
                                            : "Opening \(name)…") + artworkWarning)
            window.orderOut(nil)
            activateLaunchedGame(process, attempts: 12)
        } catch {
            recordingSession = nil
            recordingStartedAt = nil
            recordingFinalizing = false
            recordingMonitor?.invalidate()
            recordingMonitor = nil
            sendState(message: "Could not open \(name): \(error.localizedDescription)")
        }
    }

    private func openSaves() {
        guard let profilePath = resolvedUserPath() else {
            sendState(message: "The disposable MM7 profile is invalid; saves were not opened.")
            return
        }
        NSWorkspace.shared.open(profilePath.appendingPathComponent("saves", isDirectory: true))
    }

    private func artworkHelperReady(_ title: String) -> Bool {
        // Older MM8 helpers predate the session-only scale option. Assembly probes the actual bundled executable.
        title != "mm8" || (Bundle.main.object(forInfoDictionaryKey: "ECArtworkScaleSupportedTitles") as? [String] ?? []).contains(title)
    }

    private func requireArtworkHelper(_ pack: GeneratedArtworkPack, title: String) throws {
        try pack.requireHelper(
            independentSpriteScale: (Bundle.main.object(forInfoDictionaryKey: "ECIndependentSpriteScaleSupportedTitles") as? [String] ?? []).contains(title),
            scaledUI: (Bundle.main.object(forInfoDictionaryKey: "ECUIScaleSupportedTitles") as? [String] ?? []).contains(title))
    }

    private func artworkPath(for title: String) -> String? {
        preferences.string(forKey: "mods.\(title).generatedArtwork.path") ??
            GeneratedArtworkPack.defaultRoot(support: supportPath, game: title)?.path
    }

    private func artworkEnabled(_ title: String) -> Bool {
        GeneratedArtworkPack.isEnabled(stored: preferences.object(forKey: "mods.\(title).generatedArtwork.enabled") as? Bool,
                                       defaultPackPresent: GeneratedArtworkPack.defaultRoot(support: supportPath, game: title) != nil)
    }

    private func generatedArtworkPack(for title: String, verifyHashes: Bool = false) throws -> GeneratedArtworkPack? {
        guard artworkHelperReady(title) else {
            throw GeneratedArtworkPack.InvalidPack("An updated MM8 helper is required for upscaled artwork.")
        }
        guard let path = artworkPath(for: title) else { return nil }
        guard let nativeRoot = dataPath(for: title) else {
            throw GeneratedArtworkPack.InvalidPack("Choose the original \(title.uppercased()) game folder first.")
        }
        let pack = try GeneratedArtworkPack.load(at: URL(fileURLWithPath: path, isDirectory: true), game: title,
                                                nativeRoot: nativeRoot, verifyHashes: verifyHashes)
        try requireArtworkHelper(pack, title: title)
        return pack
    }

    private func chooseGeneratedArtwork(for title: String) {
        guard game == nil, !recordingFinalizing else { return }
        guard artworkHelperReady(title) else {
            sendState(message: "An updated MM8 helper is required for upscaled artwork. Original artwork remains available.")
            return
        }
        guard dataReady(title), let nativeRoot = dataPath(for: title) else {
            sendState(message: "Choose the original \(title.uppercased()) game folder first.")
            return
        }
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = false
        panel.message = "Choose a verified \(title.uppercased()) artwork pack. Original game files stay unchanged."
        guard panel.runModal() == .OK, let root = panel.url else { return }
        do {
            let pack = try GeneratedArtworkPack.load(at: root, game: title, nativeRoot: nativeRoot, verifyHashes: true)
            try requireArtworkHelper(pack, title: title)
            guard dataReady(title, at: pack.root) else {
                throw GeneratedArtworkPack.InvalidPack("This artwork pack is missing required \(title.uppercased()) files.")
            }
            preferences.set(root.path, forKey: "mods.\(title).generatedArtwork.path")
            sendState(message: "\(pack.summary) selected. Use the artwork switch to choose it for the next \(title.uppercased()) launch.")
        } catch {
            sendState(message: "Could not select the artwork pack: \(error.localizedDescription)")
        }
    }

    private func chooseData(for title: String) {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = false
        panel.message = "Choose the \(title.uppercased()) extracted game data folder."
        if panel.runModal() == .OK, let url = panel.url {
            if dataReady(title, at: url) {
                preferences.set(url.path, forKey: "data.\(title)")
                sendState(message: "\(title.uppercased()) data folder is ready.")
            } else {
                sendState(message: "This folder is missing required \(title.uppercased()) archives. Your previous choice was kept.")
            }
        }
    }

    private func mm8PrivateAssetsStatus() -> String {
        let portraits = FileManager.default.fileExists(atPath: mm8ModRoot.appendingPathComponent("portraits").path)
        let armor = FileManager.default.fileExists(atPath: mm8ModRoot.appendingPathComponent("armor.tsv").path)
        let folder = supportPath.appendingPathComponent("Profiles/MM8-Atlas/logs", isDirectory: true)
        let files = (try? FileManager.default.contentsOfDirectory(at: folder,
            includingPropertiesForKeys: [.contentModificationDateKey, .fileSizeKey])) ?? []
        let latest = files.filter { $0.lastPathComponent.hasPrefix("enroth-continuum-mm8_") && $0.pathExtension == "log" }
            .sorted { ((try? $0.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast) >
                      ((try? $1.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast) }.first
        var result = "Local files: portraits \(portraits ? "present" : "missing"), armor.tsv \(armor ? "present" : "missing")."
        if let latest, let size = try? latest.resourceValues(forKeys: [.fileSizeKey]).fileSize, size <= 4 * 1024 * 1024,
           let log = try? String(contentsOf: latest, encoding: .utf8) {
            var effective: [String] = []
            if log.contains("Loaded optional MM8 retained portrait override.") { effective.append("portraits loaded") }
            if log.contains("Ignoring invalid optional MM8 portrait PNG") { effective.append("invalid portrait PNG ignored") }
            if log.contains("Loaded optional MM8 armor overrides:") { effective.append("armor overrides loaded") }
            if log.contains("Ignoring optional MM8 armor overrides") { effective.append("armor file ignored; native values kept") }
            if !effective.isEmpty { result += " Last MM8 run: " + effective.joined(separator: "; ") + "." }
        }
        return result
    }

    private func seedMM8PrivateModGuide() throws {
        let guide = mm8ModRoot.appendingPathComponent("README.md")
        if FileManager.default.fileExists(atPath: guide.path) { return }
        let text = """
        # MM8 optional private assets

        Portraits and armor have separate Atlas switches. They require no special save format and may be removed.
        Required registered character appearance packs keep priority and must still be installed for their saves.

        Portrait folders bind a retained instance and its native face, never a current party position:
        portraits/<hex namespace>/<hex key>/face-<native face>/normal.png
        Example: mm8:roster-0 at native face0 uses portraits/6d6d38/726f737465722d30/face-0/normal.png.
        Hex is lowercase UTF-8 byte hex of each stable-ID component, excluding the colon. IDs use the existing
        lowercase namespace:key grammar. Native face is0..29. Custom instances use their explicit manifest ID.
        An instance keeps its art when reordered or inactive; a changed face needs a matching face folder.
        normal.png is required. Optional moods: talk, smile, sad, hurt, pain, afraid, cast, sleep, unconscious,
        weak, cursed, drunk, insane, sick, paralyzed, stone, zombie, dead, eradicated.
        PNGs must be32..512px in each dimension and at most4MiB; they fit the native59x79 portrait canvas.
        Missing moods use normal, with hurt for pain
        and sleep for unconscious; missing dead/eradicated retain native markers. Invalid normal keeps native art.
        Cache limits:64 instance/face owners and64MiB decoded pixels per live session generation.
        Files and symlink targets must remain inside this package. Restart or reload after editing art.

        armor.tsv contains at most32 non-comment rows, each: native-item-ID<TAB>base-AC<TAB>bonus-AC.
        IDs are the selected MM8 items1..802; only armor templates are accepted, with each AC field0..100.
        Empty lines and # comments are allowed; rows are at most128bytes and the whole file at most8192bytes.
        Duplicates, malformed rows, foreign/non-armor IDs or out-of-range values ignore the entire file.
        Original archives remain unchanged. Armor applies at engine startup; restart after editing armor.tsv.
        Atlas reports file presence separately from the latest MM8 run's loaded/ignored result.
        """
        try text.write(to: guide, atomically: true, encoding: .utf8)
    }

    private func portraitURL(_ slot: Int, mood: String? = nil) -> URL {
        guard let mood else { return modRoot.appendingPathComponent("portrait-\(slot).png") }
        return modRoot.appendingPathComponent("portraits/\(slot)/\(mood).png")
    }

    private func portraitExists(_ slot: Int, mood: String) -> Bool {
        FileManager.default.fileExists(atPath: portraitURL(slot, mood: mood).path) ||
            (mood == "normal" && FileManager.default.fileExists(atPath: portraitURL(slot).path))
    }

    private func validPortraitURL(_ slot: Int, mood: String) -> URL? {
        var candidates = [portraitURL(slot, mood: mood)]
        if mood == "normal" { candidates.append(portraitURL(slot)) }
        for url in candidates {
            guard let values = try? url.resourceValues(forKeys: [.fileSizeKey]),
                  let size = values.fileSize, size > 0, size <= 4 * 1024 * 1024,
                  let source = CGImageSourceCreateWithURL(url as CFURL, [kCGImageSourceShouldCache: false] as CFDictionary),
                  (CGImageSourceGetType(source) as String?) == UTType.png.identifier,
                  let properties = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any],
                  let width = properties[kCGImagePropertyPixelWidth] as? Int,
                  let height = properties[kCGImagePropertyPixelHeight] as? Int,
                  (32...512).contains(width), (32...512).contains(height) else { continue }
            return url
        }
        return nil
    }

    private func portraitPreview(_ slot: Int, mood: String) -> String? {
        guard let url = validPortraitURL(slot, mood: mood),
              let changed = (try? url.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate else { return nil }
        if let cached = portraitPreviewCache[url], cached.0 == changed { return cached.1 }
        guard let image = NSImage(contentsOf: url) else { return nil }
        guard let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 48, pixelsHigh: 48,
                                            bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true,
                                            isPlanar: false, colorSpaceName: .deviceRGB,
                                            bytesPerRow: 0, bitsPerPixel: 0),
              let context = NSGraphicsContext(bitmapImageRep: bitmap) else { return nil }
        if let pixels = bitmap.bitmapData {
            memset(pixels, 0, bitmap.bytesPerRow * bitmap.pixelsHigh)
        }
        NSGraphicsContext.saveGraphicsState()
        NSGraphicsContext.current = context
        image.draw(in: NSRect(x: 0, y: 0, width: 48, height: 48))
        context.flushGraphics()
        NSGraphicsContext.restoreGraphicsState()
        guard let data = bitmap.representation(using: .png, properties: [:]) else { return nil }
        let preview = "data:image/png;base64," + data.base64EncodedString()
        portraitPreviewCache[url] = (changed, preview)
        return preview
    }

    private func openMM7Mods() {
        do {
            try FileManager.default.createDirectory(at: modRoot, withIntermediateDirectories: true)
            try createModGuideIfNeeded()
            if NSWorkspace.shared.open(modRoot) {
                sendState(message: "Opened MM7 mods. README.md describes supported local files and armor.tsv can hold up to 32 armor overrides.")
            } else {
                sendState(message: "Could not open the local MM7 mods folder in Finder.")
            }
        } catch {
            sendState(message: "Could not open MM7 mods folder: \(error.localizedDescription)")
        }
    }

    private func mm8HorseshoeSkillPointsEnabled() -> Bool {
        let key = "mods.mm8.horseshoeSkillPointChoice"
        return preferences.object(forKey: key) == nil || preferences.bool(forKey: key)
    }

    /**
     * Writes the MM8 gameplay choices Atlas owns into the profile's config, creating the file when missing.
     *
     * @param profilePath               The Atlas MM8 profile folder.
     */
    private func writeMM8GameplayConfig(_ profilePath: URL) throws {
        let configPath = profilePath.appendingPathComponent(GameBuild.mm8ConfigName)
        let contents = FileManager.default.fileExists(atPath: configPath.path) ? try String(contentsOf: configPath, encoding: .utf8) : ""
        let values = GameBuild.mm8GameplayConfig(monstersBlockingShots: preferences.bool(forKey: "mods.mm8.monstersBlockingShots"))
        let updated = GameBuild.settingConfigValues(values, section: "gameplay", in: contents)
        if updated != contents {
            try updated.write(to: configPath, atomically: true, encoding: .utf8)
        }
    }

    private func horseshoeSkillPointsEnabled(_ title: String) -> Bool {
        let key = "mods.\(title).horseshoeSkillPoints"
        return preferences.object(forKey: key) == nil || preferences.bool(forKey: key)
    }

    private func fortunesTurnEnabled(_ title: String) -> Bool {
        preferences.bool(forKey: "mods.\(title).chestReroll") || preferences.bool(forKey: "mods.\(title).monsterLootReroll")
    }

    private func setFortunesTurn(_ enabled: Bool, title: String) {
        preferences.set(enabled, forKey: "mods.\(title).chestReroll")
        preferences.set(enabled, forKey: "mods.\(title).monsterLootReroll")
        sendState(message: "Fortune's Turn is \(enabled ? "on" : "off") for the next \(title.uppercased()) launch.")
    }

    private func seedDragoonClassIconIfNeeded() throws {
        let destination = modRoot.appendingPathComponent("dragoon-class-icon.png")
        guard !FileManager.default.fileExists(atPath: destination.path),
              let source = Bundle.main.resourceURL?.appendingPathComponent("Atlas/dragoon-class-icon.png") else { return }
        try FileManager.default.copyItem(at: source, to: destination)
    }

    private func createModGuideIfNeeded() throws {
        let guide = modRoot.appendingPathComponent("README.md")
        guard !FileManager.default.fileExists(atPath: guide.path) else { return }
        let contents = """
        # Enroth Continuum MM7 local mods

        This folder is local to this Mac. It is not copied into game archives,
        saves, the Enroth Continuum repository, or cloud services. Enable
        **Private mods** in The Atlas before launching MM7 for these files to apply.

        ## Portraits

        Put a PNG for each party position at `portraits/<slot>/normal.png`, where
        `<slot>` is 1 through 4. Optional mood PNGs use the same folder, for
        example `portraits/1/talk.png` or `portraits/1/hurt.png`. Images must be
        PNG, 32 to 512 pixels on each side, and at most 4 MB. The Atelier can
        import and validate these files. Legacy `portrait-1.png` through
        `portrait-4.png` remain supported.

        ## Armor templates

        `armor.tsv` can contain up to 32 overrides. Each non-comment row has
        exactly three tab-separated fields: item ID, base AC, and bonus AC.
        Values must be armor item IDs and AC values from 0 through 100. Invalid
        rows cause the engine to ignore the whole file and retain original values.

        ```text
        # item_id<TAB>base_ac<TAB>bonus_ac
        66<TAB>20<TAB>3
        76<TAB>35<TAB>5
        ```

        Other files are currently ignored by the engine. Keep original game data
        and existing saves outside this folder.

        ## Gameplay toggles

        **All Artifacts + Storage** is controlled in The Atlas rather than by a
        file in this folder. On a Private mods MM7 launch it removes the normal
        cap on randomly spawnable artifacts and relics and excludes each one
        only after the party collects it. Castle Harmondale's existing chests
        remain the persistent storage location. It does not grant quest
        artifacts or add backpack slots.

        **Reroll chest loot** adds a small button only to MM7 chests with
        unclaimed random loot. It keeps authored items and the chest's possible
        treasure-level range. Taking or depositing an item ends rerolls for
        that chest. This toggle also applies on the next Private mods launch.

        **Reroll monster loot** is a separate MM7 option. Eligible random-loot
        corpses open a paused popup with Reroll and Take. Use the dice checkbox
        left of the first party portrait to switch the popup on or off during
        play. Monsters with carried or stored rewards use normal looting.
        """
        try contents.write(to: guide, atomically: true, encoding: .utf8)
    }

    private func choosePortrait(_ slot: Int, mood: String? = nil) {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.png]
        panel.canChooseDirectories = false
        panel.allowsMultipleSelection = false
        panel.message = "Choose a PNG \(mood ?? "normal") portrait for MM7 party member \(slot)."
        guard panel.runModal() == .OK, let source = panel.url else { return }
        do {
            guard let png = normalizedPortraitPNG(from: source) else {
                sendState(message: "Choose a valid PNG between 32 and 512 pixels in each dimension, under 4 MB.")
                return
            }
            let destination = portraitURL(slot, mood: mood)
            try FileManager.default.createDirectory(at: destination.deletingLastPathComponent(), withIntermediateDirectories: true)
            try png.write(to: destination, options: .atomic)
            sendState(message: "Portrait \(slot) \(mood ?? "normal") is ready for the next modded MM7 launch.")
        } catch {
            sendState(message: "Could not add portrait: \(error.localizedDescription)")
        }
    }

    private func normalizedPortraitPNG(from source: URL) -> Data? {
        guard let values = try? source.resourceValues(forKeys: [.fileSizeKey]),
              let size = values.fileSize, size > 0, size <= 4 * 1024 * 1024,
              let imageSource = CGImageSourceCreateWithURL(source as CFURL,
                  [kCGImageSourceShouldCache: false] as CFDictionary),
              (CGImageSourceGetType(imageSource) as String?) == UTType.png.identifier,
              let properties = CGImageSourceCopyPropertiesAtIndex(imageSource, 0, nil) as? [CFString: Any],
              let width = properties[kCGImagePropertyPixelWidth] as? Int,
              let height = properties[kCGImagePropertyPixelHeight] as? Int,
              (32...512).contains(width), (32...512).contains(height),
              let data = try? Data(contentsOf: source),
              let image = NSBitmapImageRep(data: data),
              let png = image.representation(using: .png, properties: [:]),
              png.count <= 4 * 1024 * 1024 else { return nil }
        return png
    }

    private func importPortraitFolder(_ slot: Int) {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.allowsMultipleSelection = false
        panel.message = "Choose a folder of named MM7 mood PNGs for party member \(slot)."
        guard panel.runModal() == .OK, let folder = panel.url else { return }
        do {
            let names = try FileManager.default.contentsOfDirectory(atPath: folder.path)
            let lookup = Dictionary(names.map { ($0.lowercased(), $0) }, uniquingKeysWith: { first, _ in first })
            let targetFolder = modRoot.appendingPathComponent("portraits/\(slot)", isDirectory: true)
            var imported = 0
            var rejected = 0
            for mood in portraitMoods {
                guard let name = lookup["\(mood).png"] else { continue }
                let source = folder.appendingPathComponent(name)
                guard let png = normalizedPortraitPNG(from: source) else { rejected += 1; continue }
                do {
                    try FileManager.default.createDirectory(at: targetFolder, withIntermediateDirectories: true)
                    try png.write(to: targetFolder.appendingPathComponent("\(mood).png"), options: .atomic)
                    imported += 1
                } catch {
                    rejected += 1
                }
            }
            sendState(message: "Imported \(imported) mood PNGs for party member \(slot). \(rejected) invalid files skipped. Changes apply next launch.")
        } catch {
            sendState(message: "Could not import portrait folder: \(error.localizedDescription)")
        }
    }

    private func clearPortrait(_ slot: Int, mood: String? = nil) {
        do {
            let destination = portraitURL(slot, mood: mood)
            if FileManager.default.fileExists(atPath: destination.path) {
                try FileManager.default.removeItem(at: destination)
            }
            sendState(message: "Portrait \(slot) \(mood ?? "normal") cleared for the next MM7 launch.")
        } catch {
            sendState(message: "Could not remove portrait: \(error.localizedDescription)")
        }
    }

    private func saveArmor(_ action: String) {
        let fields = action.split(separator: ":", omittingEmptySubsequences: false)
        guard fields.count == 4, let id = Int(fields[1]), let base = Int(fields[2]), let bonus = Int(fields[3]),
              (66...78).contains(id), (0...100).contains(base), (0...100).contains(bonus) else {
            sendState(message: "Armor needs an item from the list and AC values from 0 to 100.")
            return
        }
        do {
            try FileManager.default.createDirectory(at: modRoot, withIntermediateDirectories: true)
            try "# item_id\tbase_ac\tbonus_ac\n\(id)\t\(base)\t\(bonus)\n"
                .write(to: modRoot.appendingPathComponent("armor.tsv"), atomically: true, encoding: .utf8)
            preferences.set(id, forKey: "mods.mm7.armor.id")
            preferences.set(base, forKey: "mods.mm7.armor.base")
            preferences.set(bonus, forKey: "mods.mm7.armor.bonus")
            preferences.set(true, forKey: "mods.mm7.armor.saved")
            sendState(message: "Armor template \(id) will use AC \(base) + \(bonus) on the next modded launch. Every copy changes.")
        } catch {
            sendState(message: "Could not save armor values: \(error.localizedDescription)")
        }
    }

    private func clearArmor() {
        do {
            let file = modRoot.appendingPathComponent("armor.tsv")
            if FileManager.default.fileExists(atPath: file.path) {
                try FileManager.default.removeItem(at: file)
            }
            preferences.removeObject(forKey: "mods.mm7.armor.saved")
            preferences.removeObject(forKey: "mods.mm7.armor.id")
            preferences.removeObject(forKey: "mods.mm7.armor.base")
            preferences.removeObject(forKey: "mods.mm7.armor.bonus")
            sendState(message: "Original armor AC will apply on the next MM7 launch.")
        } catch {
            sendState(message: "Could not remove armor override: \(error.localizedDescription)")
        }
    }

    private func backupSaves() {
        guard let profilePath = resolvedUserPath() else {
            sendState(message: "The disposable MM7 profile is invalid; saves were not backed up.")
            return
        }
        let source = profilePath.appendingPathComponent("saves", isDirectory: true)
        guard FileManager.default.fileExists(atPath: source.path) else {
            sendState(message: "There are no saves to back up yet.")
            return
        }
        let stamp = ISO8601DateFormatter().string(from: Date()).replacingOccurrences(of: ":", with: "-")
        let destination = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/Enroth Continuum/Backups/MM7-\(stamp)", isDirectory: true)
        do {
            try FileManager.default.createDirectory(at: destination.deletingLastPathComponent(), withIntermediateDirectories: true)
            try FileManager.default.copyItem(at: source, to: destination)
            sendState(message: "Saved a local MM7 backup in Enroth Continuum/Backups.")
        } catch {
            sendState(message: "Backup failed: \(error.localizedDescription)")
        }
    }

    private func showError(_ text: String) {
        let alert = NSAlert()
        alert.messageText = text
        alert.runModal()
    }
}

@main
struct AtlasEntry {
    static func main() {
        let app = NSApplication.shared
        let delegate = AtlasApp()
        app.delegate = delegate
        app.setActivationPolicy(.regular)
        app.run()
    }
}
