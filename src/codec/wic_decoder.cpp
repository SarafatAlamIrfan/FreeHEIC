// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "wic_decoder.h"

#include "../common/guids.h"

#include <cstring>

namespace freeheic {

namespace {

constexpr ULONGLONG kMaxFileSize = 1ull << 30;  // 1 GB

HRESULT CreateWicFactory(IWICImagingFactory** factory) {
    return CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                            reinterpret_cast<void**>(factory));
}

HRESULT ProvideColorContext(const std::vector<uint8_t>& icc, UINT count, IWICColorContext** contexts,
                            UINT* actual) {
    if (!actual) return E_INVALIDARG;
    *actual = icc.empty() ? 0 : 1;
    if (icc.empty() || count == 0 || !contexts) return S_OK;
    if (!contexts[0]) return E_INVALIDARG;  // caller pre-creates the context objects
    return contexts[0]->InitializeFromMemory(icc.data(), static_cast<UINT>(icc.size()));
}

}  // namespace

static HRESULT ReadWholeStreamUnguarded(IStream* stream, std::vector<uint8_t>* out);

HRESULT ReadWholeStream(IStream* stream, std::vector<uint8_t>* out) {
    if (!stream || !out) return E_INVALIDARG;
    try {
        return ReadWholeStreamUnguarded(stream, out);
    } catch (...) {
        out->clear();
        return E_OUTOFMEMORY;
    }
}

HRESULT ReadWholeStreamUnguarded(IStream* stream, std::vector<uint8_t>* out) {
    out->clear();

    LARGE_INTEGER zero = {};
    HRESULT hr = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    if (FAILED(hr)) return hr;

    STATSTG stat = {};
    if (SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME)) && stat.cbSize.QuadPart > 0) {
        if (stat.cbSize.QuadPart > kMaxFileSize) return WINCODEC_ERR_STREAMREAD;
        out->reserve(static_cast<size_t>(stat.cbSize.QuadPart));
    }

    uint8_t chunk[64 * 1024];
    for (;;) {
        ULONG read = 0;
        hr = stream->Read(chunk, sizeof(chunk), &read);
        if (FAILED(hr)) return hr;
        if (read == 0) break;
        if (out->size() + read > kMaxFileSize) return WINCODEC_ERR_STREAMREAD;
        out->insert(out->end(), chunk, chunk + read);
        if (hr == S_FALSE) break;  // end of stream
    }
    return out->empty() ? WINCODEC_ERR_STREAMREAD : S_OK;
}

// ============================ HeicWicDecoder ============================

HeicWicDecoder::HeicWicDecoder() { ModuleAddRef(); }
HeicWicDecoder::~HeicWicDecoder() { ModuleRelease(); }

STDMETHODIMP HeicWicDecoder::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IWICBitmapDecoder) {
        *ppv = static_cast<IWICBitmapDecoder*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) HeicWicDecoder::AddRef() { return ++refs_; }

STDMETHODIMP_(ULONG) HeicWicDecoder::Release() {
    long r = --refs_;
    if (r == 0) delete this;
    return r;
}

STDMETHODIMP HeicWicDecoder::QueryCapability(IStream* stream, DWORD* capability) {
    if (!stream || !capability) return E_INVALIDARG;
    *capability = 0;

    // The stream position must be left unchanged.
    LARGE_INTEGER zero = {};
    ULARGE_INTEGER original = {};
    HRESULT hr = stream->Seek(zero, STREAM_SEEK_CUR, &original);
    if (FAILED(hr)) return hr;

    uint8_t header[256] = {};  // ftyp boxes with many compatible brands can be long
    ULONG read = 0;
    hr = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
    if (SUCCEEDED(hr)) hr = stream->Read(header, sizeof(header), &read);

    LARGE_INTEGER back;
    back.QuadPart = static_cast<LONGLONG>(original.QuadPart);
    stream->Seek(back, STREAM_SEEK_SET, nullptr);
    if (FAILED(hr)) return hr;

    if (LooksLikeHeic(header, read)) {
        *capability = WICBitmapDecoderCapabilityCanDecodeAllImages | WICBitmapDecoderCapabilityCanDecodeSomeImages;
    }
    return S_OK;
}

