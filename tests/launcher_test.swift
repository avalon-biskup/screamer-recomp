// launcher_test.swift - checks the launcher unseen: draws its window into pictures without showing it, tries wrong folders,
// starts each game through it. Run by tests/app_test.sh, inside a copy of the app.
import SwiftUI

@main
@MainActor
enum LauncherTest {
    static let out = URL(fileURLWithPath: CommandLine.arguments[1]), games = URL(fileURLWithPath: CommandLine.arguments[2])

    static func snap(_ view: NSView, _ name: String) async {
        try? await Task.sleep(for: .milliseconds(400))
        view.layoutSubtreeIfNeeded()
        let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
        view.cacheDisplay(in: view.bounds, to: rep)
        try! rep.representation(using: .png, properties: [:])!.write(to: out.appendingPathComponent(name + ".png"))
    }

    static func main() async {
        let app = NSApplication.shared
        app.setActivationPolicy(.prohibited)
        let l = Launcher()
        let host = NSHostingView(rootView: LauncherView().environmentObject(l))
        host.frame = NSRect(x: 0, y: 0, width: 740, height: 720)
        let window = NSWindow(contentRect: host.frame, styleMask: [.borderless], backing: .buffered, defer: false)
        window.contentView = host // never ordered in
        let fm = FileManager.default

        // wrong folders
        let bad = out.appendingPathComponent("bad"); try? fm.createDirectory(at: bad, withIntermediateDirectories: true)
        l.settings.folders = [:]
        l.use(bad); precondition(l.error != nil); print("empty:", l.error!)
        try! Data("other".utf8).write(to: bad.appendingPathComponent("starth.exe"))
        l.use(bad); precondition(l.error != nil); print("other version:", l.error!)
        await snap(host, "1wrong")
        l.settings.folders[.screamer1] = "/Volumes/Gone/Screamer"; l.checkFolder()
        precondition(!l.canPlay); await snap(host, "2gone")

        // the right ones: each by its folder, whichever game is shown
        l.use(games.appendingPathComponent("Screamer 2")); precondition(l.canPlay && l.settings.title == .screamer2 && l.error == nil)
        l.use(games.appendingPathComponent("Screamer")); precondition(l.canPlay && l.settings.title == .screamer1)
        precondition(Launcher().files == l.files && Settings(IniFile(url: Launcher.iniURL)) == l.settings, "not remembered")

        // settings
        l.settings.reshape(.tall); precondition(l.settings.windowSize.argument == "1280x800" && l.arguments(for: games).contains("16:10"))
        l.settings.reshape(.classic); precondition(l.settings.windowSize.argument == "960x720" && l.arguments(for: games).contains("4:3"))
        l.saveSettings(); let again = Settings(IniFile(url: Launcher.iniURL)); precondition(again == l.settings && again.wideShape == .tall, "shape not remembered")
        l.settings.smooth = false; await snap(host, "3classic")
        l.settings.reshape(.wide); l.settings.smooth = true
        precondition(AppInfo.credits.attribute(.link, at: 0, effectiveRange: nil) as? URL == AppInfo.github, "no GitHub link in the About window")
        precondition(!l.arguments(for: games).contains("--upscale")); l.settings.upscale = true
        precondition(l.arguments(for: games).contains("--upscale")); l.saveSettings(); precondition(Settings(IniFile(url: Launcher.iniURL)).upscale, "upscale not remembered")
        precondition(!l.arguments(for: games).contains("--pad"))
        l.settings.assign(.rb, to: .accelerate); l.settings.assign(.back, to: .view)
        precondition(l.settings.button(.gearup) == .rt, "the two buttons don't change places")
        precondition(l.arguments(for: games).contains("accelerate=rb,brake=lt,gearup=rt,geardown=lb,view=back,extra=x"))
        l.saveSettings(); precondition(Settings(IniFile(url: Launcher.iniURL)).buttons == l.settings.buttons, "buttons not remembered")
        window.contentView = NSHostingView(rootView: LauncherView(controller: true).environmentObject(l)); window.contentView!.frame = host.frame
        await snap(window.contentView!, "3buttons"); window.contentView = host
        // the choice of a controller: two made-up ones (SCR_PADS in app_test.sh), then one that isn't connected
        l.watchPads(false); l.watchPads(true); for _ in 0..<50 where l.pads.count < 2 { try? await Task.sleep(for: .milliseconds(100)) }
        precondition(l.pads.map(\.name) == ["Test controller", "Test controller 2"], "\(l.pads)"); precondition(!l.arguments(for: games).contains("--controller"))
        l.choosePad(l.pads[1].id); precondition(l.arguments(for: games).suffix(from: l.arguments(for: games).firstIndex(of: "--controller")!).dropFirst().first == "f00d:0002")
        l.saveSettings(); precondition(Settings(IniFile(url: Launcher.iniURL)).pad == l.settings.pad, "controller not remembered")
        window.contentView = NSHostingView(rootView: LauncherView(controller: true).environmentObject(l)); window.contentView!.frame = host.frame; await snap(window.contentView!, "3chosen")
        l.settings.pad = Pad(id: "1:2", name: "Gone"); precondition(l.padChoices.count == 3 && l.padChoices[2].name == "Gone (not connected)"); await snap(window.contentView!, "3chosen-gone"); window.contentView = host
        l.choosePad(""); precondition(l.settings.pad == nil && l.padChoices.count == 2); l.watchPads(false);
        l.saveSettings(); precondition(Settings(IniFile(url: Launcher.iniURL)).pad == nil)
        l.settings.resetButtons(); precondition(l.settings.buttons == Settings.originalButtons)
        l.settings.fullscreen = true; print(l.arguments(for: games)); l.settings.fullscreen = false; print(l.arguments(for: games))

        l.use(games.appendingPathComponent("Screamer Rally")); precondition(l.canPlay && l.settings.title == .rally && l.error == nil)
        for t in Title.allCases {
            l.settings.title = t; l.checkFolder(); await snap(host, "5" + t.rawValue)
            l.play(); precondition(l.running, l.error ?? "not started")
            while l.running { try? await Task.sleep(for: .milliseconds(100)) }
            precondition(l.error == nil, l.error!); print(t.name, "ended normally")
        }
        print("launcher ok"); exit(0)
    }
}
