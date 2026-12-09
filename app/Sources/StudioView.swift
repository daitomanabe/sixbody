import AppKit
import SwiftUI

private let instrumentGreen = Color(red: 0.79, green: 0.93, blue: 0.52)
private let studioBackground = Color(red: 0.055, green: 0.069, blue: 0.066)
private let panel = Color(red: 0.085, green: 0.107, blue: 0.099)
private let plotBackground = Color(red: 0.058, green: 0.080, blue: 0.073)
private let divider = Color(red: 0.162, green: 0.207, blue: 0.185)
private let secondary = Color(red: 0.62, green: 0.70, blue: 0.65)
private let faultColor = Color(red: 1, green: 0.62, blue: 0.43)
private let roles = ["Left woofer 1", "Left woofer 2", "Left tweeter", "Right tweeter", "Right woofer 1", "Right woofer 2"]
private let traceColors: [Color] = [
    instrumentGreen, Color(red: 0.70, green: 0.87, blue: 0.57), Color(red: 0.48, green: 0.82, blue: 0.72),
    Color(red: 0.52, green: 0.79, blue: 0.84), Color(red: 0.50, green: 0.74, blue: 0.65),
    Color(red: 0.50, green: 0.69, blue: 0.57)
]

struct StudioView: View {
    @ObservedObject var model: StudioModel
    let openAudio: () -> Void
    let saveWAV: () -> Void
    @State private var dropTargeted = false

    private var meterState: (String, Color) {
        if model.settings.telemetry != .nominal { return ("FAULT", faultColor) }
        if let result = model.preview, result.issue != nil { return ("CHECK INPUT", faultColor) }
        return model.settings.muted ? ("MUTED", secondary) : ("SIGNAL ENABLED", instrumentGreen)
    }

    var body: some View {
        VStack(spacing: 0) {
            header
            Rectangle().fill(divider).frame(height: 1)
            sourceBar
            Rectangle().fill(divider).frame(height: 1)
            HStack(alignment: .top, spacing: 16) {
                OutputMonitor(model: model)
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                ChannelInspector(model: model)
                    .id(model.selected)
                    .frame(width: 312)
                    .frame(maxHeight: .infinity)
            }
            .padding(18)
            Rectangle().fill(divider).frame(height: 1)
            footer
        }
        .frame(minWidth: 1000, minHeight: 728)
        .background(studioBackground)
        .foregroundStyle(Color(white: 0.94))
        .tint(instrumentGreen)
        .preferredColorScheme(.dark)
        .overlay(Rectangle().strokeBorder(instrumentGreen, lineWidth: 3).opacity(dropTargeted ? 1 : 0)
            .allowsHitTesting(false))
        .dropDestination(for: URL.self) { urls, _ in
            guard let url = urls.first(where: \.isFileURL) else { return false }
            model.selectFile(url)
            return true
        } isTargeted: { dropTargeted = $0 }
    }

