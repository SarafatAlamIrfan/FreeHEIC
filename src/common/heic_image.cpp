// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "heic_image.h"

#include <libheif/heif.h>

#include <cstring>
#include <mutex>
#include <new>

namespace freeheic {

namespace {

void EnsureLibheifInitialized() {
    static std::once_flag once;
    // Reference-counted; we intentionally never call heif_deinit() because
    // DLLs can be unloaded at awkward times and the leak is a few bytes.
    std::call_once(once, [] { heif_init(nullptr); });
}

bool Fail(std::string* error, const char* what, const heif_error& err) {
    if (error) {
        *error = what;
        if (err.message && *err.message) {
            *error += ": ";
            *error += err.message;
        }
    }
    return false;
}

bool Fail(std::string* error, const char* what) {
    if (error) *error = what;
    return false;
}

// Converts a decoded libheif RGBA image into our BGRA buffer.
bool CopyToBgra(heif_image* img, bool hasAlpha, BgraImage* out, std::string* error) {
    int stride = 0;
    const uint8_t* src = heif_image_get_plane_readonly(img, heif_channel_interleaved, &stride);
    const int w = heif_image_get_width(img, heif_channel_interleaved);
    const int h = heif_image_get_height(img, heif_channel_interleaved);
    if (!src || w <= 0 || h <= 0) return Fail(error, "Decoded image has no pixel data");

    out->width = static_cast<uint32_t>(w);
    out->height = static_cast<uint32_t>(h);
    out->hasAlpha = hasAlpha;
    out->pixels.resize(static_cast<size_t>(w) * h * 4);

    for (int y = 0; y < h; ++y) {
        const uint8_t* s = src + static_cast<size_t>(y) * stride;
        uint8_t* d = out->pixels.data() + static_cast<size_t>(y) * w * 4;
        for (int x = 0; x < w; ++x) {
            d[0] = s[2];
            d[1] = s[1];
            d[2] = s[0];
            d[3] = s[3];
            s += 4;
            d += 4;
        }
    }
    return true;
}

// Largest image we decode: 256 megapixels (1 GB as BGRA). Real photos,
// including 200 MP phone shots and big panoramas, stay below this.
constexpr uint64_t kMaxPixels = 256ull * 1000 * 1000;

bool DecodeHandleUnguarded(heif_image_handle* handle, BgraImage* out, std::string* error) {
    const uint64_t pixels = uint64_t(heif_image_handle_get_width(handle)) * uint64_t(heif_image_handle_get_height(handle));
    if (pixels == 0) return Fail(error, "Image has no size");
    if (pixels > kMaxPixels) return Fail(error, "Image is too large (over 256 megapixels)");
    if (sizeof(void*) < 8 && pixels > 64ull * 1000 * 1000)
        return Fail(error, "Image is too large for a 32-bit program (over 64 megapixels)");

    const bool hasAlpha = heif_image_handle_has_alpha_channel(handle) != 0;

    heif_decoding_options* options = heif_decoding_options_alloc();
    if (options) {
        options->ignore_transformations = 0;  // apply irot / imir / clap
        options->convert_hdr_to_8bit = 1;
    }

    heif_image* img = nullptr;
    heif_error err = heif_decode_image(handle, &img, heif_colorspace_RGB,
                                       heif_chroma_interleaved_RGBA, options);
    if (options) heif_decoding_options_free(options);
    if (err.code != heif_error_Ok || !img) return Fail(error, "Could not decode image", err);

    bool ok = false;
    try {
        ok = CopyToBgra(img, hasAlpha, out, error);
    } catch (const std::bad_alloc&) {
        out->pixels.clear();
        Fail(error, "Out of memory");
    }
    heif_image_release(img);
    return ok;
}

// Never lets an exception escape: callers sit behind COM boundaries.
bool DecodeHandle(heif_image_handle* handle, BgraImage* out, std::string* error) {
    try {
        return DecodeHandleUnguarded(handle, out, error);
    } catch (...) {
        return Fail(error, "Unexpected error while decoding");
    }
}

uint16_t Read16(const uint8_t* p, bool le) {
    return le ? static_cast<uint16_t>(p[0] | (p[1] << 8)) : static_cast<uint16_t>((p[0] << 8) | p[1]);
}

uint32_t Read32(const uint8_t* p, bool le) {
    return le ? (uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24))
              : ((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]));
}

