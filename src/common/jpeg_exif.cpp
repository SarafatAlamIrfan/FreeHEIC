// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "jpeg_exif.h"

namespace freeheic {

bool InsertExifIntoJpeg(std::vector<uint8_t>& jpeg, const std::vector<uint8_t>& tiff) {
    if (jpeg.size() < 4 || jpeg[0] != 0xFF || jpeg[1] != 0xD8) return false;
    if (tiff.size() < 8) return false;

    static const uint8_t kExifHeader[] = {'E', 'x', 'i', 'f', 0, 0};
    const size_t segmentLength = 2 + sizeof(kExifHeader) + tiff.size();  // includes the length field
    if (segmentLength > 0xFFFF) return false;

    // Skip a JFIF APP0 segment so it stays directly after SOI.
    size_t insertAt = 2;
    if (jpeg.size() >= 6 && jpeg[2] == 0xFF && jpeg[3] == 0xE0) {
        const size_t len = (size_t(jpeg[4]) << 8) | jpeg[5];
        if (4 + len <= jpeg.size()) insertAt = 4 + len;
    }

    std::vector<uint8_t> segment;
    segment.reserve(2 + segmentLength);
    segment.push_back(0xFF);
    segment.push_back(0xE1);
    segment.push_back(uint8_t(segmentLength >> 8));
    segment.push_back(uint8_t(segmentLength & 0xFF));
    segment.insert(segment.end(), kExifHeader, kExifHeader + sizeof(kExifHeader));
    segment.insert(segment.end(), tiff.begin(), tiff.end());

    jpeg.insert(jpeg.begin() + insertAt, segment.begin(), segment.end());
    return true;
}

}  // namespace freeheic
