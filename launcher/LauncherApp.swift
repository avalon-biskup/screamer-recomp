import SwiftUI

#if !LAUNCHER_TEST
@main
enum Main {
    @MainActor static func main() {
        Direct.playIfAsked()
        LauncherApp.main()
    }
}
#endif

struct LauncherApp: App {
    @NSApplicationDelegateAdaptor(Delegate.self) private var delegate
    @StateObject private var game = Launcher()

    var body: some Scene {
        Window(AppInfo.name, id: "launcher") {
            LauncherView().environmentObject(game)
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentSize)
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button("About \(AppInfo.name)") { NSApplication.shared.orderFrontStandardAboutPanel(options: [.credits: AppInfo.credits]) }
            }
            CommandGroup(after: .newItem) {
                Button("Choose Game Folder…") { game.chooseFolder() }.keyboardShortcut("o")
                Divider()
                Button("Show Saved Games in Finder") { game.showSaves() }
                Button("Show Log in Finder") { NSWorkspace.shared.open(Launcher.log.deletingLastPathComponent()) }
            }
        }
    }

    final class Delegate: NSObject, NSApplicationDelegate {
        func applicationWillTerminate(_ note: Notification) { Launcher.current?.stopConverting() }
        // The window is only hidden, not closed, while the game runs.
        func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool {
            app.activationPolicy() == .regular
        }
    }
}

struct LauncherView: View {
    @EnvironmentObject private var game: Launcher
    @State private var dropTargeted = false
    @State private var controller: Bool
    /// `controller`: starts on the controller's page (tests).
    init(controller: Bool = false) { _controller = State(initialValue: controller) }

    var body: some View {
        VStack(spacing: 0) {
            header
            VStack(spacing: 18) {
                titles
                // Both pages keep their place, so the window keeps its size.
                ZStack(alignment: .top) {
                    HStack(alignment: .top, spacing: 36) {
                        display
                        graphics
                    }
                    .opacity(controller ? 0 : 1).disabled(controller).accessibilityHidden(controller)
                    if controller { buttons }
                }
                footer
            }
            // The hidden title bar still adds its height below the content.
            .padding(.horizontal, 24).padding(.top, 10)
        }
        .frame(width: 740)
        .frame(maxHeight: .infinity, alignment: .top)
        .background(AppInfo.background.ignoresSafeArea())
        .preferredColorScheme(.dark)
        .tint(AppInfo.accent)
        .ignoresSafeArea()
        .onChange(of: controller, initial: true) { game.watchPads(controller) }
        .onChange(of: game.settings) { game.saveSettings() }
        .onChange(of: game.settings.title) { game.error = nil; game.checkFolder() }
        .dropDestination(for: URL.self) { urls, _ in
            guard let url = urls.first else { return false }
            game.use(url)
            return true
        } isTargeted: { dropTargeted = $0 }
        .overlay { if dropTargeted { Rectangle().strokeBorder(.tint, lineWidth: 4) } }
        // A drive connected or removed meanwhile.
        .onReceive(NotificationCenter.default.publisher(for: NSApplication.didBecomeActiveNotification)) { _ in
            if !game.running { game.checkFolder() }
        }
    }

