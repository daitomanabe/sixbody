import AppKit
import SixbodyBridge

let channelCount = Int(SB_CHANNELS)
let channelNames = (0..<channelCount).map { String(cString: sb_channel_name(UInt32($0))) }
let defaultPreviewFrames = 4096
let previewOptions: [(frames: Int, label: String)] = [(64, "1.3 ms"), (512, "10.7 ms"), (4096, "85.3 ms"), (48000, "1 s")]
let wavLengthOptions = [1, 2, 5, 10, 30]
let audioFormatsText = "48 kHz WAV (1, 2 or 6 ch; 16/24/32-bit integer or 32/64-bit float) or raw 6-ch float32 LE"

struct ChannelSettings: Equatable, Sendable, Codable {
    var frequency: Double
    var amplitude = 0.1
    var gain = 0.0
    var phase = 0.0
    var delay = 0.0
    var inverted = false
    var fir = "1"

    init(_ index: Int) { frequency = Double(sb_demo_frequency(UInt32(index))) }

    func clamped(index: Int) -> ChannelSettings {
        func limit(_ value: Double, _ range: ClosedRange<Double>, _ fallback: Double) -> Double {
            value.isFinite ? min(max(value, range.lowerBound), range.upperBound) : fallback
        }
        var copy = self
        let defaults = ChannelSettings(index)
        copy.frequency = limit(frequency, 1...23999, defaults.frequency)
        copy.amplitude = limit(amplitude, 0...1, defaults.amplitude)
        copy.gain = limit(gain, -96...24, 0)
        copy.phase = limit(phase, -360...360, 0)
        copy.delay = limit(delay, 0...2048, 0)
        return copy
    }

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

// Raw values are the stored session identifiers; `title` is the label shown in the UI.
enum SignalSource: String, CaseIterable, Identifiable, Sendable, Codable {
    case tones
    case impulse
    case pcm = "file"

    var id: Self { self }
    var title: String {
        switch self {
        case .tones: "Sine waves"
        case .impulse: "Impulses"
        case .pcm: "Audio file"
        }
    }
    var bridgeValue: SBSource {
        switch self {
        case .tones: SB_TONES
        case .impulse: SB_IMPULSE
        case .pcm: SB_PCM
        }
    }
}

enum TelemetryState: String, CaseIterable, Identifiable, Sendable, Codable {
    case nominal
    case missing
    case unsafe

    var id: Self { self }
    var title: String { rawValue.capitalized }
    var bridgeValue: SBTelemetry {
        switch self {
        case .nominal: SB_NOMINAL
        case .missing: SB_MISSING
        case .unsafe: SB_UNSAFE
        }
    }
}

struct SessionSettings: Equatable, Sendable, Codable {
    var source = SignalSource.tones
    var input: URL?
    var telemetry = TelemetryState.nominal
    var muted = true
    var channels = (0..<channelCount).map(ChannelSettings.init)

    var validationMessage: String? {
        if let invalid = channels.firstIndex(where: { $0.coefficients == nil }) {
            return "\(channelNames[invalid]): Enter 1–64 finite FIR coefficients separated by commas."
        }
        if source == .pcm && input == nil { return "Choose an audio file: \(audioFormatsText)." }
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
    /// Raw fault id returned by the bridge with status 1 (for example "missing_telemetry").
    var fault: String?
    /// Raw input description from the bridge, e.g. "wav/2ch/int24"; nil for generated sources.
    var inputFormat: String?
    /// Sentence for the footer; set for faults and errors.
    var issue: String?

    /// Compact label such as "WAV · 2 ch · int24 → 6 ch" and the channel mapping for help text.
    var inputFormatDisplay: (text: String, mapping: String)? {
        guard let inputFormat else { return nil }
        let parts = inputFormat.split(separator: "/").map(String.init)
        guard parts.count == 3, let channels = Int(parts[1].dropLast(2)) else { return (inputFormat, "") }
        let kind = parts[0] == "wav" ? "WAV" : "Raw"
        let mapping = switch channels {
        case 1: "Copied to all six channels"
        case 2: "Left feeds LW1, LW2, LT; right feeds RT, RW1, RW2"
        default: "File order: LW1, LW2, LT, RT, RW1, RW2"
        }
        let expand = channels == 6 ? "" : " → 6 ch"
        return ("\(kind) · \(channels) ch · \(parts[2])\(expand)", mapping)
    }

    static func sentence(forFault id: String) -> String {
        switch id {
        case "hardware_requested": "Hardware output is not available in the simulator. Output stays muted."
        case "invalid_settings": "A channel setting is out of range. Output stays muted."
        case "invalid_block": "The simulator received an invalid block. Output stays muted."
        case "nonfinite_signal": "The input contains NaN or infinite samples. Output was muted from that block on."
        case "missing_telemetry":
            "Simulated telemetry is missing. Output is latched to silence; set Telemetry to Nominal to resume."
        case "unsafe_telemetry":
            "Simulated telemetry reports an unsafe state. Output is latched to silence; set Telemetry to Nominal to resume."
        default: "Simulator fault: \(id). Output stays muted."
        }
    }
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
        let fault = status == 0 ? nil : String(cString: message)
        let format = withUnsafeBytes(of: report.input_format) { bytes in
            String(decoding: bytes.prefix { $0 != 0 }, as: UTF8.self)
        }
        return RenderResult(frames: report.frames, limitedSamples: report.limited_samples, traces: traces,
                            fault: fault, inputFormat: format.isEmpty ? nil : format, issue: fault.map(RenderResult.sentence(forFault:)))
    }

