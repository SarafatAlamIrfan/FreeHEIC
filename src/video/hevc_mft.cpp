// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "hevc_mft.h"

#include "../common/guids.h"

#include <vector>

namespace freeheic {

namespace {

constexpr DWORD Fourcc(char a, char b, char c, char d) {
    return DWORD(uint8_t(a)) | (DWORD(uint8_t(b)) << 8) | (DWORD(uint8_t(c)) << 16) | (DWORD(uint8_t(d)) << 24);
}

// Pts value meaning "the input sample had no timestamp".
constexpr int64_t kNoTime = INT64_MIN;

bool IsAcceptedInputSubtype(REFGUID subtype) {
    for (size_t i = 0; i < kHevcInputFourccCount; ++i)
        if (subtype == MakeVideoSubtype(kHevcInputFourccs[i])) return true;
    return false;
}

}  // namespace

const DWORD kHevcInputFourccs[] = {
    Fourcc('H', 'E', 'V', 'C'),  // MFVideoFormat_HEVC
    Fourcc('H', 'E', 'V', 'S'),  // MFVideoFormat_HEVC_ES
    Fourcc('h', 'v', 'c', '1'), Fourcc('h', 'e', 'v', '1'), Fourcc('H', '2', '6', '5'),
    Fourcc('h', '2', '6', '5'), Fourcc('X', '2', '6', '5'),
};
const size_t kHevcInputFourccCount = sizeof(kHevcInputFourccs) / sizeof(kHevcInputFourccs[0]);

GUID MakeVideoSubtype(DWORD fourcc) {
    // {XXXXXXXX-0000-0010-8000-00AA00389B71}, the standard FOURCC subtype pattern.
    GUID g = {fourcc, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71}};
    return g;
}

HevcDecoderMft::HevcDecoderMft() {
    ModuleAddRef();
    if (SUCCEEDED(MFCreateAttributes(attributes_.ReleaseAndGetAddressOf(), 2))) {
        // Lets diagnostics (FreeHeicCheck) tell which decoder a pipeline picked.
        attributes_->SetGUID(MFT_TRANSFORM_CLSID_Attribute, CLSID_FreeHevcDecoderMft);
        attributes_->SetString(MFT_FRIENDLY_NAME_Attribute, L"FreeHEIC HEVC Video Decoder");
    }
}

HevcDecoderMft::~HevcDecoderMft() { ModuleRelease(); }

STDMETHODIMP HevcDecoderMft::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IMFTransform) {
        *ppv = static_cast<IMFTransform*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) HevcDecoderMft::AddRef() { return ++refs_; }

STDMETHODIMP_(ULONG) HevcDecoderMft::Release() {
    long r = --refs_;
    if (r == 0) delete this;
    return r;
}

bool HevcDecoderMft::EnsureDecoder() {
    if (!decoderReady_) decoderReady_ = decoder_.Init(0);
    return decoderReady_;
}

// ---------------------------- stream layout ----------------------------