    private var header: some View {
        HStack(spacing: 15) {
            ChannelMark()
                .padding(9)
                .background(panel, in: RoundedRectangle(cornerRadius: 10))
                .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(divider))
                .accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 3) {
                Text("SIXBODY")
                    .font(.system(size: 27, weight: .semibold, design: .monospaced))
                    .tracking(2.5)
                Text("Six-channel DSP simulator")
                    .font(.system(size: 12))
                    .foregroundStyle(secondary)
            }
            Spacer(minLength: 20)
            HStack(spacing: 7) {
                Circle().fill(meterState.1).frame(width: 6, height: 6).accessibilityHidden(true)
                LabelText(meterState.0, color: meterState.1)
            }
            .padding(.trailing, 4)
            Button {
                model.settings.muted.toggle()
            } label: {
                Label(model.settings.muted ? "Unmute" : "Mute", systemImage: "waveform")
            }
            .buttonStyle(StudioButton())
            Button(action: saveWAV) {
                if model.exporting { ProgressView().controlSize(.small).frame(width: 94) }
                else { Label("Export WAV", systemImage: "square.and.arrow.down") }
            }
            .buttonStyle(StudioButton(primary: true))
            .disabled(!model.canExport)
            .accessibilityLabel("Export WAV")
        }
        .padding(.horizontal, 22)
        .padding(.vertical, 13)
    }

    private var sourceBar: some View {
        HStack(spacing: 14) {
            LabelText("INPUT")
            Picker("Input", selection: $model.settings.source) {
                ForEach(SignalSource.allCases) { Text($0.title).tag($0) }
            }
            .labelsHidden()
            .frame(width: 126)
            Button(action: openAudio) { Label("Open Audio…", systemImage: "folder") }
                .buttonStyle(StudioButton(compact: true))
                .help(audioFormatsText.prefix(1).uppercased() + audioFormatsText.dropFirst() + ". You can also drop a file on the window.")
            if model.settings.source == .pcm, let file = model.settings.input {
                Text(file.lastPathComponent)
                    .font(.system(size: 12))
                    .foregroundStyle(secondary)
                    .lineLimit(1)
                    .truncationMode(.middle)
                    .help(file.lastPathComponent)
                    .layoutPriority(0)
                if let format = model.preview?.inputFormatDisplay {
                    Text(format.text)
                        .font(.system(size: 11, design: .monospaced))
                        .foregroundStyle(secondary)
                        .fixedSize()
                        .layoutPriority(1)
                        .help(format.mapping)
                }
            }
            Spacer(minLength: 6)
            if model.settings.source != .pcm {
                LabelText("WAV LENGTH")
                Picker("WAV length", selection: $model.duration) {
                    ForEach(wavLengthOptions, id: \.self) { Text("\($0) s").tag($0) }
                }
                .labelsHidden()
                .frame(width: 68)
            }
            Rectangle().fill(divider).frame(width: 1, height: 19)
            LabelText("TELEMETRY")
            Picker("Simulated telemetry", selection: $model.settings.telemetry) {
                ForEach(TelemetryState.allCases) { Text($0.title).tag($0) }
            }
            .labelsHidden()
            .frame(width: 96)
            .help("Inject missing or unsafe feedback in the simulator")
        }
        .controlSize(.small)
        .padding(.horizontal, 22)
        .padding(.vertical, 11)
        .background(panel.opacity(0.62))
    }

    private var footer: some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            LabelText("48 kHz  /  FLOAT32  /  6 CH")
            Spacer(minLength: 12)
            if let issue = model.settings.validationMessage ?? model.preview?.issue {
                Text(issue)
                    .font(.system(size: 11, weight: .medium))
                    .foregroundStyle(faultColor)
                    .fixedSize(horizontal: false, vertical: true)
            } else if let message = model.exportMessage {
                Text(message)
                    .font(.system(size: 11))
                    .foregroundStyle(model.exportFailed ? faultColor : instrumentGreen)
                    .lineLimit(1)
                    .truncationMode(.middle)
                    .help(message)
                if let url = model.exportedURL {
                    Button("Show in Finder") { NSWorkspace.shared.activateFileViewerSelecting([url]) }
                        .buttonStyle(StudioButton(compact: true))
                }
            } else {
                LabelText("FILE OUTPUT ONLY")
            }
        }
        .padding(.horizontal, 22)
        .padding(.vertical, 9)
    }
}

private struct OutputMonitor: View {
    @ObservedObject var model: StudioModel

    private var traces: [Trace] { model.preview?.traces ?? Array(repeating: Trace(), count: channelCount) }
    private var scale: Float { max(0.25, ceil((traces.map(\.peak).max() ?? 0) * 4) / 4) }
    private var shownFrames: Int { Int(model.preview?.frames ?? UInt64(model.previewFrames)) }
    private var timeLabel: String {
        let ms = Double(shownFrames) / 48.0
        let time = ms >= 1000 ? String(format: "%g s", ms / 1000) : String(format: "%.1f ms", ms)
        return "\(time) · \(shownFrames) smp"
    }

