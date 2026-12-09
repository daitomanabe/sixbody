#include "simulator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <limits>
#include <string_view>

namespace {
using namespace sixbody;
using Block = std::array<Frame, 64>;
constexpr std::size_t latency = interpolation_latency;

void require(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

bool silent(const auto& block) {
    return std::ranges::all_of(block, [](const Frame& frame) { return frame == Frame{}; });
}

void routing() {
    Block input{}, output{};
    for (std::size_t channel = 0; channel < channel_names.size(); ++channel) {
        input[channel][channel] = 0.25f;
    }
    Simulator simulator;
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none && silent(output),
            "a newly constructed simulator must be muted");
    require(simulator.set_muted(false), "simulation should accept unmute");
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none,
            "routing block should process");
    for (std::size_t frame = 0; frame < output.size(); ++frame) {
        const Frame expected = frame < latency ? Frame{} : input[frame - latency];
        require(output[frame] == expected, "an impulse on each channel must only appear on that output, delayed by the latency");
    }
}

Settings dsp_settings() {
    Settings settings;
    settings.channels[0].delay_samples = 0.5f;
    settings.channels[0].polarity = -1;
    settings.channels[0].fir[1] = 0.5f;
    settings.channels[0].fir_size = 2;
    settings.channels[1].frequency_hz = 1200.0f;
    settings.channels[1].amplitude = 0.2f;
    settings.channels[1].phase_deg = 90.0f;
    settings.channels[2].gain_db = 6.0f;
    return settings;
}

void dsp() {
    Simulator simulator(dsp_settings()), whole(dsp_settings());
    require(simulator.set_muted(false) && whole.set_muted(false), "valid DSP settings should allow simulation");
    Block input{}, output{}, reference{};
    input[0][0] = 0.5f;
    input[0][2] = 1.0f;
    require(simulator.process(std::span(input).first(1), std::span(output).first(1), Telemetry::nominal)
                == Fault::none,
            "first block should process");
    require(simulator.process(std::span(input).subspan(1), std::span(output).subspan(1), Telemetry::nominal)
                == Fault::none,
            "second block should process");
    require(whole.process(input, reference, Telemetry::nominal) == Fault::none, "whole block should process");
    double sum = 0.0;
    for (std::size_t frame = 0; frame < output.size(); ++frame) {
        require(output[frame][0] == reference[frame][0], "output must not depend on block boundaries");
        sum += output[frame][0];
    }
    require(std::abs(sum + 0.75) < 1.0e-6, "unit DC gain, FIR sum and polarity must give -0.75");
    require(std::abs(output[latency][1] - 0.2f) < 1.0e-6f && output[latency + 1][1] < output[latency][1],
            "phase-shifted sine should begin at its peak");
    require(output[latency][2] == 1.0f && simulator.limited_samples() == 1,
            "digital sample ceiling should act after gain");
    require(simulator.process(std::span(input).first(1), std::span(output).first(1), Telemetry::nominal)
                == Fault::none,
            "seed the delay and FIR history immediately before muting");
    require(simulator.set_muted(true) && simulator.set_muted(false), "mute should be reversible");
    input = {};
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none &&
                std::ranges::all_of(output, [](const Frame& frame) { return frame[0] == 0.0f; }),
            "muting must clear the signal history");
}

void fractional() {
    constexpr std::array<double, 4> frequency{10000.0, 20000.0, 20000.0, 1000.0};
    constexpr std::array<double, 4> delay{0.5, 0.5, 0.25, 2047.75};
    Settings settings;
    for (std::size_t ch = 0; ch < frequency.size(); ++ch) {
        settings.channels[ch].frequency_hz = static_cast<float>(frequency[ch]);
        settings.channels[ch].amplitude = 0.5f;
        settings.channels[ch].delay_samples = static_cast<float>(delay[ch]);
    }
    Simulator simulator(settings);
    require(simulator.set_muted(false), "fractional settings should be valid");
    constexpr std::size_t frames = 2600;
    std::array<Frame, block_frames> silence{}, block{};
    for (std::size_t start = 0; start < frames; start += block_frames) {
        const auto count = std::min(block_frames, frames - start);
        require(simulator.process(std::span(silence).first(count), std::span(block).first(count),
                                  Telemetry::nominal) == Fault::none, "fractional block should process");
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t n = start + i;
            for (std::size_t ch = 0; ch < frequency.size(); ++ch) {
                if (n < static_cast<std::size_t>(delay[ch]) + interpolation_taps) continue;
                const double expected = 0.5 * std::sin(2.0 * std::numbers::pi * frequency[ch] *
                                                       (static_cast<double>(n) - latency - delay[ch]) / sample_rate);
                require(std::abs(block[i][ch] - expected) < 1.0e-3, "sub-sample delay must be band-limited accurate");
            }
        }
    }
}

void faults() {
    Block input{}, output{};
    input[0][0] = 0.25f;
    Simulator simulator;
    require(simulator.set_muted(false), "simulation should accept unmute");
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none && !silent(output),
            "fault test requires an active output first");
    input.back().back() = std::numeric_limits<float>::quiet_NaN();
    require(simulator.process(input, output, Telemetry::nominal) == Fault::nonfinite_signal && silent(output),
            "NaN at the end of a block must zero the entire block");
    input.back().back() = 0.0f;
    require(!simulator.set_muted(false) &&
                simulator.process(input, output, Telemetry::nominal) == Fault::nonfinite_signal && silent(output),
            "a later valid block must not clear a latched fault");
    simulator.reset();
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none && silent(output),
            "explicit reset must return to muted startup");
    input.back().back() = std::numeric_limits<float>::infinity();
    require(simulator.process(input, output, Telemetry::nominal) == Fault::nonfinite_signal && silent(output),
            "nonfinite input must also be detected while muted");
    simulator.reset();
    input.back().back() = 0.0f;
    require(simulator.set_muted(false) &&
                simulator.process(input, output, Telemetry::missing) == Fault::missing_telemetry && silent(output),
            "missing simulated telemetry must latch silence");
    simulator.reset();
    require(simulator.set_muted(false) &&
                simulator.process(input, output, Telemetry::unsafe) == Fault::unsafe_telemetry && silent(output),
            "unsafe simulated telemetry must latch silence");
    Settings settings;
    settings.hardware_requested = true;
    Simulator hardware(settings);
    require(!hardware.set_muted(false) &&
                hardware.process(input, output, Telemetry::nominal) == Fault::hardware_requested && silent(output),
            "the simulation core must reject a hardware request");
    settings.hardware_requested = false;
    settings.channels[5].delay_samples = -0.25f;
    Simulator invalid(settings);
    require(!invalid.set_muted(false) &&
                invalid.process(input, output, Telemetry::nominal) == Fault::invalid_settings && silent(output),
            "invalid settings must latch silence");
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 2, "select a test case");
    const std::string_view name = argv[1];
    if (name == "routing") routing();
    else if (name == "dsp") dsp();
    else if (name == "fractional") fractional();
    else if (name == "faults") faults();
    else require(false, "unknown test case");
}
