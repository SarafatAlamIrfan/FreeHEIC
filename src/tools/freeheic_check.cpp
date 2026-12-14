// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// FreeHeicCheck.exe - checks that FreeHEIC is installed and working, and shows
// which components Windows actually uses. Also the end-to-end test run by CI.
//
//   FreeHeicCheck                      registration checks only
//   FreeHeicCheck photo.heic           + decode the photo through WIC and the thumbnail handler
//   FreeHeicCheck --video clip.mp4     + decode a video through Media Foundation
//
// Options for automated tests:
//   --expect-size WxH        decoded photo must have this size
//   --expect-frames N        video must yield exactly N frames
//   --require-ours           fail unless Windows picked FreeHEIC's components
// Exit code: 0 when every check passed, 1 otherwise.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>
#include <objbase.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <thumbcache.h>
#include <wincodec.h>

#include "../common/guids.h"

#include <chrono>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

using namespace freeheic;

namespace {

int g_failures = 0;
int g_warnings = 0;

template <class T>
struct Com {
    T* p = nullptr;
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com() { reset(); }
    void reset() { if (p) { p->Release(); p = nullptr; } }
    T** operator&() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

void Pass(const std::wstring& msg) { wprintf(L"  [ OK ] %ls\n", msg.c_str()); }
void Warn(const std::wstring& msg) { wprintf(L"  [WARN] %ls\n", msg.c_str()); ++g_warnings; }
void Fail(const std::wstring& msg) { wprintf(L"  [FAIL] %ls\n", msg.c_str()); ++g_failures; }
void Info(const std::wstring& msg) { wprintf(L"         %ls\n", msg.c_str()); }

std::wstring Hr(HRESULT hr) {
    wchar_t buf[32];
    swprintf(buf, 32, L"0x%08lX", static_cast<unsigned long>(hr));
    return buf;
}

std::wstring Guid(REFGUID g) {
    wchar_t buf[64] = {};
    StringFromGUID2(g, buf, 64);
    return buf;
}

std::wstring ReadClassesRoot(const std::wstring& key, const wchar_t* value) {
    wchar_t buf[512] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_CLASSES_ROOT, key.c_str(), value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return std::wstring();
    return buf;
}

double MsSince(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

// ------------------------------------------------------------------ WIC

void CheckWicRegistration(IWICImagingFactory* factory) {
    wprintf(L"\nImage decoder (WIC)\n");
    Com<IWICComponentInfo> info;
    HRESULT hr = factory->CreateComponentInfo(CLSID_FreeHeicWicDecoder, &info);
    if (FAILED(hr)) {
        Fail(L"FreeHEIC decoder is not registered (" + Hr(hr) + L"). Reinstall FreeHEIC.");
        return;
    }
    Pass(L"FreeHEIC decoder is registered");

    // List every decoder that claims .heic, to spot conflicts.
    Com<IEnumUnknown> en;
    if (FAILED(factory->CreateComponentEnumerator(WICDecoder, WICComponentEnumerateDefault, &en))) return;
    for (;;) {
        Com<IUnknown> unk;
        ULONG fetched = 0;
        if (en->Next(1, &unk, &fetched) != S_OK || fetched == 0) break;
        Com<IWICBitmapCodecInfo> codec;
        if (FAILED(unk->QueryInterface(IID_IWICBitmapCodecInfo, reinterpret_cast<void**>(&codec)))) continue;
        wchar_t ext[256] = {}, name[256] = {};
        UINT n = 0;
        codec->GetFileExtensions(256, ext, &n);
        if (!StrStrIW(ext, L".heic")) continue;
        codec->GetFriendlyName(256, name, &n);
        CLSID clsid = {};
        codec->GetCLSID(&clsid);
        if (clsid != CLSID_FreeHeicWicDecoder)
            Info(std::wstring(L"Another HEIC decoder is also installed: ") + name);
    }
}

// Returns the decoded size's longest side (0 if decoding failed).
UINT CheckWicDecode(IWICImagingFactory* factory, const std::wstring& path, int expectW, int expectH, bool requireOurs) {
    wprintf(L"\nOpening %ls through WIC (as Paint, Photo Viewer and Office do)\n", path.c_str());
    auto t0 = std::chrono::steady_clock::now();
    Com<IWICBitmapDecoder> decoder;
    HRESULT hr = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand,
                                                    &decoder);
    if (FAILED(hr)) {
        Fail(L"Windows could not find a decoder for this file (" + Hr(hr) + L")");
        return 0;
    }

    Com<IWICBitmapDecoderInfo> dinfo;
    CLSID used = {};
    wchar_t name[256] = L"(unknown)";
    UINT n = 0;
    if (SUCCEEDED(decoder->GetDecoderInfo(&dinfo))) {
        dinfo->GetCLSID(&used);
        dinfo->GetFriendlyName(256, name, &n);
    }
    if (used == CLSID_FreeHeicWicDecoder) Pass(L"Windows picked the FreeHEIC decoder");
    else if (requireOurs) Fail(std::wstring(L"Windows picked a different decoder: ") + name);
    else Warn(std::wstring(L"Windows picked a different decoder: ") + name);

    Com<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr)) {
        Fail(L"The chosen decoder could not decode the photo (" + Hr(hr) + L")");
        return 0;
    }
    UINT w = 0, h = 0;
    frame->GetSize(&w, &h);

