import Foundation

/// Screamer.ini, the launcher's settings. Lines it doesn't know about are kept as they are.
struct IniFile {
    let url: URL
    private var lines: [String]

    init(url: URL) {
        self.url = url
        lines = ((try? String(contentsOf: url, encoding: .utf8)) ?? "").components(separatedBy: .newlines)
        while lines.last?.isEmpty == true { lines.removeLast() }
    }

    private func find(_ section: String, _ key: String) -> (line: Int?, end: Int?) {
        var inside = false, end: Int?
        for (i, line) in lines.enumerated() {
            let t = line.trimmingCharacters(in: .whitespaces)
            if t.hasPrefix("[") {
                inside = t.trimmingCharacters(in: CharacterSet(charactersIn: "[]")).lowercased() == section
                if inside { end = i + 1 }
            } else if inside, let eq = t.firstIndex(of: "=") {
                end = i + 1
                if t[..<eq].trimmingCharacters(in: .whitespaces).lowercased() == key { return (i, end) }
            }
        }
        return (nil, end)
    }

    func string(_ section: String, _ key: String) -> String? {
        guard let i = find(section, key).line, let eq = lines[i].firstIndex(of: "=") else { return nil }
        return lines[i][lines[i].index(after: eq)...].trimmingCharacters(in: .whitespaces)
    }
    func bool(_ section: String, _ key: String) -> Bool? { string(section, key).map { (Int($0) ?? 0) != 0 } }

    mutating func set(_ section: String, _ key: String, _ value: String) {
        let place = find(section, key), entry = "\(key)=\(value)"
        if let i = place.line { lines[i] = entry }
        else if let i = place.end { lines.insert(entry, at: i) }
        else { lines += ["[\(section)]", entry] }
    }
    mutating func set(_ section: String, _ key: String, _ value: Bool) { set(section, key, value ? "1" : "0") }

    func save() throws {
        try (lines.joined(separator: "\n") + "\n").write(to: url, atomically: true, encoding: .utf8)
    }
}

enum Shape: String, CaseIterable, Identifiable {
    case classic = "4:3", wide = "16:9", tall = "16:10"
    var id: Self { self }
    var label: String { self == .classic ? "4:3 (original)" : rawValue }
    var windowSizes: [WindowSize] {
        switch self {
        case .tall: return [.init(960, 600), .init(1280, 800), .init(1440, 900), .init(1680, 1050), .init(1920, 1200)]
        case .wide: return [.init(960, 540), .init(1280, 720), .init(1600, 900), .init(1920, 1080), .init(2560, 1440)]
        case .classic: return [.init(640, 480), .init(960, 720), .init(1280, 960), .init(1600, 1200)]
        }
    }
}

struct WindowSize: Hashable, Identifiable {
    let width: Int, height: Int
    init(_ width: Int, _ height: Int) { self.width = width; self.height = height }
    init?(_ text: String) {
        let n = text.split(separator: "x").compactMap { Int($0) }
        guard n.count == 2 else { return nil }
        self.init(n[0], n[1])
    }
    var id: Self { self }
    var label: String { "\(width) × \(height)" }
    var argument: String { "\(width)x\(height)" }
}

/// What a controller's button can do in a race. Steering is always the left stick.
enum PadAction: String, CaseIterable, Identifiable {
    case accelerate, brake, gearup, geardown, view, extra
    var id: Self { self }
    /// The games' own third key: Screamer's car has a CD player, the other two a mirror.
    func label(_ title: Title) -> String {
        switch self {
        case .accelerate: return "Accelerate"
        case .brake: return "Brake"
        case .gearup: return "Gear up"
        case .geardown: return "Gear down"
        case .view: return "Change view"
        case .extra: return title == .screamer1 ? "CD player" : "Rear-view mirror"
        }
    }
    var original: PadButton {
        switch self {
        case .accelerate: return .rt
        case .brake: return .lt
        case .gearup: return .rb
        case .geardown: return .lb
        case .view: return .y
        case .extra: return .x
        }
    }
}

