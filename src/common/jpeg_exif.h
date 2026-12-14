// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

#include <cstdint>
#include <vector>

namespace freeheic {

// Inserts an EXIF APP1 segment holding `tiff` (raw TIFF data starting with
// "II" or "MM") into a JPEG file, after SOI and any JFIF APP0 segment.
// Returns false (leaving `jpeg` untouched) if the input is not a JPEG or the
// EXIF block is too large for a single APP1 segment.
bool InsertExifIntoJpeg(std::vector<uint8_t>& jpeg, const std::vector<uint8_t>& tiff);

}  // namespace freeheic
