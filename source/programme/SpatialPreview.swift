// Ersatz fuer Apples Framework "SpatialPreview" (macOS 27), das es nur fuer ARM gibt. Die Vorschau fragt beim Oeffnen eines Dokuments, ob eine
// Apple Vision Pro verbunden ist. Hier lautet die Antwort immer "nein"; alles andere wird dadurch nie benutzt und meldet zur Sicherheit einen Fehler.
import Foundation
import Network
import UniformTypeIdentifiers
public struct NichtVerfuegbar: Error { init() {} }
public final class ConnectedSpatialEndpointObserver { public init() {} ; public var isEndpointAvailable: Bool { false } }
public enum SpatialPreviewSessionState { case waiting, connected, interrupted, invalidated }
public struct SpatialPreviewEndpoint { public init(nwEndpoint: Network.NWEndpoint) {} }
public final class DocumentPreviewSession {
  public init(name: String, contentType: UTType) {}
  public var state: SpatialPreviewSessionState { .invalidated }
  public func start(endpoint: SpatialPreviewEndpoint) async throws { throw NichtVerfuegbar() }
  public func updateContents(url: URL) async throws { throw NichtVerfuegbar() }
  public func close() async throws {} }