STDMETHODIMP HeicWicDecoder::Initialize(IStream* stream, WICDecodeOptions) {
    if (!stream) return E_INVALIDARG;
    std::lock_guard<std::mutex> guard(lock_);
    if (file_) return WINCODEC_ERR_WRONGSTATE;

    try {
        std::vector<uint8_t> data;
        HRESULT hr = ReadWholeStream(stream, &data);
        if (FAILED(hr)) return hr;

        auto file = std::make_unique<HeicFile>();
        if (!file->Open(data.data(), data.size())) return WINCODEC_ERR_UNKNOWNIMAGEFORMAT;
        icc_ = file->GetIccProfile();
        file_ = std::move(file);
        return S_OK;
    } catch (...) {
        return E_OUTOFMEMORY;
    }
}

STDMETHODIMP HeicWicDecoder::GetContainerFormat(GUID* format) {
    if (!format) return E_INVALIDARG;
    *format = GUID_ContainerFormatHeif_;
    return S_OK;
}

STDMETHODIMP HeicWicDecoder::GetDecoderInfo(IWICBitmapDecoderInfo** info) {
    if (!info) return E_INVALIDARG;
    *info = nullptr;
    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CreateWicFactory(factory.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return hr;
    ComPtr<IWICComponentInfo> component;
    hr = factory->CreateComponentInfo(CLSID_FreeHeicWicDecoder, component.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return hr;
    return component->QueryInterface(IID_IWICBitmapDecoderInfo, reinterpret_cast<void**>(info));
}

STDMETHODIMP HeicWicDecoder::CopyPalette(IWICPalette*) { return WINCODEC_ERR_PALETTEUNAVAILABLE; }

STDMETHODIMP HeicWicDecoder::GetMetadataQueryReader(IWICMetadataQueryReader** reader) {
    if (reader) *reader = nullptr;
    return WINCODEC_ERR_UNSUPPORTEDOPERATION;
}

STDMETHODIMP HeicWicDecoder::GetPreview(IWICBitmapSource** preview) {
    if (preview) *preview = nullptr;
    return WINCODEC_ERR_UNSUPPORTEDOPERATION;
}

STDMETHODIMP HeicWicDecoder::GetColorContexts(UINT count, IWICColorContext** contexts, UINT* actual) {
    std::lock_guard<std::mutex> guard(lock_);
    if (!file_) return WINCODEC_ERR_NOTINITIALIZED;
    return ProvideColorContext(icc_, count, contexts, actual);
}

STDMETHODIMP HeicWicDecoder::GetThumbnail(IWICBitmapSource** thumbnail) {
    if (thumbnail) *thumbnail = nullptr;
    return WINCODEC_ERR_CODECNOTHUMBNAIL;
}

STDMETHODIMP HeicWicDecoder::GetFrameCount(UINT* count) {
    if (!count) return E_INVALIDARG;
    std::lock_guard<std::mutex> guard(lock_);
    if (!file_) return WINCODEC_ERR_NOTINITIALIZED;
    *count = 1;
    return S_OK;
}

STDMETHODIMP HeicWicDecoder::GetFrame(UINT index, IWICBitmapFrameDecode** frame) {
    if (!frame) return E_INVALIDARG;
    *frame = nullptr;
    std::lock_guard<std::mutex> guard(lock_);
    if (!file_) return WINCODEC_ERR_NOTINITIALIZED;
    if (index != 0) return WINCODEC_ERR_FRAMEMISSING;

    if (!frame_) {
        try {
            auto image = std::make_shared<BgraImage>();
            if (!file_->DecodePrimary(image.get())) return WINCODEC_ERR_BADIMAGE;
            auto* f = new (std::nothrow) HeicFrame(std::move(image), icc_);
            if (!f) return E_OUTOFMEMORY;
            frame_.Attach(f);
        } catch (...) {
            return E_OUTOFMEMORY;
        }
    }
    frame_.CopyTo(frame);
    return S_OK;
}

// ============================== HeicFrame ==============================

HeicFrame::HeicFrame(std::shared_ptr<const BgraImage> image, std::vector<uint8_t> icc)
    : image_(std::move(image)), icc_(std::move(icc)) {
    ModuleAddRef();
}

HeicFrame::~HeicFrame() { ModuleRelease(); }

STDMETHODIMP HeicFrame::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IWICBitmapSource || riid == IID_IWICBitmapFrameDecode) {
        *ppv = static_cast<IWICBitmapFrameDecode*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) HeicFrame::AddRef() { return ++refs_; }

STDMETHODIMP_(ULONG) HeicFrame::Release() {
    long r = --refs_;
    if (r == 0) delete this;
    return r;
}

STDMETHODIMP HeicFrame::GetSize(UINT* width, UINT* height) {
    if (!width || !height) return E_INVALIDARG;
    *width = image_->width;
    *height = image_->height;
    return S_OK;
}

STDMETHODIMP HeicFrame::GetPixelFormat(WICPixelFormatGUID* format) {
    if (!format) return E_INVALIDARG;
    // Same memory layout either way; BGR tells callers the 4th byte is padding.
    *format = image_->hasAlpha ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppBGR;
    return S_OK;
}

STDMETHODIMP HeicFrame::GetResolution(double* dpiX, double* dpiY) {
    if (!dpiX || !dpiY) return E_INVALIDARG;
    *dpiX = 96.0;
    *dpiY = 96.0;
    return S_OK;
}

STDMETHODIMP HeicFrame::CopyPalette(IWICPalette*) { return WINCODEC_ERR_PALETTEUNAVAILABLE; }

STDMETHODIMP HeicFrame::CopyPixels(const WICRect* rect, UINT stride, UINT bufferSize, BYTE* buffer) {
    if (!buffer) return E_INVALIDARG;

    WICRect full = {0, 0, static_cast<INT>(image_->width), static_cast<INT>(image_->height)};
    const WICRect r = rect ? *rect : full;
    if (r.X < 0 || r.Y < 0 || r.Width < 0 || r.Height < 0 ||
        static_cast<UINT>(r.X) + static_cast<UINT>(r.Width) > image_->width ||
        static_cast<UINT>(r.Y) + static_cast<UINT>(r.Height) > image_->height)
        return E_INVALIDARG;
    if (r.Width == 0 || r.Height == 0) return S_OK;

    const UINT64 rowBytes = static_cast<UINT64>(r.Width) * 4;
    if (stride < rowBytes) return E_INVALIDARG;
    const UINT64 needed = static_cast<UINT64>(stride) * (r.Height - 1) + rowBytes;
    if (bufferSize < needed) return WINCODEC_ERR_INSUFFICIENTBUFFER;

    const uint8_t* src = image_->pixels.data() + (static_cast<size_t>(r.Y) * image_->width + r.X) * 4;
    for (INT y = 0; y < r.Height; ++y) {
        memcpy(buffer + static_cast<size_t>(y) * stride, src + static_cast<size_t>(y) * image_->stride(),
               static_cast<size_t>(rowBytes));
    }
    return S_OK;
}

STDMETHODIMP HeicFrame::GetMetadataQueryReader(IWICMetadataQueryReader** reader) {
    if (reader) *reader = nullptr;
    return WINCODEC_ERR_UNSUPPORTEDOPERATION;
}

STDMETHODIMP HeicFrame::GetColorContexts(UINT count, IWICColorContext** contexts, UINT* actual) {
    return ProvideColorContext(icc_, count, contexts, actual);
}

STDMETHODIMP HeicFrame::GetThumbnail(IWICBitmapSource** thumbnail) {
    if (thumbnail) *thumbnail = nullptr;
    return WINCODEC_ERR_CODECNOTHUMBNAIL;
}

}  // namespace freeheic