    static func export(_ settings: SessionSettings, frames: Int, to target: URL) -> String? {
        if settings.source == .pcm && settings.input?.standardizedFileURL == target.standardizedFileURL {
            return "Choose a destination separate from the audio source."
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

enum ApplyTarget: String, CaseIterable {
    case gain, delay, polarity, fir, frequency, amplitude, phase, all
}

private struct PersistedSession: Codable {
    var settings: SessionSettings
    var duration: Int
    var previewFrames: Int
    var selected: Int
}

@MainActor
final class StudioModel: ObservableObject {
    static let sessionKey = "session.v1"

    @Published var settings = SessionSettings() {
        didSet {
            guard settings != oldValue else { return }
            exportMessage = nil
            exportedURL = nil
            if settings.muted || settings.source != oldValue.source || settings.input != oldValue.input ||
                settings.telemetry != oldValue.telemetry || settings.validationMessage != nil {
                preview = nil
            }
            scheduleSave()
            refresh()
        }
    }
    @Published var selected = 0 { didSet { if selected != oldValue { scheduleSave() } } }
    @Published var duration: Int = 2 { didSet { if duration != oldValue { scheduleSave() } } }
    @Published var previewFrames = defaultPreviewFrames {
        didSet {
            guard previewFrames != oldValue else { return }
            scheduleSave()
            refresh()
        }
    }
    @Published private(set) var preview: RenderResult?
    @Published private(set) var pending = true
    @Published private(set) var exporting = false
    @Published private(set) var exportMessage: String?
    @Published private(set) var exportedURL: URL?
    @Published private(set) var exportFailed = false
    var onExportFinished: (() -> Void)?
    private var previewTask: Task<Void, Never>?
    private var saveTask: Task<Void, Never>?
    private let persist: Bool

    var canExport: Bool {
        !exporting && !pending && settings.validationMessage == nil && settings.telemetry == .nominal &&
            preview?.issue == nil && (preview?.frames ?? 0) > 0
    }

    init(persist: Bool = false) {
        self.persist = persist
        if persist { restoreSession() }
        refresh()
    }

    // MARK: Session memory

    private func restoreSession() {
        guard let data = UserDefaults.standard.data(forKey: Self.sessionKey),
              let saved = try? JSONDecoder().decode(PersistedSession.self, from: data),
              saved.settings.channels.count == channelCount else { return }
        var restored = saved.settings
        restored.muted = true
        restored.telemetry = .nominal
        restored.channels = restored.channels.enumerated().map { $1.clamped(index: $0) }
        if let input = restored.input, !FileManager.default.fileExists(atPath: input.path) {
            restored.input = nil
            if restored.source == .pcm { restored.source = .tones }
        }
        settings = restored
        duration = wavLengthOptions.contains(saved.duration) ? saved.duration : 2
        previewFrames = previewOptions.contains { $0.frames == saved.previewFrames } ? saved.previewFrames : defaultPreviewFrames
        selected = min(max(saved.selected, 0), channelCount - 1)
    }

    private func scheduleSave() {
        guard persist else { return }
        saveTask?.cancel()
        saveTask = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(500))
            guard !Task.isCancelled else { return }
            self?.saveSessionNow()
        }
    }

    func saveSessionNow() {
        guard persist else { return }
        saveTask?.cancel()
        var stored = settings
        stored.muted = true
        stored.telemetry = .nominal
        let session = PersistedSession(settings: stored, duration: duration, previewFrames: previewFrames,
                                       selected: selected)
        if let data = try? JSONEncoder().encode(session) {
            UserDefaults.standard.set(data, forKey: Self.sessionKey)
        }
    }

    // MARK: Editing

    func selectFile(_ url: URL) {
        var new = settings
        new.input = url
        new.source = .pcm
        settings = new
    }

    func resetSelected() { settings.channels[selected] = ChannelSettings(selected) }

    func resetAll() { settings.channels = (0..<channelCount).map(ChannelSettings.init) }

    func applyToAll(_ target: ApplyTarget) {
        var new = settings
        let source = new.channels[selected]
        for index in new.channels.indices where index != selected {
            switch target {
            case .gain: new.channels[index].gain = source.gain
            case .delay: new.channels[index].delay = source.delay
            case .polarity: new.channels[index].inverted = source.inverted
            case .fir: new.channels[index].fir = source.fir
            case .frequency: new.channels[index].frequency = source.frequency
            case .amplitude: new.channels[index].amplitude = source.amplitude
            case .phase: new.channels[index].phase = source.phase
            case .all: new.channels[index] = source
            }
        }
        settings = new
    }

    func showNotice(_ text: String) {
        exportMessage = text
        exportedURL = nil
        exportFailed = false
    }

    func refresh() {
        previewTask?.cancel()
        let snapshot = settings
        let frames = previewFrames
        pending = true
        previewTask = Task { [weak self] in
            try? await Task.sleep(for: .milliseconds(45))
            guard !Task.isCancelled else { return }
            let result = await Task.detached(priority: .userInitiated) {
                RenderEngine.render(snapshot, frames: frames)
            }.value
            guard !Task.isCancelled else { return }
            self?.preview = result
            self?.pending = false
        }
    }

    func export(to url: URL, frames override: Int? = nil) async {
        while pending, let task = previewTask { await task.value }
        guard canExport else { return }
        exporting = true
        exportMessage = nil
        exportedURL = nil
        exportFailed = false
        let snapshot = settings
        let frames = override ?? duration * Int(SB_SAMPLE_RATE)
        let issue = await Task.detached(priority: .userInitiated) {
            RenderEngine.export(snapshot, frames: frames, to: url)
        }.value
        exportMessage = issue ?? "Saved \(url.lastPathComponent)"
        exportedURL = issue == nil ? url : nil
        exportFailed = issue != nil
        exporting = false
        onExportFinished?()
    }
}
