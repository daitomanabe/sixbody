#pragma once

#include "simulator.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace sixbody {

enum class Source { silence, impulse, tones };
inline constexpr std::array demo_frequencies{101.0f, 113.0f, 127.0f, 139.0f, 151.0f, 163.0f};

struct RenderRequest {
    Settings settings;
    Source source = Source::silence;
    Telemetry telemetry = Telemetry::nominal;
    std::uint64_t frames = sample_rate;
    std::optional<std::uint64_t> input_frame_limit;
    std::string input;
    std::string output;
    bool muted = true;
};

struct RenderReport {
    std::uint64_t frames = 0;
    Frame peak{};
    std::array<double, channel_names.size()> rms{};
    std::optional<std::uint64_t> fault_frame;
    Fault fault = Fault::none;
    std::size_t limited_samples = 0;
    std::string input_format; // empty for generated sources
};

// Capture the first frames of the rendered output in preview, if requested.
RenderReport render(const RenderRequest& request, std::span<Frame> preview = {});

} // namespace sixbody
