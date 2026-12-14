// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "thumbnail_provider.h"

#include "../common/guids.h"
#include "../common/heic_image.h"
#include "../common/image_scale.h"
#include "wic_decoder.h"

#include <cstring>

namespace freeheic {

HeicThumbnailProvider::HeicThumbnailProvider() { ModuleAddRef(); }
HeicThumbnailProvider::~HeicThumbnailProvider() { ModuleRelease(); }

STDMETHODIMP HeicThumbnailProvider::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    if (riid == IID_IUnknown || riid == IID_IInitializeWithStream_) {
        *ppv = static_cast<IInitializeWithStream*>(this);
    } else if (riid == IID_IThumbnailProvider_) {
        *ppv = static_cast<IThumbnailProvider*>(this);
    } else {
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

STDMETHODIMP_(ULONG) HeicThumbnailProvider::AddRef() { return ++refs_; }

STDMETHODIMP_(ULONG) HeicThumbnailProvider::Release() {
    long r = --refs_;
    if (r == 0) delete this;
    return r;
}

STDMETHODIMP HeicThumbnailProvider::Initialize(IStream* stream, DWORD) {
    if (!data_.empty()) return HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
    return ReadWholeStream(stream, &data_);
}

STDMETHODIMP HeicThumbnailProvider::GetThumbnail(UINT cx, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) {
    if (!bitmap || !alpha || cx == 0) return E_INVALIDARG;
    *bitmap = nullptr;
    *alpha = WTSAT_UNKNOWN;
    if (data_.empty()) return E_UNEXPECTED;

    BgraImage thumb;
    try {
        HeicFile file;
        if (!file.Open(data_.data(), data_.size())) return E_FAIL;
        BgraImage source;
        if (!file.DecodeForThumbnail(cx, &source)) return E_FAIL;
        thumb = ScaleToFit(source, cx);
    } catch (...) {
        return E_OUTOFMEMORY;
    }
    if (thumb.empty()) return E_FAIL;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = static_cast<LONG>(thumb.width);
    bmi.bmiHeader.biHeight = -static_cast<LONG>(thumb.height);  // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hbmp = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hbmp || !bits) return E_OUTOFMEMORY;
    std::memcpy(bits, thumb.pixels.data(), thumb.pixels.size());

    *bitmap = hbmp;
    *alpha = thumb.hasAlpha ? WTSAT_ARGB : WTSAT_RGB;
    return S_OK;
}

}  // namespace freeheic
