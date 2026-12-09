#include "simulator.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sixbody {
namespace {
constexpr double turn = 2.0 * std::numbers::pi;

bool bounded(float value, float low, float high) noexcept {
    return std::isfinite(value) && value >= low && value <= high;
}

bool valid(const ChannelSettings& channel) noexcept {
    if (!bounded(channel.gain_db, -96.0f, 24.0f) || !bounded(channel.phase_deg, -360.0f, 360.0f) ||
        !bounded(channel.frequency_hz, 1.0f, static_cast<float>(sample_rate) / 2.0f - 1.0f) ||
        !bounded(channel.amplitude, 0.0f, 1.0f) ||
        !bounded(channel.delay_samples, 0.0f, static_cast<float>(max_delay_samples)) ||
        (channel.polarity != 1 && channel.polarity != -1) ||
        channel.fir_size < 1 || channel.fir_size > max_fir_taps) {
        return false;
    }
    return std::ranges::all_of(std::span(channel.fir).first(channel.fir_size),
                               [](float tap) { return std::isfinite(tap); });
}

double bessel_i0(double x) noexcept {
    const double quarter = x * x / 4.0;
    double term = 1.0, sum = 1.0;
    for (int k = 1; k < 64; ++k) {
        term *= quarter / (static_cast<double>(k) * k);
        sum += term;
        if (term < 1.0e-17 * sum) break;
    }
    return sum;
}

std::array<double, interpolation_taps> interpolation_kernel(double fraction) noexcept {
    std::array<double, interpolation_taps> taps{};
    if (fraction == 0.0) {
        taps[interpolation_latency] = 1.0;
        return taps;
    }
    constexpr double beta = 8.0;
    const double norm = bessel_i0(beta);
    double total = 0.0;
    for (std::size_t k = 0; k < taps.size(); ++k) {
        const double t = static_cast<double>(k) - static_cast<double>(interpolation_latency) - fraction;
        const double x = t / (interpolation_taps / 2.0);
        const double window = bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - x * x))) / norm;
        taps[k] = std::sin(std::numbers::pi * t) / (std::numbers::pi * t) * window;
        total += taps[k];
    }
    for (double& tap : taps) tap /= total;
    return taps;
}
} // namespace

std::string_view fault_name(Fault fault) noexcept {
    switch (fault) {
        case Fault::none: return "none";
        case Fault::hardware_requested: return "hardware_requested";
        case Fault::invalid_settings: return "invalid_settings";
        case Fault::invalid_block: return "invalid_block";
        case Fault::nonfinite_signal: return "nonfinite_signal";
        case Fault::missing_telemetry: return "missing_telemetry";
        case Fault::unsafe_telemetry: return "unsafe_telemetry";
    }
    return "unknown";
}

Simulator::Simulator(const Settings& settings) noexcept : settings_(settings) {
    if (settings.hardware_requested) startup_fault_ = Fault::hardware_requested;
    else if (!std::ranges::all_of(settings.channels, valid)) startup_fault_ = Fault::invalid_settings;
    if (startup_fault_ == Fault::none) {
        for (std::size_t channel = 0; channel < channel_names.size(); ++channel) {
            const auto& config = settings_.channels[channel];
            gain_[channel] = std::pow(10.0f, config.gain_db / 20.0f) * static_cast<float>(config.polarity);
            const double delay = config.delay_samples;
            offset_[channel] = static_cast<std::size_t>(delay);
            const double fraction = delay - static_cast<double>(offset_[channel]);
            kernel_[channel] = interpolation_kernel(fraction);
            integer_delay_[channel] = fraction == 0.0;
        }
    }
    reset();
}

void Simulator::clear_history() noexcept {
    state_ = {};
    if (startup_fault_ != Fault::none) return;
    for (std::size_t channel = 0; channel < channel_names.size(); ++channel) {
        state_[channel].phase = std::fmod(settings_.channels[channel].phase_deg * turn / 360.0, turn);
    }
}

void Simulator::reset() noexcept {
    muted_ = true;
    fault_ = startup_fault_;
    limited_samples_ = 0;
    clear_history();
}

bool Simulator::set_muted(bool muted) noexcept {
    if (!muted && fault_ != Fault::none) return false;
    if (muted && !muted_) clear_history();
    muted_ = muted;
    return true;
}

Fault Simulator::fail(Fault fault, std::span<Frame> output) noexcept {
    if (fault_ == Fault::none) fault_ = fault;
    muted_ = true;
    std::ranges::fill(output, Frame{});
    return fault_;
}

Fault Simulator::process(std::span<const Frame> input, std::span<Frame> output, Telemetry telemetry) noexcept {
    if (fault_ != Fault::none) return fail(fault_, output);
    if (input.empty() || input.size() != output.size() || input.size() > block_frames) {
        return fail(Fault::invalid_block, output);
    }
    if (telemetry == Telemetry::missing) return fail(Fault::missing_telemetry, output);
    if (telemetry != Telemetry::nominal) return fail(Fault::unsafe_telemetry, output);
    for (const auto& frame : input) {
        if (!std::ranges::all_of(frame, [](float value) { return std::isfinite(value); })) {
            return fail(Fault::nonfinite_signal, output);
        }
    }
    if (muted_) {
        std::ranges::fill(output, Frame{});
        return Fault::none;
    }

    std::size_t limited = 0;
    for (std::size_t frame = 0; frame < input.size(); ++frame) {
        for (std::size_t channel = 0; channel < channel_names.size(); ++channel) {
            const auto& config = settings_.channels[channel];
            auto& state = state_[channel];
            float sample = input[frame][channel];
            if (config.amplitude > 0.0f) {
                sample += config.amplitude * static_cast<float>(std::sin(state.phase));
                state.phase += config.frequency_hz * turn / sample_rate;
                if (state.phase >= turn) state.phase -= turn;
            }

            const auto size = state.delay.size();
            const auto offset = offset_[channel];
            state.delay[state.delay_position] = sample;
            if (integer_delay_[channel]) {
                sample = state.delay[(state.delay_position + size - offset - interpolation_latency) % size];
            } else {
                auto index = (state.delay_position + size - offset) % size;
                double sum = 0.0;
                for (std::size_t tap = 0; tap < interpolation_taps; ++tap) {
                    sum += kernel_[channel][tap] * state.delay[index];
                    index = index == 0 ? size - 1 : index - 1;
                }
                sample = static_cast<float>(sum);
            }
            state.delay_position = (state.delay_position + 1) % size;

            state.fir[state.fir_position] = sample;
            double filtered = 0.0;
            for (std::size_t tap = 0; tap < config.fir_size; ++tap) {
                const auto index = (state.fir_position + state.fir.size() - tap) % state.fir.size();
                filtered += static_cast<double>(state.fir[index]) * config.fir[tap];
            }
            state.fir_position = (state.fir_position + 1) % state.fir.size();
            const double gained = filtered * gain_[channel];
            if (!std::isfinite(gained)) return fail(Fault::nonfinite_signal, output);
            if (std::abs(gained) > 1.0) ++limited;
            output[frame][channel] = static_cast<float>(std::clamp(gained, -1.0, 1.0));
        }
    }
    limited_samples_ += limited;
    return Fault::none;
}

} // namespace sixbody
