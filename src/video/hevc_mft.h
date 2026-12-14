// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Media Foundation transform (MFT) that decodes HEVC/H.265 video to NV12 in
// software with libde265. Registered as a video decoder, it lets Media
// Foundation apps and Explorer video thumbnails handle H.265 files.

#pragma once

#include "../common/com_util.h"
#include "../common/hevc_stream.h"

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>

#include <mutex>

namespace freeheic {

// Video subtypes accepted on the input (FOURCC-based media subtype GUIDs).
GUID MakeVideoSubtype(DWORD fourcc);
extern const DWORD kHevcInputFourccs[];
extern const size_t kHevcInputFourccCount;

class HevcDecoderMft final : public IMFTransform {
public:
    HevcDecoderMft();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IMFTransform
    STDMETHODIMP GetStreamLimits(DWORD* inMin, DWORD* inMax, DWORD* outMin, DWORD* outMax) override;
    STDMETHODIMP GetStreamCount(DWORD* inputs, DWORD* outputs) override;
    STDMETHODIMP GetStreamIDs(DWORD inSize, DWORD* inIds, DWORD outSize, DWORD* outIds) override;
    STDMETHODIMP GetInputStreamInfo(DWORD id, MFT_INPUT_STREAM_INFO* info) override;
    STDMETHODIMP GetOutputStreamInfo(DWORD id, MFT_OUTPUT_STREAM_INFO* info) override;
    STDMETHODIMP GetAttributes(IMFAttributes** attributes) override;
    STDMETHODIMP GetInputStreamAttributes(DWORD id, IMFAttributes** attributes) override;
    STDMETHODIMP GetOutputStreamAttributes(DWORD id, IMFAttributes** attributes) override;
    STDMETHODIMP DeleteInputStream(DWORD id) override;
    STDMETHODIMP AddInputStreams(DWORD count, DWORD* ids) override;
    STDMETHODIMP GetInputAvailableType(DWORD id, DWORD index, IMFMediaType** type) override;
    STDMETHODIMP GetOutputAvailableType(DWORD id, DWORD index, IMFMediaType** type) override;
    STDMETHODIMP SetInputType(DWORD id, IMFMediaType* type, DWORD flags) override;
    STDMETHODIMP SetOutputType(DWORD id, IMFMediaType* type, DWORD flags) override;
    STDMETHODIMP GetInputCurrentType(DWORD id, IMFMediaType** type) override;
    STDMETHODIMP GetOutputCurrentType(DWORD id, IMFMediaType** type) override;
    STDMETHODIMP GetInputStatus(DWORD id, DWORD* flags) override;
    STDMETHODIMP GetOutputStatus(DWORD* flags) override;
    STDMETHODIMP SetOutputBounds(LONGLONG lower, LONGLONG upper) override;
    STDMETHODIMP ProcessEvent(DWORD id, IMFMediaEvent* event) override;
    STDMETHODIMP ProcessMessage(MFT_MESSAGE_TYPE message, ULONG_PTR param) override;
    STDMETHODIMP ProcessInput(DWORD id, IMFSample* sample, DWORD flags) override;
    STDMETHODIMP ProcessOutput(DWORD flags, DWORD count, MFT_OUTPUT_DATA_BUFFER* buffers, DWORD* status) override;

private:
    ~HevcDecoderMft();

    HRESULT CreateOutputType(IMFMediaType** type);
    HRESULT WriteFrame(IMFSample* sample, int64_t* pts);
    bool EnsureDecoder();
    UINT32 OutputFrameBytes() const { return width_ * height_ * 3 / 2; }

    std::atomic<long> refs_{1};
    std::mutex lock_;
    ComPtr<IMFAttributes> attributes_;
    ComPtr<IMFMediaType> inputType_;
    ComPtr<IMFMediaType> outputType_;
    HevcStreamDecoder decoder_;
    bool decoderReady_ = false;

    // Output geometry: buffer size (even) and visible size.
    UINT32 width_ = 0, height_ = 0;
    UINT32 visibleWidth_ = 0, visibleHeight_ = 0;
    MFRatio frameRate_ = {0, 0};
    MFRatio pixelAspect_ = {1, 1};
    LONGLONG frameDuration_ = 0;  // 100-ns units
    LONGLONG nextSyntheticTime_ = 0;
};

}  // namespace freeheic
