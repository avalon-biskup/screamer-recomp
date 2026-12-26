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
        l.settings.reshape(widescreen: true, shape: .ultra); precondition(l.settings.windowSize.argument == "1680x720")
        l.settings.reshape(widescreen: false, shape: .ultra); precondition(l.settings.windowSize.argument == "960x720")
        l.settings.smooth = false; await snap(host, "3classic")
        l.settings.reshape(widescreen: true, shape: .wide); l.settings.smooth = true
        precondition(AppInfo.credits.attribute(.link, at: 0, effectiveRange: nil) as? URL == AppInfo.github, "no GitHub link in the About window")
        precondition(!l.arguments(for: games).contains("--upscale")); l.settings.upscale = true
        precondition(l.arguments(for: games).contains("--upscale")); l.saveSettings(); precondition(Settings(IniFile(url: Launcher.iniURL)).upscale, "upscale not remembered")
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
