import AppKit
import CryptoKit
import SwiftUI

enum AppInfo {
    static let name = "Screamer"
    static let background = Color(red: 0.03, green: 0.05, blue: 0.12)
    static let accent = Color(red: 0.86, green: 0.20, blue: 0.09)
}

/// The games of the series. Each has a program of its own in the app, made from the user's copy.
enum Title: String, CaseIterable, Identifiable {
    case screamer1, screamer2, rally
    var id: Self { self }
    var name: String {
        switch self {
        case .screamer1: return "Screamer"
        case .screamer2: return "Screamer 2"
        case .rally: return "Screamer Rally"
        }
    }
    /// The program that tells a game's folder, and its SHA-256: the app only runs the version it was made from.
    var program: String {
        switch self {
        case .screamer1: return "STARTH.EXE"
        case .screamer2: return "S2_3DFX.EXE"
        case .rally: return "STRT3FX.EXE"
        }
    }
    var sha256: String {
        switch self {
        case .screamer1: return "1246afc95463f96598d5fee764fc99c847b6d3e0bf8ca2268bd362c664bb28a3"
        case .screamer2: return "e6c24c84650938f2baee5f4b571baa45bb09a93ba12dd24e3e1d2cefd9b6f3ec"
        case .rally: return "9eac6e12ab309389bdda019cfa695bfbbc791fbda1a4634464a444fce35165d1"
        }
    }
    var executable: URL { Bundle.main.bundleURL.appendingPathComponent("Contents/MacOS/" + rawValue) }
    var isBuilt: Bool { FileManager.default.isExecutableFile(atPath: executable.path) }
}

/// The games' folders, the settings and starting a game.
@MainActor
final class Launcher: ObservableObject {
    enum Files: Equatable {
        case notBuilt         // the app has no program for it
        case none             // folder not chosen yet
        case gone(String)     // chosen before, and not there now
        case unsupported(String)
        case found(URL)       // the shared version: right, but not converted for this computer yet
        case ready(URL)
    }

    @Published private(set) var files = Files.none
    @Published private(set) var running = false
    /// How far the conversion of a game is (0...1), and what it is doing.
    @Published private(set) var progress: (Double, String)?
    private var converting: Process?
    private var stopped = false     // the player cancelled the conversion
    @Published var error: String?
    @Published var settings: Settings
    /// The connected controllers, while the controller's page is shown.
    @Published private(set) var pads: [Pad] = []
    private var padList: Process?, padInput: Pipe?, padsWanted = false

    /// The folder that another launcher wants everything kept in (RecompLauncher sets it).
    nonisolated static let launcherData = ProcessInfo.processInfo.environment["RECOMPLAUNCHER_DATA"].flatMap { $0.isEmpty ? nil : $0 }
    nonisolated static let support: URL = {
        let env = ProcessInfo.processInfo.environment
        let url = (env["SCREAMER_SUPPORT"] ?? launcherData).map { URL(fileURLWithPath: $0, isDirectory: true) }
            ?? FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent(AppInfo.name)
        try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        return url
    }()
    nonisolated static let iniURL = support.appendingPathComponent("Screamer.ini")
    nonisolated static let log = launcherData != nil || ProcessInfo.processInfo.environment["SCREAMER_SUPPORT"] != nil ? support.appendingPathComponent("game.log") : FileManager.default.urls(for: .libraryDirectory, in: .userDomainMask)[0]
        .appendingPathComponent("Logs/\(AppInfo.name)/game.log")
    /// The shared version holds no game code: `convert` makes it from the player's copy (convert/), into this folder.
    nonisolated static let converter = Bundle.main.bundleURL.appendingPathComponent("Contents/MacOS/convert")
    nonisolated static let isShared = FileManager.default.isExecutableFile(atPath: converter.path)
    nonisolated static let converted = support.appendingPathComponent("Converted", isDirectory: true)
    /// Made by this version of the converter?
    nonisolated static func isConverted(_ title: Title) -> Bool {
        let stamp = Bundle.main.object(forInfoDictionaryKey: "ConverterStamp") as? String ?? "?"
        let made = try? String(contentsOf: converted.appendingPathComponent(title.rawValue + ".made"), encoding: .utf8)
        return made?.hasPrefix(stamp + " ") == true && ["code", "bin"].allSatisfy { FileManager.default.fileExists(atPath: converted.appendingPathComponent(title.rawValue + "." + $0).path) }
    }
    /// Where the converter found the game when that is deeper inside the copy, as in GOG's Mac app: two lines, the copy and the folder.
    nonisolated static func note(_ title: Title) -> URL { converted.appendingPathComponent(title.rawValue + ".from") }
    nonisolated static func deeper(_ copy: String?, _ title: Title) -> String? {
        let lines = ((try? String(contentsOf: note(title), encoding: .utf8)) ?? "").split(separator: "\n").map(String.init)
        return lines.count == 2 && lines[0] == copy.map { URL(fileURLWithPath: $0).path } ? lines[1] : nil
    }
    /// The folder to play from when the player's copy is `copy` (a folder, or something the converter has unpacked).
    nonisolated static func playFolder(_ copy: String?, _ title: Title) -> String? {
        [copy, deeper(copy, title), converted.appendingPathComponent(title.rawValue).path].compactMap { $0 }
            .first { if case .ready = check(URL(fileURLWithPath: $0, isDirectory: true), title) { return true } else { return false } }
    }
    var saves: URL { Self.support.appendingPathComponent(settings.title.name) }

