#include "pcm.hpp"
#include "simulator.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
using namespace sixbody;
constexpr std::string_view usage = R"(Usage: sixbody-sim [options]
  --unmute                     Enable the simulation signal (muted by default)
  --demo impulse|tones         Use a routing impulse or one sine per channel
  --input FILE.f32              Input interleaved float32 LE, 48 kHz, six channels
  --output FILE.wav             Write a 6ch float32 WAVE (must not already exist)
  --frames N                   Frame count for generated input (default 48000)
  --gain-db CH VALUE           -96 to +24 dB
  --phase-deg CH VALUE         Sine phase, -360 to +360 degrees
  --delay-samples CH VALUE     0 to 2048 samples (fractional allowed)
  --polarity CH -1|1           Invert or retain polarity
  --fir CH TAP[,TAP...]        Set 1 to 64 FIR coefficients
  --telemetry nominal|missing|unsafe   Simulated feedback (default nominal)
  --help                       Print this help
  CH is 1..6 in the order LW1, LW2, LT, RT, RW1, RW2.
  Without an input or demo the source is silence. Without output the CLI reports metrics only.
)";

enum class Demo { none, impulse, tones };

struct Options {
    Settings settings;
    Demo demo = Demo::none;
    Telemetry telemetry = Telemetry::nominal;
    std::optional<std::uint64_t> frames;
    std::string input;
    std::string output;
    bool muted = true;
};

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

void set_fir(ChannelSettings& channel, std::string_view taps) {
    channel.fir_size = 0;
    while (true) {
        if (channel.fir_size == max_fir_taps) throw std::runtime_error("too many FIR coefficients");
        const auto comma = taps.find(',');
        channel.fir[channel.fir_size++] = number<float>(taps.substr(0, comma));
        if (comma == std::string_view::npos) return;
        taps.remove_prefix(comma + 1);
    }
}

Options parse(std::span<char*> args) {
    Options options;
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
        else if (flag == "--frames") options.frames = number<std::uint64_t>(next());
        else if (flag == "--demo") {
            const auto value = next();
            if (value == "impulse") options.demo = Demo::impulse;
            else if (value == "tones") options.demo = Demo::tones;
            else throw std::runtime_error("demo must be impulse or tones");
        } else if (flag == "--telemetry") {
            const auto value = next();
            if (value == "nominal") options.telemetry = Telemetry::nominal;
            else if (value == "missing") options.telemetry = Telemetry::missing;
            else if (value == "unsafe") options.telemetry = Telemetry::unsafe;
            else throw std::runtime_error("telemetry must be nominal, missing or unsafe");
        } else if (flag == "--gain-db" || flag == "--phase-deg" || flag == "--delay-samples" ||
                   flag == "--polarity" || flag == "--fir") {
            const auto ch = number<std::size_t>(next());
            if (ch < 1 || ch > channel_names.size()) throw std::runtime_error("channel must be 1..6");
            auto& config = options.settings.channels[ch - 1];
            const auto value = next();
            if (flag == "--gain-db") config.gain_db = number<float>(value);
            else if (flag == "--phase-deg") config.phase_deg = number<float>(value);
            else if (flag == "--delay-samples") config.delay_samples = number<float>(value);
            else if (flag == "--polarity") config.polarity = number<int>(value);
            else set_fir(config, value);
        } else {
            throw std::runtime_error("unknown option '" + std::string(flag) + "'");
        }
    }
    if (!options.input.empty() && (options.demo != Demo::none || options.frames.has_value())) {
        throw std::runtime_error("use --input on its own or set --demo/--frames for generated input");
    }
    if (options.demo == Demo::tones) {
        constexpr std::array frequencies{101.0f, 113.0f, 127.0f, 139.0f, 151.0f, 163.0f};
        for (std::size_t ch = 0; ch < frequencies.size(); ++ch) {
            options.settings.channels[ch].frequency_hz = frequencies[ch];
            options.settings.channels[ch].amplitude = 0.1f;
        }
    }
    return options;
}

int run(const Options& options) {
    Simulator simulator(options.settings);
    if (simulator.fault() != Fault::none) {
        throw std::runtime_error("simulator configuration fault: " + std::string(fault_name(simulator.fault())));
    }
    simulator.set_muted(options.muted);
    std::optional<PcmInput> input;
    if (!options.input.empty()) input.emplace(options.input);
    const auto frames = input ? input->frames() : options.frames.value_or(sample_rate);
    if (frames == 0 || frames > WaveOutput::max_frames) throw std::runtime_error("frame count outside supported range");
    if (options.demo == Demo::impulse && frames < channel_names.size()) {
        throw std::runtime_error("the impulse demo requires at least six frames");
    }
    std::optional<WaveOutput> output;
    if (!options.output.empty()) output.emplace(options.output, frames);

    std::array<Frame, block_frames> pcm{}, rendered{};
    Frame peak{};
    std::array<double, channel_names.size()> sum_squares{};
    std::optional<std::uint64_t> fault_frame;
    for (std::uint64_t offset = 0; offset < frames;) {
        const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(block_frames, frames - offset));
        auto source = std::span(pcm).first(count);
        auto block = std::span(rendered).first(count);
        if (input) input->read(source);
        else {
            std::ranges::fill(source, Frame{});
            if (options.demo == Demo::impulse && offset == 0) {
                for (std::size_t ch = 0; ch < channel_names.size(); ++ch) source[ch][ch] = 0.25f;
            }
        }
        if (simulator.process(source, block, options.telemetry) != Fault::none && !fault_frame) fault_frame = offset;
        if (output) output->write(block);
        for (const auto& frame : block) {
            for (std::size_t ch = 0; ch < channel_names.size(); ++ch) {
                peak[ch] = std::max(peak[ch], std::abs(frame[ch]));
                sum_squares[ch] += static_cast<double>(frame[ch]) * frame[ch];
            }
        }
        offset += count;
    }
    if (output) output->close();

    std::cout << "mode=simulation frames=" << frames << " sample_rate=" << sample_rate
              << " muted=" << std::boolalpha << (options.muted || fault_frame.has_value())
              << " limited_samples=" << simulator.limited_samples()
              << " fault=" << fault_name(simulator.fault());
    if (fault_frame) std::cout << " fault_block_start=" << *fault_frame;
    std::cout << '\n' << std::fixed << std::setprecision(8);
    for (std::size_t ch = 0; ch < channel_names.size(); ++ch) {
        std::cout << channel_names[ch] << " peak=" << peak[ch]
                  << " rms=" << std::sqrt(sum_squares[ch] / static_cast<double>(frames)) << '\n';
    }
    return fault_frame ? 1 : 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << usage;
        return 0;
    }
    try {
        return run(parse(std::span(argv + 1, static_cast<std::size_t>(argc - 1))));
    } catch (const std::exception& error) {
        std::cerr << "sixbody-sim: " << error.what() << '\n';
        return 2;
    }
}