enum PadButton: String, CaseIterable, Identifiable {
    case rt, lt, rb, lb, y, x, a, b, ls, rs, back
    var id: Self { self }
    var label: String {
        switch self {
        case .rt: return "Right trigger"
        case .lt: return "Left trigger"
        case .rb: return "Right shoulder"
        case .lb: return "Left shoulder"
        case .y: return "Y / Triangle"
        case .x: return "X / Square"
        case .a: return "A / Cross"
        case .b: return "B / Circle"
        case .ls: return "Left stick press"
        case .rs: return "Right stick press"
        case .back: return "Back / Share"
        }
    }
}

/// A connected controller, as the games' `--pads` tells it.
struct Pad: Hashable, Identifiable {
    let id: String, name: String
}

struct Settings: Equatable {
    var title = Title.screamer1
    var folders: [Title: String] = [:]
    var fullscreen = false
    var shape = Shape.wide
    /// The shape that switching widescreen back on returns to.
    private(set) var wideShape = Shape.wide
    var widescreen: Bool { shape != .classic }
    var windowSize = WindowSize(1280, 720)
    var smooth = true
    var upscale = false
    static let originalButtons = Dictionary(uniqueKeysWithValues: PadAction.allCases.map { ($0, $0.original) })
    private(set) var buttons = Settings.originalButtons
    /// The only controller the games use; nil: any. It keeps its name for when it isn't connected.
    var pad: Pad?

    init(_ ini: IniFile) {
        title = ini.string("launcher", "game").flatMap(Title.init) ?? title
        for t in Title.allCases { folders[t] = ini.string(t.rawValue, "folder") }
        fullscreen = ini.bool("video", "fullscreen") ?? fullscreen
        if let s = ini.string("video", "shape").flatMap(Shape.init), s != .classic { wideShape = s }
        shape = ini.bool("video", "widescreen") ?? true ? wideShape : .classic
        smooth = ini.bool("video", "smooth") ?? smooth
        upscale = ini.bool("video", "upscale") ?? upscale
        for a in PadAction.allCases { buttons[a] = ini.string("controller", a.rawValue).flatMap(PadButton.init) ?? a.original }
        if let id = ini.string("controller", "use"), !id.isEmpty { pad = Pad(id: id, name: ini.string("controller", "name") ?? id) }
        let size = ini.string("video", "window").flatMap { WindowSize($0) } ?? windowSize
        windowSize = shape.windowSizes.contains(size) ? size : shape.windowSizes[1]
    }

    /// Another shape keeps the closest window size.
    mutating func reshape(_ new: Shape) {
        let index = shape.windowSizes.firstIndex(of: windowSize) ?? 1
        shape = new
        if new != .classic { wideShape = new }
        windowSize = new.windowSizes[min(index, new.windowSizes.count - 1)]
    }

    func button(_ action: PadAction) -> PadButton { buttons[action] ?? action.original }
    /// The action that had the button until now gets the other one, so that no button does two things.
    mutating func assign(_ button: PadButton, to action: PadAction) {
        let old = self.button(action)
        for other in PadAction.allCases where other != action && self.button(other) == button { buttons[other] = old }
        buttons[action] = button
    }
    mutating func resetButtons() { buttons = Self.originalButtons }
    var padArgument: String { PadAction.allCases.map { "\($0.rawValue)=\(button($0).rawValue)" }.joined(separator: ",") }

    func write(to ini: inout IniFile) {
        ini.set("launcher", "game", title.rawValue)
        for (t, folder) in folders.sorted(by: { $0.key.rawValue < $1.key.rawValue }) { ini.set(t.rawValue, "folder", folder) }
        ini.set("video", "fullscreen", fullscreen)
        ini.set("video", "widescreen", widescreen)
        ini.set("video", "shape", wideShape.rawValue)
        ini.set("video", "window", windowSize.argument)
        ini.set("video", "smooth", smooth)
        ini.set("video", "upscale", upscale)
        for a in PadAction.allCases { ini.set("controller", a.rawValue, button(a).rawValue) }
        ini.set("controller", "use", pad?.id ?? "")
        ini.set("controller", "name", pad?.name ?? "")
    }

    var note: String {
        (widescreen ? "Races show more of the track at the sides. Menus stay 4:3. " : "Everything is shown in 4:3, as on DOS. ")
            + (smooth ? "Races run at 60 frames a second." : "Races run at the original rate: 50 steps a second, 33 in Rally.")
            + (!upscale ? "" : title == .screamer1 ? " The whole picture is redrawn at twice its size." : " Textures are redrawn at twice their size.")
    }
}
