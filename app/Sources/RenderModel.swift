import AppKit
import SixbodyBridge

let channelCount = Int(SB_CHANNELS)
let channelNames = (0..<channelCount).map { String(cString: sb_channel_name(UInt32($0))) }
let previewFrameCount = 4096

struct ChannelSettings: Equatable, Sendable {
    var frequency: Double
    var amplitude = 0.1
    var gain = 0.0
    var phase = 0.0
    var delay = 0.0
    var inverted = false
    var fir = "1"

    init(_ index: Int) { frequency = Double(sb_demo_frequency(UInt32(index))) }

    var coefficients: [Float]? {
        let parts = fir.split(separator: ",", omittingEmptySubsequences: false)
        guard (1...Int(SB_MAX_TAPS)).contains(parts.count) else { return nil }
        let values = parts.compactMap { Float($0.trimmingCharacters(in: .whitespacesAndNewlines)) }
        guard values.count == parts.count, values.allSatisfy(\.isFinite) else { return nil }
        return values
    }

    func bridgeValue(_ taps: [Float]) -> SBChannel {
        var value = SBChannel()
        value.frequency_hz = Float(frequency)
        value.amplitude = Float(amplitude)
        value.gain_db = Float(gain)
        value.phase_deg = Float(phase)
        value.delay_samples = Float(delay)
        value.polarity = inverted ? -1 : 1
        value.fir_size = UInt32(taps.count)
        withUnsafeMutableBytes(of: &value.fir) { destination in
            taps.withUnsafeBytes { destination.copyBytes(from: $0) }
        }
        return value
    }
}

enum SignalSource: String, CaseIterable, Identifiable, Sendable {
    case tones = "Sine waves"
    case impulse = "Impulses"
    case pcm = "PCM file"

    var id: Self { self }
    var bridgeValue: SBSource {
        switch self {
        case .tones: SB_TONES
        case .impulse: SB_IMPULSE
        case .pcm: SB_PCM
        }
    }
}

enum TelemetryState: String, CaseIterable, Identifiable, Sendable {
    case nominal = "Nominal"
    case missing = "Missing"
    case unsafe = "Unsafe"

    var id: Self { self }
    var bridgeValue: SBTelemetry {
        switch self {
        case .nominal: SB_NOMINAL
        case .missing: SB_MISSING
        case .unsafe: SB_UNSAFE
        }
    }
}

struct SessionSettings: Equatable, Sendable {
    var source = SignalSource.tones
    var input: URL?
    var telemetry = TelemetryState.nominal
    var muted = true
    var channels = (0..<channelCount).map(ChannelSettings.init)

    var validationMessage: String? {
        if let invalid = channels.firstIndex(where: { $0.coefficients == nil }) {
            return "\(channelNames[invalid]): Enter 1–64 finite FIR coefficients separated by commas."
        }
        if source == .pcm && input == nil { return "Choose a 48 kHz, 6-channel float32 LE PCM file." }
        return nil
    }
}

struct Trace: Sendable {
    var samples: [Float] = []
    var peak: Float = 0
    var rms: Float = 0
}

struct RenderResult: Sendable {
    var frames: UInt64 = 0
    var limitedSamples: UInt64 = 0
    var traces = Array(repeating: Trace(), count: channelCount)
    var issue: String?
}

