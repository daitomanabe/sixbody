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
    void read(std::span<Frame> block);

private:
    std::ifstream file_;
    std::uint64_t frames_ = 0;
};

class WaveOutput {
public:
    static constexpr std::uint64_t max_frames = (UINT32_MAX - 72U) / (channel_names.size() * 4U);

    WaveOutput(const std::string& path, std::uint64_t frames);
    void write(std::span<const Frame> block);
    void close();

private:
    std::unique_ptr<std::FILE, decltype(&std::fclose)> file_{nullptr, &std::fclose};
};

} // namespace sixbody