    // Pull every pixel through a format converter, like a real app would.
    Com<IWICFormatConverter> conv;
    hr = factory->CreateFormatConverter(&conv);
    if (SUCCEEDED(hr))
        hr = conv->Initialize(frame.p, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                              WICBitmapPaletteTypeCustom);
    std::vector<BYTE> pixels(static_cast<size_t>(w) * h * 4);
    if (SUCCEEDED(hr)) hr = conv->CopyPixels(nullptr, w * 4, static_cast<UINT>(pixels.size()), pixels.data());
    if (FAILED(hr)) {
        Fail(L"Reading pixels failed (" + Hr(hr) + L")");
        return 0;
    }
    wchar_t msg[128];
    swprintf(msg, 128, L"Decoded %ux%u pixels in %.0f ms", w, h, MsSince(t0));
    Pass(msg);
    if (expectW > 0 && (int(w) != expectW || int(h) != expectH)) {
        swprintf(msg, 128, L"Expected %dx%d (rotation not applied?)", expectW, expectH);
        Fail(msg);
    }

    // Cropped reads must work too (thumbnails and tiles use them).
    if (w >= 4 && h >= 4) {
        WICRect r = {INT(w / 4), INT(h / 4), INT(w / 2), INT(h / 2)};
        std::vector<BYTE> part(static_cast<size_t>(r.Width) * r.Height * 4);
        hr = frame->CopyPixels(&r, r.Width * 4, static_cast<UINT>(part.size()), part.data());
        if (FAILED(hr)) Fail(L"Reading a rectangle of pixels failed (" + Hr(hr) + L")");
    }
    return w > h ? w : h;
}

// ------------------------------------------------------------ thumbnails

// imageLongest: longest side of the photo, if known (0 = unknown).
void CheckThumbnail(const std::wstring& path, UINT imageLongest) {
    wprintf(L"\nFile Explorer thumbnails\n");
    const std::wstring ours = Guid(CLSID_FreeHeicThumbnailProvider);
    const std::wstring slot = L"\\ShellEx\\" FREEHEIC_SHELLEX_THUMBNAIL;
    std::wstring handler = ReadClassesRoot(L".heic" + slot, nullptr);
    if (handler.empty()) handler = ReadClassesRoot(L"SystemFileAssociations\\.heic" + slot, nullptr);

    if (_wcsicmp(handler.c_str(), ours.c_str()) == 0) Pass(L"FreeHEIC is the thumbnail handler for .heic");
    else if (handler.empty()) Fail(L"No thumbnail handler registered for .heic");
    else Warn(L"Another thumbnail handler is registered for .heic: " + handler);

    if (path.empty()) return;

    IThumbnailProvider* provider = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_FreeHeicThumbnailProvider, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IThumbnailProvider_, reinterpret_cast<void**>(&provider));
    if (FAILED(hr)) {
        Fail(L"Could not load the FreeHEIC thumbnail handler (" + Hr(hr) + L")");
        return;
    }
    IInitializeWithStream* init = nullptr;
    IStream* stream = nullptr;
    hr = provider->QueryInterface(IID_IInitializeWithStream_, reinterpret_cast<void**>(&init));
    if (SUCCEEDED(hr)) hr = SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr, &stream);
    if (SUCCEEDED(hr)) hr = init->Initialize(stream, STGM_READ);
    HBITMAP bmp = nullptr;
    WTS_ALPHATYPE alpha = WTSAT_UNKNOWN;
    auto t0 = std::chrono::steady_clock::now();
    if (SUCCEEDED(hr)) hr = provider->GetThumbnail(256, &bmp, &alpha);
    if (SUCCEEDED(hr) && bmp) {
        BITMAP bm = {};
        GetObjectW(bmp, sizeof(bm), &bm);
        wchar_t msg[128];
        swprintf(msg, 128, L"Made a %ldx%ld thumbnail in %.0f ms", bm.bmWidth, bm.bmHeight, MsSince(t0));
        // Fits in 256x256; smaller photos are not enlarged.
        const LONG longest = bm.bmWidth > bm.bmHeight ? bm.bmWidth : bm.bmHeight;
        const LONG expected = imageLongest ? LONG(imageLongest < 256 ? imageLongest : 256) : longest;
        if (longest <= 256 && longest == expected) Pass(msg);
        else Fail(std::wstring(msg) + L" (wrong size)");
        DeleteObject(bmp);
    } else {
        Fail(L"Thumbnail failed (" + Hr(hr) + L")");
    }
    if (stream) stream->Release();
    if (init) init->Release();
    provider->Release();
}

