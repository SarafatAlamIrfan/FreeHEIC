// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "hevc_stream.h"

#include <libde265/de265.h>

#include <algorithm>
#include <cstring>
#include <thread>

namespace freeheic {

namespace {

de265_decoder_context* Ctx(void* p) { return static_cast<de265_decoder_context*>(p); }

bool StartsWithStartCode(const uint8_t* d, size_t n) {
    return (n >= 3 && d[0] == 0 && d[1] == 0 && d[2] == 1) ||
           (n >= 4 && d[0] == 0 && d[1] == 0 && d[2] == 0 && d[3] == 1);
}

// Reads one plane sample as 8 bits regardless of the source bit depth.
inline uint8_t Sample8(const uint8_t* row, int x, int bits) {
    if (bits <= 8) return row[x];
    uint16_t v;
    std::memcpy(&v, row + size_t(x) * 2, 2);
    const int shifted = (v + (1 << (bits - 9))) >> (bits - 8);  // rounded
    return uint8_t(shifted > 255 ? 255 : shifted);
}

// True if `data` is exactly a sequence of NAL units each preceded by a
// big-endian length of `lengthSize` bytes.
bool IsLengthPrefixed(const uint8_t* d, size_t n, int lengthSize) {
    size_t off = 0;
    int nals = 0;
    while (off < n) {
        if (off + size_t(lengthSize) > n) return false;
        size_t len = 0;
        for (int i = 0; i < lengthSize; ++i) len = (len << 8) | d[off + i];
        off += size_t(lengthSize);
        if (len < 2 || off + len > n) return false;
        off += len;
        ++nals;
    }
    return nals > 0;
}

}  // namespace

HevcStreamDecoder::HevcStreamDecoder() = default;

HevcStreamDecoder::~HevcStreamDecoder() {
    if (ctx_) de265_free_decoder(Ctx(ctx_));
}

bool HevcStreamDecoder::InitImpl(int threads) {
    if (ctx_) return true;
    ctx_ = de265_new_decoder();
    if (!ctx_) return false;
    if (threads <= 0) {
        const unsigned hw = std::thread::hardware_concurrency();
        threads = int(std::min(8u, std::max(1u, hw)));
    }
    if (threads > 1) de265_start_worker_threads(Ctx(ctx_), threads);
    return true;
}

void HevcStreamDecoder::SetCodecConfigImpl(const uint8_t* data, size_t size) {
    configAnnexB_.clear();
    configNals_.clear();
    nalLengthSize_ = 0;
    if (!data || size == 0) return;

    if (StartsWithStartCode(data, size)) {
        configAnnexB_.assign(data, data + size);
    } else if (size >= 23 && data[0] == 1) {
        // HEVCDecoderConfigurationRecord (ISO/IEC 14496-15, 8.3.3.1).
        nalLengthSize_ = (data[21] & 3) + 1;
        const int numArrays = data[22];
        size_t off = 23;
        for (int a = 0; a < numArrays && off + 3 <= size; ++a) {
            const int numNalus = (data[off + 1] << 8) | data[off + 2];
            off += 3;
            for (int n = 0; n < numNalus && off + 2 <= size; ++n) {
                const size_t len = (size_t(data[off]) << 8) | data[off + 1];
                off += 2;
                if (off + len > size) break;
                configNals_.emplace_back(data + off, data + off + len);
                off += len;
            }
        }
    }
    configPending_ = !configAnnexB_.empty() || !configNals_.empty();
}

void HevcStreamDecoder::PushConfigIfNeeded(int64_t pts) {
    if (!configPending_ || !ctx_) return;
    configPending_ = false;
    if (!configAnnexB_.empty()) {
        de265_push_data(Ctx(ctx_), configAnnexB_.data(), int(configAnnexB_.size()), pts, nullptr);
        de265_push_end_of_NAL(Ctx(ctx_));
    }
    for (const auto& nal : configNals_) {
        if (nal.size() >= 2) de265_push_NAL(Ctx(ctx_), nal.data(), int(nal.size()), pts, nullptr);
    }
}

void HevcStreamDecoder::PushLengthPrefixed(const uint8_t* data, size_t size, int lengthSize, int64_t pts) {
    size_t off = 0;
    while (off + size_t(lengthSize) <= size) {
        size_t len = 0;
        for (int i = 0; i < lengthSize; ++i) len = (len << 8) | data[off + i];
        off += size_t(lengthSize);
        if (len == 0) continue;
        if (off + len > size) break;  // truncated sample; drop the remainder
        if (len >= 2) de265_push_NAL(Ctx(ctx_), data + off, int(len), pts, nullptr);
        off += len;
    }
}

bool HevcStreamDecoder::PushSampleImpl(const uint8_t* data, size_t size, int64_t pts) {
    if (!ctx_ || !data || size == 0 || size > 0x7FFFFFFF) return false;
    if (draining_) {
        // New data after a drain starts a new segment.
        Reset();
    }
    PushConfigIfNeeded(pts);

    // With an hvcC record the samples are length-prefixed for sure. Otherwise
    // decide by content: note a 4-byte length such as 0x00000171 also begins
    // with the bytes 00 00 01, so a start-code check alone is not enough.
    const bool annexB = nalLengthSize_ == 0 && StartsWithStartCode(data, size) && !IsLengthPrefixed(data, size, 4);
    if (annexB) {
        if (de265_push_data(Ctx(ctx_), data, int(size), pts, nullptr) != DE265_OK) return false;
        // The sample ends on a NAL boundary. (Don't use de265_push_end_of_frame:
        // it forces the picture out immediately and breaks B-frame reordering.)
        de265_push_end_of_NAL(Ctx(ctx_));
    } else {
        PushLengthPrefixed(data, size, nalLengthSize_ ? nalLengthSize_ : 4, pts);
    }
    return true;
}

void HevcStreamDecoder::DrainImpl() {
    if (!ctx_ || draining_) return;
    draining_ = true;
    de265_flush_data(Ctx(ctx_));
}

void HevcStreamDecoder::ResetImpl() {
    if (!ctx_) return;
    de265_reset(Ctx(ctx_));
    draining_ = false;
    configPending_ = !configAnnexB_.empty() || !configNals_.empty();
}

bool HevcStreamDecoder::HasPictureImpl() {
    if (!ctx_) return false;
    // Bounded loop: every iteration either consumes input or produces output.
    for (int guard = 0; guard < 100000; ++guard) {
        if (de265_peek_next_picture(Ctx(ctx_))) return true;
        int more = 0;
        const de265_error err = de265_decode(Ctx(ctx_), &more);
        if (err == DE265_ERROR_WAITING_FOR_INPUT_DATA) return de265_peek_next_picture(Ctx(ctx_)) != nullptr;
        if (!more) return de265_peek_next_picture(Ctx(ctx_)) != nullptr;
        // Other errors with more != 0 (e.g. damaged slices) are skipped over.
    }
    return de265_peek_next_picture(Ctx(ctx_)) != nullptr;
}

bool HevcStreamDecoder::PeekPictureSizeImpl(uint32_t* visibleWidth, uint32_t* visibleHeight) {
    const de265_image* img = ctx_ ? de265_peek_next_picture(Ctx(ctx_)) : nullptr;
    if (!img) return false;
    const int w = de265_get_image_width(img, 0);
    const int h = de265_get_image_height(img, 0);
    if (w <= 0 || h <= 0) return false;
    *visibleWidth = uint32_t(w);
    *visibleHeight = uint32_t(h);
    return true;
}

void HevcStreamDecoder::DropPictureImpl() {
    if (ctx_ && de265_peek_next_picture(Ctx(ctx_))) de265_release_next_picture(Ctx(ctx_));
}

bool HevcStreamDecoder::PopPictureNv12Impl(uint8_t* dst, size_t dstSize, uint32_t stride, int64_t* pts) {
    const de265_image* img = ctx_ ? de265_peek_next_picture(Ctx(ctx_)) : nullptr;
    if (!img || !dst) return false;

    const int w = de265_get_image_width(img, 0);
    const int h = de265_get_image_height(img, 0);
    const uint32_t aw = AlignedSize(uint32_t(w));
    const uint32_t ah = AlignedSize(uint32_t(h));
    if (stride < aw || dstSize < size_t(stride) * ah * 3 / 2) return false;

    // ---- Luma ----
    int ys = 0;
    const uint8_t* yPlane = de265_get_image_plane(img, 0, &ys);
    const int yBits = de265_get_bits_per_pixel(img, 0);
    for (uint32_t y = 0; y < ah; ++y) {
        const uint8_t* srow = yPlane + size_t(std::min<int>(int(y), h - 1)) * ys;
        uint8_t* drow = dst + size_t(y) * stride;
        if (yBits <= 8) {
            std::memcpy(drow, srow, size_t(w));
        } else {
            for (int x = 0; x < w; ++x) drow[x] = Sample8(srow, x, yBits);
        }
        if (aw > uint32_t(w)) drow[w] = drow[w - 1];  // pad odd width
    }

    // ---- Chroma, interleaved U/V at half resolution ----
    uint8_t* uv = dst + size_t(stride) * ah;
    const uint32_t cw = aw / 2, ch = ah / 2;
    const de265_chroma format = de265_get_chroma_format(img);
    if (format == de265_chroma_mono) {
        for (uint32_t y = 0; y < ch; ++y) std::memset(uv + size_t(y) * stride, 128, size_t(cw) * 2);
    } else {
        int us = 0, vs = 0;
        const uint8_t* uPlane = de265_get_image_plane(img, 1, &us);
        const uint8_t* vPlane = de265_get_image_plane(img, 2, &vs);
        const int cBits = de265_get_bits_per_pixel(img, 1);
        const int srcCw = de265_get_image_width(img, 1);
        const int srcCh = de265_get_image_height(img, 1);
        // Step through the source chroma planes to reach 4:2:0.
        const int stepX = (format == de265_chroma_444) ? 2 : 1;
        const int stepY = (format == de265_chroma_420) ? 1 : 2;
        for (uint32_t y = 0; y < ch; ++y) {
            const int sy = std::min<int>(int(y) * stepY, srcCh - 1);
            const uint8_t* urow = uPlane + size_t(sy) * us;
            const uint8_t* vrow = vPlane + size_t(sy) * vs;
            uint8_t* drow = uv + size_t(y) * stride;
            for (uint32_t x = 0; x < cw; ++x) {
                const int sx = std::min<int>(int(x) * stepX, srcCw - 1);
                drow[x * 2] = Sample8(urow, sx, cBits);
                drow[x * 2 + 1] = Sample8(vrow, sx, cBits);
            }
        }
    }

    if (pts) *pts = de265_get_image_PTS(img);
    de265_release_next_picture(Ctx(ctx_));
    return true;
}

// ---- Public entry points: no exception ever escapes (see header). ----

bool HevcStreamDecoder::Init(int threads) {
    try {
        return InitImpl(threads);
    } catch (...) {
        return false;
    }
}

void HevcStreamDecoder::SetCodecConfig(const uint8_t* data, size_t size) {
    try {
        SetCodecConfigImpl(data, size);
    } catch (...) {
        // Nothing to report; the decoder simply produces no picture.
    }
}

bool HevcStreamDecoder::PushSample(const uint8_t* data, size_t size, int64_t pts) {
    try {
        return PushSampleImpl(data, size, pts);
    } catch (...) {
        return false;
    }
}

void HevcStreamDecoder::Drain() {
    try {
        DrainImpl();
    } catch (...) {
        // Nothing to report; the decoder simply produces no picture.
    }
}

void HevcStreamDecoder::Reset() {
    try {
        ResetImpl();
    } catch (...) {
        // Nothing to report; the decoder simply produces no picture.
    }
}

bool HevcStreamDecoder::HasPicture() {
    try {
        return HasPictureImpl();
    } catch (...) {
        return false;
    }
}

bool HevcStreamDecoder::PeekPictureSize(uint32_t* visibleWidth, uint32_t* visibleHeight) {
    try {
        return PeekPictureSizeImpl(visibleWidth, visibleHeight);
    } catch (...) {
        return false;
    }
}

void HevcStreamDecoder::DropPicture() {
    try {
        DropPictureImpl();
    } catch (...) {
        // Nothing to report; the decoder simply produces no picture.
    }
}

bool HevcStreamDecoder::PopPictureNv12(uint8_t* dst, size_t dstSize, uint32_t stride, int64_t* pts) {
    try {
        return PopPictureNv12Impl(dst, dstSize, stride, pts);
    } catch (...) {
        return false;
    }
}

}  // namespace freeheic
