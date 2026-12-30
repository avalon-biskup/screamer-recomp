// make_icon.swift OUT_DIR: the shared version's own pictures, drawn here (nothing from the games): icon.png and header-GAME.jpg, a road into a sunset
import AppKit
func rgb(_ r: Double, _ g: Double, _ b: Double, _ a: Double = 1) -> CGColor { CGColor(srgbRed: r, green: g, blue: b, alpha: a) }
let night = rgb(0.05, 0.07, 0.14), white = rgb(0.96, 0.96, 0.96)
/// W x H, horizon at `h`, the road's half width at the foot `foot`
func scene(_ c: CGContext, _ w: Double, _ top: Double, _ h: Double, _ foot: Double, _ skies: [CGColor], _ kerb: CGColor) {
    let m = w / 2, s = foot / 360
    func shape(_ p: [(Double, Double)], _ color: CGColor) { c.beginPath(); c.addLines(between: p.map { CGPoint(x: $0.0, y: $0.1) }); c.closePath(); c.setFillColor(color); c.fillPath() }
    c.drawLinearGradient(CGGradient(colorsSpace: nil, colors: skies as CFArray, locations: nil)!, start: CGPoint(x: 0, y: top), end: CGPoint(x: 0, y: h), options: .drawsAfterEndLocation)
    c.setFillColor(rgb(1, 0.9, 0.55)); c.fillEllipse(in: CGRect(x: m - 120 * s, y: h - 110 * s, width: 240 * s, height: 240 * s))
    c.setFillColor(night); c.fill(CGRect(x: 0, y: 0, width: w, height: h))
    shape([(0, h), (0, h + 57 * s), (m - 420 * s, h + 60 * s), (m - 262 * s, h + 105 * s), (m - 112 * s, h + 20 * s), (m - 112 * s, h)], night)
    shape([(m + 128 * s, h), (m + 248 * s, h + 80 * s), (m + 412 * s, h + 45 * s), (w, h + 44 * s), (w, h)], night)
    shape([(m - 28 * s, h), (m + 28 * s, h), (m + 28 * s + foot, 0), (m - 28 * s - foot, 0)], rgb(0.20, 0.21, 0.27))
    for k in 0..<7 { // red and white kerbs, wider as they come closer
        let y = { (i: Double) in h * (1 - pow(i / 7, 1.7)) }, a = y(Double(k)), b = y(Double(k + 1)), x = { (v: Double, d: Double, o: Double) in m + d * (28 * s + (h - v) / h * foot + o * (h - v) / h * foot * 0.19) }
        for d in [-1.0, 1.0] { shape([(x(a, d, 0), a), (x(a, d, 1), a), (x(b, d, 1), b), (x(b, d, 0), b)], k % 2 == 0 ? kerb : white) }
        if k % 2 == 1 { let q = { (v: Double) in (2 + (h - v) / h * 16) * s }; shape([(m - q(a), a), (m + q(a), a), (m + q(b), b), (m - q(b), b)], white) }
    }
}
func context(_ w: Int, _ h: Int) -> CGContext { CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)! }
func save(_ c: CGContext, _ name: String) throws {
    let jpg = name.hasSuffix("jpg"); try FileManager.default.createDirectory(atPath: CommandLine.arguments[1], withIntermediateDirectories: true)
    try NSBitmapImageRep(cgImage: c.makeImage()!).representation(using: jpg ? .jpeg : .png, properties: jpg ? [.compressionFactor: 0.9] : [:])!.write(to: URL(fileURLWithPath: CommandLine.arguments[1]).appendingPathComponent(name)) }
let dusk = [rgb(0.09, 0.05, 0.24), rgb(0.86, 0.20, 0.09), rgb(1, 0.72, 0.2)], red = rgb(0.88, 0.16, 0.1)
let i = context(1024, 1024), path = CGPath(roundedRect: CGRect(x: 100, y: 100, width: 824, height: 824), cornerWidth: 185, cornerHeight: 185, transform: nil)
i.saveGState(); i.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: rgb(0, 0, 0, 0.45)); i.addPath(path); i.setFillColor(rgb(0, 0, 0)); i.fillPath(); i.restoreGState()
i.addPath(path); i.clip(); scene(i, 1024, 924, 520, 420, dusk, red); try save(i, "icon.png")
for (id, name, sky, kerb) in [("screamer1", "SCREAMER", dusk, red), ("screamer2", "SCREAMER 2", [rgb(0.02, 0.10, 0.26), rgb(0.10, 0.45, 0.70), rgb(0.98, 0.82, 0.50)], rgb(0.10, 0.42, 0.80)), ("rally", "SCREAMER RALLY", [rgb(0.10, 0.12, 0.10), rgb(0.55, 0.42, 0.14), rgb(1, 0.85, 0.45)], rgb(0.90, 0.55, 0.08))] {
    let c = context(1480, 832); scene(c, 1480, 832, 330, 620, sky, kerb)
    NSGraphicsContext.current = NSGraphicsContext(cgContext: c, flipped: false); let shade = NSShadow(); shade.shadowColor = NSColor(white: 0, alpha: 0.6); shade.shadowBlurRadius = 18; shade.shadowOffset = NSSize(width: 0, height: -6)
    let font = NSFontManager.shared.convert(NSFont.systemFont(ofSize: 132, weight: .black), toHaveTrait: .italicFontMask)
    let t = NSAttributedString(string: name, attributes: [.font: font, .foregroundColor: NSColor.white, .kern: 2, .shadow: shade]); let z = t.size(); t.draw(at: NSPoint(x: (1480 - z.width) / 2, y: 545)); c.flush(); try save(c, "header-\(id).jpg") }
