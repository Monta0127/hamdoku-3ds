import Foundation
import CoreImage
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

// usage: swift qr.swift <text> <out.png>  |  swift qr.swift --decode <in.png>
let args = CommandLine.arguments
if args.count >= 3 && args[1] == "--decode" {
    guard let src = CGImageSourceCreateWithURL(URL(fileURLWithPath: args[2]) as CFURL, nil),
          let img = CGImageSourceCreateImageAtIndex(src, 0, nil) else { print("cannot read image"); exit(1) }
    let det = CIDetector(ofType: CIDetectorTypeQRCode, context: nil, options: [CIDetectorAccuracy: CIDetectorAccuracyHigh])!
    let feats = det.features(in: CIImage(cgImage: img))
    for f in feats { if let q = f as? CIQRCodeFeature { print("decoded:", q.messageString ?? "nil") } }
    if feats.isEmpty { print("no QR found"); exit(2) }
    exit(0)
}
let text = args[1], out = args[2]
let f = CIFilter(name: "CIQRCodeGenerator")!
f.setValue(text.data(using: .utf8)!, forKey: "inputMessage")
f.setValue("M", forKey: "inputCorrectionLevel")
let qr = f.outputImage!
let modules = Int(qr.extent.width)
let scale = 12, quiet = 4
let side = (modules + quiet * 2) * scale
let ctx = CIContext(options: [.useSoftwareRenderer: true])
// read the 1 px/module matrix, then draw every module as an exact square (no interpolation)
guard let small = ctx.createCGImage(qr, from: qr.extent) else { fatalError("render") }
let cs = CGColorSpaceCreateDeviceGray()
var px = [UInt8](repeating: 255, count: modules * modules)
let rd = CGContext(data: &px, width: modules, height: modules, bitsPerComponent: 8, bytesPerRow: modules, space: cs,
                   bitmapInfo: CGImageAlphaInfo.none.rawValue)!
rd.interpolationQuality = .none
rd.draw(small, in: CGRect(x: 0, y: 0, width: modules, height: modules))
let bm = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8, bytesPerRow: 0, space: cs,
                   bitmapInfo: CGImageAlphaInfo.none.rawValue)!
bm.setFillColor(gray: 1, alpha: 1); bm.fill(CGRect(x: 0, y: 0, width: side, height: side))
bm.setFillColor(gray: 0, alpha: 1)
for row in 0..<modules {
    for col in 0..<modules where px[row * modules + col] < 128 {
        // the bitmap buffer is stored top row first; CGContext y runs upwards
        let y = (modules - 1 - row + quiet) * scale
        bm.fill(CGRect(x: (col + quiet) * scale, y: y, width: scale, height: scale))
    }
}
let dst = CGImageDestinationCreateWithURL(URL(fileURLWithPath: out) as CFURL, UTType.png.identifier as CFString, 1, nil)!
CGImageDestinationAddImage(dst, bm.makeImage()!, nil)
guard CGImageDestinationFinalize(dst) else { fatalError("write") }
print("wrote \(out): \(modules)x\(modules) modules, \(side)px")