    var body: some View {
        VStack(spacing: 0) {
            HStack(alignment: .firstTextBaseline) {
                Text("Output monitor").font(.system(size: 17, weight: .semibold))
                Spacer()
                if let limited = model.preview?.limitedSamples, limited > 0 {
                    LabelText("\(limited) LIMITED", color: faultColor)
                }
                Picker("Preview length", selection: $model.previewFrames) {
                    ForEach(previewOptions, id: \.frames) { Text($0.label).tag($0.frames) }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                .controlSize(.small)
                .frame(width: 236)
                .help("Preview length in samples: " + previewOptions.map { "\($0.frames)" }.joined(separator: ", "))
                ProgressView().controlSize(.small).scaleEffect(0.6)
                    .frame(width: 14, height: 14)
                    .opacity(model.pending ? 1 : 0)
                    .accessibilityLabel("Rendering preview")
                    .accessibilityHidden(!model.pending)
            }
            .padding(.horizontal, 15)
            .padding(.top, 14)
            .padding(.bottom, 12)
            HStack(spacing: 9) {
                LabelText("CHANNEL").frame(width: 80, alignment: .leading)
                LabelText(String(format: "±%.2f FS", scale))
                Spacer()
                LabelText("PEAK dBFS").frame(width: 61, alignment: .trailing)
                LabelText("RMS dBFS").frame(width: 61, alignment: .trailing)
            }
            .padding(.horizontal, 15)
            .padding(.bottom, 7)
            VStack(spacing: 5) {
                ForEach(0..<channelCount, id: \.self) { index in
                    let active = model.selected == index
                    let trace = traces[index]
                    Button { model.selected = index } label: {
                        HStack(spacing: 9) {
                            VStack(alignment: .leading, spacing: 2) {
                                Text(channelNames[index])
                                    .font(.system(size: 16, weight: .semibold, design: .monospaced))
                                    .foregroundStyle(traceColors[index])
                                Text(roles[index])
                                    .font(.system(size: 9))
                                    .foregroundStyle(secondary)
                                    .fixedSize()
                            }
                            .frame(width: 71, alignment: .leading)
                            Waveform(samples: trace.samples, scale: scale, tint: traceColors[index])
                                .accessibilityHidden(true)
                            metric(trace.peak)
                            metric(trace.rms)
                        }
                        .padding(.horizontal, 9)
                        .padding(.vertical, 5)
                        .frame(minHeight: 50, maxHeight: .infinity)
                        .background(active ? traceColors[index].opacity(0.095) : plotBackground,
                                    in: RoundedRectangle(cornerRadius: 6))
                        .overlay(RoundedRectangle(cornerRadius: 6)
                            .strokeBorder(active ? traceColors[index].opacity(0.6) : divider.opacity(0.6)))
                        .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .accessibilityLabel("\(channelNames[index]), \(roles[index])")
                    .accessibilityValue("Peak \(decibels(trace.peak)), RMS \(decibels(trace.rms))")
                    .accessibilityAddTraits(active ? [.isSelected] : [])
                }
            }
            .padding(.horizontal, 7)
            HStack(spacing: 0) {
                Color.clear.frame(width: 96, height: 1).accessibilityHidden(true)
                LabelText("0 ms")
                Spacer()
                LabelText(timeLabel)
                Color.clear.frame(width: 154, height: 1).accessibilityHidden(true)
            }
            .padding(.vertical, 8)
        }
        .background(panel, in: RoundedRectangle(cornerRadius: 10))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(divider).allowsHitTesting(false))
    }

    private func metric(_ value: Float) -> some View {
        Text(decibels(value))
            .font(.system(size: 11, weight: .medium, design: .monospaced))
            .monospacedDigit()
            .foregroundStyle(value > 0 ? Color(white: 0.87) : secondary)
            .fixedSize()
            .frame(width: 61, alignment: .trailing)
    }

    private func decibels(_ value: Float) -> String {
        guard value > 0 else { return "−∞" }
        return String(format: "%+.1f", 20 * log10(value))
    }
}

private struct ChannelInspector: View {
    @ObservedObject var model: StudioModel

