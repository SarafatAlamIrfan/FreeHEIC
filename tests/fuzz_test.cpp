// FreeHEIC - mutation fuzzer for the parsing code that sees untrusted files.
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Build with sanitizers and run, e.g.:
//   g++ -O1 -g -fsanitize=address,undefined ... fuzz_test.cpp -lheif -lde265
//   fuzz_test heic  20000 tests/data/*.heic
//   fuzz_test hevc  20000 packets.bin            (see make_packets.py)
//
// Every input is a seed file with random bit flips, byte changes, truncation
// and duplication applied. The program must never crash or trip a sanitizer;
// failing to decode is fine.

#include "heic_image.h"
#include "hevc_stream.h"
#include "image_scale.h"
#include "jpeg_exif.h"

#include <cstdio>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

using namespace freeheic;

static std::vector<uint8_t> ReadFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static std::vector<uint8_t> Mutate(const std::vector<uint8_t>& seed, std::mt19937& rng) {
    std::vector<uint8_t> d = seed;
    const int ops = 1 + int(rng() % 8);
    for (int i = 0; i < ops && !d.empty(); ++i) {
        const size_t pos = rng() % d.size();
        switch (rng() % 6) {
            case 0: d[pos] ^= uint8_t(1u << (rng() % 8)); break;
            case 1: d[pos] = uint8_t(rng()); break;
            case 2: d[pos] = (rng() & 1) ? 0xFF : 0x00; break;
            case 3: d.resize(pos + 1); break;  // truncate
            case 4: {                          // duplicate a chunk
                const size_t len = std::min<size_t>(d.size() - pos, 1 + rng() % 64);
                std::vector<uint8_t> chunk(d.begin() + pos, d.begin() + pos + len);
                d.insert(d.begin() + rng() % d.size(), chunk.begin(), chunk.end());
                break;
            }
            case 5: d.erase(d.begin() + pos, d.begin() + std::min(d.size(), pos + 1 + rng() % 16)); break;
        }
    }
    return d;
}

static void FuzzHeic(const std::vector<uint8_t>& data) {
    HeicFile file;
    if (!file.Open(data.data(), data.size())) return;
    uint32_t w, h;
    file.GetDisplaySize(&w, &h);
    BgraImage img;
    if (file.DecodeForThumbnail(64, &img)) {
        BgraImage small = ScaleToFit(img, 32);
        if (!small.empty() && small.pixels.size() != size_t(small.width) * small.height * 4) std::abort();
    }
    std::vector<uint8_t> exif = file.GetExifForReencoding();
    std::vector<uint8_t> jpeg = {0xFF, 0xD8, 0xFF, 0xD9};
    InsertExifIntoJpeg(jpeg, exif);
    file.GetIccProfile();
    if (data.size() < 64 * 1024) {  // full decode is slower; do it for small seeds
        BgraImage full;
        file.DecodePrimary(&full);
    }
}

static void FuzzHevc(const std::vector<uint8_t>& file) {
    // Same layout as hevc_stream_test: u32 config size, config, {i64 pts, u32 size, data}*
    HevcStreamDecoder dec;
    if (!dec.Init(1)) return;
    size_t off = 0;
    uint32_t cs = 0;
    if (file.size() < 4) return;
    std::memcpy(&cs, file.data(), 4);
    off = 4;
    if (cs > file.size() - off) cs = uint32_t(file.size() - off);
    dec.SetCodecConfig(file.data() + off, cs);
    off += cs;

    std::vector<uint8_t> out;
    auto pull = [&] {
        for (int n = 0; n < 64 && dec.HasPicture(); ++n) {
            uint32_t w = 0, h = 0;
            if (!dec.PeekPictureSize(&w, &h) || w > 8192 || h > 8192) { dec.DropPicture(); continue; }
            const uint32_t aw = HevcStreamDecoder::AlignedSize(w), ah = HevcStreamDecoder::AlignedSize(h);
            out.resize(size_t(aw) * ah * 3 / 2);
            int64_t pts;
            if (!dec.PopPictureNv12(out.data(), out.size(), aw, &pts)) dec.DropPicture();
        }
    };
    int packets = 0;
    while (off + 12 <= file.size() && packets < 200) {
        uint32_t size;
        std::memcpy(&size, file.data() + off + 8, 4);
        off += 12;
        if (size > file.size() - off) size = uint32_t(file.size() - off);
        dec.PushSample(file.data() + off, size, packets);
        off += size;
        ++packets;
        pull();
        if (packets == 20) dec.Reset();  // exercise seeking
    }
    dec.Drain();
    pull();
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s heic|hevc iterations seed...\n", argv[0]);
        return 2;
    }
    const bool heic = std::strcmp(argv[1], "heic") == 0;
    const int iterations = std::atoi(argv[2]);
    std::vector<std::vector<uint8_t>> seeds;
    for (int i = 3; i < argc; ++i) seeds.push_back(ReadFile(argv[i]));

    std::mt19937 rng(12345);
    for (const auto& s : seeds) heic ? FuzzHeic(s) : FuzzHevc(s);  // unmutated first
    for (int i = 0; i < iterations; ++i) {
        const auto input = Mutate(seeds[rng() % seeds.size()], rng);
        heic ? FuzzHeic(input) : FuzzHevc(input);
        if ((i + 1) % 2000 == 0) std::printf("%d iterations ok\n", i + 1);
    }
    std::printf("fuzzing finished: %d iterations, no crashes\n", iterations);
    return 0;
}