    private(set) static weak var current: Launcher?

    init() {
        settings = Settings(IniFile(url: Self.iniURL))
        Self.current = self
        checkFolder()
    }

    var canPlay: Bool { if case .ready = files { return true } else { return false } }

    // MARK: The game folder

    func checkFolder() {
        let title = settings.title
        guard title.isBuilt else { files = .notBuilt; return }
        guard let path = settings.folders[title] ?? Self.guess(title) else { files = .none; return }
        let folder = URL(fileURLWithPath: path, isDirectory: true)
        files = Self.find(title.program, in: folder) == nil ? .gone(path) : Self.check(folder, title)
        if case .ready = files, settings.folders[title] == nil { settings.folders[title] = path }
        if Self.isShared, case .ready(let url) = files, !Self.isConverted(title) { files = .found(url) }
    }

    /// A folder with the game's name beside the app, where the app was built, or beside the other game's folder.
    nonisolated static func guess(_ title: Title) -> String? {
        let ini = Settings(IniFile(url: iniURL))
        let built = (Bundle.main.object(forInfoDictionaryKey: "GameFolders") as? String).map { URL(fileURLWithPath: $0, isDirectory: true) }
        let places = [Bundle.main.bundleURL.deletingLastPathComponent(), built].compactMap { $0 }
            + ini.folders.values.map { URL(fileURLWithPath: $0).deletingLastPathComponent() }
        return places.map { $0.appendingPathComponent(title.name) }
            .first { if case .ready = check($0, title) { return true } else { return false } }?.path ?? (isShared ? playFolder(nil, title) : nil)
    }

    func chooseFolder() {
        let panel = NSOpenPanel()
        panel.message = !Self.isShared ? "Choose your \(settings.title.name) folder (the one with \(settings.title.program))"
            : settings.title == .rally ? "Choose your Screamer Rally: its CD image (.cue, .iso), a zip, or the installed game with the CD image in it"
            : "Choose your \(settings.title.name): the installed GOG game (folder or Mac app), or a zip of it"
        panel.prompt = "Choose"
        panel.canChooseDirectories = true
        panel.canChooseFiles = Self.isShared
        if panel.runModal() == .OK, let url = panel.url { use(url) }
    }

