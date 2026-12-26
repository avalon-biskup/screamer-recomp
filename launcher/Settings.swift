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
    case tall = "16:10", wide = "16:9", ultra = "21:9"
    var id: Self { self }
    var windowSizes: [WindowSize] {
        switch self {
        case .tall: return [.init(960, 600), .init(1280, 800), .init(1440, 900), .init(1680, 1050), .init(1920, 1200)]
        case .wide: return [.init(960, 540), .init(1280, 720), .init(1600, 900), .init(1920, 1080), .init(2560, 1440)]
        case .ultra: return [.init(1260, 540), .init(1680, 720), .init(2100, 900), .init(2520, 1080)]
        }
    }
    static let classicSizes: [WindowSize] = [.init(640, 480), .init(960, 720), .init(1280, 960), .init(1600, 1200)]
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

struct Settings: Equatable {
    var title = Title.screamer1
    var folders: [Title: String] = [:]
    var fullscreen = false
    var widescreen = true
    var shape = Shape.wide
    var windowSize = WindowSize(1280, 720)
    var smooth = true
    var upscale = false

    init(_ ini: IniFile) {
        title = ini.string("launcher", "game").flatMap(Title.init) ?? title
        for t in Title.allCases { folders[t] = ini.string(t.rawValue, "folder") }
        fullscreen = ini.bool("video", "fullscreen") ?? fullscreen
        widescreen = ini.bool("video", "widescreen") ?? widescreen
        shape = ini.string("video", "shape").flatMap(Shape.init) ?? shape
        smooth = ini.bool("video", "smooth") ?? smooth
        upscale = ini.bool("video", "upscale") ?? upscale
        let size = ini.string("video", "window").flatMap { WindowSize($0) } ?? windowSize
        windowSize = windowSizes.contains(size) ? size : windowSizes[1]
    }

    var windowSizes: [WindowSize] { widescreen ? shape.windowSizes : Shape.classicSizes }

    /// Another shape keeps the closest window size.
    mutating func reshape(widescreen wide: Bool, shape new: Shape) {
        let index = windowSizes.firstIndex(of: windowSize) ?? 1
        widescreen = wide
        shape = new
        windowSize = windowSizes[min(index, windowSizes.count - 1)]
    }

    func write(to ini: inout IniFile) {
        ini.set("launcher", "game", title.rawValue)
        for (t, folder) in folders.sorted(by: { $0.key.rawValue < $1.key.rawValue }) { ini.set(t.rawValue, "folder", folder) }
        ini.set("video", "fullscreen", fullscreen)
        ini.set("video", "widescreen", widescreen)
        ini.set("video", "shape", shape.rawValue)
        ini.set("video", "window", windowSize.argument)
        ini.set("video", "smooth", smooth)
        ini.set("video", "upscale", upscale)
    }

    var note: String {
        (widescreen ? "Races show more of the track at the sides. Menus stay 4:3. " : "Everything is shown in 4:3, as on DOS. ")
            + (smooth ? "Races run at 60 frames a second." : "Races run at the original rate: 50 steps a second, 33 in Rally.")
            + (!upscale ? "" : title == .screamer1 ? " The whole picture is redrawn at twice its size." : " Textures are redrawn at twice their size.")
    }
}
