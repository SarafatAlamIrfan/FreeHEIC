// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// File Explorer thumbnail handler for .heic / .heif / .hif files.

#pragma once

#include "../common/com_util.h"

#include <propsys.h>
#include <shobjidl.h>
#include <thumbcache.h>

#include <vector>

namespace freeheic {

class HeicThumbnailProvider final : public IInitializeWithStream, public IThumbnailProvider {
public:
    HeicThumbnailProvider();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IInitializeWithStream
    STDMETHODIMP Initialize(IStream* stream, DWORD mode) override;

    // IThumbnailProvider
    STDMETHODIMP GetThumbnail(UINT cx, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) override;

private:
    ~HeicThumbnailProvider();

    std::atomic<long> refs_{1};
    std::vector<uint8_t> data_;
};

}  // namespace freeheic
