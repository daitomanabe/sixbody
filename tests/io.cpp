#include "pcm.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace sixbody;
namespace fs = std::filesystem;
using Bytes = std::vector<unsigned char>;

void require(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(EXIT_FAILURE);
    }
}

void put(Bytes& out, std::string_view text) { out.insert(out.end(), text.begin(), text.end()); }
void put_le(Bytes& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(static_cast<unsigned char>(value >> (8 * i)));
}

void chunk(Bytes& out, std::string_view id, const Bytes& body) {
    put(out, id);
    put_le(out, static_cast<std::uint32_t>(body.size()), 4);
    out.insert(out.end(), body.begin(), body.end());
    if (body.size() & 1U) out.push_back(0);
}

Bytes fmt_chunk(unsigned tag, unsigned channels, unsigned rate, unsigned bits) {
    Bytes fmt;
    put_le(fmt, tag, 2);
    put_le(fmt, channels, 2);
    put_le(fmt, rate, 4);
    put_le(fmt, rate * channels * bits / 8, 4);
    put_le(fmt, channels * bits / 8, 2);
    put_le(fmt, bits, 2);
    return fmt;
}

void write_wav(const fs::path& path, const Bytes& fmt, const Bytes& data, bool with_list) {
    Bytes body;
    put(body, "WAVE");
    chunk(body, "fmt ", fmt);
    if (with_list) chunk(body, "LIST", Bytes{'a', 'b', 'c'});
    chunk(body, "data", data);
    Bytes file;
    put(file, "RIFF");
    put_le(file, static_cast<std::uint32_t>(body.size()), 4);
    file.insert(file.end(), body.begin(), body.end());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(file.data()),
                                                 static_cast<std::streamsize>(file.size()));
}

bool throws_containing(const fs::path& path, std::string_view text) {
    try {
        PcmInput input(path.string());
    } catch (const std::runtime_error& error) {
        return std::string_view(error.what()).find(text) != std::string_view::npos;
    }
    return false;
}

void io() {
    const auto dir = fs::temp_directory_path() / ("sixbody-io-" + std::to_string(std::rand()) + "-" +
                                                  std::to_string(static_cast<long long>(fs::file_time_type::clock::now().time_since_epoch().count())));
    fs::create_directories(dir);

    // (a) float32 6-ch round trip is bit-exact.
    std::array<Frame, 10> original{}, loaded{};
    for (std::size_t i = 0; i < original.size(); ++i) {
        for (std::size_t ch = 0; ch < 6; ++ch) original[i][ch] = 0.0123f * static_cast<float>(i * 6 + ch) - 0.3f;
    }
    {
        WaveOutput output((dir / "a.wav").string(), original.size());
        output.write(original);
        output.close();
        PcmInput input((dir / "a.wav").string());
        require(input.frames() == original.size() && input.format() == "wav/6ch/float32", "round trip format");
        input.read(loaded);
        require(loaded == original, "round trip must be bit-exact");
    }

    // (b) 2-ch int16 with an extra LIST chunk.
    {
        Bytes data;
        put_le(data, 16384, 2);
        put_le(data, 0x10000U - 16384U, 2); // -0.5
        write_wav(dir / "b.wav", fmt_chunk(1, 2, 48000, 16), data, true);
        PcmInput input((dir / "b.wav").string());
        std::array<Frame, 1> frame{};
        input.read(frame);
        require(input.format() == "wav/2ch/int16" && input.frames() == 1, "2ch format");
        for (std::size_t ch = 0; ch < 3; ++ch) require(frame[0][ch] == 0.5f && frame[0][ch + 3] == -0.5f, "2ch mapping");
    }

    // (c) 1-ch int24 feeds all six.
    {
        Bytes data;
        put_le(data, 0x400000, 3);
        write_wav(dir / "c.wav", fmt_chunk(1, 1, 48000, 24), data, false);
        PcmInput input((dir / "c.wav").string());
        std::array<Frame, 1> frame{};
        input.read(frame);
        require(input.format() == "wav/1ch/int24", "1ch format");
        for (float sample : frame[0]) require(sample == 0.5f, "1ch mapping");
    }

    // (d) wrong sample rate.
    write_wav(dir / "d.wav", fmt_chunk(1, 2, 44100, 16), Bytes{0, 0, 0, 0}, false);
    require(throws_containing(dir / "d.wav", "48000"), "44.1 kHz must be rejected naming 48000");

    // (e) output cleanup.
    {
        const auto path = (dir / "e.wav").string();
        {
            WaveOutput output(path, 10);
            require(fs::exists(path), "output file should exist while open");
        }
        require(!fs::exists(path), "unfinished output must be removed");
        std::ofstream(dir / "f.wav") << "keep";
        bool threw = false;
        try {
            WaveOutput output((dir / "f.wav").string(), 10);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        require(threw && fs::file_size(dir / "f.wav") == 4, "existing file must be refused and untouched");
    }

    fs::remove_all(dir);
}
} // namespace

int main() {
    io();
    return 0;
}
