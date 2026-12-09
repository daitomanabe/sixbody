#include "pcm.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <string_view>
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

void write_bytes(std::FILE* file, std::span<const unsigned char> bytes) {
    if (std::fwrite(bytes.data(), 1, bytes.size(), file) != bytes.size()) {
        throw std::runtime_error("could not write WAVE output");
    }
}
} // namespace

namespace {
constexpr std::size_t max_sample_bytes = 8;
constexpr std::array<unsigned char, 14> guid_tail{0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80,
                                                  0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71};

std::uint32_t le(const unsigned char* source, std::size_t bytes) {
    std::uint32_t value = 0;
    for (std::size_t byte = 0; byte < bytes; ++byte) value |= static_cast<std::uint32_t>(source[byte]) << (byte * 8);
    return value;
}

std::uint64_t le64(const unsigned char* source) {
    return static_cast<std::uint64_t>(le(source, 4)) | (static_cast<std::uint64_t>(le(source + 4, 4)) << 32);
}

float decode(const unsigned char* source, std::size_t bytes, bool is_float) {
    if (is_float) {
        if (bytes == 4) return std::bit_cast<float>(le(source, 4));
        return static_cast<float>(std::bit_cast<double>(le64(source)));
    }
    if (bytes == 2) return static_cast<float>(static_cast<std::int16_t>(le(source, 2))) / 32768.0f;
    if (bytes == 3) {
        auto value = static_cast<std::int32_t>(le(source, 3));
        if (value & 0x800000) value -= 0x1000000;
        return static_cast<float>(value) / 8388608.0f;
    }
    return static_cast<float>(static_cast<double>(static_cast<std::int32_t>(le(source, 4))) / 2147483648.0);
}
} // namespace

