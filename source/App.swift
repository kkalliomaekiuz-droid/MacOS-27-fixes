// Oberflaeche beider Mac27-Apps. Was die App tut, steht in app.json und im Motor-Skript daneben.
import AppKit
import CryptoKit
import SwiftUI

struct Teil: Codable, Identifiable { let id, name, text, symbol: String }
struct Plan: Codable { let titel, satz, motor, symbol: String; let kdk: Bool; let teile: [Teil] }
struct Ziel: Identifiable, Hashable { var id: String { sys }; let name, version, bau, sys, daten: String }
struct Zustand { var art = "?"; var text = "Checking…" }
struct KDKEintrag: Codable { let build, version, url: String; let sha256sum: String?; let fileSize: Int? }
enum KDKStand: Equatable { case unbekannt, da(String), fehlt, laedt(Double, String), prueft, installiert, fehler(String) }
struct Fehler: Error { let text: String; init(_ t: String) { text = t } }
let kdkListe = "https://dortania.github.io/KdkSupportPkg/manifest.json" // Sammlung von Apples KDKs, Echtheit prueft der Motor an Apples Signatur
let umgebung = ProcessInfo.processInfo.environment

@discardableResult func starte(_ pfad: String, _ args: [String], zeile: ((String) -> Void)? = nil) -> (code: Int32, aus: String) {
  let p = Process(), r = Pipe(); p.executableURL = URL(fileURLWithPath: pfad); p.arguments = args; p.standardOutput = r; p.standardError = r; p.standardInput = FileHandle.nullDevice
  do { try p.run() } catch { return (127, "cannot start \(pfad)") }
  var alles = Data(), rest = Data()
  while true { let d = r.fileHandleForReading.availableData; if d.isEmpty { break }; alles.append(d); guard let z = zeile else { continue }; rest.append(d)
    while let i = rest.firstIndex(where: { $0 == 10 || $0 == 13 }) { z(String(decoding: rest[rest.startIndex..<i], as: UTF8.self)); rest = Data(rest[(i + 1)...]) } }
  if let z = zeile, !rest.isEmpty { z(String(decoding: rest, as: UTF8.self)) }
  p.waitUntilExit(); return (p.terminationStatus, String(decoding: alles, as: UTF8.self))
}
func plist(_ args: [String]) -> [String: Any] { let r = starte("/usr/sbin/diskutil", args); return (try? PropertyListSerialization.propertyList(from: Data(r.aus.utf8), format: nil)) as? [String: Any] ?? [:] }
func eigenes() -> (version: String, bau: String) { let d = NSDictionary(contentsOfFile: "/System/Library/CoreServices/SystemVersion.plist"); return (d?["ProductVersion"] as? String ?? "", d?["ProductBuildVersion"] as? String ?? "") }

@MainActor final class Modell: ObservableObject {
  let plan: Plan, ordner: String
  @Published var ziele: [Ziel] = []; @Published var ziel: Ziel?; @Published var stand: [String: Zustand] = [:]; @Published var wahl: Set<String> = []
  @Published var kdk = KDKStand.unbekannt; @Published var laeuft = false; @Published var schritt = ""; @Published var protokoll: [String] = []; @Published var meldung: (gut: Bool, text: String)?; @Published var neu = false; @Published var sucht = true
  var abbruch: (() -> Void)?
  let probe = umgebung["MAC27_TEST_SYS"] != nil
  init() {
    ordner = Bundle.main.resourcePath ?? "."
    plan = try! JSONDecoder().decode(Plan.self, from: Data(contentsOf: URL(fileURLWithPath: ordner + "/app.json")))
    wahl = Set(plan.teile.map(\.id)); Task { await suche() }
  }
  var tahoe: Bool { eigenes().version.hasPrefix("26.") }
  var bereit: Bool { ziel != nil && !laeuft && tahoe && !wahl.isEmpty }
  var fertig: Bool { !plan.teile.isEmpty && plan.teile.allSatisfy { stand[$0.id]?.art == "ok" } }

