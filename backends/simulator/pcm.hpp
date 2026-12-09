#pragma once

#include "simulator.hpp"

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>

namespace sixbody {

class PcmInput {
public:
    explicit PcmInput(const std::string& path);
    std::uint64_t frames() const { return frames_; }
    // Token without spaces, e.g. "wav/2ch/int24" or "raw/6ch/float32".
    std::string format() const { return format_; }
    // Fills exactly block.size() frames (at most block_frames); throws on a short read.
    void read(std::span<Frame> block);

private:
    std::ifstream file_;
    std::uint64_t frames_ = 0;
    std::string format_;
    std::size_t channels_ = 6;
    std::size_t sample_bytes_ = 4;
    bool float_ = true;
};

class WaveOutput {
public:
    static constexpr std::uint64_t max_frames = (UINT32_MAX - 72U) / (channel_names.size() * 4U);

    WaveOutput(const std::string& path, std::uint64_t frames);
    void write(std::span<const Frame> block);
    void close();
    ~WaveOutput();
    WaveOutput(const WaveOutput&) = delete;
    WaveOutput& operator=(const WaveOutput&) = delete;

private:
    void discard() noexcept;

    std::string path_;
    std::unique_ptr<std::FILE, decltype(&std::fclose)> file_{nullptr, &std::fclose};
};

} // namespace sixbody