    var body: some View {
        let index = model.selected
        let channel = $model.settings.channels[index]
        VStack(alignment: .leading, spacing: 11) {
            HStack(alignment: .top) {
                VStack(alignment: .leading, spacing: 4) {
                    LabelText("CHANNEL \(index + 1)")
                    Text(channelNames[index])
                        .font(.system(size: 27, weight: .semibold, design: .monospaced))
                        .foregroundStyle(traceColors[index])
                    Text(roles[index]).font(.system(size: 11)).foregroundStyle(secondary)
                }
                Spacer(minLength: 10)
                HStack(spacing: 6) {
                    Button("Reset") { model.resetSelected() }
                        .buttonStyle(StudioButton(compact: true))
                        .accessibilityLabel("Reset channel \(channelNames[index])")
                    Menu {
                        Button("Gain") { model.applyToAll(.gain) }
                        Button("Delay") { model.applyToAll(.delay) }
                        Button("Polarity") { model.applyToAll(.polarity) }
                        Button("FIR Coefficients") { model.applyToAll(.fir) }
                        Divider()
                        Button("Frequency") { model.applyToAll(.frequency) }
                        Button("Amplitude") { model.applyToAll(.amplitude) }
                        Button("Initial Phase") { model.applyToAll(.phase) }
                        Divider()
                        Button("All Settings") { model.applyToAll(.all) }
                    } label: {
                        HStack(spacing: 4) {
                            Text("Apply to All")
                            Image(systemName: "chevron.down").font(.system(size: 8, weight: .bold))
                                .foregroundStyle(secondary)
                        }
                        .font(.system(size: 11, weight: .semibold))
                        .padding(.horizontal, 9)
                        .padding(.vertical, 5)
                        .background(panel, in: RoundedRectangle(cornerRadius: 6))
                        .overlay(RoundedRectangle(cornerRadius: 6).strokeBorder(divider))
                    }
                    .menuStyle(.button)
                    .buttonStyle(.plain)
                    .foregroundStyle(Color(white: 0.92))
                    .menuIndicator(.hidden)
                    .fixedSize()
                    .help("Copy this channel's values to all six channels")
                }
            }
            LabelText("OSCILLATOR")
            VStack(spacing: 7) {
                Parameter("Frequency", value: channel.frequency, range: 1...23999, unit: "Hz", digits: 1,
                          logarithmic: true)
                Parameter("Amplitude", value: channel.amplitude, range: 0...1, unit: "FS", digits: 3)
                Parameter("Initial phase", value: channel.phase, range: -360...360, unit: "°", digits: 1)
            }
            .disabled(model.settings.source != .tones)
            .opacity(model.settings.source == .tones ? 1 : 0.45)
            Rectangle().fill(divider).frame(height: 1)
            LabelText("SIGNAL PATH")
            VStack(spacing: 7) {
                Parameter("Gain", value: channel.gain, range: -96...24, unit: "dB", digits: 1)
                Parameter("Delay", value: channel.delay, range: 0...2048, unit: "smp", digits: 2)
            }
            Toggle("Invert polarity", isOn: channel.inverted)
                .toggleStyle(.switch)
                .controlSize(.mini)
                .font(.system(size: 12))
            VStack(alignment: .leading, spacing: 5) {
                LabelText("FIR COEFFICIENTS")
                TextField("1, 0.5, …", text: channel.fir)
                    .font(.system(size: 12, design: .monospaced))
                    .textFieldStyle(.roundedBorder)
                    .accessibilityLabel("FIR coefficients")
                    .help("Enter 1–64 finite coefficients separated by commas")
            }
            Spacer(minLength: 0)
        }
        .padding(15)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(panel, in: RoundedRectangle(cornerRadius: 10))
        .overlay(RoundedRectangle(cornerRadius: 10).strokeBorder(divider).allowsHitTesting(false))
    }
}

private struct Parameter: View {
    let label: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    let unit: String
    let digits: Int
    let logarithmic: Bool

    init(_ label: String, value: Binding<Double>, range: ClosedRange<Double>, unit: String, digits: Int,
         logarithmic: Bool = false) {
        self.label = label
        self._value = value
        self.range = range
        self.unit = unit
        self.digits = digits
        self.logarithmic = logarithmic
    }

    var body: some View {
        let controlValue = Binding(get: { value }, set: { newValue in
            if newValue.isFinite { value = min(max(newValue, range.lowerBound), range.upperBound) }
        })
        let sliderValue = logarithmic ? Binding(get: { log(value) }, set: { controlValue.wrappedValue = exp($0) })
            : controlValue
        let sliderRange = logarithmic ? log(range.lowerBound)...log(range.upperBound) : range
        VStack(alignment: .leading, spacing: 2) {
            Text(label).font(.system(size: 11, weight: .medium)).fixedSize()
            HStack(spacing: 6) {
                Slider(value: sliderValue, in: sliderRange)
                    .labelsHidden().accessibilityLabel(label).accessibilityValue("\(value.formatted()) \(unit)")
                TextField(label, value: controlValue, format: .number.grouping(.never).precision(.fractionLength(0...digits)))
                    .font(.system(size: 11, design: .monospaced))
                    .textFieldStyle(.roundedBorder)
                    .multilineTextAlignment(.trailing)
                    .frame(width: 72)
                Text(unit).font(.system(size: 10, design: .monospaced)).foregroundStyle(secondary)
                    .frame(width: 23, alignment: .trailing)
            }
            .controlSize(.small)
        }
    }
}

private struct Waveform: View {
    let samples: [Float]
    let scale: Float
    let tint: Color

