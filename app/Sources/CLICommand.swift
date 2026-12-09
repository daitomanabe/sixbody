import Foundation
import SixbodyBridge

/// Builds the sixbody-sim command line that reproduces a set of settings.
enum CLICommand {
    static func number(_ value: Float) -> String {
        var text = value.description
        if text.hasSuffix(".0") { text.removeLast(2) }
        return text
    }

    static func quoted(_ text: String) -> String {
        "'" + text.replacingOccurrences(of: "'", with: "'\\''") + "'"
    }

    static func build(_ settings: SessionSettings, wavSeconds: Int) -> String? {
        guard settings.validationMessage == nil else { return nil }
        var tokens = ["./build/sixbody-sim"]
        switch settings.source {
        case .tones:
            tokens += ["--demo", "tones", "--frames", String(wavSeconds * Int(SB_SAMPLE_RATE))]
        case .impulse:
            tokens += ["--demo", "impulse", "--frames", String(wavSeconds * Int(SB_SAMPLE_RATE))]
        case .pcm:
            tokens += ["--input", quoted(settings.input?.path ?? "")]
        }
        if !settings.muted { tokens.append("--unmute") }
        switch settings.telemetry {
        case .nominal: break
        case .missing: tokens += ["--telemetry", "missing"]
        case .unsafe: tokens += ["--telemetry", "unsafe"]
        }
        for (index, channel) in settings.channels.enumerated() {
            let id = String(index + 1)
            if settings.source == .tones {
                let frequency = Float(channel.frequency)
                if frequency != Float(ChannelSettings(index).frequency) {
                    tokens += ["--frequency", id, number(frequency)]
                }
                if Float(channel.amplitude) != 0.1 { tokens += ["--amplitude", id, number(Float(channel.amplitude))] }
                if Float(channel.phase) != 0 { tokens += ["--phase-deg", id, number(Float(channel.phase))] }
            }
            if Float(channel.gain) != 0 { tokens += ["--gain-db", id, number(Float(channel.gain))] }
            if Float(channel.delay) != 0 { tokens += ["--delay-samples", id, number(Float(channel.delay))] }
            if channel.inverted { tokens += ["--polarity", id, "-1"] }
            if let taps = channel.coefficients, taps != [1] {
                tokens += ["--fir", id, taps.map(number).joined(separator: ",")]
            }
        }
        tokens += ["--output", "sixbody.wav"]
        return tokens.joined(separator: " ")
    }
}