    /// Takes the folder, or the one inside it that holds a game. A wrong one never replaces a working one.
    func use(_ chosen: URL) {
        guard !running, progress == nil else { return }
        error = nil
        if Self.isShared {
            // a game's folder selects its game; anything else is looked through for the game shown
            if let title = Title.allCases.first(where: { if case .ready = Self.check(chosen, $0) { return true } else { return false } }) { settings.title = title }
            convert(chosen)
            return
        }
        let fm = FileManager.default
        var isFolder: ObjCBool = false
        fm.fileExists(atPath: chosen.path, isDirectory: &isFolder)
        let top = isFolder.boolValue ? chosen : chosen.deletingLastPathComponent()
        let inside = ((try? fm.contentsOfDirectory(at: top, includingPropertiesForKeys: [.isDirectoryKey],
                                                   options: .skipsHiddenFiles)) ?? [])
            .filter { (try? $0.resourceValues(forKeys: [.isDirectoryKey]))?.isDirectory == true }
        // the game shown first, then the others: a dropped folder selects its game
        let titles = [settings.title] + Title.allCases.filter { $0 != settings.title }
        var why: String?
        for title in titles where title.isBuilt {
            for folder in [top] + inside where Self.find(title.program, in: folder) != nil {
                switch Self.check(folder, title) {
                case .ready:
                    settings.folders[title] = folder.path
                    settings.title = title
                    saveSettings()
                    checkFolder()
                    return
                case .unsupported(let text): why = why ?? text
                default: break
                }
            }
        }
        error = why ?? "“\(top.lastPathComponent)” is not a \(settings.title.name) folder: it has no \(settings.title.program)."
    }

    /// The file with this name, whatever the case of its name on this disk.
    nonisolated static func find(_ name: String, in folder: URL) -> URL? {
        let exact = folder.appendingPathComponent(name)
        if FileManager.default.fileExists(atPath: exact.path) { return exact }
        return (try? FileManager.default.contentsOfDirectory(atPath: folder.path))?
            .first { $0.caseInsensitiveCompare(name) == .orderedSame }.map { folder.appendingPathComponent($0) }
    }

    nonisolated static func check(_ folder: URL, _ title: Title) -> Files {
        guard let url = find(title.program, in: folder), let data = try? Data(contentsOf: url) else {
            return .unsupported("“\(folder.lastPathComponent)” is incomplete: \(title.program) is missing.")
        }
        guard SHA256.hash(data: data).map({ String(format: "%02x", $0) }).joined() == title.sha256 else {
            return .unsupported("“\(folder.lastPathComponent)” is another version of \(title.name) (\(title.program) differs). "
                + "This app only runs the version it was built from.")
        }
        guard find("GFX", in: folder) != nil, find("DATA", in: folder) != nil else {
            return .unsupported("“\(folder.lastPathComponent)” is incomplete: its GFX or DATA folder is missing.")
        }
        if let why = noCD(folder, title) { return .unsupported(why) }
        return .ready(folder)
    }

    /// Screamer and Screamer 2 ask for their CD, as Rally does (which the converter sees to): is there an image the game's program will find (runtime/cd.c)?
    /// Nil when there is one, else what to tell the player.
    nonisolated static func noCD(_ folder: URL, _ title: Title) -> String? {
        guard title != .rally else { return nil }
        for name in (try? FileManager.default.contentsOfDirectory(atPath: folder.path)) ?? [] {
            let sheet = folder.appendingPathComponent(name)
            guard ["cue", "dat", "inst"].contains(sheet.pathExtension.lowercased()), let size = try? sheet.resourceValues(forKeys: [.fileSizeKey]).fileSize, size < 8192,
                  let data = try? Data(contentsOf: sheet) else { continue }
            let text = String(decoding: data, as: UTF8.self)
            guard let file = text.range(of: "FILE"), let open = text.range(of: "\"", range: file.upperBound..<text.endIndex),
                  let close = text.range(of: "\"", range: open.upperBound..<text.endIndex), text.range(of: "TRACK", range: close.upperBound..<text.endIndex) != nil else { continue }
            let image = text[open.upperBound..<close.lowerBound].split(separator: "\\").last.map(String.init) ?? ""
            if !image.isEmpty, find(image, in: folder) != nil { return nil }
        }
        return "“\(folder.lastPathComponent)” is incomplete: its CD image is missing, and the game asks for its CD. "
            + "Choose the whole installed GOG game, with \(title == .screamer1 ? "SCREAM.GOG and SCREAM.DAT" : "GAME.GOG and GAME.DAT")."
    }