  func suche() async {
    sucht = true; pruefeKDK()
    let gefunden: [Ziel] = await Task.detached {
      if let s = umgebung["MAC27_TEST_SYS"], let d = umgebung["MAC27_TEST_DATA"] { return [Ziel(name: "Test folder", version: "27.2", bau: "26B123", sys: s, daten: d)] }
      var gruppen: [String: [String: String]] = [:]; let eigene = plist(["info", "-plist", "/"])["APFSVolumeGroupID"] as? String ?? "-"
      for c in plist(["apfs", "list", "-plist"])["Containers"] as? [[String: Any]] ?? [] { for v in c["Volumes"] as? [[String: Any]] ?? [] {
        guard let rolle = (v["Roles"] as? [String])?.first, rolle == "System" || rolle == "Data", let dev = v["DeviceIdentifier"] as? String else { continue }
        let i = plist(["info", "-plist", dev]); guard let g = i["APFSVolumeGroupID"] as? String, !g.isEmpty, g != eigene else { continue }
        var m = i["MountPoint"] as? String ?? ""; if m.isEmpty { starte("/usr/sbin/diskutil", ["mount", dev]); m = plist(["info", "-plist", dev])["MountPoint"] as? String ?? "" }
        gruppen[g, default: [:]][rolle] = m; if rolle == "System" { gruppen[g]?["name"] = v["Name"] as? String ?? dev } } }
      return gruppen.values.compactMap { g in guard let s = g["System"], let d = g["Data"], !s.isEmpty, !d.isEmpty, let v = NSDictionary(contentsOfFile: s + "/System/Library/CoreServices/SystemVersion.plist"), let n = v["ProductVersion"] as? String, n.hasPrefix("27") else { return nil }
        return Ziel(name: g["name"] ?? "macOS 27", version: n, bau: v["ProductBuildVersion"] as? String ?? "", sys: s, daten: d) }.sorted { $0.name < $1.name }
    }.value
    ziele = gefunden; if let z = ziel, gefunden.contains(z) {} else { ziel = gefunden.first }; sucht = false; await pruefe()
  }
  func pruefe() async {
    guard let z = ziel else { stand = [:]; return }; let m = ordner + "/" + plan.motor
    let aus = await Task.detached { starte("/bin/bash", [m, "status", z.sys, z.daten]).aus }.value; var n: [String: Zustand] = [:]
    for l in aus.split(separator: "\n") { let f = l.split(separator: "|", maxSplits: 3).map(String.init); if f.count == 4, f[0] == "PART" { n[f[1]] = Zustand(art: f[2], text: f[3]) } }
    stand = n; if n.isEmpty { meldung = (false, aus.split(separator: "\n").first { $0.hasPrefix("ERROR") }.map { String($0.dropFirst(7)) } ?? "Cannot read the state of macOS 27.") }
  }
  func notiere(_ z: String) { var t = z.trimmingCharacters(in: .whitespaces); guard !t.isEmpty else { return }
    if t.hasPrefix("STEP ") { var s = String(t.dropFirst(5)); for p in plan.teile where s.hasSuffix(" " + p.id) { s = s.dropLast(p.id.count) + p.name }; schritt = s; t = "STEP " + s }; protokoll.append(t); if protokoll.count > 400 { protokoll.removeFirst(100) } }

