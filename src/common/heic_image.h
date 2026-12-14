// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Platform-neutral HEIC decoding on top of libheif. Used by the WIC codec,
// the thumbnail provider and the heic2jpg converter.
//
// No function here throws: they sit behind COM boundaries, where an escaping
// exception would crash the host process (Explorer, Paint...). Failures,
// including running out of memory, are reported as `false`.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace freeheic {

// A decoded image in 8-bit BGRA, top-down, tightly packed (stride = width * 4).
// Alpha is straight (not premultiplied); images without alpha get 255.
struct BgraImage {
    uint32_t width = 0;
    uint32_t height = 0;
    bool hasAlpha = false;
    std::vector<uint8_t> pixels;

    uint32_t stride() const { return width * 4; }
    bool empty() const { return width == 0 || height == 0; }
};

// Quick check of the first bytes of a file: does it look like an HEVC-coded HEIF?
// Needs at least 12 bytes.
bool LooksLikeHeic(const uint8_t* data, size_t size);

class HeicFile {
public:
    HeicFile();
    ~HeicFile();
    HeicFile(const HeicFile&) = delete;
    HeicFile& operator=(const HeicFile&) = delete;

    // Parses the container. The data is copied; the caller may free it afterwards.
    bool Open(const uint8_t* data, size_t size, std::string* error = nullptr);

    // Size of the primary image as displayed (after rotation/mirroring).
    bool GetDisplaySize(uint32_t* width, uint32_t* height);

    // Decodes the primary image, with rotation, mirroring and cropping applied.
    bool DecodePrimary(BgraImage* out, std::string* error = nullptr);

    // Decodes something suitable for a thumbnail whose longest side is at least
    // `minSide` pixels: the embedded thumbnail if it is big enough, otherwise
    // the primary image. The result is NOT scaled down; the caller does that.
    bool DecodeForThumbnail(uint32_t minSide, BgraImage* out, std::string* error = nullptr);

    // Raw TIFF data of the EXIF block (starting with "II*\0" or "MM\0*"), with the
    // orientation tag reset to 1 because decoded pixels are already rotated.
    // Returns an empty vector if the file has no EXIF.
    std::vector<uint8_t> GetExifForReencoding();

    // ICC profile of the primary image, if any.
    std::vector<uint8_t> GetIccProfile();

private:
    bool OpenUnguarded(const uint8_t* data, size_t size, std::string* error);
    bool DecodeForThumbnailUnguarded(uint32_t minSide, BgraImage* out, std::string* error);
    std::vector<uint8_t> GetExifUnguarded();

    struct Impl;
    Impl* impl_;
};

// Sets the EXIF orientation tag (0x0112) in IFD0 of a TIFF block to `value`.
// Returns true if the tag was found and patched. Exposed for tests.
bool PatchExifOrientation(std::vector<uint8_t>& tiff, uint16_t value);

}  // namespace freeheic
