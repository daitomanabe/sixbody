#include "render.hpp"

#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace sixbody;
constexpr std::string_view usage = R"(Usage: sixbody-sim [options]
  --unmute                     Enable the simulation signal (muted by default)
  --demo impulse|tones         Use a routing impulse or one sine per channel
  --input FILE                 48 kHz input, format detected from the file header:
                                 WAV (RIFF): 16/24/32-bit integer or 32/64-bit float,
                                   1, 2 or 6 channels (1: all six; 2: L to LW1 LW2 LT,
                                   R to RT RW1 RW2; 6: LW1 LW2 LT RT RW1 RW2)
                                 otherwise: raw interleaved float32 LE, six channels
  --output FILE.wav             Write a 6ch float32 WAVE (must not already exist;
                               removed again if the render fails)
  --frames N                   Frame count for generated input (default 48000)
  --gain-db CH VALUE           -96 to +24 dB
  --phase-deg CH VALUE         Sine phase, -360 to +360 degrees
  --delay-samples CH VALUE     0 to 2048 samples (fractional allowed)
  --polarity CH -1|1           Invert or retain polarity
  --fir CH TAP[,TAP...]        Set 1 to 64 FIR coefficients
  --frequency CH HZ            Sine frequency, 1 to 23999 Hz (needs --demo tones)
  --amplitude CH VALUE         Sine amplitude, 0 to 1 (needs --demo tones)
                               --demo tones defaults: 101, 113, 127, 139, 151, 163 Hz at 0.1
  --telemetry nominal|missing|unsafe   Simulated feedback (default nominal)
  --help, -h                   Print this help
  CH is 1..6 in the order LW1, LW2, LT, RT, RW1, RW2.
  Without an input or demo the source is silence. Without output the CLI reports metrics only.
)";

template<class Number>
Number number(std::string_view text) {
    Number value{};
    auto digits = text;
    if (digits.starts_with('+') && !digits.substr(1).starts_with('-')) digits.remove_prefix(1);
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
    if (error != std::errc{} || end != digits.data() + digits.size()) {
        throw std::runtime_error("invalid number '" + std::string(text) + "'");
    }
    return value;
}

std::string_view trim(std::string_view text) {
    while (text.starts_with(' ')) text.remove_prefix(1);
    while (text.ends_with(' ')) text.remove_suffix(1);
    return text;
}

float ranged(std::string_view flag, std::string_view text, float low, float high, std::string_view range) {
    const auto value = number<float>(text);
    if (!(value >= low && value <= high)) {
        throw std::runtime_error(std::string(flag) + " must be " + std::string(range) + " (got " +
                                 std::string(text) + ")");
    }
    return value;
}

void set_fir(ChannelSettings& channel, std::string_view taps) {
    channel.fir_size = 0;
    while (true) {
        if (channel.fir_size == max_fir_taps) throw std::runtime_error("--fir takes 1 to 64 taps");
        const auto comma = taps.find(',');
        const auto tap = number<float>(trim(taps.substr(0, comma)));
        if (!std::isfinite(tap)) throw std::runtime_error("--fir taps must be finite numbers");
        channel.fir[channel.fir_size++] = tap;
        if (comma == std::string_view::npos) return;
        taps.remove_prefix(comma + 1);
    }
}

