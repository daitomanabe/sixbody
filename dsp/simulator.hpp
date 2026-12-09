#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace sixbody {

inline constexpr unsigned sample_rate = 48000;
inline constexpr std::size_t block_frames = 256;
inline constexpr std::array<std::string_view, 6> channel_names{"LW1", "LW2", "LT", "RT", "RW1", "RW2"};
inline constexpr std::size_t max_delay_samples = 2048;
inline constexpr std::size_t max_fir_taps = 64;
// Sub-sample delays use a 32-tap Kaiser-windowed sinc (beta 8). Every channel passes through the
// interpolator, so the core's output lags each delay setting by the same interpolation_latency
// frames. Offline renders remove this common latency (backends/simulator/render.cpp).
inline constexpr std::size_t interpolation_taps = 32;
inline constexpr std::size_t interpolation_latency = interpolation_taps / 2 - 1; // 15 frames
using Frame = std::array<float, channel_names.size()>;

enum class Telemetry { nominal, missing, unsafe };
enum class Fault { none, hardware_requested, invalid_settings, invalid_block, nonfinite_signal,
                   missing_telemetry, unsafe_telemetry };

struct ChannelSettings {
    float gain_db = 0.0f;
    float phase_deg = 0.0f;
    float frequency_hz = 440.0f;
    float amplitude = 0.0f;
    float delay_samples = 0.0f;
    int polarity = 1;
    std::array<float, max_fir_taps> fir{1.0f};
    std::size_t fir_size = 1;
};

struct Settings {
    std::array<ChannelSettings, channel_names.size()> channels{};
    bool hardware_requested = false;
};

std::string_view fault_name(Fault fault) noexcept;

class Simulator {
public:
    explicit Simulator(const Settings& settings = {}) noexcept;

    // The caller owns the processor on one thread. Input and output may be identical
    // or disjoint. Each block has 1–256 frames. No allocation or I/O occurs here.
    // Output lags the input by interpolation_latency frames on every channel.
    Fault process(std::span<const Frame> input, std::span<Frame> output, Telemetry telemetry) noexcept;
    bool set_muted(bool muted) noexcept;
    void reset() noexcept;
    Fault fault() const noexcept { return fault_; }
    std::size_t limited_samples() const noexcept { return limited_samples_; }

private:
    struct ChannelState {
        std::array<float, max_delay_samples + interpolation_taps> delay{};
        std::array<float, max_fir_taps> fir{};
        double phase = 0.0;
        std::size_t delay_position = 0;
        std::size_t fir_position = 0;
    };

    void clear_history() noexcept;
    Fault fail(Fault fault, std::span<Frame> output) noexcept;

    Settings settings_;
    std::array<ChannelState, channel_names.size()> state_{};
    Frame gain_{};
    std::array<std::array<double, interpolation_taps>, channel_names.size()> kernel_{};
    std::array<std::size_t, channel_names.size()> offset_{};
    std::array<bool, channel_names.size()> integer_delay_{};
    Fault startup_fault_ = Fault::none;
    Fault fault_ = Fault::none;
    bool muted_ = true;
    std::size_t limited_samples_ = 0;
};

} // namespace sixbody
