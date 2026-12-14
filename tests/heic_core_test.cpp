// FreeHEIC - tests for the platform-neutral HEIC core.
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Usage: heic_core_test <file.heic> [expected_width expected_height]
// Builds on Linux and Windows; no Windows APIs used.

#include "heic_image.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

using namespace freeheic;

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static void TestBrandDetection() {
    const uint8_t heic[] = {0, 0, 0, 24, 'f', 't', 'y', 'p', 'h', 'e', 'i', 'c', 0, 0, 0, 0,
                            'm', 'i', 'f', '1', 'h', 'e', 'i', 'c'};
    const uint8_t avif[] = {0, 0, 0, 24, 'f', 't', 'y', 'p', 'a', 'v', 'i', 'f', 0, 0, 0, 0,
                            'm', 'i', 'f', '1', 'a', 'v', 'i', 'f'};
    const uint8_t mif1Heic[] = {0, 0, 0, 24, 'f', 't', 'y', 'p', 'm', 'i', 'f', '1', 0, 0, 0, 0,
                                'm', 'i', 'f', '1', 'h', 'e', 'i', 'c'};
    const uint8_t mif1Avif[] = {0, 0, 0, 24, 'f', 't', 'y', 'p', 'm', 'i', 'f', '1', 0, 0, 0, 0,
                                'm', 'i', 'f', '1', 'a', 'v', 'i', 'f'};
    CHECK(LooksLikeHeic(heic, sizeof heic));
    CHECK(!LooksLikeHeic(avif, sizeof avif));
    CHECK(LooksLikeHeic(mif1Heic, sizeof mif1Heic));
    CHECK(!LooksLikeHeic(mif1Avif, sizeof mif1Avif));
    CHECK(!LooksLikeHeic(heic, 8));
}

static void TestExifPatch() {
    // Little-endian TIFF, IFD0 at 8 with one entry: Orientation = 6.
    std::vector<uint8_t> le = {'I', 'I', 0x2A, 0, 8, 0, 0, 0, 1, 0,
                               0x12, 0x01, 3, 0, 1, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0};
    CHECK(PatchExifOrientation(le, 1));
    CHECK(le[18] == 1 && le[19] == 0);

    std::vector<uint8_t> be = {'M', 'M', 0, 0x2A, 0, 0, 0, 8, 0, 1,
                               0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, 8, 0, 0, 0, 0, 0, 0};
    CHECK(PatchExifOrientation(be, 1));
    CHECK(be[18] == 0 && be[19] == 1);

    std::vector<uint8_t> junk = {1, 2, 3};
    CHECK(!PatchExifOrientation(junk, 1));
}

int main(int argc, char** argv) {
    TestBrandDetection();
    TestExifPatch();

    if (argc >= 2) {
        std::ifstream f(argv[1], std::ios::binary);
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(!data.empty());

        HeicFile file;
        std::string err;
        bool opened = file.Open(data.data(), data.size(), &err);
        if (!opened) std::fprintf(stderr, "open error: %s\n", err.c_str());
        CHECK(opened);

        if (opened) {
            // Remaining checks need a decodable image; bail out cleanly if not.
            uint32_t dw = 0, dh = 0;
            CHECK(file.GetDisplaySize(&dw, &dh));

            BgraImage img;
            bool decoded = file.DecodePrimary(&img, &err);
            if (!decoded) std::fprintf(stderr, "decode error: %s\n", err.c_str());
            CHECK(decoded);
            if (!decoded) return 1;
            CHECK(img.pixels.size() == size_t(img.width) * img.height * 4);
            CHECK(img.width == dw && img.height == dh);
            if (argc >= 4) {
                CHECK(img.width == uint32_t(std::atoi(argv[2])));
                CHECK(img.height == uint32_t(std::atoi(argv[3])));
            }
            // Print the centre pixel so the caller can compare colours (B G R A).
            const uint8_t* p = &img.pixels[(size_t(img.height / 2) * img.width + img.width / 2) * 4];
            std::printf("decoded %ux%u alpha=%d centre BGRA=%u,%u,%u,%u\n", img.width, img.height,
                        int(img.hasAlpha), p[0], p[1], p[2], p[3]);

            BgraImage thumb;
            CHECK(file.DecodeForThumbnail(64, &thumb, &err));
            std::printf("thumbnail source %ux%u\n", thumb.width, thumb.height);

            std::vector<uint8_t> exif = file.GetExifForReencoding();
            std::printf("exif bytes=%zu icc bytes=%zu\n", exif.size(), file.GetIccProfile().size());
        }
    }

    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("all checks passed\n");
    return 0;
}
