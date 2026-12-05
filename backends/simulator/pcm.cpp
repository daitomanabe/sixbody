#include "pcm.hpp"

#include <algorithm>
#include <bit>
#include <cerrno>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace sixbody {
namespace {
constexpr std::size_t bytes_per_frame = channel_names.size() * 4;
using Bytes = std::array<unsigned char, block_frames * bytes_per_frame>;
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

void write_le(unsigned char* destination, std::uint32_t value, std::size_t bytes) {
    for (std::size_t byte = 0; byte < bytes; ++byte) {
        destination[byte] = static_cast<unsigned char>(value & 0xffU);
        value >>= 8;
    }
}

std::uint32_t read_le(const unsigned char* source) {
    std::uint32_t value = 0;
    for (std::size_t byte = 0; byte < 4; ++byte) {
        value |= static_cast<std::uint32_t>(source[byte]) << (byte * 8);
    }
    return value;
}

void write_bytes(std::FILE* file, std::span<const unsigned char> bytes) {
    if (std::fwrite(bytes.data(), 1, bytes.size(), file) != bytes.size()) {
        throw std::runtime_error("could not write WAVE output");
    }
}
} // namespace

PcmInput::PcmInput(const std::string& path) : file_(path, std::ios::binary | std::ios::ate) {
    const auto length = static_cast<std::streamoff>(file_.tellg());
    if (length <= 0 || length % static_cast<std::streamoff>(bytes_per_frame) != 0) {
        throw std::runtime_error("input must be a readable, nonempty f32le file with complete 6-channel frames");
    }
    frames_ = static_cast<std::uint64_t>(length) / bytes_per_frame;
    file_.seekg(0);
}

void PcmInput::read(std::span<Frame> block) {
    Bytes buffer{};
    const auto count = static_cast<std::streamsize>(block.size() * bytes_per_frame);
    if (!file_.read(reinterpret_cast<char*>(buffer.data()), count)) {
        throw std::runtime_error("could not read a complete PCM block");
    }
    std::size_t offset = 0;
    for (auto& frame : block) {
        for (float& sample : frame) {
            sample = std::bit_cast<float>(read_le(buffer.data() + offset));
            offset += 4;
        }
    }
}

WaveOutput::WaveOutput(const std::string& path, std::uint64_t frames) {
    if (frames == 0 || frames > max_frames) throw std::runtime_error("frame count exceeds RIFF WAVE range");
    file_.reset(std::fopen(path.c_str(), "wbx"));
    if (!file_) {
        const int error = errno;
        throw std::runtime_error("could not create WAVE output '" + path + "' (" + std::strerror(error) + ")");
    }

    const auto data_size = static_cast<std::uint32_t>(frames * bytes_per_frame);
    std::array<unsigned char, 80> header{};
    std::copy_n("RIFF", 4, header.begin());
    write_le(header.data() + 4, data_size + 72, 4);
    std::copy_n("WAVEfmt ", 8, header.begin() + 8);
    write_le(header.data() + 16, 40, 4);
    write_le(header.data() + 20, 0xfffe, 2); // WAVE_FORMAT_EXTENSIBLE
    write_le(header.data() + 22, static_cast<std::uint32_t>(channel_names.size()), 2);
    write_le(header.data() + 24, sample_rate, 4);
    write_le(header.data() + 28, sample_rate * bytes_per_frame, 4);
    write_le(header.data() + 32, bytes_per_frame, 2);
    write_le(header.data() + 34, 32, 2);
    write_le(header.data() + 36, 22, 2);
    write_le(header.data() + 38, 32, 2);
    // A zero channel mask keeps the SIXBODY channels free of surround labels.
    constexpr std::array<unsigned char, 16> ieee_float{
        0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71};
    std::ranges::copy(ieee_float, header.begin() + 44);
    std::copy_n("fact", 4, header.begin() + 60);
    write_le(header.data() + 64, 4, 4);
    write_le(header.data() + 68, static_cast<std::uint32_t>(frames), 4);
    std::copy_n("data", 4, header.begin() + 72);
    write_le(header.data() + 76, data_size, 4);
    write_bytes(file_.get(), header);
}

void WaveOutput::write(std::span<const Frame> block) {
    Bytes buffer{};
    std::size_t offset = 0;
    for (const auto& frame : block) {
        for (float sample : frame) {
            write_le(buffer.data() + offset, std::bit_cast<std::uint32_t>(sample), 4);
            offset += 4;
        }
    }
    write_bytes(file_.get(), std::span(buffer).first(offset));
}

void WaveOutput::close() {
    if (std::fclose(file_.release()) != 0) throw std::runtime_error("could not finalize WAVE output");
}

} // namespace sixbody
