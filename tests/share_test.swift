// share_test.swift - the shared version's launcher, unseen: wrong copies, converting, cancelling, starting each game. Run by tests/share_test.sh, inside a copy of the app.
import SwiftUI

@main
@MainActor
enum ShareTest {
    static let out = URL(fileURLWithPath: CommandLine.arguments[1]), games = URL(fileURLWithPath: CommandLine.arguments[2])
    static func snap(_ view: NSView, _ name: String) async {
        try? await Task.sleep(for: .milliseconds(300)); view.layoutSubtreeIfNeeded()
        let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds)!; view.cacheDisplay(in: view.bounds, to: rep)
        try! rep.representation(using: .png, properties: [:])!.write(to: out.appendingPathComponent(name + ".png"))
    }
    static func done(_ l: Launcher) async { while l.progress != nil { try? await Task.sleep(for: .milliseconds(50)) } }
    static func main() async {
        let app = NSApplication.shared; app.setActivationPolicy(.prohibited)
        precondition(Launcher.isShared)
        let l = Launcher(), host = NSHostingView(rootView: LauncherView().environmentObject(l)); host.frame = NSRect(x: 0, y: 0, width: 740, height: 720)
        let window = NSWindow(contentRect: host.frame, styleMask: [.borderless], backing: .buffered, defer: false); window.contentView = host // never ordered in
        l.settings.title = .rally; l.checkFolder(); precondition(l.files == .none && !l.canPlay); await snap(host, "0rally")
        l.settings.title = .screamer1; l.checkFolder(); precondition(l.files == .none); await snap(host, "1first")
        let bad = out.appendingPathComponent("setup.exe"); try! Data("x".utf8).write(to: bad)
        l.use(bad); precondition(l.progress != nil); await done(l); precondition(l.error!.contains("installer") && !l.canPlay, l.error ?? "?"); await snap(host, "2installer")
        l.use(out.appendingPathComponent("No CD")); await done(l); precondition(l.settings.title == .screamer1 && l.error!.contains("CD image is missing") && !l.canPlay, l.error ?? "?"); await snap(host, "2nocd")
        // stopped in the middle
        l.use(games.appendingPathComponent("Screamer")); while l.progress != nil && l.progress!.0 < 0.4 { try? await Task.sleep(for: .milliseconds(20)) }
        precondition(l.error == nil && l.progress != nil, l.error ?? ""); await snap(host, "3converting"); l.play(); precondition(!l.running)
        l.stopConverting(); await done(l); precondition(!l.canPlay && l.error == nil && l.settings.folders[.screamer1] == nil, "cancel: \(l.error ?? "")"); print("cancelled")
        // each game, from what a player may have
        l.use(games.appendingPathComponent("Screamer")); await done(l); precondition(l.canPlay, l.error ?? "?"); await snap(host, "4ready")
        l.use(games.appendingPathComponent("Screamer 2")); precondition(l.settings.title == .screamer2); await done(l); precondition(l.canPlay, l.error ?? "?")
        l.settings.title = .rally; l.checkFolder(); l.use(games.appendingPathComponent("Screamer Rally/CD.cue")); await done(l); precondition(l.canPlay, l.error ?? "?")
        precondition(l.settings.folders[.rally]!.hasPrefix(Launcher.converted.path)); precondition(Launcher().files == l.files, "not remembered")
        let left = try! FileManager.default.contentsOfDirectory(atPath: Launcher.converted.path); precondition(!left.contains { $0.hasPrefix("work-") || $0.hasSuffix(".new") }, "\(left)")
        for t in Title.allCases {
            l.settings.title = t; l.checkFolder(); l.play(); precondition(l.running, l.error ?? "not started"); while l.running { try? await Task.sleep(for: .milliseconds(100)) }
            precondition(l.error == nil, l.error!); print(t.name, "ended normally")
        }
        // a newer converter: set up again
        l.settings.title = .screamer1; let made = Launcher.converted.appendingPathComponent("screamer1.made"); try! "old 1\n".write(to: made, atomically: true, encoding: .utf8)
        l.checkFolder(); if case .found(let f) = l.files { await snap(host, "5again"); l.convert(f); await done(l) } else { preconditionFailure("not seen as old") }
        precondition(l.canPlay, l.error ?? "?"); print("shared launcher ok"); exit(0)
    }
}