void Write16(uint8_t* p, uint16_t v, bool le) {
    if (le) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
    else    { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v); }
}

}  // namespace

bool LooksLikeHeic(const uint8_t* data, size_t size) {
    if (!data || size < 12) return false;
    if (std::memcmp(data + 4, "ftyp", 4) != 0) return false;

    // Brands that promise HEVC-coded content. Generic HEIF brands (mif1, msf1,
    // mif2...) are also used by AVIF, so they alone are not enough: we only
    // claim a file when the major or a compatible brand says HEVC. That keeps
    // .avif files going to the AV1 decoder.
    static const char* kHevcBrands[] = {"heic", "heix", "heim", "heis", "hevc", "hevx", "hevm", "hevs"};
    auto isHevcBrand = [](const uint8_t* b) {
        for (const char* brand : kHevcBrands)
            if (std::memcmp(b, brand, 4) == 0) return true;
        return false;
    };

    if (isHevcBrand(data + 8)) return true;

    // Compatible brands follow the major brand and minor version (offset 16).
    const uint32_t boxSize = Read32(data, false);
    // Scan as much of the ftyp box as we were given.
    const size_t end = boxSize >= 16 ? (boxSize < size ? boxSize : size) : 0;
    for (size_t off = 16; off + 4 <= end; off += 4) {
        if (isHevcBrand(data + off)) return true;
    }
    return false;
}

bool PatchExifOrientation(std::vector<uint8_t>& tiff, uint16_t value) {
    if (tiff.size() < 8) return false;
    bool le;
    if (tiff[0] == 'I' && tiff[1] == 'I') le = true;
    else if (tiff[0] == 'M' && tiff[1] == 'M') le = false;
    else return false;

    const uint32_t ifd0 = Read32(&tiff[4], le);
    if (ifd0 + 2 > tiff.size()) return false;
    const uint16_t count = Read16(&tiff[ifd0], le);
    for (uint32_t i = 0; i < count; ++i) {
        const size_t entry = ifd0 + 2 + size_t(i) * 12;
        if (entry + 12 > tiff.size()) return false;
        if (Read16(&tiff[entry], le) == 0x0112) {
            // Type SHORT, count 1: value lives in the first 2 bytes of the value field.
            Write16(&tiff[entry + 8], value, le);
            return true;
        }
    }
    return false;
}

struct HeicFile::Impl {
    heif_context* ctx = nullptr;
    heif_image_handle* primary = nullptr;

    void Reset() {
        if (primary) heif_image_handle_release(primary);
        if (ctx) heif_context_free(ctx);
        primary = nullptr;
        ctx = nullptr;
    }
};

HeicFile::HeicFile() : impl_(new Impl) { EnsureLibheifInitialized(); }

HeicFile::~HeicFile() {
    impl_->Reset();
    delete impl_;
}

bool HeicFile::Open(const uint8_t* data, size_t size, std::string* error) {
    try {
        return OpenUnguarded(data, size, error);
    } catch (...) {
        impl_->Reset();
        return Fail(error, "Unexpected error while reading the file");
    }
}

bool HeicFile::OpenUnguarded(const uint8_t* data, size_t size, std::string* error) {
    impl_->Reset();
    if (!LooksLikeHeic(data, size)) return Fail(error, "Not an HEIC file");

    impl_->ctx = heif_context_alloc();
    if (!impl_->ctx) return Fail(error, "Out of memory");

    // Note: err.message points into memory owned by the context, so the
    // message must be copied (Fail) before the context is freed (Reset).
    heif_error err = heif_context_read_from_memory(impl_->ctx, data, size, nullptr);
    if (err.code != heif_error_Ok) {
        Fail(error, "Could not read HEIC container", err);
        impl_->Reset();
        return false;
    }
    err = heif_context_get_primary_image_handle(impl_->ctx, &impl_->primary);
    if (err.code != heif_error_Ok) {
        Fail(error, "HEIC file has no primary image", err);
        impl_->Reset();
        return false;
    }
    return true;
}

