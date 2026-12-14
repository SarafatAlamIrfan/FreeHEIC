// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// WIC (Windows Imaging Component) decoder for HEIC. Once registered, every
// program that loads images through WIC can open .heic files: File Explorer,
// Windows Photo Viewer, Paint, Office, IrfanView, and many more.

#pragma once

#include "../common/com_util.h"
#include "../common/heic_image.h"

#include <objidl.h>
#include <wincodec.h>

#include <memory>
#include <mutex>
#include <vector>

namespace freeheic {

// Reads the whole stream (from its start) into memory. Caps at 1 GB.
HRESULT ReadWholeStream(IStream* stream, std::vector<uint8_t>* out);

class HeicFrame;

class HeicWicDecoder final : public IWICBitmapDecoder {
public:
    HeicWicDecoder();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IWICBitmapDecoder
    STDMETHODIMP QueryCapability(IStream* stream, DWORD* capability) override;
    STDMETHODIMP Initialize(IStream* stream, WICDecodeOptions options) override;
    STDMETHODIMP GetContainerFormat(GUID* format) override;
    STDMETHODIMP GetDecoderInfo(IWICBitmapDecoderInfo** info) override;
    STDMETHODIMP CopyPalette(IWICPalette* palette) override;
    STDMETHODIMP GetMetadataQueryReader(IWICMetadataQueryReader** reader) override;
    STDMETHODIMP GetPreview(IWICBitmapSource** preview) override;
    STDMETHODIMP GetColorContexts(UINT count, IWICColorContext** contexts, UINT* actual) override;
    STDMETHODIMP GetThumbnail(IWICBitmapSource** thumbnail) override;
    STDMETHODIMP GetFrameCount(UINT* count) override;
    STDMETHODIMP GetFrame(UINT index, IWICBitmapFrameDecode** frame) override;

private:
    ~HeicWicDecoder();

    std::atomic<long> refs_{1};
    std::mutex lock_;
    std::unique_ptr<HeicFile> file_;
    std::vector<uint8_t> icc_;
    ComPtr<IWICBitmapFrameDecode> frame_;  // cached after first GetFrame
};

// One decoded frame. Holds the pixels for its whole lifetime.
class HeicFrame final : public IWICBitmapFrameDecode {
public:
    HeicFrame(std::shared_ptr<const BgraImage> image, std::vector<uint8_t> icc);

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IWICBitmapSource
    STDMETHODIMP GetSize(UINT* width, UINT* height) override;
    STDMETHODIMP GetPixelFormat(WICPixelFormatGUID* format) override;
    STDMETHODIMP GetResolution(double* dpiX, double* dpiY) override;
    STDMETHODIMP CopyPalette(IWICPalette* palette) override;
    STDMETHODIMP CopyPixels(const WICRect* rect, UINT stride, UINT bufferSize, BYTE* buffer) override;

    // IWICBitmapFrameDecode
    STDMETHODIMP GetMetadataQueryReader(IWICMetadataQueryReader** reader) override;
    STDMETHODIMP GetColorContexts(UINT count, IWICColorContext** contexts, UINT* actual) override;
    STDMETHODIMP GetThumbnail(IWICBitmapSource** thumbnail) override;

private:
    ~HeicFrame();

    std::atomic<long> refs_{1};
    std::shared_ptr<const BgraImage> image_;
    std::vector<uint8_t> icc_;
};

}  // namespace freeheic
