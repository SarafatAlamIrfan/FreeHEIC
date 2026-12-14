// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Platform-neutral HEVC (H.265) video decoding on top of libde265, producing
// NV12 frames. The Media Foundation decoder wraps this; tests drive it directly.
//
// No method throws (libde265 is C++ and may throw std::bad_alloc on corrupt or
// huge streams): this runs inside other programs via Media Foundation.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace freeheic {

class HevcStreamDecoder {
public:
    HevcStreamDecoder();
    ~HevcStreamDecoder();
    HevcStreamDecoder(const HevcStreamDecoder&) = delete;
    HevcStreamDecoder& operator=(const HevcStreamDecoder&) = delete;

    // threads <= 0 picks a sensible default.
    bool Init(int threads);

    // Codec configuration from the container: either an hvcC record (MP4/MOV)
    // or Annex-B parameter sets (VPS/SPS/PPS with start codes). Pushed into the
    // decoder before the next sample and again after every Reset().
    void SetCodecConfig(const uint8_t* data, size_t size);

    // One compressed access unit. Annex-B (start codes) or length-prefixed NAL
    // units are detected automatically. `pts` is returned with the picture.
    bool PushSample(const uint8_t* data, size_t size, int64_t pts);

    // Signals end of stream so the decoder releases its reordering buffer.
    void Drain();
    bool IsDraining() const { return draining_; }

    // Discards everything (seek/flush). Parameter sets are re-sent automatically.
    void Reset();

    // Decodes until a picture is ready or more input is needed.
    // Returns true when a picture is ready.
    bool HasPicture();

    // Size of the next ready picture: the visible size and the NV12 buffer
    // size (width/height rounded up to even numbers).
    bool PeekPictureSize(uint32_t* visibleWidth, uint32_t* visibleHeight);
    static uint32_t AlignedSize(uint32_t v) { return (v + 1) & ~1u; }

    // Writes the next ready picture as NV12 into `dst` (Y plane of
    // `stride` x alignedHeight, followed by the interleaved UV plane) and
    // removes it from the queue. `dstSize` must be >= stride * alignedHeight * 3 / 2.
    bool PopPictureNv12(uint8_t* dst, size_t dstSize, uint32_t stride, int64_t* pts);

    // Discards the next ready picture.
    void DropPicture();

    // The NAL length size from the hvcC record (0 when Annex-B). For tests.
    int NalLengthSize() const { return nalLengthSize_; }

private:
    bool InitImpl(int threads);
    void SetCodecConfigImpl(const uint8_t* data, size_t size);
    bool PushSampleImpl(const uint8_t* data, size_t size, int64_t pts);
    void DrainImpl();
    void ResetImpl();
    bool HasPictureImpl();
    bool PeekPictureSizeImpl(uint32_t* visibleWidth, uint32_t* visibleHeight);
    void DropPictureImpl();
    bool PopPictureNv12Impl(uint8_t* dst, size_t dstSize, uint32_t stride, int64_t* pts);
    void PushConfigIfNeeded(int64_t pts);
    void PushLengthPrefixed(const uint8_t* data, size_t size, int lengthSize, int64_t pts);
    void* ctx_ = nullptr;  // de265_decoder_context*
    std::vector<uint8_t> configAnnexB_;              // parameter sets with start codes
    std::vector<std::vector<uint8_t>> configNals_;   // parameter sets from hvcC
    int nalLengthSize_ = 0;
    bool configPending_ = false;
    bool draining_ = false;
};

}  // namespace freeheic
