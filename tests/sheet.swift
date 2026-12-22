// sheet OUT.png WIDTH PICTURES...: contact sheet
import AppKit
let a=CommandLine.arguments, w=Int(a[2])!, im=a[3...].compactMap{ p in NSBitmapImageRep(data:(try? Data(contentsOf:URL(fileURLWithPath:p))) ?? Data()).map{(p.split(separator:"/").last!.dropLast(4),$0.cgImage!)} }
let n=im.count, c=min(4,max(1,Int(ceil(sqrt(Double(n)))))), h=im.map{$0.1.height*w/$0.1.width}.max()!, r=(n+c-1)/c
let x=CGContext(data:nil,width:c*w,height:r*h,bitsPerComponent:8,bytesPerRow:0,space:CGColorSpaceCreateDeviceRGB(),bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!; x.interpolationQuality = .high
NSGraphicsContext.current=NSGraphicsContext(cgContext:x,flipped:false)
for (k,(t,i)) in im.enumerated(){ let y=(r-1-k/c)*h, q=i.height*w/i.width; x.draw(i,in:CGRect(x:k%c*w,y:y+h-q,width:w,height:q)); (String(t) as NSString).draw(at:NSPoint(x:k%c*w+4,y:y+h-18),withAttributes:[.foregroundColor:NSColor.yellow,.backgroundColor:NSColor.black,.font:NSFont.boldSystemFont(ofSize:13)]) }
try! NSBitmapImageRep(cgImage:x.makeImage()!).representation(using:.png,properties:[:])!.write(to:URL(fileURLWithPath:a[1]))