enum RenderEngine {
    static func render(_ settings: SessionSettings, frames: Int, output: URL? = nil) -> RenderResult {
        if let issue = settings.validationMessage { return RenderResult(issue: issue) }
        let channels = settings.channels.compactMap { channel in
            channel.coefficients.map { channel.bridgeValue($0) }
        }
        var report = SBReport()
        var message = [CChar](repeating: 0, count: 512)
        var samples = output == nil ? [Float](repeating: 0, count: frames * channelCount) : []
        let status = (settings.input?.path ?? "").withCString { input in
            func run(_ path: UnsafePointer<CChar>?) -> Int32 {
                sb_render(settings.source.bridgeValue, settings.telemetry.bridgeValue, settings.muted ? 1 : 0,
                          channels, input, path, UInt64(frames), &samples, &report, &message, UInt32(message.count))
            }
            if let output { return output.path.withCString { run($0) } }
            return run(nil)
        }
        if status == 2 { return RenderResult(issue: String(cString: message)) }
        let framesInMemory = output == nil ? Int(report.frames) : 0
        let peaks = withUnsafeBytes(of: report.peak) { Array($0.bindMemory(to: Float.self)) }
        let rms = withUnsafeBytes(of: report.rms) { Array($0.bindMemory(to: Float.self)) }
        let traces = (0..<channelCount).map { channel in
            Trace(samples: (0..<framesInMemory).map { samples[$0 * channelCount + channel] },
                  peak: peaks[channel], rms: rms[channel])
        }
        return RenderResult(frames: report.frames, limitedSamples: report.limited_samples, traces: traces,
                            issue: status == 0 ? nil : String(cString: message))
    }

    static func export(_ settings: SessionSettings, frames: Int, to target: URL) -> String? {
        if settings.source == .pcm && settings.input?.standardizedFileURL == target.standardizedFileURL {
            return "Choose a destination separate from the PCM source."
        }
        let temp = target.deletingLastPathComponent().appending(path: ".sixbody-\(UUID().uuidString).wav")
        defer { try? FileManager.default.removeItem(at: temp) }
        let result = render(settings, frames: frames, output: temp)
        if let issue = result.issue { return issue }
        // The save panel explicitly approves the destination, including replacement.
        // Rename in the same directory keeps the previous WAV intact until rendering succeeds.
        if rename(temp.path, target.path) != 0 { return String(cString: strerror(errno)) }
        return nil
    }
}

@MainActor
final class StudioModel: ObservableObject {
    @Published var settings = SessionSettings() {
        didSet {
            guard settings != oldValue else { return }
            exportMessage = nil
            if settings.muted || settings.source != oldValue.source || settings.input != oldValue.input ||
                settings.telemetry != oldValue.telemetry || settings.validationMessage != nil {
                preview = nil
            }
            refresh()
        }
    }
    @Published var selected = 0
    @Published var duration: Int = 2
    @Published private(set) var preview: RenderResult?
    @Published private(set) var pending = true
    @Published private(set) var exporting = false
    @Published private(set) var exportMessage: String?
    @Published private(set) var exportFailed = false
    var onExportFinished: (() -> Void)?
    private var previewTask: Task<Void, Never>?

    var canExport: Bool {
        !exporting && !pending && settings.validationMessage == nil && settings.telemetry == .nominal &&
            preview?.issue == nil && (preview?.frames ?? 0) > 0
    }

    init() { refresh() }

    func selectFile(_ url: URL) {
        var new = settings
        new.input = url
        new.source = .pcm
        settings = new
    }

    func refresh() {
        previewTask?.cancel()
        let snapshot = settings
        pending = true
        previewTask = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(45))
            guard !Task.isCancelled else { return }
            let result = await Task.detached(priority: .userInitiated) {
                RenderEngine.render(snapshot, frames: previewFrameCount)
            }.value
            guard !Task.isCancelled else { return }
            self?.preview = result
            self?.pending = false
        }
    }

    func export(to url: URL, frames override: Int? = nil) async {
        guard canExport else { return }
        exporting = true
        exportMessage = nil
        exportFailed = false
        let snapshot = settings
        let frames = override ?? duration * Int(SB_SAMPLE_RATE)
        let issue = await Task.detached(priority: .userInitiated) {
            RenderEngine.export(snapshot, frames: frames, to: url)
        }.value
        exportMessage = issue ?? "Saved \(url.lastPathComponent)"
        exportFailed = issue != nil
        exporting = false
        onExportFinished?()
    }
}