    func showSaves() {
        try? FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
        NSWorkspace.shared.open(saves)
    }

    func saveSettings() {
        var ini = IniFile(url: Self.iniURL)
        settings.write(to: &ini)
        do { try ini.save() } catch { self.error = "Couldn’t save settings: \(error.localizedDescription)" }
    }

    func arguments(for folder: URL) -> [String] {
        var a = ["--game", folder.path, "--save", saves.path, "--log", Self.log.path, "--fps", settings.smooth ? "60" : "original"]
        if Self.isShared { a += ["--image", Self.converted.appendingPathComponent(settings.title.rawValue + ".bin").path] }
        if settings.upscale { a.append("--upscale") }
        if settings.buttons != Settings.originalButtons { a += ["--pad", settings.padArgument] }
        if let pad = settings.pad { a += ["--controller", pad.id] }
        if settings.fullscreen {
            a += ["--fullscreen", "--aspect", settings.widescreen ? "screen" : "4:3"]
        } else {
            a += ["--window", settings.windowSize.argument, "--aspect", settings.shape.rawValue]
        }
        // a test starts the packaged app unseen (tests/app_test.sh)
        if let extra = ProcessInfo.processInfo.environment["SCREAMER_ARGS"] { a += extra.split(separator: " ").map(String.init) }
        return a
    }

    // MARK: The shared version: converting a game

    private func converterProcess(_ copy: URL) -> Process {
        let process = Process()
        process.executableURL = Self.converter
        process.arguments = [settings.title.rawValue, copy.path, Self.converted.path]
        return process
    }

