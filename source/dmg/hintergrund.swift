// hintergrund <ziel.png> <faktor> <ueberschrift> <zeile>: Fensterbild der DMG, 680 x 440 Punkte. Heller Streifen hinter den Namen, der Finder schreibt sie hier immer schwarz.
import AppKit
let a = CommandLine.arguments, k = CGFloat(Double(a[2])!), B: CGFloat = 680, H: CGFloat = 440
func f(_ h: Int, _ al: CGFloat = 1) -> NSColor { NSColor(srgbRed: CGFloat(h >> 16) / 255, green: CGFloat(h >> 8 & 255) / 255, blue: CGFloat(h & 255) / 255, alpha: al) }
let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(B * k), pixelsHigh: Int(H * k), bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
r.size = NSSize(width: B, height: H); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); let c = NSGraphicsContext.current!.cgContext
// Koordinaten: y von unten
NSGradient(colorsAndLocations: (f(0xAEC3D3), 0), (f(0x93AFC5), 0.36), (f(0x5C7FA2), 0.60), (f(0x2F4A6B), 1))!.draw(in: NSRect(x: 0, y: 0, width: B, height: H), angle: 90)
// Huegel hinter der Bucht
func huegel(_ y: CGFloat, _ h: [(CGFloat, CGFloat)], _ farbe: NSColor) { let p = NSBezierPath(); p.move(to: NSPoint(x: 0, y: 0)); p.line(to: NSPoint(x: 0, y: y + h[0].1)); for i in 1..<h.count { let (x0, y0) = h[i - 1], (x1, y1) = h[i], m = (x0 + x1) / 2; p.curve(to: NSPoint(x: x1, y: y + y1), controlPoint1: NSPoint(x: m, y: y + y0), controlPoint2: NSPoint(x: m, y: y + y1)) }; p.line(to: NSPoint(x: B, y: 0)); p.close(); farbe.setFill(); p.fill() }
huegel(30, [(0, 44), (110, 62), (240, 22), (400, 14), (560, 46), (680, 70)], f(0x4A6B8C, 0.55))
// Bruecke: zwei Tuerme, Tragseile, Haenger, Fahrbahn
let rot = f(0xE2532F), dunkel = f(0xB93C1F), bahn: CGFloat = 44, spitze: CGFloat = 122, t1: CGFloat = 176, t2: CGFloat = 504
func seil(_ x: CGFloat) -> CGFloat { if x < t1 { let u = (t1 - x) / 220; return spitze - (spitze - bahn - 4) * (1.25 * u - 0.25 * u * u) }; if x > t2 { let u = (x - t2) / 220; return spitze - (spitze - bahn - 4) * (1.25 * u - 0.25 * u * u) }; let u = (x - (t1 + t2) / 2) / ((t2 - t1) / 2); return bahn + 9 + (spitze - bahn - 9) * u * u }
f(0xE2532F, 0.55).setStroke(); for i in stride(from: CGFloat(8), to: B, by: 12) where seil(i) > bahn + 3 { let p = NSBezierPath(); p.lineWidth = 0.7; p.move(to: NSPoint(x: i, y: bahn)); p.line(to: NSPoint(x: i, y: seil(i))); p.stroke() }
let s = NSBezierPath(); s.lineWidth = 2.2; s.lineJoinStyle = .round; for x in stride(from: CGFloat(-4), through: B + 4, by: 2) { let q = NSPoint(x: x, y: max(seil(x), bahn)); if x < 0 { s.move(to: q) } else { s.line(to: q) } }; rot.setStroke(); s.stroke()
for t in [t1, t2] { for (dx, w) in [(CGFloat(-9), CGFloat(5)), (4, 5)] { rot.setFill(); NSRect(x: t + dx, y: 6, width: w, height: spitze - 4).fill(); dunkel.setFill(); NSRect(x: t + dx + w - 1.4, y: 6, width: 1.4, height: spitze - 4).fill() }
  for (y, h) in [(CGFloat(112), CGFloat(6)), (92, 5), (71, 5), (24, 5)] { rot.setFill(); NSRect(x: t - 9, y: y, width: 18, height: h).fill() } }
rot.setFill(); NSRect(x: 0, y: bahn - 5, width: B, height: 5).fill(); dunkel.setFill(); NSRect(x: 0, y: bahn - 7, width: B, height: 2).fill()
// Nebel
c.saveGState(); for (x, y, w, h, al) in [(CGFloat(-80), CGFloat(-40), CGFloat(420), CGFloat(86), CGFloat(0.85)), (210, -46, 380, 84, 0.8), (430, -36, 360, 80, 0.85), (60, -20, 220, 48, 0.5), (400, -14, 200, 44, 0.5)] {
  let g = CGGradient(colorsSpace: CGColorSpace(name: CGColorSpace.sRGB)!, colors: [f(0xDCE6EE, al).cgColor, f(0xDCE6EE, 0).cgColor] as CFArray, locations: [0, 1])!; c.saveGState(); c.translateBy(x: x + w / 2, y: y + h / 2); c.scaleBy(x: w / h, y: 1); c.drawRadialGradient(g, startCenter: .zero, startRadius: 0, endCenter: .zero, endRadius: h / 2 * 1.25, options: []); c.restoreGState() }; c.restoreGState()
// Text und Pfeil
func text(_ t: String, _ x: CGFloat, _ oben: CGFloat, _ g: CGFloat, _ w: NSFont.Weight, _ al: CGFloat) { let n = NSAttributedString(string: t, attributes: [.font: NSFont.systemFont(ofSize: g, weight: w), .foregroundColor: f(0xFFFFFF, al)]); let z = n.size(); n.draw(at: NSPoint(x: x - z.width / 2, y: H - oben - z.height)) }
text(a[3], B / 2, 30, 24, .semibold, 1); text(a[4], B / 2, 64, 14, .regular, 0.92)
let y = H - 196, p = NSBezierPath(); p.lineWidth = 5; p.lineCapStyle = .round; p.lineJoinStyle = .round; p.move(to: NSPoint(x: 320, y: y)); p.line(to: NSPoint(x: 360, y: y)); p.move(to: NSPoint(x: 346, y: y + 14)); p.line(to: NSPoint(x: 360, y: y)); p.line(to: NSPoint(x: 346, y: y - 14)); f(0xFFFFFF, 0.9).setStroke(); p.stroke()
try! r.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[1]))
