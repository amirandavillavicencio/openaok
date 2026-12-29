// Read only the compressed DAT signature before handing tables to genieutils.
// A shared signature (AoC/UserPatch) cannot identify the dialect by itself.
#pragma once

#include <array>
#include <fstream>
#include <stdexcept>
#include <string>
#if __has_include(<zlib.h>)
#include <zlib.h>
#else
#include <miniz.h>
#endif

namespace DatProfile {
inline std::string Signature(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open DAT");
    std::array<unsigned char, 65536> input{};
    file.read(reinterpret_cast<char*>(input.data()), input.size());
    std::array<unsigned char, 8> output{};
    z_stream stream{};
    stream.next_in = input.data();
    stream.avail_in = static_cast<uInt>(file.gcount());
    stream.next_out = output.data();
    stream.avail_out = output.size();
    if (inflateInit2(&stream, -15) != Z_OK) throw std::runtime_error("cannot initialize DAT reader");
    const int result = inflate(&stream, Z_NO_FLUSH);
    const auto count = stream.total_out;
    inflateEnd(&stream);
    if ((result != Z_OK && result != Z_STREAM_END) || count != output.size() || output[7] != 0)
        throw std::runtime_error("invalid, truncated or unsupported compressed DAT header");
    return std::string(reinterpret_cast<const char*>(output.data()), 7);
}

inline const char* Expected(const std::string& profile) {
    // The existing AoK preparation and genieutils' TC mapping both use 5.7.
    // It is deliberately not used to choose a dialect automatically.
    if (profile == "aok" || profile == "aoc" || profile == "up15") return "VER 5.7";
    throw std::runtime_error("unknown DAT profile (use aok, aoc or up15)");
}

inline void Validate(const char* path, const std::string& profile) {
    const std::string expected = Expected(profile);
    if (Signature(path) != expected)
        throw std::runtime_error("DAT signature does not match selected profile " + profile);
}
} // namespace DatProfile
