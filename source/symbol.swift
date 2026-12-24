// symbol <sf-symbol> <farbe1> <farbe2> <ziel.iconset>
import AppKit
let a = CommandLine.arguments; func f(_ s: String) -> NSColor { let v = Int(s, radix: 16)!; return NSColor(srgbRed: CGFloat(v >> 16) / 255, green: CGFloat(v >> 8 & 255) / 255, blue: CGFloat(v & 255) / 255, alpha: 1) }
try! FileManager.default.createDirectory(atPath: a[4], withIntermediateDirectories: true)
for (g, n) in [(16, "16x16"), (32, "16x16@2x"), (32, "32x32"), (64, "32x32@2x"), (128, "128x128"), (256, "128x128@2x"), (256, "256x256"), (512, "256x256@2x"), (512, "512x512"), (1024, "512x512@2x")] {
  let b = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: g, pixelsHigh: g, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!; let s = CGFloat(g)
  NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: b); let r = NSRect(x: s * 0.098, y: s * 0.098, width: s * 0.804, height: s * 0.804)
  NSGradient(starting: f(a[2]), ending: f(a[3]))!.draw(in: NSBezierPath(roundedRect: r, xRadius: s * 0.18, yRadius: s * 0.18), angle: -90)
  let i = NSImage(systemSymbolName: a[1], accessibilityDescription: nil)!.withSymbolConfiguration(.init(pointSize: s * 0.36, weight: .medium).applying(.init(paletteColors: [.white])))!; let z = i.size, k = min(s * 0.5 / z.width, s * 0.5 / z.height)
  i.draw(in: NSRect(x: (s - z.width * k) / 2, y: (s - z.height * k) / 2, width: z.width * k, height: z.height * k)); NSGraphicsContext.restoreGraphicsState()
  try! b.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[4] + "/icon_\(n).png")) }