PcmInput::PcmInput(const std::string& path) : file_(path, std::ios::binary | std::ios::ate) {
    const auto length = static_cast<std::streamoff>(file_.tellg());
    const auto raw_error = [] {
        return std::runtime_error("input must be a readable, nonempty f32le file with complete 6-channel frames");
    };
    if (length <= 0) throw raw_error();
    file_.seekg(0);
    std::array<unsigned char, 12> head{};
    file_.read(reinterpret_cast<char*>(head.data()), std::min<std::streamoff>(12, length));
    const std::string_view magic(reinterpret_cast<const char*>(head.data()), length >= 4 ? 4 : 0);
    if (magic == "RF64" || magic == "BW64") {
        throw std::runtime_error("input is an RF64/BW64 file; only standard RIFF WAV is supported");
    }
    const bool wav = length >= 12 && magic == "RIFF" &&
                     std::string_view(reinterpret_cast<const char*>(head.data()) + 8, 4) == "WAVE";
    if (!wav) {
        if (length % static_cast<std::streamoff>(bytes_per_frame) != 0) throw raw_error();
        frames_ = static_cast<std::uint64_t>(length) / bytes_per_frame;
        format_ = "raw/6ch/float32";
        file_.clear();
        file_.seekg(0);
        return;
    }

    const auto total = static_cast<std::uint64_t>(length);
    std::uint64_t position = 12, data_offset = 0, data_size = 0;
    bool have_fmt = false, have_data = false;
    std::array<unsigned char, 40> fmt{};
    std::size_t fmt_size = 0;
    while (position + 8 <= total && !(have_fmt && have_data)) {
        std::array<unsigned char, 8> chunk{};
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(position));
        if (!file_.read(reinterpret_cast<char*>(chunk.data()), 8)) break;
        const std::string_view id(reinterpret_cast<const char*>(chunk.data()), 4);
        const std::uint64_t size = le(chunk.data() + 4, 4);
        const std::uint64_t body = position + 8;
        if (id == "fmt " && !have_fmt) {
            if (size < 16 || body + 16 > total) throw std::runtime_error("WAV fmt chunk is truncated or too small");
            fmt_size = static_cast<std::size_t>(std::min<std::uint64_t>({size, fmt.size(), total - body}));
            if (!file_.read(reinterpret_cast<char*>(fmt.data()), static_cast<std::streamsize>(fmt_size))) {
                throw std::runtime_error("WAV fmt chunk is truncated or too small");
            }
            have_fmt = true;
        } else if (id == "data" && !have_data) {
            data_offset = body;
            data_size = std::min(size, total - body);
            have_data = true;
        }
        position = body + size + (size & 1U);
    }
    if (!have_fmt) throw std::runtime_error("WAV file has no fmt chunk");
    if (!have_data) throw std::runtime_error("WAV file has no data chunk");

    auto tag = le(fmt.data(), 2);
    const auto channels = le(fmt.data() + 2, 2);
    const auto rate = le(fmt.data() + 4, 4);
    const auto block_align = le(fmt.data() + 12, 2);
    const auto bits = le(fmt.data() + 14, 2);
    if (tag == 0xfffe) {
        if (fmt_size < 40 || le(fmt.data() + 16, 2) < 22) {
            throw std::runtime_error("WAV extensible fmt chunk is too small");
        }
        const auto sub = le(fmt.data() + 24, 2);
        if ((sub != 1 && sub != 3) || !std::equal(guid_tail.begin(), guid_tail.end(), fmt.begin() + 26)) {
            throw std::runtime_error("WAV extensible SubFormat is not PCM or IEEE float; "
                                     "use 16/24/32-bit integer or 32/64-bit float");
        }
        tag = sub;
    }
    const bool is_float = tag == 3;
    if (tag != 1 && tag != 3) {
        throw std::runtime_error("WAV format tag " + std::to_string(tag) +
                                 " is not supported; use 16/24/32-bit integer or 32/64-bit float");
    }
    const bool bits_ok = is_float ? (bits == 32 || bits == 64) : (bits == 16 || bits == 24 || bits == 32);
    if (!bits_ok) {
        throw std::runtime_error("WAV encoding is " + std::to_string(bits) + "-bit " + (is_float ? "float" : "integer") +
                                 "; use 16/24/32-bit integer or 32/64-bit float");
    }
    if (channels != 1 && channels != 2 && channels != 6) {
        throw std::runtime_error("WAV has " + std::to_string(channels) + " channels; SIXBODY reads 1, 2 or 6");
    }
    if (rate != sample_rate) {
        throw std::runtime_error("WAV sample rate is " + std::to_string(rate) + " Hz; SIXBODY needs " +
                                 std::to_string(sample_rate) + " Hz");
    }
    channels_ = channels;
    sample_bytes_ = bits / 8;
    float_ = is_float;
    if (block_align != channels_ * sample_bytes_) {
        throw std::runtime_error("WAV block align is " + std::to_string(block_align) + "; expected " +
                                 std::to_string(channels_ * sample_bytes_));
    }
    frames_ = data_size / block_align;
    if (frames_ == 0) throw std::runtime_error("WAV data chunk contains no complete frames");
    format_ = "wav/" + std::to_string(channels) + "ch/" + (is_float ? "float" : "int") + std::to_string(bits);
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(data_offset));
}

void PcmInput::read(std::span<Frame> block) {
    std::array<unsigned char, block_frames * channel_names.size() * max_sample_bytes> buffer{};
    const auto frame_bytes = channels_ * sample_bytes_;
    if (block.size() > block_frames) throw std::runtime_error("PCM block is too large");
    const auto count = static_cast<std::streamsize>(block.size() * frame_bytes);
    if (!file_.read(reinterpret_cast<char*>(buffer.data()), count)) {
        throw std::runtime_error("could not read a complete PCM block");
    }
    const unsigned char* source = buffer.data();
    for (auto& frame : block) {
        Frame samples{};
        for (std::size_t ch = 0; ch < channels_; ++ch, source += sample_bytes_) {
            samples[ch] = decode(source, sample_bytes_, float_);
        }
        if (channels_ == 6) frame = samples;
        else if (channels_ == 1) frame.fill(samples[0]);
        else {
            for (std::size_t ch = 0; ch < 6; ++ch) frame[ch] = samples[ch < 3 ? 0 : 1];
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
    path_ = path; // exclusive creation succeeded: this file is ours to remove on failure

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
    try {
        write_bytes(file_.get(), header);
    } catch (...) {
        discard();
        throw;
    }
}

void WaveOutput::discard() noexcept {
    if (path_.empty()) return;
    file_.reset();
    std::remove(path_.c_str());
    path_.clear();
}

WaveOutput::~WaveOutput() { discard(); }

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
    if (!file_) return;
    if (std::fclose(file_.release()) != 0) {
        discard();
        throw std::runtime_error("could not finalize WAVE output");
    }
    path_.clear(); // finished: keep the file
}

} // namespace sixbody
