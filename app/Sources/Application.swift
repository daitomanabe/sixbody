import AppKit
import SwiftUI
import UniformTypeIdentifiers

enum AppInfo {
    static let version = "0.2.0"
    static let build = "1"
    static let identifier = "ws.daito.sixbody"
}

@main
@MainActor
struct SixbodyApp {
    static func main() {
        let args = CommandLine.arguments
        if args.dropFirst() == ["--version"] {
            print("SIXBODY \(AppInfo.version)")
            return
        }
        let screenshot = args.count == 3 && args[1] == "--verify-ui" ? URL(filePath: args[2]) : nil
        if args.dropFirst().contains("--verify-ui") && screenshot == nil {
            fputs("Usage: SIXBODY --verify-ui screenshot.png\n", stderr)
            exit(2)
        }
        let app = NSApplication.shared
        let delegate = AppDelegate(screenshot: screenshot)
        app.delegate = delegate
        app.setActivationPolicy(screenshot == nil ? .regular : .accessory)
        withExtendedLifetime(delegate) { app.run() }
    }
}

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuItemValidation {
    private let model: StudioModel
    private let screenshot: URL?
    private var window: NSWindow?
    private var activity: NSObjectProtocol?

    init(screenshot: URL?) {
        self.screenshot = screenshot
        model = StudioModel(persist: screenshot == nil)
    }

    func applicationWillFinishLaunching(_ notification: Notification) {
        buildMenus()
        NSApp.appearance = NSAppearance(named: .darkAqua)
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        activity = ProcessInfo.processInfo.beginActivity(
            options: [.userInitiatedAllowingIdleSystemSleep, .latencyCritical],
            reason: "Render SIXBODY previews and exports while its window is hidden"
        )
        let view = StudioView(model: model, openAudio: { [weak self] in self?.chooseAudio() },
                              saveWAV: { [weak self] in self?.chooseDestination() })
        let width = screenshot == nil ? 1180 : 1000
        let height = screenshot == nil ? 780 : 728
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: width, height: height),
                              styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered, defer: false)
        window.isReleasedWhenClosed = false
        window.title = "SIXBODY"
        window.contentView = NSHostingView(rootView: view)
        window.contentMinSize = NSSize(width: 1000, height: 728)
        if screenshot == nil {
            // Restores the last frame when one is saved; centers only the first time.
            let hasSavedFrame = UserDefaults.standard.string(forKey: "NSWindow Frame SIXBODYMain") != nil
            window.setFrameAutosaveName("SIXBODYMain")
            if !hasSavedFrame { window.center() }
        } else {
            window.center()
        }
        self.window = window

        if let screenshot {
            Task { await runDiagnostics(screenshot: screenshot, window: window) }
        } else if NSApp.isActive {
            window.makeKeyAndOrderFront(nil)
        } else {
            window.orderBack(nil)
        }
    }

    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows: Bool) -> Bool {
        // This delegate method handles the user's Dock reopen action.
        if screenshot == nil { window?.makeKeyAndOrderFront(nil) }
        return true
    }

    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        guard model.exporting else { return .terminateNow }
        model.onExportFinished = { sender.reply(toApplicationShouldTerminate: true) }
        return .terminateLater
    }

    func applicationWillTerminate(_ notification: Notification) {
        model.saveSessionNow()
        if let activity { ProcessInfo.processInfo.endActivity(activity) }
    }

    private func buildMenus() {
        let main = NSMenu()
        func addMenu(_ title: String) -> NSMenu {
            let item = NSMenuItem()
            let menu = NSMenu(title: title)
            item.submenu = menu
            main.addItem(item)
            return menu
        }
        let app = addMenu("SIXBODY")
        app.addItem(withTitle: "About SIXBODY", action: #selector(NSApplication.orderFrontStandardAboutPanel(_:)),
                    keyEquivalent: "")
        app.addItem(.separator())
        app.addItem(withTitle: "Hide SIXBODY", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
        let hideOthers = app.addItem(withTitle: "Hide Others", action: #selector(NSApplication.hideOtherApplications(_:)),
                                     keyEquivalent: "h")
        hideOthers.keyEquivalentModifierMask = [.command, .option]
        app.addItem(withTitle: "Show All", action: #selector(NSApplication.unhideAllApplications(_:)), keyEquivalent: "")
        app.addItem(.separator())
        app.addItem(withTitle: "Quit SIXBODY", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")

        let file = addMenu("File")
        file.addItem(withTitle: "Open Audio…", action: #selector(chooseAudio), keyEquivalent: "o").target = self
        file.addItem(withTitle: "Export WAV…", action: #selector(chooseDestination), keyEquivalent: "s").target = self
        file.addItem(.separator())
        file.addItem(withTitle: "Close Window", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")

        let edit = addMenu("Edit")
        edit.addItem(withTitle: "Undo", action: NSSelectorFromString("undo:"), keyEquivalent: "z")
        let redo = edit.addItem(withTitle: "Redo", action: NSSelectorFromString("redo:"), keyEquivalent: "z")
        redo.keyEquivalentModifierMask = [.command, .shift]
        edit.addItem(.separator())
        edit.addItem(withTitle: "Cut", action: #selector(NSText.cut(_:)), keyEquivalent: "x")
        edit.addItem(withTitle: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
        edit.addItem(withTitle: "Paste", action: #selector(NSText.paste(_:)), keyEquivalent: "v")
        edit.addItem(withTitle: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
        edit.addItem(.separator())
        let copyCLI = edit.addItem(withTitle: "Copy CLI Command", action: #selector(copyCLICommand), keyEquivalent: "c")
        copyCLI.keyEquivalentModifierMask = [.command, .option]
        copyCLI.target = self

        let signal = addMenu("Signal")
        let mute = signal.addItem(withTitle: "Unmute", action: #selector(toggleMute), keyEquivalent: "m")
        mute.keyEquivalentModifierMask = [.command, .shift]
        mute.target = self
        signal.addItem(.separator())
        for index in 0..<channelCount {
            let item = signal.addItem(withTitle: channelNames[index], action: #selector(selectChannel(_:)),
                                      keyEquivalent: String(index + 1))
            item.tag = index
            item.target = self
        }
        signal.addItem(.separator())
        signal.addItem(withTitle: "Reset Channel", action: #selector(resetChannel), keyEquivalent: "").target = self
        signal.addItem(withTitle: "Reset All Channels…", action: #selector(resetAllChannels), keyEquivalent: "").target = self

        let windowMenu = addMenu("Window")
        windowMenu.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
        windowMenu.addItem(withTitle: "Zoom", action: #selector(NSWindow.performZoom(_:)), keyEquivalent: "")
        windowMenu.addItem(.separator())
        windowMenu.addItem(withTitle: "SIXBODY", action: #selector(showMainWindow), keyEquivalent: "0").target = self
        NSApp.windowsMenu = windowMenu
        NSApp.mainMenu = main
    }

    func validateMenuItem(_ menuItem: NSMenuItem) -> Bool {
        let action = menuItem.action
        if action == #selector(showMainWindow) { return true }
        if action == #selector(toggleMute) { menuItem.title = model.settings.muted ? "Unmute" : "Mute" }
        if action == #selector(selectChannel(_:)) { menuItem.state = model.selected == menuItem.tag ? .on : .off }
        guard window?.isVisible == true && window?.attachedSheet == nil else { return false }
        if action == #selector(chooseDestination) { return model.canExport }
        if action == #selector(copyCLICommand) { return model.settings.validationMessage == nil }
        return true
    }

    @objc private func showMainWindow() { window?.makeKeyAndOrderFront(nil) }

    @objc private func toggleMute() { model.settings.muted.toggle() }

    @objc private func selectChannel(_ sender: NSMenuItem) { model.selected = sender.tag }

    @objc private func resetChannel() { model.resetSelected() }

    @objc private func resetAllChannels() {
        guard let window, window.attachedSheet == nil else { return }
        let alert = NSAlert()
        alert.messageText = "Reset all channels?"
        alert.informativeText = "All six channels return to their default oscillator and signal-path settings."
        alert.addButton(withTitle: "Reset All")
        alert.addButton(withTitle: "Cancel")
        alert.beginSheetModal(for: window) { [weak self] response in
            if response == .alertFirstButtonReturn { self?.model.resetAll() }
        }
    }

    @objc private func copyCLICommand() {
        guard let command = CLICommand.build(model.settings, wavSeconds: model.duration) else { return }
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(command, forType: .string)
        model.showNotice("Copied CLI command")
    }

    @objc private func chooseAudio() {
        guard let window, window.attachedSheet == nil else { return }
        let panel = NSOpenPanel()
        panel.title = "Open audio file"
        panel.message = "Choose \(audioFormatsText)."
        panel.canChooseDirectories = false
        panel.beginSheetModal(for: window) { [weak self] response in
            if response == .OK, let url = panel.url { self?.model.selectFile(url) }
        }
    }

    @objc private func chooseDestination() {
        guard model.canExport, let window, window.attachedSheet == nil else { return }
        guard model.settings.muted else { presentSavePanel(); return }
        let alert = NSAlert()
        alert.messageText = "Output is muted"
        alert.informativeText = "A WAV exported now would be silent. Unmute to export the simulated signal."
        alert.addButton(withTitle: "Unmute and Export…")
        alert.addButton(withTitle: "Export Silent WAV…")
        alert.addButton(withTitle: "Cancel")
        alert.beginSheetModal(for: window) { [weak self] response in
            guard let self else { return }
            switch response {
            case .alertFirstButtonReturn:
                self.model.settings.muted = false
                DispatchQueue.main.async { self.presentSavePanel() }
            case .alertSecondButtonReturn:
                DispatchQueue.main.async { self.presentSavePanel() }
            default: break
            }
        }
    }

    private func presentSavePanel() {
        guard let window, window.attachedSheet == nil else { return }
        let panel = NSSavePanel()
        panel.title = "Export six-channel WAV"
        panel.allowedContentTypes = [.wav]
        panel.nameFieldStringValue = "SIXBODY.wav"
        panel.beginSheetModal(for: window) { [weak self] response in
            guard response == .OK, let url = panel.url, let self else { return }
            Task { await self.model.export(to: url) }
        }
    }

    private func runDiagnostics(screenshot: URL, window: NSWindow) async {
        do {
            let quit = NSApp.mainMenu?.items.first?.submenu?.items.first { $0.keyEquivalent == "q" }
            try require(quit?.action == #selector(NSApplication.terminate(_:)) &&
                        quit?.keyEquivalentModifierMask.contains(.command) == true, "Quit menu")
            try require(activity != nil && !window.isVisible && !window.isKeyWindow, "passive window and activity")
            try await waitForPreview()
            try require(model.settings.muted && model.preview?.traces.allSatisfy { $0.peak == 0 } == true,
                        "startup mute")

            var settings = model.settings
            settings.source = .impulse
            settings.muted = false
            settings.channels[0].delay = 0.5
            settings.channels[0].inverted = true
            settings.channels[0].fir = "1, 0.5"
            model.settings = settings
            try await waitForPreview()
            let first = model.preview?.traces[0].samples ?? []
            try require(first.count > 1 && first[0] < -0.1 && first[1] < first[0], "first channel signal")
            try require(model.preview?.traces[1].samples[1] == 0.25 && model.preview?.traces[1].samples[0] == 0,
                        "second channel routing")

            try require(CLICommand.build(model.settings, wavSeconds: model.duration) ==
                        "./build/sixbody-sim --demo impulse --frames 96000 --unmute --delay-samples 1 0.5 --polarity 1 -1 --fir 1 1,0.5 --output sixbody.wav",
                        "CLI command")
            model.previewFrames = 64
            try await waitForPreview()
            try require(model.preview?.frames == 64, "64-frame preview")
            model.previewFrames = defaultPreviewFrames
            try await waitForPreview()

            model.settings.telemetry = .missing
            try await waitForPreview()
            try require(model.preview?.fault == "missing_telemetry" &&
                        model.preview?.traces.allSatisfy { $0.peak == 0 } == true && !model.canExport,
                        "fault mute and export state")
            model.settings.telemetry = .nominal
            try await waitForPreview()

            let directory = FileManager.default.temporaryDirectory.appending(path: UUID().uuidString, directoryHint: .isDirectory)
            try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: false)
            defer { try? FileManager.default.removeItem(at: directory) }
            let wav = directory.appending(path: "hidden-render.wav")
            await model.export(to: wav, frames: 10)
            let data = try Data(contentsOf: wav)
            try require(data.count == 320 && data.prefix(4) == Data("RIFF".utf8), "hidden export WAVE")
            let expected: [Float] = (0..<60).map { sample in
                switch sample {
                case 7, 14, 21, 28, 35: 0.25
                default: 0
                }
            }
            let payload = data.dropFirst(80).withUnsafeBytes { bytes in
                (0..<60).map { Float(bitPattern: bytes.loadUnaligned(fromByteOffset: $0 * 4, as: UInt32.self).littleEndian) }
            }
            // Channel 0 uses the band-limited fractional delay (ripple around the impulse); the integer-delay channels stay exact.
            let others = (0..<60).filter { $0 % 6 != 0 }.allSatisfy { payload[$0] == expected[$0] }
            try require(others && payload[0] < -0.1 && payload[6] < payload[0] && !window.isVisible && !window.isKeyWindow, "hidden export sample values")

            let raw = directory.appending(path: "six-channel.f32")
            try Data(data.dropFirst(80)).write(to: raw)
            model.settings.channels[0] = ChannelSettings(0)
            model.selectFile(raw)
            try await waitForPreview()
            try require(model.preview?.frames == 10 && model.preview?.traces[0].samples[1] == payload[6] &&
                        model.preview?.traces[5].samples[5] == 0.25, "PCM import previews the original samples")

            model.selectFile(wav)
            try await waitForPreview()
            try require(model.preview?.frames == 10 && model.preview?.traces[0].samples[1] == payload[6] &&
                        model.preview?.traces[5].samples[5] == 0.25 && model.preview?.inputFormat == "wav/6ch/float32",
                        "WAV import previews the original samples")

            model.settings = SessionSettings()
            model.settings.muted = false
            try await waitForPreview()
            try require(model.preview?.traces.allSatisfy { $0.peak > 0.09 } == true, "sine preview")
            guard let content = window.contentView else { throw DiagnosticFailure("content view") }
            content.layoutSubtreeIfNeeded()
            content.displayIfNeeded()
            guard let bitmap = content.bitmapImageRepForCachingDisplay(in: content.bounds) else {
                throw DiagnosticFailure("snapshot context")
            }
            content.cacheDisplay(in: content.bounds, to: bitmap)
            guard let png = bitmap.representation(using: .png, properties: [:]) else {
                throw DiagnosticFailure("snapshot PNG")
            }
            try png.write(to: screenshot, options: .atomic)
            print("SIXBODY verified: muted startup, channel controls, fault mute, hidden 10-frame WAV export, PCM import, \(bitmap.pixelsWide)×\(bitmap.pixelsHigh) UI.")
        } catch {
            fputs("SIXBODY verification failed: \(error)\n", stderr)
            exit(1)
        }
        NSApp.terminate(nil)
    }

    private func waitForPreview() async throws {
        for _ in 0..<80 {
            if !model.pending { return }
            try await Task.sleep(for: .milliseconds(25))
        }
        throw DiagnosticFailure("render timed out")
    }

    private func require(_ success: Bool, _ message: String) throws {
        if !success { throw DiagnosticFailure(message) }
    }
}

private struct DiagnosticFailure: Error, CustomStringConvertible {
    let description: String
    init(_ description: String) { self.description = description }
}