RenderRequest parse(std::span<char*> args) {
    RenderRequest options;
    bool frames_specified = false;
    std::array<bool, channel_names.size()> frequency_set{}, amplitude_set{};
    std::string per_channel_flag;
    for (std::size_t index = 0; index < args.size(); ++index) {
        const std::string_view flag = args[index];
        const auto next = [&]() -> std::string_view {
            if (++index == args.size() || std::string_view(args[index]).empty() ||
                std::string_view(args[index]).starts_with("--")) {
                throw std::runtime_error("missing value for " + std::string(flag));
            }
            return args[index];
        };
        if (flag == "--unmute") options.muted = false;
        else if (flag == "--input") options.input = next();
        else if (flag == "--output") options.output = next();
        else if (flag == "--frames") {
            options.frames = number<std::uint64_t>(next());
            frames_specified = true;
        }
        else if (flag == "--demo") {
            const auto value = next();
            if (value == "impulse") options.source = Source::impulse;
            else if (value == "tones") options.source = Source::tones;
            else throw std::runtime_error("demo must be impulse or tones");
        } else if (flag == "--telemetry") {
            const auto value = next();
            if (value == "nominal") options.telemetry = Telemetry::nominal;
            else if (value == "missing") options.telemetry = Telemetry::missing;
            else if (value == "unsafe") options.telemetry = Telemetry::unsafe;
            else throw std::runtime_error("telemetry must be nominal, missing or unsafe");
        } else if (flag == "--gain-db" || flag == "--phase-deg" || flag == "--delay-samples" ||
                   flag == "--polarity" || flag == "--fir" || flag == "--frequency" || flag == "--amplitude") {
            const auto ch = number<std::size_t>(next());
            if (ch < 1 || ch > channel_names.size()) throw std::runtime_error("channel must be 1..6");
            auto& config = options.settings.channels[ch - 1];
            const auto value = next();
            if (flag == "--gain-db") {
                config.gain_db = ranged(flag, value, -96.0f, 24.0f, "between -96 and 24 dB");
            } else if (flag == "--phase-deg") {
                config.phase_deg = ranged(flag, value, -360.0f, 360.0f, "between -360 and 360 degrees");
            } else if (flag == "--delay-samples") {
                config.delay_samples = ranged(flag, value, 0.0f, static_cast<float>(max_delay_samples),
                                              "between 0 and " + std::to_string(max_delay_samples) + " samples");
            } else if (flag == "--polarity") {
                config.polarity = number<int>(value);
                if (config.polarity != 1 && config.polarity != -1) {
                    throw std::runtime_error("--polarity must be -1 or 1 (got " + std::string(value) + ")");
                }
            } else if (flag == "--frequency") {
                config.frequency_hz = ranged(flag, value, 1.0f, 23999.0f, "between 1 and 23999 Hz");
                frequency_set[ch - 1] = true;
                per_channel_flag = flag;
            } else if (flag == "--amplitude") {
                config.amplitude = ranged(flag, value, 0.0f, 1.0f, "between 0 and 1");
                amplitude_set[ch - 1] = true;
                per_channel_flag = flag;
            } else set_fir(config, value);
        } else {
            throw std::runtime_error("unknown option '" + std::string(flag) + "'");
        }
    }
    if (!options.input.empty() && (options.source != Source::silence || frames_specified)) {
        throw std::runtime_error("use --input on its own or set --demo/--frames for generated input");
    }
    if (options.source != Source::tones && !per_channel_flag.empty()) {
        throw std::runtime_error(per_channel_flag + " requires --demo tones");
    }
    if (options.source == Source::tones) {
        for (std::size_t ch = 0; ch < demo_frequencies.size(); ++ch) {
            if (!frequency_set[ch]) options.settings.channels[ch].frequency_hz = demo_frequencies[ch];
            if (!amplitude_set[ch]) options.settings.channels[ch].amplitude = 0.1f;
        }
    }
    return options;
}

int run(const RenderRequest& options) {
    const auto report = render(options);
    std::cout << "mode=simulation frames=" << report.frames << " sample_rate=" << sample_rate
              << " muted=" << std::boolalpha << (options.muted || report.fault_frame.has_value())
              << " limited_samples=" << report.limited_samples
              << " fault=" << fault_name(report.fault);
    if (report.fault_frame) std::cout << " fault_block_start=" << *report.fault_frame;
    if (!options.input.empty()) std::cout << " input_format=" << report.input_format;
    std::cout << '\n' << std::fixed << std::setprecision(8);
    for (std::size_t ch = 0; ch < channel_names.size(); ++ch) {
        std::cout << channel_names[ch] << " peak=" << report.peak[ch]
                  << " rms=" << report.rms[ch] << '\n';
    }
    return report.fault_frame ? 1 : 0;
}
} // namespace

int main(int argc, char** argv) {
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument = argv[index];
        if (argument == "--help" || argument == "-h") {
            std::cout << usage;
            return 0;
        }
    }
    try {
        return run(parse(std::span(argv + 1, static_cast<std::size_t>(argc - 1))));
    } catch (const std::exception& error) {
        std::cerr << "sixbody-sim: " << error.what() << '\n';
        return 2;
    }
}
