#include "SixbodyBridge.h"

#include "render.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {
using namespace sixbody;
static_assert(SB_CHANNELS == channel_names.size() && SB_MAX_TAPS == max_fir_taps && SB_SAMPLE_RATE == sample_rate);

void write_message(std::string_view value, char* message, uint32_t capacity) {
    if (capacity == 0) return;
    const auto count = std::min(value.size(), static_cast<std::size_t>(capacity - 1));
    std::memcpy(message, value.data(), count);
    message[count] = '\0';
}
} // namespace

const char* sb_channel_name(uint32_t channel) {
    return channel < SB_CHANNELS ? channel_names[channel].data() : "";
}

float sb_demo_frequency(uint32_t channel) {
    return channel < SB_CHANNELS ? demo_frequencies[channel] : 440.0f;
}

int32_t sb_render(SBSource source, SBTelemetry telemetry, int32_t muted, const SBChannel* channels,
                  const char* input_path, const char* output_path, uint64_t frames, float* preview,
                  SBReport* report, char* message, uint32_t message_capacity) {
    *report = {};
    try {
        RenderRequest request;
        request.muted = muted != 0;
        request.frames = frames;
        switch (source) {
            case SB_TONES: request.source = Source::tones; break;
            case SB_IMPULSE: request.source = Source::impulse; break;
            case SB_PCM:
                if (!input_path || *input_path == '\0') throw std::runtime_error("Choose a six-channel PCM file first.");
                request.input = input_path;
                break;
            default: throw std::runtime_error("Unknown source.");
        }
        switch (telemetry) {
            case SB_NOMINAL: request.telemetry = Telemetry::nominal; break;
            case SB_MISSING: request.telemetry = Telemetry::missing; break;
            case SB_UNSAFE: request.telemetry = Telemetry::unsafe; break;
            default: throw std::runtime_error("Unknown telemetry state.");
        }
        for (std::size_t ch = 0; ch < request.settings.channels.size(); ++ch) {
            auto& config = request.settings.channels[ch];
            const auto& value = channels[ch];
            config.gain_db = value.gain_db;
            config.phase_deg = value.phase_deg;
            config.frequency_hz = value.frequency_hz;
            config.amplitude = source == SB_TONES ? value.amplitude : 0.0f;
            config.delay_samples = value.delay_samples;
            config.polarity = value.polarity;
            config.fir_size = value.fir_size;
            std::ranges::copy(value.fir, config.fir.begin());
        }

        std::vector<Frame> capture;
        if (output_path) request.output = output_path;
        else {
            if (frames == 0 || frames > sample_rate || !preview) throw std::runtime_error("Invalid preview size.");
            request.input_frame_limit = frames;
            capture.resize(static_cast<std::size_t>(frames));
        }
        const auto result = render(request, capture);
        report->frames = result.frames;
        report->limited_samples = result.limited_samples;
        for (std::size_t ch = 0; ch < channel_names.size(); ++ch) {
            report->peak[ch] = result.peak[ch];
            report->rms[ch] = static_cast<float>(result.rms[ch]);
        }
        write_message(result.input_format, report->input_format, sizeof(report->input_format));
        if (!capture.empty()) {
            for (std::size_t frame = 0; frame < result.frames; ++frame) {
                std::ranges::copy(capture[frame], preview + frame * channel_names.size());
            }
        }
        if (result.fault != Fault::none) {
            write_message(fault_name(result.fault), message, message_capacity);
            return 1;
        }
        write_message("", message, message_capacity);
        return 0;
    } catch (const std::exception& error) {
        write_message(error.what(), message, message_capacity);
        return 2;
    }
}