bool HeicFile::GetDisplaySize(uint32_t* width, uint32_t* height) {
    if (!impl_->primary) return false;
    const int w = heif_image_handle_get_width(impl_->primary);
    const int h = heif_image_handle_get_height(impl_->primary);
    if (w <= 0 || h <= 0) return false;
    *width = uint32_t(w);
    *height = uint32_t(h);
    return true;
}

bool HeicFile::DecodePrimary(BgraImage* out, std::string* error) {
    if (!impl_->primary) return Fail(error, "No file open");
    return DecodeHandle(impl_->primary, out, error);
}

bool HeicFile::DecodeForThumbnail(uint32_t minSide, BgraImage* out, std::string* error) {
    if (!impl_->primary) return Fail(error, "No file open");
    try {
        return DecodeForThumbnailUnguarded(minSide, out, error);
    } catch (...) {
        return Fail(error, "Unexpected error while decoding");
    }
}

bool HeicFile::DecodeForThumbnailUnguarded(uint32_t minSide, BgraImage* out, std::string* error) {

    const int count = heif_image_handle_get_number_of_thumbnails(impl_->primary);
    if (count > 0) {
        std::vector<heif_item_id> ids(count);
        heif_image_handle_get_list_of_thumbnail_IDs(impl_->primary, ids.data(), count);
        for (heif_item_id id : ids) {
            heif_image_handle* thumb = nullptr;
            if (heif_image_handle_get_thumbnail(impl_->primary, id, &thumb).code != heif_error_Ok) continue;
            const int w = heif_image_handle_get_width(thumb);
            const int h = heif_image_handle_get_height(thumb);
            const uint32_t longest = uint32_t(w > h ? w : h);
            bool ok = false;
            if (longest >= minSide) ok = DecodeHandle(thumb, out, nullptr);
            heif_image_handle_release(thumb);
            if (ok) return true;
        }
    }
    return DecodeHandle(impl_->primary, out, error);
}

std::vector<uint8_t> HeicFile::GetExifForReencoding() {
    try {
        return GetExifUnguarded();
    } catch (...) {
        return std::vector<uint8_t>();
    }
}

std::vector<uint8_t> HeicFile::GetExifUnguarded() {
    std::vector<uint8_t> result;
    if (!impl_->primary) return result;

    heif_item_id id;
    if (heif_image_handle_get_list_of_metadata_block_IDs(impl_->primary, "Exif", &id, 1) != 1) return result;
    const size_t size = heif_image_handle_get_metadata_size(impl_->primary, id);
    if (size < 4 + 8 || size > 16 * 1024 * 1024) return result;

    std::vector<uint8_t> raw(size);
    if (heif_image_handle_get_metadata(impl_->primary, id, raw.data()).code != heif_error_Ok) return result;

    // HEIF Exif items start with a 4-byte big-endian offset to the TIFF header.
    size_t offset = 4 + Read32(raw.data(), false);
    if (offset + 8 > size) {
        // Some writers get the offset wrong; search for a TIFF header instead.
        offset = 0;
        for (size_t i = 4; i + 4 <= size; ++i) {
            if ((raw[i] == 'I' && raw[i + 1] == 'I' && raw[i + 2] == 0x2A && raw[i + 3] == 0) ||
                (raw[i] == 'M' && raw[i + 1] == 'M' && raw[i + 2] == 0 && raw[i + 3] == 0x2A)) {
                offset = i;
                break;
            }
        }
        if (offset == 0) return result;
    }

    result.assign(raw.begin() + offset, raw.end());
    PatchExifOrientation(result, 1);
    return result;
}

std::vector<uint8_t> HeicFile::GetIccProfile() {
    std::vector<uint8_t> result;
    if (!impl_->primary) return result;
    try {
    const heif_color_profile_type type = heif_image_handle_get_color_profile_type(impl_->primary);
    if (type != heif_color_profile_type_prof && type != heif_color_profile_type_rICC) return result;
    const size_t size = heif_image_handle_get_raw_color_profile_size(impl_->primary);
    if (size == 0) return result;
    result.resize(size);
    if (heif_image_handle_get_raw_color_profile(impl_->primary, result.data()).code != heif_error_Ok) result.clear();
    } catch (...) {
        result.clear();
    }
    return result;
}

}  // namespace freeheic
