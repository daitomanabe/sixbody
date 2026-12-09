#include "render.hpp"

#include "pcm.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sixbody {

RenderReport render(const RenderRequest& request, std::span<Frame> preview) {
    Simulator simulator(request.settings);
    if (simulator.fault() != Fault::none) {
        throw std::runtime_error("simulator configuration fault: " + std::string(fault_name(simulator.fault())));
    }
    simulator.set_muted(request.muted);

    std::optional<PcmInput> input;
    if (!request.input.empty()) input.emplace(request.input);
    auto frames = request.frames;
    if (input) {
        frames = std::min(input->frames(), request.input_frame_limit.value_or(input->frames()));
    }
    if (frames == 0 || frames > WaveOutput::max_frames) throw std::runtime_error("frame count outside supported range");
    if (request.source == Source::impulse && frames < channel_names.size()) {
        throw std::runtime_error("the impulse demo requires at least six frames");
    }
    std::optional<WaveOutput> output;
    if (!request.output.empty()) output.emplace(request.output, frames);

    std::array<Frame, block_frames> pcm{}, rendered{};
    RenderReport report;
    report.frames = frames;
    if (input) report.input_format = input->format();
    // The core lags its input by interpolation_latency frames; process that many extra frames
    // and drop the first ones so output frame n lines up with input frame n.
    constexpr std::uint64_t latency = interpolation_latency;
    const std::uint64_t total = frames + latency;
    const std::uint64_t readable = input ? std::min<std::uint64_t>(input->frames(), total) : 0;
    std::size_t preroll_limited = 0;
    for (std::uint64_t processed = 0; processed < total;) {
        const std::uint64_t end = processed < latency ? latency : std::min<std::uint64_t>(total, processed + block_frames);
        const auto count = static_cast<std::size_t>(end - processed);
        auto source = std::span(pcm).first(count);
        auto block = std::span(rendered).first(count);
        std::ranges::fill(source, Frame{});
        if (input) {
            if (processed < readable) {
                const auto available = static_cast<std::size_t>(std::min<std::uint64_t>(count, readable - processed));
                input->read(source.first(available));
            }
        } else if (request.source == Source::impulse && processed == 0) {
            for (std::size_t ch = 0; ch < channel_names.size(); ++ch) source[ch][ch] = 0.25f;
        }
        const bool faulted = simulator.process(source, block, request.telemetry) != Fault::none;
        if (processed < latency) {
            if (faulted && !report.fault_frame) report.fault_frame = 0;
            preroll_limited = simulator.limited_samples();
            processed = end;
            continue;
        }
        const std::uint64_t offset = processed - latency;
        if (faulted && !report.fault_frame) report.fault_frame = offset;
        if (output) output->write(block);
        if (offset < preview.size()) {
            const auto start = static_cast<std::size_t>(offset);
            std::ranges::copy(block.first(std::min(count, preview.size() - start)), preview.begin() + start);
        }
        for (const auto& frame : block) {
            for (std::size_t ch = 0; ch < channel_names.size(); ++ch) {
                report.peak[ch] = std::max(report.peak[ch], std::abs(frame[ch]));
                report.rms[ch] += static_cast<double>(frame[ch]) * frame[ch];
            }
        }
        processed = end;
    }
    if (output) output->close();

    report.fault = simulator.fault();
    report.limited_samples = simulator.limited_samples() - preroll_limited;
    for (double& rms : report.rms) rms = std::sqrt(rms / static_cast<double>(frames));
    return report;
}

} // namespace sixbody