// ------------------------------------------------------------------ video

void CheckVideoRegistration(bool requireOurs) {
    wprintf(L"\nVideo decoder (Media Foundation)\n");
    MFT_REGISTER_TYPE_INFO input = {MFMediaType_Video, MFVideoFormat_HEVC};
    IMFActivate** activates = nullptr;
    UINT32 count = 0;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_ALL | MFT_ENUM_FLAG_SORTANDFILTER, &input,
                           nullptr, &activates, &count);
    if (FAILED(hr)) {
        Fail(L"Could not list video decoders (" + Hr(hr) + L")");
        return;
    }
    bool found = false;
    for (UINT32 i = 0; i < count; ++i) {
        CLSID clsid = {};
        activates[i]->GetGUID(MFT_TRANSFORM_CLSID_Attribute, &clsid);
        WCHAR* name = nullptr;
        UINT32 len = 0;
        activates[i]->GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &name, &len);
        if (clsid == CLSID_FreeHevcDecoderMft) {
            found = true;
            if (i == 0) Pass(L"FreeHEIC HEVC decoder is registered and is the first choice");
            else Info(L"FreeHEIC HEVC decoder is registered; Windows prefers another one listed above it");
        } else {
            Info(std::wstring(L"Other HEVC decoder: ") + (name ? name : L"(unnamed)"));
        }
        CoTaskMemFree(name);
        activates[i]->Release();
    }
    CoTaskMemFree(activates);
    if (!found) {
        if (requireOurs) Fail(L"FreeHEIC HEVC decoder is not registered. Reinstall FreeHEIC.");
        else Warn(L"FreeHEIC HEVC decoder is not registered (optional component)");
    }
}