    /// Makes the shown game's program from the player's copy. A copy that doesn't fit never replaces a working one.
    func convert(_ copy: URL) {
        guard Self.isShared, converting == nil, !running else { return }
        let title = settings.title, process = converterProcess(copy), output = Pipe(), errors = Pipe()
        if Self.find(title.program, in: copy) != nil, let why = Self.noCD(copy, title) { error = why; return }
        process.standardOutput = output
        process.standardError = errors
        (error, progress, converting, stopped) = (nil, (0, "Checking your copy"), process, false)
        do { try process.run() } catch {
            (progress, converting) = (nil, nil)
            self.error = "Couldn’t start the conversion: \(error.localizedDescription)"
            return
        }
        Task.detached {
            var folder: String?
            do {
                for try await line in output.fileHandleForReading.bytes.lines {
                    if line.hasPrefix("folder ") { folder = String(line.dropFirst(7)) }
                    let part = line.split(separator: " ", maxSplits: 2)
                    if part.count == 3, part[0] == "progress", let done = Double(part[1]) {
                        await MainActor.run { if self.converting === process { self.progress = (done, String(part[2])) } }
                    }
                }
            } catch {}
            let why = String(decoding: errors.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
            process.waitUntilExit()
            let ok = process.terminationReason == .exit && process.terminationStatus == 0
            await MainActor.run { [folder] in
                (self.progress, self.converting) = (nil, nil)
                if ok, let folder, let why = Self.noCD(URL(fileURLWithPath: folder), title) { self.error = why }
                else if ok, let folder { self.settings.folders[title] = folder; self.saveSettings() }
                else if !self.stopped {       // it gave a reason, or it crashed
                    self.error = why.range(of: "error: ").map { String(why[$0.upperBound...]).trimmingCharacters(in: .whitespacesAndNewlines) + "." } ?? "The conversion stopped unexpectedly."
                }
                self.checkFolder()
            }
        }
    }

    func stopConverting() { stopped = true; converting?.terminate() }

    /// Without a window: another launcher asks for the game. Nil when it worked, else the reason.
    func convertNow(_ copy: URL) -> String? {
        if Self.find(settings.title.program, in: copy) != nil, let why = Self.noCD(copy, settings.title) { return why }
        let process = converterProcess(copy), output = Pipe(), errors = Pipe()
        process.standardOutput = output
        process.standardError = errors
        guard (try? process.run()) != nil else { return "Couldn’t start the conversion." }
        var heard = Data(), folder: String?
        while case let more = output.fileHandleForReading.availableData, !more.isEmpty {        // its progress lines go to the caller
            FileHandle.standardOutput.write(more)
            heard.append(more)
        }
        for line in String(decoding: heard, as: UTF8.self).split(separator: "\n") where line.hasPrefix("folder ") { folder = String(line.dropFirst(7)) }
        let why = String(decoding: errors.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        process.waitUntilExit()
        if process.terminationStatus == 0, let folder {
            if let why = Self.noCD(URL(fileURLWithPath: folder), settings.title) { return why }
            try? "\(copy.path)\n\(folder)\n".write(to: Self.note(settings.title), atomically: true, encoding: .utf8)
        }
        if process.terminationStatus == 0 { return nil }
        let reason = why.replacingOccurrences(of: "error: ", with: "").trimmingCharacters(in: .whitespacesAndNewlines)
        return reason.isEmpty ? "The conversion stopped unexpectedly." : reason
    }

    // MARK: Controllers

    func watchPads(_ on: Bool) {
        padsWanted = on
        if on { startPads() } else { stopPads() }
    }

    /// A game's program tells which controllers it sees, so that both mean the same ones. It ends when its input is closed.
    private func startPads() {
        guard padList == nil, !running, let title = Title.allCases.first(where: \.isBuilt) else { return }
        let process = Process(), input = Pipe(), output = Pipe()
        process.executableURL = title.executable
        process.arguments = ["--pads"]
        process.standardInput = input
        process.standardOutput = output
        process.standardError = FileHandle.nullDevice
        guard (try? process.run()) != nil else { return }
        (padList, padInput) = (process, input)
        // (the handler's calls come one after the other)
        final class Text: @unchecked Sendable { var data = Data() }
        let text = Text()
        output.fileHandleForReading.readabilityHandler = { [weak self, weak process] handle in
            let more = handle.availableData
            if more.isEmpty { handle.readabilityHandler = nil; return }
            text.data.append(more)
            while let end = text.data.range(of: Data("\n.\n".utf8)) ?? (text.data.starts(with: Data(".\n".utf8)) ? text.data.startIndex..<text.data.startIndex + 2 : nil) {
                let list = String(decoding: text.data[..<end.lowerBound], as: UTF8.self).split(separator: "\n").compactMap { line -> Pad? in
                    let part = line.split(separator: "\t", maxSplits: 1).map(String.init)
                    return part.count == 2 ? Pad(id: part[0], name: part[1]) : nil
                }
                text.data = Data(text.data[end.upperBound...])
                Task { @MainActor in if let self, let process, self.padList === process { self.pads = list } }
            }
        }
    }

    private func stopPads() {
        try? padInput?.fileHandleForWriting.close()
        (padList, padInput) = (nil, nil)
    }

    /// The connected ones, and the chosen one even when it isn't.
    var padChoices: [Pad] {
        guard let chosen = settings.pad, !pads.contains(where: { $0.id == chosen.id }) else { return pads }
        return pads + [Pad(id: chosen.id, name: chosen.name + (padList == nil ? "" : " (not connected)"))]
    }

    func choosePad(_ id: String) {
        if id.isEmpty { settings.pad = nil } else if id != settings.pad?.id { settings.pad = pads.first { $0.id == id } }
    }

    func play() {
        guard !running, progress == nil else { return }
        checkFolder() // its drive may be gone since
        guard case .ready(let folder) = files else { return }
        saveSettings()
        error = nil
        try? FileManager.default.createDirectory(at: Self.log.deletingLastPathComponent(), withIntermediateDirectories: true)
        let process = Process()
        process.executableURL = settings.title.executable
        process.arguments = arguments(for: folder)
        process.terminationHandler = { finished in
            let crashed = finished.terminationReason == .uncaughtSignal || finished.terminationStatus != 0
            Task { @MainActor in self.gameEnded(crashed: crashed) }
        }
        do {
            try process.run()
            running = true
            stopPads()
            // The game has its own Dock icon while it runs.
            NSApp?.windows.forEach { $0.orderOut(nil) }
            NSApp?.setActivationPolicy(.accessory)
        } catch {
            self.error = "Couldn’t start the game: \(error.localizedDescription)"
        }
    }

    /// Back to the launcher after a game, to choose the other one or to quit.
    private func gameEnded(crashed: Bool) {
        running = false
        if padsWanted { startPads() }
        checkFolder()
        error = crashed ? "The game stopped unexpectedly. Its log is in the Logs folder." : nil
#if !LAUNCHER_TEST // tests/launcher_test.swift runs unseen
        NSApp.setActivationPolicy(.regular)
        NSApp.windows.first { $0.canBecomeMain }?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
#endif
    }
}

/// Started by another launcher (recomplauncher.json): --play=screamer1|screamer2|rally --game=FOLDER starts that game at once, without
/// the window. The settings are those of Screamer.ini, which is only read.
@MainActor
enum Direct {
    /// This launcher's own exit code for a game that can't be started; recomplauncher.json explains it.
    static let cannotStart: Int32 = 20

    static func value(_ name: String) -> String? {
        CommandLine.arguments.dropFirst().first { $0.hasPrefix(name + "=") }.map { String($0.dropFirst(name.count + 1)) }
    }

    static func fail(_ why: String) -> Never {
        FileHandle.standardError.write(Data((why + "\n").utf8))
        // added at the end: the log of the last game stays readable
        let old = (try? String(contentsOf: Launcher.log, encoding: .utf8)) ?? ""
        try? (old + why + "\n").write(to: Launcher.log, atomically: true, encoding: .utf8)
        exit(cannotStart)
    }

    /// Converts the shown game if that hasn't been done. Nil when it worked, else the reason.
    static func setUp(_ l: Launcher, _ copy: String?) -> String? {
        let title = l.settings.title
        if !(Launcher.isConverted(title) && Launcher.playFolder(copy, title) != nil), let copy, let why = l.convertNow(URL(fileURLWithPath: copy)) { return why }
        if let folder = Launcher.playFolder(copy, title) { l.settings.folders[title] = folder }
        return nil
    }

    /// --prepare --screamer1=COPY --screamer2=COPY --rally=COPY (each if wanted): only the set-up, for another launcher.
    static func prepare() -> Never {
        let l = Launcher()
        for title in Title.allCases {
            guard Launcher.isShared, let copy = value("--" + title.rawValue), !copy.isEmpty else { continue }
            l.settings.title = title
            if let why = setUp(l, copy) { print("wrong-input \(title.rawValue) \(why)"); exit(cannotStart) }
        }
        print("progress 1 Already built")
        exit(0)
    }

    /// Only returns when no game was asked for.
    static func playIfAsked() {
        if CommandLine.arguments.contains("--prepare") { prepare() }
        guard let id = value("--play") else { return }
        try? FileManager.default.createDirectory(at: Launcher.log.deletingLastPathComponent(), withIntermediateDirectories: true)
        guard let title = Title(rawValue: id) else { fail("There is no game called “\(id)”.") }
        let l = Launcher()
        l.settings.title = title
        if let folder = value("--game") { l.settings.folders[title] = folder }
        if ProcessInfo.processInfo.environment["RECOMPLAUNCHER_MODE"] == "bigpicture" { l.settings.fullscreen = true }
        if Launcher.isShared, let why = setUp(l, l.settings.folders[title]) { fail(why) }
        l.checkFolder()
        switch l.files {
        case .ready(let folder):
            // the game takes this program's place, so that its end and its exit code are seen
            let program = title.executable.path
            var arguments = ([program] + l.arguments(for: folder)).map { strdup($0) } + [nil]
            execv(program, &arguments)
            fail("Couldn’t start the game: \(String(cString: strerror(errno)))")
        case .unsupported(let why): fail(why)
        case .found: fail("\(title.name) couldn’t be converted.")
        case .notBuilt: fail("\(title.name) isn’t part of this app.")
        case .none, .gone: fail("The \(title.name) folder isn’t there: it must hold \(title.program).")
        }
    }
}
