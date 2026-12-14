// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "image_scale.h"

#include <algorithm>

namespace freeheic {

BgraImage ScaleToFit(const BgraImage& src, uint32_t maxSide) {
    if (src.empty() || maxSide == 0) return BgraImage();
    const uint32_t longest = std::max(src.width, src.height);
    if (longest <= maxSide) return src;

    BgraImage dst;
    dst.hasAlpha = src.hasAlpha;
    if (src.width >= src.height) {
        dst.width = maxSide;
        dst.height = std::max<uint32_t>(1, uint32_t((uint64_t(src.height) * maxSide + longest / 2) / longest));
    } else {
        dst.height = maxSide;
        dst.width = std::max<uint32_t>(1, uint32_t((uint64_t(src.width) * maxSide + longest / 2) / longest));
    }
    dst.pixels.resize(size_t(dst.width) * dst.height * 4);

    // Precompute source column ranges for each destination column.
    std::vector<uint32_t> x0(dst.width), x1(dst.width);
    for (uint32_t x = 0; x < dst.width; ++x) {
        x0[x] = uint32_t(uint64_t(x) * src.width / dst.width);
        x1[x] = std::max(x0[x] + 1, uint32_t(uint64_t(x + 1) * src.width / dst.width));
    }

    std::vector<uint32_t> acc(size_t(dst.width) * 4);
    for (uint32_t y = 0; y < dst.height; ++y) {
        const uint32_t y0 = uint32_t(uint64_t(y) * src.height / dst.height);
        const uint32_t y1 = std::max(y0 + 1, uint32_t(uint64_t(y + 1) * src.height / dst.height));
        std::fill(acc.begin(), acc.end(), 0u);

        for (uint32_t sy = y0; sy < y1; ++sy) {
            const uint8_t* row = src.pixels.data() + size_t(sy) * src.width * 4;
            for (uint32_t x = 0; x < dst.width; ++x) {
                uint32_t* a = &acc[size_t(x) * 4];
                for (uint32_t sx = x0[x]; sx < x1[x]; ++sx) {
                    const uint8_t* p = row + size_t(sx) * 4;
                    a[0] += p[0];
                    a[1] += p[1];
                    a[2] += p[2];
                    a[3] += p[3];
                }
            }
        }

        uint8_t* out = dst.pixels.data() + size_t(y) * dst.width * 4;
        for (uint32_t x = 0; x < dst.width; ++x) {
            const uint32_t n = (x1[x] - x0[x]) * (y1 - y0);
            const uint32_t* a = &acc[size_t(x) * 4];
            for (int c = 0; c < 4; ++c) out[size_t(x) * 4 + c] = uint8_t((a[c] + n / 2) / n);
        }
    }
    return dst;
}

}  // namespace freeheic