  // Motor mit Administratorrechten starten; macOS fragt selbst nach dem Passwort
  func motor(_ args: [String]) async -> (Bool, String) {
    let m = ordner + "/" + plan.motor, q = { (s: String) in "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'" }
    var pf = [m] + args; let r: (code: Int32, aus: String)
    if probe { r = await Task.detached { [weak self] in starte("/bin/bash", pf) { z in Task { @MainActor in self?.notiere(z) } } }.value }
    else {
      let log = NSTemporaryDirectory() + "mac27-\(UUID().uuidString).log"; FileManager.default.createFile(atPath: log, contents: nil); pf = pf.map(q)
      let befehl = "/bin/bash " + pf.joined(separator: " ") + " > " + q(log) + " 2>&1", a = { (s: String) in s.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"") }
      let text = "do shell script \"\(a(befehl))\" with prompt \"\(a(plan.titel)) wants to change macOS 27.\" with administrator privileges"
      let t = Task { [weak self] in var o: UInt64 = 0; while !Task.isCancelled { if let h = FileHandle(forReadingAtPath: log) { try? h.seek(toOffset: o); let d = h.readDataToEndOfFile(); try? h.close(); if let e = d.lastIndex(of: 10) { let n = d[d.startIndex...e]; o += UInt64(n.count); for z in String(decoding: n, as: UTF8.self).split(separator: "\n") { self?.notiere(String(z)) } } }; try? await Task.sleep(nanoseconds: 250_000_000) } }
      let e = await Task.detached { starte("/usr/bin/osascript", ["-e", text]) }.value; try? await Task.sleep(nanoseconds: 400_000_000); t.cancel()
      let inhalt = (try? String(contentsOfFile: log, encoding: .utf8)) ?? ""; try? FileManager.default.removeItem(atPath: log); if e.aus.contains("-128") { return (false, "Canceled. Nothing was changed.") }; r = (e.code, inhalt.isEmpty ? "ERROR: " + e.aus : inhalt)
    }
    if r.code == 0 { return (true, "") }
    let f = r.aus.split(separator: "\n").last { $0.hasPrefix("ERROR") }.map { String($0.dropFirst(7)) }; return (false, f ?? "Unexpected error, see the log.")
  }
  func los(_ befehl: String) { guard let z = ziel, !laeuft else { return }
    laeuft = true; meldung = nil; protokoll = []; schritt = ""
    Task {
      var liste = plan.teile.map(\.id).filter(wahl.contains), gut = true, text = ""
      if befehl == "installieren", plan.kdk, liste.contains("kexte"), neu || stand["kexte"]?.art != "ok" { if case .da = kdk {} else { (gut, text) = await holeKDK() } }
      if gut { if befehl == "installieren", neu { liste.append("--neu") }; schritt = "Waiting for your password…"; (gut, text) = await motor([befehl, z.sys, z.daten] + liste) }
      await pruefe(); pruefeKDK(); laeuft = false; schritt = ""
      meldung = (gut, gut ? (befehl == "installieren" ? "Done. Start macOS 27 now." : "Reset. The previous files are active again.") : text)
    } }

  // ---- KDK
  func pruefeKDK() { guard plan.kdk else { return }; let bau = eigenes().bau, o = "/Library/Developer/KDKs"
    let da = ((try? FileManager.default.contentsOfDirectory(atPath: o)) ?? []).filter { $0.hasSuffix(".kdk") && $0.hasPrefix("KDK_26.") && FileManager.default.fileExists(atPath: "\(o)/\($0)/System/Library/Extensions/AMDSupport.kext") }
    if let k = da.first(where: { $0.contains("_\(bau).") }) ?? da.sorted().last { kdk = .da(k.dropFirst(4).dropLast(4).replacingOccurrences(of: "_", with: " (") + ")") } else { switch kdk { case .fehler: break; default: kdk = .fehlt } } }
  func nurKDK() { guard !laeuft else { return }; laeuft = true; meldung = nil; protokoll = []; Task { let (g, t) = await holeKDK(); laeuft = false; schritt = ""; meldung = (g, g ? "The KDK is installed." : t) } }
  func holeKDK() async -> (Bool, String) {
    do {
      kdk = .laedt(0, "Looking for the matching KDK"); schritt = "Looking for the matching KDK"; let (v, b) = eigenes()
      let liste: [KDKEintrag]; do { let (d, a) = try await URLSession.shared.data(from: URL(string: probe ? umgebung["MAC27_TEST_KDK"] ?? kdkListe : kdkListe)!); guard (a as? HTTPURLResponse)?.statusCode == 200 else { throw Fehler("") }; liste = try JSONDecoder().decode([KDKEintrag].self, from: d) } catch { throw Fehler("Cannot reach the KDK list. Check your internet connection.") }
      guard let k = waehle(liste, v, b), let u = URL(string: k.url), (u.scheme == "https" && u.host == "github.com" && u.path.hasPrefix("/dortania/KdkSupportPkg/")) || (probe && u.host == "localhost") else { throw Fehler("There is no KDK for macOS \(v) (\(b)) yet.") }
      guard let soll = k.sha256sum, soll.count == 64 else { throw Fehler("The KDK list has no checksum. Nothing was downloaded.") }
      notiere("Downloading KDK \(k.version) (\(k.build))"); let o = FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("Mac27Polaris"); try FileManager.default.createDirectory(at: o, withIntermediateDirectories: true); let datei = o.appendingPathComponent("KDK_\(k.version)_\(k.build).dmg")
      if !FileManager.default.fileExists(atPath: datei.path) { let frei = (try? o.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey]).volumeAvailableCapacityForImportantUsage) ?? 0; if frei < 8_000_000_000 { throw Fehler("Not enough space: the KDK needs about 7 GB.") }
        schritt = "Downloading KDK \(k.version)"; let l = Lader(datei) { p, t in Task { @MainActor [weak self] in if case .laedt = self?.kdk { self?.kdk = .laedt(p, t) } } }; abbruch = { l.abbrechen() }; defer { abbruch = nil }; try await l.lade(u) }
      kdk = .prueft; schritt = "Comparing the checksum"; let ist = await Task.detached { summe(datei) }.value
      guard ist == soll.lowercased() else { try? FileManager.default.removeItem(at: datei); throw Fehler("The downloaded file is incomplete. Try again.") }
      notiere("Checksum matches"); kdk = .installiert; schritt = "Waiting for your password…"; let (g, t) = await motor(["kdk", datei.path]); guard g else { throw Fehler(t) }
      if !probe { try? FileManager.default.removeItem(at: datei) }; kdk = .fehlt; pruefeKDK(); return (true, "")
    } catch { let t = (error as? Fehler)?.text ?? ((error as? URLError)?.code == .cancelled ? "Download canceled." : "The download was interrupted. Try again."); kdk = .fehler(t); return (false, t) }
  }
  func waehle(_ l: [KDKEintrag], _ v: String, _ b: String) -> KDKEintrag? { // genau dieses macOS, sonst das naechstaeltere derselben Reihe, sonst das naechstneuere
    if let k = l.first(where: { $0.build == b }) { return k }; let h = String(v.split(separator: ".")[0]); func vor(_ x: KDKEintrag, _ y: KDKEintrag) -> Bool { x.version.compare(y.version, options: .numeric) == .orderedAscending }
    let r = l.filter { ($0.version == h || $0.version.hasPrefix(h + ".")) && !$0.build.contains(where: \.isLowercase) }
    return r.filter { $0.version.compare(v, options: .numeric) != .orderedDescending }.max(by: vor) ?? r.min(by: vor)
  }
}
func summe(_ u: URL) -> String { guard let h = try? FileHandle(forReadingFrom: u) else { return "" }; var s = SHA256(); while let d = try? h.read(upToCount: 8 << 20), !d.isEmpty { s.update(data: d) }; return s.finalize().map { String(format: "%02x", $0) }.joined() }
final class Lader: NSObject, URLSessionDownloadDelegate {
  let ziel: URL, melde: (Double, String) -> Void; var weiter: CheckedContinuation<Void, Error>?, aufgabe: URLSessionDownloadTask?, fehler: Error?, zuletzt = Date.distantPast
  init(_ z: URL, _ m: @escaping (Double, String) -> Void) { ziel = z; melde = m }
  func lade(_ u: URL) async throws { let s = URLSession(configuration: .default, delegate: self, delegateQueue: nil); defer { s.finishTasksAndInvalidate() }; try await withCheckedThrowingContinuation { c in weiter = c; aufgabe = s.downloadTask(with: u); aufgabe?.resume() } }
  func abbrechen() { aufgabe?.cancel() }
  func urlSession(_ s: URLSession, downloadTask: URLSessionDownloadTask, didWriteData: Int64, totalBytesWritten n: Int64, totalBytesExpectedToWrite g: Int64) { guard Date().timeIntervalSince(zuletzt) > 0.2, g > 0 else { return }; zuletzt = Date(); melde(Double(n) / Double(g), "\(n / 1_000_000) of \(g / 1_000_000) MB") }
  func urlSession(_ s: URLSession, downloadTask t: URLSessionDownloadTask, didFinishDownloadingTo o: URL) { do { guard (t.response as? HTTPURLResponse)?.statusCode == 200 else { throw URLError(.badServerResponse) }; try? FileManager.default.removeItem(at: ziel); try FileManager.default.moveItem(at: o, to: ziel) } catch { fehler = error } }
  func urlSession(_ s: URLSession, task: URLSessionTask, didCompleteWithError e: Error?) { if let f = e ?? fehler { weiter?.resume(throwing: f) } else { weiter?.resume() }; weiter = nil }
}

