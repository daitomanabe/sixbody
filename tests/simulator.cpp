#include "simulator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace sixbody;
using Block = std::array<Frame, 10>;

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
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none && output == input,
            "an impulse on each channel must only appear on that output");
}

void dsp() {
    Settings settings;
    settings.channels[0].delay_samples = 0.5f;
    settings.channels[0].polarity = -1;
    settings.channels[0].fir[1] = 0.5f;
    settings.channels[0].fir_size = 2;
    settings.channels[1].frequency_hz = 1200.0f;
    settings.channels[1].amplitude = 0.2f;
    settings.channels[1].phase_deg = 90.0f;
    settings.channels[2].gain_db = 6.0f;
    Simulator simulator(settings);
    require(simulator.set_muted(false), "valid DSP settings should allow simulation");
    Block input{}, output{};
    input[0][0] = 0.5f;
    input[0][2] = 1.0f;
    require(simulator.process(std::span(input).first(1), std::span(output).first(1), Telemetry::nominal)
                == Fault::none,
            "first block should process");
    require(simulator.process(std::span(input).subspan(1), std::span(output).subspan(1), Telemetry::nominal)
                == Fault::none,
            "second block should process");
    const std::array expected{-0.25f, -0.375f, -0.125f};
    for (std::size_t frame = 0; frame < output.size(); ++frame) {
        require(output[frame][0] == (frame < expected.size() ? expected[frame] : 0.0f),
                "fractional delay, polarity and FIR must match across block boundaries");
    }
    require(std::abs(output[0][1] - 0.2f) < 1.0e-6f && output[1][1] < output[0][1],
            "phase-shifted sine should begin at its peak");
    require(output[0][2] == 1.0f && simulator.limited_samples() == 1,
            "digital sample ceiling should act after gain");
    require(simulator.process(std::span(input).first(1), std::span(output).first(1), Telemetry::nominal)
                == Fault::none,
            "seed the delay and FIR history immediately before muting");
    require(simulator.set_muted(true) && simulator.set_muted(false), "mute should be reversible");
    input = {};
    require(simulator.process(input, output, Telemetry::nominal) == Fault::none && output[0][0] == 0.0f,
            "muting must clear the signal history");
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
    else if (name == "faults") faults();
    else require(false, "unknown test case");
}