void CheckVideoDecode(const std::wstring& path, int expectFrames, bool requireOurs) {
    wprintf(L"\nPlaying %ls through Media Foundation\n", path.c_str());
    Com<IMFAttributes> attrs;
    MFCreateAttributes(&attrs, 1);
    if (attrs) attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, FALSE);

    Com<IMFSourceReader> reader;
    HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), attrs.p, &reader);
    if (FAILED(hr)) {
        Fail(L"Could not open the video (" + Hr(hr) + L")");
        return;
    }
    const DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    Com<IMFMediaType> nv12;
    MFCreateMediaType(&nv12);
    nv12->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    nv12->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    hr = reader->SetCurrentMediaType(stream, nullptr, nv12.p);
    if (FAILED(hr)) {
        Fail(L"No HEVC decoder could be connected (" + Hr(hr) + L")");
        return;
    }

    // Which decoder did Media Foundation insert?
    Com<IMFSourceReaderEx> readerEx;
    if (SUCCEEDED(reader->QueryInterface(__uuidof(IMFSourceReaderEx), reinterpret_cast<void**>(&readerEx)))) {
        GUID category = {};
        Com<IMFTransform> mft;
        if (SUCCEEDED(readerEx->GetTransformForStream(stream, 0, &category, &mft))) {
            Com<IMFAttributes> mftAttrs;
            CLSID clsid = {};
            if (SUCCEEDED(mft->GetAttributes(&mftAttrs))) mftAttrs->GetGUID(MFT_TRANSFORM_CLSID_Attribute, &clsid);
            if (clsid == CLSID_FreeHevcDecoderMft) Pass(L"Windows picked the FreeHEIC HEVC decoder");
            else if (requireOurs) Fail(L"Windows picked a different HEVC decoder");
            else Info(L"Windows picked a different HEVC decoder");
        }
    }

    int frames = 0;
    auto t0 = std::chrono::steady_clock::now();
    UINT32 w = 0, h = 0;
    for (;;) {
        DWORD flags = 0;
        LONGLONG ts = 0;
        Com<IMFSample> sample;
        hr = reader->ReadSample(stream, 0, nullptr, &flags, &ts, &sample);
        if (FAILED(hr)) {
            Fail(L"Decoding stopped with an error (" + Hr(hr) + L")");
            return;
        }
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
            Com<IMFMediaType> t;
            if (SUCCEEDED(reader->GetCurrentMediaType(stream, &t))) MFGetAttributeSize(t.p, MF_MT_FRAME_SIZE, &w, &h);
        }
        if (sample) ++frames;
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    if (w == 0) {
        Com<IMFMediaType> t;
        if (SUCCEEDED(reader->GetCurrentMediaType(stream, &t))) MFGetAttributeSize(t.p, MF_MT_FRAME_SIZE, &w, &h);
    }
    const double ms = MsSince(t0);
    wchar_t msg[160];
    swprintf(msg, 160, L"Decoded %d frames of %ux%u in %.0f ms (%.0f fps)", frames, w, h, ms,
             ms > 0 ? frames * 1000.0 / ms : 0.0);
    if (frames > 0) Pass(msg); else Fail(msg);
    if (expectFrames > 0 && frames != expectFrames) {
        swprintf(msg, 160, L"Expected %d frames", expectFrames);
        Fail(msg);
    }
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring photo, video;
    int expectW = 0, expectH = 0, expectFrames = 0;
    bool requireOurs = false;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--video" && i + 1 < argc) video = argv[++i];
        else if (a == L"--expect-size" && i + 1 < argc) swscanf(argv[++i], L"%dx%d", &expectW, &expectH);
        else if (a == L"--expect-frames" && i + 1 < argc) expectFrames = _wtoi(argv[++i]);
        else if (a == L"--require-ours") requireOurs = true;
        else if (a == L"--help" || a == L"/?") {
            wprintf(L"Usage: FreeHeicCheck [photo.heic] [--video clip.mp4] [--expect-size WxH]\n"
                    L"                     [--expect-frames N] [--require-ours]\n");
            return 0;
        } else photo = a;
    }

    wprintf(L"FreeHEIC installation check\n");
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    // mfplat.dll is delay-loaded (see CMakeLists.txt): Windows "N" editions
    // don't have it, and the photo checks must still run there.
    HMODULE mfplat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const bool haveMf = mfplat && SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_FULL));

    {
        UINT imageLongest = 0;
        Com<IWICImagingFactory> factory;
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                      reinterpret_cast<void**>(&factory));
        if (FAILED(hr)) {
            Fail(L"Windows Imaging Component is unavailable (" + Hr(hr) + L")");
        } else {
            CheckWicRegistration(factory.p);
            if (!photo.empty()) imageLongest = CheckWicDecode(factory.p, photo, expectW, expectH, requireOurs);
        }
        CheckThumbnail(photo, imageLongest);
        if (haveMf) {
            CheckVideoRegistration(requireOurs);
            if (!video.empty()) CheckVideoDecode(video, expectFrames, requireOurs);
        } else {
            wprintf(L"\nVideo decoder (Media Foundation)\n");
            Warn(L"Media Foundation is not available, so video playback can't be checked. On Windows \"N\" "
                 L"editions, install the Media Feature Pack (Settings > Apps > Optional features).");
        }
    }

    if (haveMf) MFShutdown();
    if (mfplat) FreeLibrary(mfplat);
    CoUninitialize();

    wprintf(L"\n%ls: %d failure(s), %d warning(s)\n", g_failures ? L"PROBLEMS FOUND" : L"ALL GOOD", g_failures,
            g_warnings);

    // Started by double-click (e.g. from the Start menu)? Keep the window open.
    DWORD processes[2];
    if (GetConsoleProcessList(processes, 2) <= 1) {
        wprintf(L"\nPress Enter to close this window.");
        (void)getwchar();
    }
    return g_failures ? 1 : 0;
}
