// FreeHEIC - copies the EXIF of an HEIC file into a JPEG, the way heic2jpg does.
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Usage: jpeg_exif_test <in.heic> <in.jpg> <out.jpg>
// Then check out.jpg with any EXIF reader: orientation must be 1, other tags kept.

#include "heic_image.h"
#include "jpeg_exif.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

static std::vector<uint8_t> ReadFile(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    std::vector<uint8_t> heic = ReadFile(argv[1]);
    std::vector<uint8_t> jpeg = ReadFile(argv[2]);

    freeheic::HeicFile file;
    if (!file.Open(heic.data(), heic.size())) return 1;
    std::vector<uint8_t> exif = file.GetExifForReencoding();
    if (exif.empty()) { std::fprintf(stderr, "no exif\n"); return 1; }
    if (!freeheic::InsertExifIntoJpeg(jpeg, exif)) { std::fprintf(stderr, "insert failed\n"); return 1; }

    // Check the result: APP1 "Exif" segment present, orientation reset to 1.
    const size_t app1 = (jpeg[2] == 0xFF && jpeg[3] == 0xE0) ? 4 + ((size_t(jpeg[4]) << 8) | jpeg[5]) : 2;
    if (jpeg[app1] != 0xFF || jpeg[app1 + 1] != 0xE1 || std::string(reinterpret_cast<char*>(&jpeg[app1 + 4]), 4) != "Exif") {
        std::fprintf(stderr, "APP1 segment missing\n");
        return 1;
    }
    std::vector<uint8_t> tiff(jpeg.begin() + app1 + 10, jpeg.end());
    std::vector<uint8_t> probe = tiff;
    if (!freeheic::PatchExifOrientation(probe, 1) || probe != tiff) {
        std::fprintf(stderr, "orientation is not 1\n");
        return 1;
    }

    std::ofstream out(argv[3], std::ios::binary);
    out.write(reinterpret_cast<const char*>(jpeg.data()), std::streamsize(jpeg.size()));
    std::printf("wrote %zu bytes with %zu bytes of EXIF\n", jpeg.size(), exif.size());
    return 0;
}
