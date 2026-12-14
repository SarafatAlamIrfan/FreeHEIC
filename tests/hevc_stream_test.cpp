// FreeHEIC - tests for the platform-neutral HEVC stream decoder.
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Usage: hevc_stream_test <packets.bin> <out.nv12> [--annexb] [--expect-hash HEX]
//
// packets.bin layout (little-endian), produced by tests/make_packets.py:
//   u32 configSize, config bytes (hvcC record or Annex-B, may be empty)
//   repeated: i64 pts, u32 size, payload
// Every decoded frame is written to out.nv12 as tightly packed NV12, in output
// order, so it can be compared byte-for-byte with a reference decoder.

#include "hevc_stream.h"

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

using namespace freeheic;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s packets.bin out.nv12\n", argv[0]);
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t off = 0;
    auto read32 = [&](uint32_t* v) { if (off + 4 > file.size()) return false; std::memcpy(v, &file[off], 4); off += 4; return true; };
    auto read64 = [&](int64_t* v) { if (off + 8 > file.size()) return false; std::memcpy(v, &file[off], 8); off += 8; return true; };

    HevcStreamDecoder dec;
    if (!dec.Init(0)) { std::fprintf(stderr, "init failed\n"); return 1; }

    uint32_t configSize = 0;
    if (!read32(&configSize) || off + configSize > file.size()) { std::fprintf(stderr, "bad file\n"); return 1; }
    dec.SetCodecConfig(file.data() + off, configSize);
    off += configSize;
    std::printf("config %u bytes, nal length size %d\n", configSize, dec.NalLengthSize());

    FILE* out = std::fopen(argv[2], "wb");
    if (!out) return 1;

    int frames = 0, packets = 0;
    int64_t lastPts = INT64_MIN;
    bool ptsMonotonic = true;
    std::vector<uint8_t> buf;
    uint64_t hash = 1469598103934665603ull;  // FNV-1a over all output bytes

    auto drainPictures = [&]() {
        while (dec.HasPicture()) {
            uint32_t w = 0, h = 0;
            dec.PeekPictureSize(&w, &h);
            const uint32_t aw = HevcStreamDecoder::AlignedSize(w), ah = HevcStreamDecoder::AlignedSize(h);
            buf.assign(size_t(aw) * ah * 3 / 2, 0);
            int64_t pts = 0;
            if (!dec.PopPictureNv12(buf.data(), buf.size(), aw, &pts)) { std::fprintf(stderr, "pop failed\n"); break; }
            if (pts <= lastPts) ptsMonotonic = false;
            lastPts = pts;
            if (frames == 0) std::printf("first picture %ux%u (buffer %ux%u)\n", w, h, aw, ah);
            std::fwrite(buf.data(), 1, buf.size(), out);
            for (uint8_t b : buf) hash = (hash ^ b) * 1099511628211ull;
            ++frames;
        }
    };

    while (off < file.size()) {
        int64_t pts; uint32_t size;
        if (!read64(&pts) || !read32(&size) || off + size > file.size()) break;
        dec.PushSample(file.data() + off, size, pts);
        off += size;
        ++packets;
        drainPictures();
    }
    dec.Drain();
    drainPictures();
    std::fclose(out);

    // Output must be in presentation order. (Raw .hevc input has no timestamps;
    // make_packets.py then numbers packets in decode order, so this only holds
    // for container input. Pass --annexb to skip the check.)
    bool checkOrder = true;
    const char* expectHash = nullptr;
    for (int i = 3; i < argc; ++i) {
        if (std::strcmp(argv[i], "--annexb") == 0) checkOrder = false;
        else if (std::strcmp(argv[i], "--expect-hash") == 0 && i + 1 < argc) expectHash = argv[++i];
    }
    char hashText[32];
    std::snprintf(hashText, sizeof hashText, "%016llx", static_cast<unsigned long long>(hash));
    std::printf("packets=%d frames=%d pts_in_presentation_order=%d output_hash=%s\n", packets, frames,
                int(ptsMonotonic), hashText);
    bool ok = frames == packets && (ptsMonotonic || !checkOrder);
    if (expectHash && std::strcmp(expectHash, hashText) != 0) {
        std::fprintf(stderr, "output hash %s != expected %s\n", hashText, expectHash);
        ok = false;
    }
    return ok ? 0 : 1;
}