    var body: some View {
        Canvas { context, size in
            let mid = size.height / 2
            var grid = Path()
            for tick in 0...4 {
                let x = 1 + CGFloat(tick) * (size.width - 2) / 4
                grid.move(to: CGPoint(x: x, y: 2))
                grid.addLine(to: CGPoint(x: x, y: size.height - 2))
            }
            grid.move(to: CGPoint(x: 0, y: mid))
            grid.addLine(to: CGPoint(x: size.width, y: mid))
            context.stroke(grid, with: .color(divider), style: StrokeStyle(lineWidth: 1, dash: [2, 3]))
            guard !samples.isEmpty, size.width >= 2 else { return }
            func y(_ value: Float) -> CGFloat { mid - (mid - 3) * CGFloat(value / scale) }
            if samples.count > 1, (size.width - 2) / CGFloat(samples.count - 1) >= 3 {
                var stems = Path()
                var dots = Path()
                for (index, value) in samples.enumerated() {
                    let x = 1 + CGFloat(index) * (size.width - 2) / CGFloat(samples.count - 1)
                    stems.move(to: CGPoint(x: x, y: mid))
                    stems.addLine(to: CGPoint(x: x, y: y(value)))
                    dots.addEllipse(in: CGRect(x: x - 1.8, y: y(value) - 1.8, width: 3.6, height: 3.6))
                }
                context.stroke(stems, with: .color(tint.opacity(0.7)), lineWidth: 1)
                context.fill(dots, with: .color(tint))
                return
            }
            let bins = min(samples.count, max(2, Int(size.width)))
            var curve = Path()
            var envelope = Path()
            for bin in 0..<bins {
                let lo = bin * samples.count / bins
                let hi = (bin + 1) * samples.count / bins
                let points = samples[lo..<hi]
                let x = 1 + CGFloat(bin) * (size.width - 2) / CGFloat(max(1, bins - 1))
                let low = points.min() ?? 0
                let high = points.max() ?? 0
                envelope.move(to: CGPoint(x: x, y: y(low)))
                envelope.addLine(to: CGPoint(x: x, y: y(high)))
                let point = CGPoint(x: x, y: y((low + high) / 2))
                if bin == 0 { curve.move(to: point) } else { curve.addLine(to: point) }
            }
            context.stroke(envelope, with: .color(tint.opacity(0.45)), lineWidth: 1)
            context.stroke(curve, with: .color(tint), lineWidth: 1.15)
        }
    }
}

private struct StudioButton: ButtonStyle {
    var primary = false
    var compact = false

    @Environment(\.isEnabled) private var enabled

    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .font(.system(size: compact ? 11 : 12, weight: .semibold))
            .fixedSize(horizontal: true, vertical: false)
            .padding(.horizontal, compact ? 9 : 12)
            .padding(.vertical, compact ? 5 : 8)
            .foregroundStyle(primary && enabled ? studioBackground : Color(white: enabled ? 0.92 : 0.66))
            .background(primary && enabled ? instrumentGreen : panel, in: RoundedRectangle(cornerRadius: 6))
            .overlay(RoundedRectangle(cornerRadius: 6).strokeBorder(primary && enabled ? .clear : divider))
            .opacity(configuration.isPressed ? 0.78 : 1)
    }
}

private struct LabelText: View {
    let text: String
    var color: Color

    init(_ text: String, color: Color = secondary) {
        self.text = text
        self.color = color
    }

    var body: some View {
        Text(text)
            .font(.system(size: 10, weight: .medium, design: .monospaced))
            .tracking(0.55)
            .foregroundStyle(color)
            .fixedSize()
    }
}

private struct ChannelMark: View {
    private let heights: [CGFloat] = [10, 17, 24, 24, 17, 10]

    var body: some View {
        HStack(spacing: 2.5) {
            ForEach(heights.indices, id: \.self) { index in
                Capsule().fill(instrumentGreen.opacity(index == 0 || index == 5 ? 0.60 : 1))
                    .frame(width: 3, height: heights[index])
            }
        }
        .frame(width: 31, height: 26)
    }
}
