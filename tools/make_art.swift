// make_art.swift IN.png X Y W H OUT.(png|jpg) OUT_W OUT_H [icon]: part of a picture (0...1 of its size), scaled; `icon` rounds it like a Mac icon.
// The pictures come from the user's own games, so art/ is never committed or shared.
import AppKit
let a = CommandLine.arguments, n = { (i: Int) in Double(a[i])! }
let src = NSBitmapImageRep(data: try Data(contentsOf: URL(fileURLWithPath: a[1])))!.cgImage!
let sw = Double(src.width), sh = Double(src.height), ow = Int(a[7])!, oh = Int(a[8])!
let part = src.cropping(to: CGRect(x: n(2) * sw, y: n(3) * sh, width: n(4) * sw, height: n(5) * sh))!
let c = CGContext(data: nil, width: ow, height: oh, bitsPerComponent: 8, bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB)!,
                  bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
c.interpolationQuality = .high
var r = CGRect(x: 0, y: 0, width: ow, height: oh)
if a.count > 9 {
    r = r.insetBy(dx: Double(ow) * 0.098, dy: Double(oh) * 0.098)
    let path = CGPath(roundedRect: r, cornerWidth: r.width * 0.225, cornerHeight: r.width * 0.225, transform: nil)
    c.saveGState(); c.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: CGColor(gray: 0, alpha: 0.45)); c.addPath(path); c.setFillColor(CGColor(gray: 0, alpha: 1)); c.fillPath(); c.restoreGState()
    c.addPath(path); c.clip()
}
c.draw(part, in: r)
let rep = NSBitmapImageRep(cgImage: c.makeImage()!), jpg = a[6].hasSuffix("jpg")
try rep.representation(using: jpg ? .jpeg : .png, properties: jpg ? [.compressionFactor: 0.88] : [:])!.write(to: URL(fileURLWithPath: a[6]))
