// Synthetic compressed headers, no proprietary DAT files. Run from a scratch dir.
#include "dat_profile.h"
#include <cstdio>
#include <iostream>

void Require(bool value) {
    if (!value) throw std::runtime_error("test failed");
}

void Write(const std::string& data) {
    std::array<unsigned char, 256> bytes{};
    z_stream stream{};
    Require(deflateInit2(&stream, 6, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.data()));
    stream.avail_in = data.size();
    stream.next_out = bytes.data();
    stream.avail_out = bytes.size();
    Require(deflate(&stream, Z_FINISH) == Z_STREAM_END);
    const auto length = stream.total_out;
    deflateEnd(&stream);
    std::ofstream file("fixture.dat", std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), length);
}

template<class F> void Reject(F action) {
    bool rejected = false;
    try { action(); } catch (const std::runtime_error&) { rejected = true; }
    Require(rejected);
}

int main() {
    try {
        Write(std::string("VER 5.7\0", 8));
        for (const auto* profile : {"aok", "aoc", "up15"}) DatProfile::Validate("fixture.dat", profile);
        Reject([] { DatProfile::Validate("fixture.dat", "de"); });
        Write(std::string("VER 5.8\0", 8));
        Reject([] { DatProfile::Validate("fixture.dat", "aok"); });
        Write("VER");
        Reject([] { DatProfile::Signature("fixture.dat"); });
        Write("VER 5.7X");
        Reject([] { DatProfile::Signature("fixture.dat"); });
        std::ofstream("fixture.dat", std::ios::binary) << "garbage";
        Reject([] { DatProfile::Signature("fixture.dat"); });
        std::remove("fixture.dat");
        Reject([] { DatProfile::Signature("fixture.dat"); });
        std::cout << "dat-profile: PASS (shared signature, profiles, malformed input, missing file)\n";
        return 0;
    } catch (const std::exception& error) {
        std::remove("fixture.dat");
        std::cerr << error.what() << '\n';
        return 1;
    }
}