    @ViewBuilder private var header: some View {
        if let art = NSImage(named: "header-\(game.settings.title.rawValue).jpg") {
            Image(nsImage: art)
                .resizable()
                .interpolation(.high)
                .aspectRatio(contentMode: .fill)
                .frame(width: 740, height: 416)
                .clipped()
                .overlay(alignment: .bottom) {
                    LinearGradient(colors: [.clear, AppInfo.background],
                                   startPoint: .top, endPoint: .bottom).frame(height: 40)
                }
                .accessibilityLabel(game.settings.title.name)
        } else {
            VStack(spacing: 12) {
                Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 160, height: 160)
                Text(game.settings.title.name).font(.largeTitle.weight(.bold))
            }
            .frame(width: 740, height: 416)
        }
    }

    private var titles: some View {
        Picker("Game", selection: $game.settings.title) {
            ForEach(Title.allCases) { Text($0.name).tag($0) }
        }
        .pickerStyle(.segmented).controlSize(.large).labelsHidden().fixedSize()
        .frame(maxWidth: .infinity, alignment: .leading)
        .overlay(alignment: .trailing) {
            Button(controller ? "Display and Graphics" : "Controller…") { controller.toggle() }.controlSize(.large)
        }
    }

    private var display: some View {
        Section("Display") {
            Row("Mode") {
                Picker("Mode", selection: $game.settings.fullscreen) {
                    Text("Window").tag(false)
                    Text("Full screen").tag(true)
                }.pickerStyle(.segmented)
            }
            Row("Window shape") {
                Picker("Window shape", selection: Binding(
                    get: { game.settings.shape },
                    set: { game.settings.reshape($0) })) {
                    ForEach(Shape.allCases) { Text($0.label).tag($0) }
                }.pickerStyle(.segmented).disabled(game.settings.fullscreen)
            }
            Row("Window size") {
                Picker("Window size", selection: $game.settings.windowSize) {
                    ForEach(game.settings.shape.windowSizes) { Text($0.label).tag($0) }
                }.disabled(game.settings.fullscreen)
            }
        }
    }

    private var buttons: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                Text("Controller").font(.title3.weight(.semibold)).accessibilityAddTraits(.isHeader)
                Picker("Controller to use", selection: Binding(
                    get: { game.settings.pad?.id ?? "" },
                    set: { game.choosePad($0) })) {
                    Text("Any controller").tag("")
                    ForEach(game.padChoices) { Text($0.name).tag($0.id) }
                }.labelsHidden().frame(width: 280, alignment: .leading).padding(.leading, 12)
                Spacer()
                Button("Original Buttons") { game.settings.resetButtons() }
                    .disabled(game.settings.buttons == Settings.originalButtons)
            }.frame(height: 20)
            HStack(alignment: .top, spacing: 36) {
                buttonRows([.accelerate, .brake, .view])
                buttonRows([.gearup, .geardown, .extra])
            }
            Text("The left stick steers, and Start opens the game’s menu. In menus, A chooses and B goes back. A button that is taken already changes places."
                + (game.settings.pad == nil ? "" : " The game uses only the chosen controller."))
                .font(.callout).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private func buttonRows(_ actions: [PadAction]) -> some View {
        VStack(spacing: 10) {
            ForEach(actions) { action in
                Row(action.label(game.settings.title)) {
                    Picker(action.label(game.settings.title), selection: Binding(
                        get: { game.settings.button(action) },
                        set: { game.settings.assign($0, to: action) })) {
                        ForEach(PadButton.allCases) { Text($0.label).tag($0) }
                    }
                }
            }
        }.frame(maxWidth: .infinity)
    }

    private var graphics: some View {
        Section("Graphics") {
            Row("Widescreen races") {
                Toggle("Widescreen races", isOn: Binding(
                    get: { game.settings.widescreen },
                    set: { game.settings.reshape($0 ? game.settings.wideShape : .classic) })).toggleStyle(.switch)
            }
            Row("60 frames a second") {
                Toggle("60 frames a second", isOn: $game.settings.smooth).toggleStyle(.switch)
            }
            Row("Upscale 2x") {
                Toggle("Upscale 2x", isOn: $game.settings.upscale).toggleStyle(.switch)
            }
            Text(game.settings.note)
                .font(.callout).foregroundStyle(.secondary)
                .frame(maxWidth: .infinity, minHeight: 50, alignment: .topLeading)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private var footer: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 3) {
                Text(status).font(.callout).fixedSize(horizontal: false, vertical: true)
                if case .ready(let folder) = game.files {
                    Text((folder.path as NSString).abbreviatingWithTildeInPath)
                        .font(.caption).foregroundStyle(.secondary).lineLimit(1).truncationMode(.middle)
                        .help(folder.path)
                }
                if let error = game.error {
                    Text(error).font(.callout).foregroundStyle(Color(red: 1, green: 0.55, blue: 0.45))
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
            Spacer(minLength: 12)
            if let (done, _) = game.progress {
                ProgressView(value: done).frame(width: 220)
                Button("Cancel") { game.stopConverting() }.controlSize(.large)
            } else if case .found(let folder) = game.files {
                Button("Change…") { game.chooseFolder() }.controlSize(.large)
                Button { game.convert(folder) } label: { Text("Set Up").frame(width: 110) }
                    .buttonStyle(.borderedProminent).controlSize(.large)
                    .keyboardShortcut(.defaultAction)
            } else if game.canPlay {
                Button("Change Folder…") { game.chooseFolder() }.controlSize(.large)
                Button("Show Saves") { game.showSaves() }.controlSize(.large)
                Button { game.play() } label: { Text("Play").frame(width: 110) }
                    .buttonStyle(.borderedProminent).controlSize(.large)
                    .keyboardShortcut(.defaultAction)
            } else if game.files != .notBuilt {
                Button(Launcher.isShared ? "Choose Your Copy…" : "Choose Game Folder…") { game.chooseFolder() }
                    .buttonStyle(.borderedProminent).controlSize(.large)
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding(.top, 4)
    }

    private var status: String {
        if let (_, what) = game.progress { return what + "… This is only needed once." }
        switch game.files {
        case .ready: return "Ready to play"
        case .notBuilt: return "\(game.settings.title.name) isn’t part of this app yet: it has to be built from your own copy of the game (\(game.settings.title.program))."
        case .found: return "Your copy of \(game.settings.title.name) is here. It has to be set up once for this Mac, which takes less than a minute."
        case .none where Launcher.isShared: return game.settings.title == .rally
            ? "Choose your own Screamer Rally: its CD image (.cue or .iso), or a zip of it."
            : "Choose your own \(game.settings.title.name): the installed GOG game, for Windows or Mac, or a zip of it."
        case .none: return "Choose your own \(game.settings.title.name) folder, the one with \(game.settings.title.program), to play."
        case .gone(let path): return "The game folder isn’t there any more: \(path). Is its drive connected?"
        case .unsupported(let why): return why
        }
    }
}

private struct Section<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content
    init(_ title: String, @ViewBuilder content: () -> Content) { self.title = title; self.content = content() }
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title).font(.title3.weight(.semibold)).accessibilityAddTraits(.isHeader)
            content
        }.frame(maxWidth: .infinity)
    }
}

private struct Row<Content: View>: View {
    let label: String
    @ViewBuilder let content: Content
    init(_ label: String, @ViewBuilder content: () -> Content) { self.label = label; self.content = content() }
    var body: some View {
        HStack {
            Text(label).accessibilityHidden(true)
            Spacer()
            content.labelsHidden().frame(width: 160, alignment: .trailing)
        }.frame(height: 24)
    }
}

extension AppInfo {
    static let github = URL(string: "https://github.com/avalon-biskup/screamer-recomp")!

    /// The text of the About window: the project's address, as a link.
    static var credits: NSAttributedString {
        let centered = NSMutableParagraphStyle(); centered.alignment = .center
        return NSAttributedString(string: "github.com/avalon-biskup/screamer-recomp", attributes: [
            .link: github, .paragraphStyle: centered, .font: NSFont.systemFont(ofSize: NSFont.smallSystemFontSize)])
    }
}