STDMETHODIMP HevcDecoderMft::GetStreamLimits(DWORD* inMin, DWORD* inMax, DWORD* outMin, DWORD* outMax) {
    if (!inMin || !inMax || !outMin || !outMax) return E_POINTER;
    *inMin = *inMax = *outMin = *outMax = 1;
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetStreamCount(DWORD* inputs, DWORD* outputs) {
    if (!inputs || !outputs) return E_POINTER;
    *inputs = *outputs = 1;
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetStreamIDs(DWORD, DWORD*, DWORD, DWORD*) { return E_NOTIMPL; }

STDMETHODIMP HevcDecoderMft::GetInputStreamInfo(DWORD id, MFT_INPUT_STREAM_INFO* info) {
    if (!info) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    info->hnsMaxLatency = 0;
    info->dwFlags = MFT_INPUT_STREAM_WHOLE_SAMPLES;
    info->cbSize = 0;
    info->cbMaxLookahead = 0;
    info->cbAlignment = 0;
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetOutputStreamInfo(DWORD id, MFT_OUTPUT_STREAM_INFO* info) {
    if (!info) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    info->dwFlags = MFT_OUTPUT_STREAM_WHOLE_SAMPLES | MFT_OUTPUT_STREAM_SINGLE_SAMPLE_PER_BUFFER |
                    MFT_OUTPUT_STREAM_FIXED_SAMPLE_SIZE | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES;
    info->cbSize = OutputFrameBytes();
    info->cbAlignment = 0;
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetAttributes(IMFAttributes** attributes) {
    if (!attributes) return E_POINTER;
    if (!attributes_) return E_NOTIMPL;
    attributes_.CopyTo(attributes);
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetInputStreamAttributes(DWORD, IMFAttributes**) { return E_NOTIMPL; }
STDMETHODIMP HevcDecoderMft::GetOutputStreamAttributes(DWORD, IMFAttributes**) { return E_NOTIMPL; }
STDMETHODIMP HevcDecoderMft::DeleteInputStream(DWORD) { return E_NOTIMPL; }
STDMETHODIMP HevcDecoderMft::AddInputStreams(DWORD, DWORD*) { return E_NOTIMPL; }

// ------------------------------ media types ------------------------------

STDMETHODIMP HevcDecoderMft::GetInputAvailableType(DWORD id, DWORD index, IMFMediaType** type) {
    if (!type) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    if (index >= kHevcInputFourccCount) return MF_E_NO_MORE_TYPES;
    ComPtr<IMFMediaType> t;
    HRESULT hr = MFCreateMediaType(t.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) hr = t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = t->SetGUID(MF_MT_SUBTYPE, MakeVideoSubtype(kHevcInputFourccs[index]));
    if (SUCCEEDED(hr)) *type = t.Detach();
    return hr;
}

HRESULT HevcDecoderMft::CreateOutputType(IMFMediaType** type) {
    ComPtr<IMFMediaType> t;
    HRESULT hr = MFCreateMediaType(t.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) hr = t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    if (SUCCEEDED(hr)) hr = MFSetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, width_, height_);
    if (SUCCEEDED(hr)) hr = t->SetUINT32(MF_MT_DEFAULT_STRIDE, width_);
    if (SUCCEEDED(hr)) hr = t->SetUINT32(MF_MT_SAMPLE_SIZE, OutputFrameBytes());
    if (SUCCEEDED(hr)) hr = t->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE);
    if (SUCCEEDED(hr)) hr = t->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
    if (SUCCEEDED(hr)) hr = t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (SUCCEEDED(hr))
        hr = MFSetAttributeRatio(t.Get(), MF_MT_PIXEL_ASPECT_RATIO, pixelAspect_.Numerator, pixelAspect_.Denominator);
    if (SUCCEEDED(hr) && frameRate_.Numerator && frameRate_.Denominator)
        hr = MFSetAttributeRatio(t.Get(), MF_MT_FRAME_RATE, frameRate_.Numerator, frameRate_.Denominator);
    if (SUCCEEDED(hr) && (visibleWidth_ != width_ || visibleHeight_ != height_)) {
        MFVideoArea area = {};
        area.Area.cx = static_cast<LONG>(visibleWidth_);
        area.Area.cy = static_cast<LONG>(visibleHeight_);
        hr = t->SetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<const UINT8*>(&area), sizeof(area));
    }
    if (SUCCEEDED(hr)) *type = t.Detach();
    return hr;
}

STDMETHODIMP HevcDecoderMft::GetOutputAvailableType(DWORD id, DWORD index, IMFMediaType** type) {
    if (!type) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    if (!inputType_) return MF_E_TRANSFORM_TYPE_NOT_SET;
    if (index > 0) return MF_E_NO_MORE_TYPES;
    return CreateOutputType(type);
}

STDMETHODIMP HevcDecoderMft::SetInputType(DWORD id, IMFMediaType* type, DWORD flags) {
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);

    if (!type) {  // clearing the type
        if (!(flags & MFT_SET_TYPE_TEST_ONLY)) {
            inputType_.Reset();
            outputType_.Reset();
        }
        return S_OK;
    }

    GUID major = {}, subtype = {};
    if (FAILED(type->GetGUID(MF_MT_MAJOR_TYPE, &major)) || major != MFMediaType_Video) return MF_E_INVALIDMEDIATYPE;
    if (FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) || !IsAcceptedInputSubtype(subtype))
        return MF_E_INVALIDMEDIATYPE;
    if (flags & MFT_SET_TYPE_TEST_ONLY) return S_OK;

    UINT32 w = 0, h = 0;
    MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &w, &h);
    visibleWidth_ = w;
    visibleHeight_ = h;
    width_ = HevcStreamDecoder::AlignedSize(w);
    height_ = HevcStreamDecoder::AlignedSize(h);

    frameRate_ = {0, 0};
    MFGetAttributeRatio(type, MF_MT_FRAME_RATE, reinterpret_cast<UINT32*>(&frameRate_.Numerator),
                        reinterpret_cast<UINT32*>(&frameRate_.Denominator));
    frameDuration_ = 0;
    if (frameRate_.Numerator && frameRate_.Denominator)
        frameDuration_ = LONGLONG(10000000) * frameRate_.Denominator / frameRate_.Numerator;

    pixelAspect_ = {1, 1};
    MFGetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, reinterpret_cast<UINT32*>(&pixelAspect_.Numerator),
                        reinterpret_cast<UINT32*>(&pixelAspect_.Denominator));
    if (!pixelAspect_.Numerator || !pixelAspect_.Denominator) pixelAspect_ = {1, 1};

    if (!EnsureDecoder()) return E_OUTOFMEMORY;

    // Parameter sets: an hvcC record (from MP4) or Annex-B VPS/SPS/PPS.
    try {
        UINT32 blobSize = 0;
        std::vector<uint8_t> config;
        if (SUCCEEDED(type->GetBlobSize(MF_MT_MPEG_SEQUENCE_HEADER, &blobSize)) && blobSize > 0 &&
            blobSize < 1024 * 1024) {
            config.resize(blobSize);
            if (FAILED(type->GetBlob(MF_MT_MPEG_SEQUENCE_HEADER, config.data(), blobSize, nullptr))) config.clear();
        }
        decoder_.SetCodecConfig(config.data(), config.size());
        decoder_.Reset();
    } catch (...) {
        return E_OUTOFMEMORY;
    }

    inputType_.Attach(type);
    type->AddRef();
    outputType_.Reset();  // geometry may have changed
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::SetOutputType(DWORD id, IMFMediaType* type, DWORD flags) {
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    if (!inputType_) return MF_E_TRANSFORM_TYPE_NOT_SET;

    if (!type) {
        if (!(flags & MFT_SET_TYPE_TEST_ONLY)) outputType_.Reset();
        return S_OK;
    }

    GUID major = {}, subtype = {};
    if (FAILED(type->GetGUID(MF_MT_MAJOR_TYPE, &major)) || major != MFMediaType_Video) return MF_E_INVALIDMEDIATYPE;
    if (FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) || subtype != MFVideoFormat_NV12) return MF_E_INVALIDMEDIATYPE;
    UINT32 w = 0, h = 0;
    if (SUCCEEDED(MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &w, &h)) && width_ && height_ &&
        (w != width_ || h != height_))
        return MF_E_INVALIDMEDIATYPE;
    if (flags & MFT_SET_TYPE_TEST_ONLY) return S_OK;

    if (!width_ && w && h) {  // input type had no size; trust the client
        width_ = w;
        height_ = h;
        visibleWidth_ = w;
        visibleHeight_ = h;
    }
    outputType_.Attach(type);
    type->AddRef();
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetInputCurrentType(DWORD id, IMFMediaType** type) {
    if (!type) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    if (!inputType_) return MF_E_TRANSFORM_TYPE_NOT_SET;
    inputType_.CopyTo(type);
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetOutputCurrentType(DWORD id, IMFMediaType** type) {
    if (!type) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    if (!outputType_) return MF_E_TRANSFORM_TYPE_NOT_SET;
    outputType_.CopyTo(type);
    return S_OK;
}

// ------------------------------ processing ------------------------------

STDMETHODIMP HevcDecoderMft::GetInputStatus(DWORD id, DWORD* flags) {
    if (!flags) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    *flags = (decoderReady_ && decoder_.HasPicture()) ? 0 : MFT_INPUT_STATUS_ACCEPT_DATA;
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::GetOutputStatus(DWORD* flags) {
    if (!flags) return E_POINTER;
    std::lock_guard<std::mutex> guard(lock_);
    *flags = (decoderReady_ && decoder_.HasPicture()) ? MFT_OUTPUT_STATUS_SAMPLE_READY : 0;
    return S_OK;
}

STDMETHODIMP HevcDecoderMft::SetOutputBounds(LONGLONG, LONGLONG) { return E_NOTIMPL; }
STDMETHODIMP HevcDecoderMft::ProcessEvent(DWORD, IMFMediaEvent*) { return E_NOTIMPL; }

STDMETHODIMP HevcDecoderMft::ProcessMessage(MFT_MESSAGE_TYPE message, ULONG_PTR) {
    std::lock_guard<std::mutex> guard(lock_);
    switch (message) {
        case MFT_MESSAGE_COMMAND_FLUSH:
            if (decoderReady_) decoder_.Reset();
            nextSyntheticTime_ = 0;
            return S_OK;
        case MFT_MESSAGE_COMMAND_DRAIN:
            if (decoderReady_) decoder_.Drain();
            return S_OK;
        case MFT_MESSAGE_NOTIFY_BEGIN_STREAMING:
        case MFT_MESSAGE_NOTIFY_START_OF_STREAM:
            return EnsureDecoder() ? S_OK : E_OUTOFMEMORY;
        case MFT_MESSAGE_NOTIFY_END_STREAMING:
        case MFT_MESSAGE_NOTIFY_END_OF_STREAM:
        case MFT_MESSAGE_COMMAND_MARKER:
            return S_OK;
        case MFT_MESSAGE_SET_D3D_MANAGER:
            return E_NOTIMPL;  // software decoder; outputs system-memory NV12
        default:
            return S_OK;
    }
}

STDMETHODIMP HevcDecoderMft::ProcessInput(DWORD id, IMFSample* sample, DWORD) {
    if (!sample) return E_POINTER;
    if (id != 0) return MF_E_INVALIDSTREAMNUMBER;
    std::lock_guard<std::mutex> guard(lock_);
    if (!inputType_ || !outputType_) return MF_E_TRANSFORM_TYPE_NOT_SET;
    if (!EnsureDecoder()) return E_OUTOFMEMORY;
    if (decoder_.HasPicture()) return MF_E_NOTACCEPTING;

    LONGLONG time = 0;
    int64_t pts = SUCCEEDED(sample->GetSampleTime(&time)) ? time : kNoTime;
    LONGLONG duration = 0;
    if (SUCCEEDED(sample->GetSampleDuration(&duration)) && duration > 0 && frameDuration_ == 0)
        frameDuration_ = duration;

    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = sample->ConvertToContiguousBuffer(buffer.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return hr;
    BYTE* data = nullptr;
    DWORD length = 0;
    hr = buffer->Lock(&data, nullptr, &length);
    if (FAILED(hr)) return hr;
    try {
        decoder_.PushSample(data, length, pts);  // damaged samples are skipped, not fatal
    } catch (...) {
        hr = E_OUTOFMEMORY;
    }
    buffer->Unlock();
    return hr;
}

HRESULT HevcDecoderMft::WriteFrame(IMFSample* sample, int64_t* pts) {
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = sample->GetBufferByIndex(0, buffer.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return hr;

    // Prefer the 2-D interface: it reports the buffer's real pitch and size.
    IMF2DBuffer2* buffer2d = nullptr;
    if (SUCCEEDED(buffer->QueryInterface(IID_IMF2DBuffer2, reinterpret_cast<void**>(&buffer2d)))) {
        BYTE* scan0 = nullptr;
        BYTE* start = nullptr;
        LONG pitch = 0;
        DWORD length = 0;
        hr = buffer2d->Lock2DSize(MF2DBuffer_LockFlags_Write, &scan0, &pitch, &start, &length);
        if (SUCCEEDED(hr)) {
            bool ok = false;
            // Only use the 2-D layout when it is exactly Y plane + UV plane of
            // our height. Allocators that pad the plane height go through the
            // contiguous path below, where Media Foundation does the copy.
            const size_t expected = size_t(pitch) * height_ * 3 / 2;
            const bool exactLayout = pitch >= LONG(width_) && scan0 >= start &&
                                     size_t(length) - size_t(scan0 - start) == expected;
            if (exactLayout) ok = decoder_.PopPictureNv12(scan0, expected, UINT32(pitch), pts);
            buffer2d->Unlock2D();
            if (exactLayout) {
                buffer2d->Release();
                if (!ok) return MF_E_BUFFERTOOSMALL;
                return buffer->SetCurrentLength(OutputFrameBytes());
            }
        }
        buffer2d->Release();
        if (FAILED(hr)) return hr;
    }

    BYTE* data = nullptr;
    DWORD maxLength = 0;
    hr = buffer->Lock(&data, &maxLength, nullptr);
    if (FAILED(hr)) return hr;
    bool ok = maxLength >= OutputFrameBytes() && decoder_.PopPictureNv12(data, maxLength, width_, pts);
    buffer->Unlock();
    if (!ok) return MF_E_BUFFERTOOSMALL;
    return buffer->SetCurrentLength(OutputFrameBytes());
}

STDMETHODIMP HevcDecoderMft::ProcessOutput(DWORD flags, DWORD count, MFT_OUTPUT_DATA_BUFFER* buffers, DWORD* status) {
    if (!buffers || !status) return E_POINTER;
    if (count < 1) return E_INVALIDARG;
    if (flags != 0) return E_INVALIDARG;
    *status = 0;
    buffers[0].dwStatus = 0;
    buffers[0].pEvents = nullptr;

    std::lock_guard<std::mutex> guard(lock_);
    if (!inputType_ || !outputType_) return MF_E_TRANSFORM_TYPE_NOT_SET;
    if (!decoderReady_ || !decoder_.HasPicture()) {
        // Also the end of a drain: everything has been delivered.
        return MF_E_TRANSFORM_NEED_MORE_INPUT;
    }

    // The stream's real size is only known once a picture is decoded. If it
    // differs from the negotiated type, renegotiate before delivering frames.
    UINT32 vw = 0, vh = 0;
    if (decoder_.PeekPictureSize(&vw, &vh)) {
        const UINT32 aw = HevcStreamDecoder::AlignedSize(vw), ah = HevcStreamDecoder::AlignedSize(vh);
        if (aw != width_ || ah != height_ || vw != visibleWidth_ || vh != visibleHeight_) {
            width_ = aw;
            height_ = ah;
            visibleWidth_ = vw;
            visibleHeight_ = vh;
            outputType_.Reset();
            buffers[0].dwStatus = MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE;
            return MF_E_TRANSFORM_STREAM_CHANGE;
        }
    }

    ComPtr<IMFSample> sample;
    HRESULT hr;
    if (buffers[0].pSample) {
        sample.Attach(buffers[0].pSample);
        sample->AddRef();
    } else {
        ComPtr<IMFMediaBuffer> buffer;
        hr = MFCreateMemoryBuffer(OutputFrameBytes(), buffer.ReleaseAndGetAddressOf());
        if (SUCCEEDED(hr)) hr = MFCreateSample(sample.ReleaseAndGetAddressOf());
        if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
        if (FAILED(hr)) return hr;
    }

    int64_t pts = kNoTime;
    try {
        hr = WriteFrame(sample.Get(), &pts);
    } catch (...) {
        hr = E_OUTOFMEMORY;
    }
    if (FAILED(hr)) {
        decoder_.DropPicture();
        return hr;
    }

    const LONGLONG time = (pts != kNoTime) ? pts : nextSyntheticTime_;
    nextSyntheticTime_ = time + frameDuration_;
    sample->SetSampleTime(time);
    if (frameDuration_ > 0) sample->SetSampleDuration(frameDuration_);
    sample->SetUINT32(MFSampleExtension_CleanPoint, TRUE);

    if (!buffers[0].pSample) buffers[0].pSample = sample.Detach();
    return S_OK;
}

}  // namespace freeheic