// ---- Ansicht
struct Marke: View { let art: String
  var body: some View { switch art { case "ok": Image(systemName: "checkmark.circle.fill").foregroundStyle(.green); case "halb": Image(systemName: "exclamationmark.triangle.fill").foregroundStyle(.orange); case "fehlt": Image(systemName: "circle.dashed").foregroundStyle(.secondary); default: ProgressView().controlSize(.small) } } }
struct Reihe<R: View>: View { let symbol, name, text: String; @ViewBuilder let rechts: R
  var body: some View { HStack(spacing: 12) { Image(systemName: symbol).font(.system(size: 17)).foregroundStyle(.tint).frame(width: 28)
    VStack(alignment: .leading, spacing: 2) { Text(name).fontWeight(.medium); Text(text).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true) }; Spacer(minLength: 12); rechts }.padding(.vertical, 9).padding(.horizontal, 14) } }
struct Karte<I: View>: View { @ViewBuilder let inhalt: I
  var body: some View { VStack(spacing: 0) { inhalt }.background(Color(nsColor: .controlBackgroundColor), in: RoundedRectangle(cornerRadius: 10)).overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(Color(nsColor: .separatorColor))) } }
struct Haupt: View { @ObservedObject var m: Modell; @State private var fragen = false; @State private var offen = false
  var body: some View { VStack(alignment: .leading, spacing: 16) {
    HStack(spacing: 14) { Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 56, height: 56); VStack(alignment: .leading, spacing: 2) { Text(m.plan.titel).font(.title2.bold()); Text(m.plan.satz).foregroundStyle(.secondary) }; Spacer() }
    Karte { zielreihe; if m.plan.kdk { Divider().padding(.leading, 54); kdkreihe } }
    Karte { ForEach(Array(m.plan.teile.enumerated()), id: \.element.id) { i, t in if i > 0 { Divider().padding(.leading, 54) }
      Reihe(symbol: t.symbol, name: t.name, text: t.text) { if m.ziel != nil { Marke(art: m.stand[t.id]?.art ?? "?").help(m.stand[t.id]?.text ?? "Checking").accessibilityLabel(m.stand[t.id]?.text ?? "Checking") }
        Toggle(t.name, isOn: Binding(get: { m.wahl.contains(t.id) }, set: { if $0 { m.wahl.insert(t.id) } else { m.wahl.remove(t.id) } })).labelsHidden().toggleStyle(.switch).controlSize(.small) } } }.disabled(m.laeuft)
    meldung
    if !m.protokoll.isEmpty { DisclosureGroup("Log", isExpanded: $offen) { ScrollView { Text(m.protokoll.joined(separator: "\n")).font(.system(.caption, design: .monospaced)).textSelection(.enabled).frame(maxWidth: .infinity, alignment: .leading).padding(8) }.frame(height: 130).background(Color(nsColor: .textBackgroundColor), in: RoundedRectangle(cornerRadius: 6)) } }
    HStack { Button("Reset…") { fragen = true }.disabled(!m.bereit); Spacer(); Toggle("Rebuild everything", isOn: $m.neu).disabled(m.laeuft).help("Also rebuilds parts that are already installed")
      Button(m.fertig && !m.neu ? "Everything installed" : "Install") { m.los("installieren") }.keyboardShortcut(.defaultAction).disabled(!m.bereit || (m.fertig && !m.neu)) }
  }.padding(22).frame(width: 600)
    .confirmationDialog("Reset the selected parts?", isPresented: $fragen) { Button("Reset", role: .destructive) { m.los("zurueck") }; Button("Cancel", role: .cancel) {} } message: { Text(m.plan.kdk ? "After this, macOS 27 may show no picture or draw without the graphics card. Install sets everything up again." : "The old problems will be back. Install sets everything up again.") } }
  @ViewBuilder var zielreihe: some View {
    let z = m.ziel, kein = m.sucht ? "Searching volumes" : "No macOS 27 with NullMoth found on this Mac"
    Reihe(symbol: "internaldrive", name: z?.name ?? "macOS 27", text: !m.tahoe ? "Open this app in macOS 26 (Tahoe), not in macOS 27" : z.map { "macOS \($0.version) (\($0.bau))" } ?? kein) {
      if m.sucht { ProgressView().controlSize(.small) } else { if m.ziele.count > 1 { Picker("Volume", selection: Binding(get: { m.ziel }, set: { m.ziel = $0; m.stand = [:]; Task { await m.pruefe() } })) { ForEach(m.ziele) { Text($0.name).tag(Optional($0)) } }.labelsHidden().fixedSize() }; Button("Search Again") { m.meldung = nil; Task { await m.suche() } }.disabled(m.laeuft) } } }
  @ViewBuilder var kdkreihe: some View {
    let e = eigenes()
    switch m.kdk {
    case .da(let n): Reihe(symbol: "hammer", name: "KDK from Apple", text: "\(n) is installed") { Marke(art: "ok") }
    case .laedt(let p, let t): Reihe(symbol: "hammer", name: "Downloading the KDK", text: t) { ProgressView(value: p).frame(width: 130); Button("Cancel") { m.abbruch?() } }
    case .prueft: Reihe(symbol: "hammer", name: "KDK from Apple", text: "Comparing the checksum") { ProgressView().controlSize(.small) }
    case .installiert: Reihe(symbol: "hammer", name: "KDK from Apple", text: "Installing, this takes a few minutes") { ProgressView().controlSize(.small) }
    case .fehler(let t): Reihe(symbol: "hammer", name: "KDK from Apple", text: t) { Button("Try Again") { m.nurKDK() }.disabled(m.laeuft) }
    default: Reihe(symbol: "hammer", name: "KDK from Apple", text: "For macOS \(e.version) (\(e.bau)): 1.2 GB download, 5 GB on disk. The app does this for you.") { Button("Download Now") { m.nurKDK() }.disabled(m.laeuft || !m.tahoe) } } }
  @ViewBuilder var meldung: some View {
    if m.laeuft { HStack(spacing: 8) { ProgressView().controlSize(.small); Text(m.schritt.isEmpty ? "Working…" : m.schritt) } }
    else if let x = m.meldung { Label(x.text, systemImage: x.gut ? "checkmark.circle.fill" : "xmark.octagon.fill").foregroundStyle(x.gut ? .green : .red).fixedSize(horizontal: false, vertical: true) } }
}
final class Vertreter: NSObject, NSApplicationDelegate { static var modell: Modell?
  func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { true }
  func applicationShouldTerminate(_ s: NSApplication) -> NSApplication.TerminateReply { MainActor.assumeIsolated { guard Vertreter.modell?.laeuft == true else { return .terminateNow }; let a = NSAlert(); a.messageText = "The app is still working"; a.informativeText = "Wait until it has finished."; a.runModal(); return .terminateCancel } } }
@main struct Mac27: App { @NSApplicationDelegateAdaptor(Vertreter.self) var v; @StateObject var m: Modell
  init() { let x = Modell(); _m = StateObject(wrappedValue: x); Vertreter.modell = x }
  var body: some Scene { Window(m.plan.titel, id: "haupt") { Haupt(m: m).task { if let b = umgebung["MAC27_AUTO"] { while m.sucht { try? await Task.sleep(nanoseconds: 200_000_000) }; if b == "kdk" { m.nurKDK() } else { m.los(b) } } } }.windowResizability(.contentSize).commands { CommandGroup(replacing: .newItem) {} } } }
