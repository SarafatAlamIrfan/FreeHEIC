// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// heic2jpg.exe - converts HEIC/HEIF photos to JPEG next to the original.
// Used by the "Convert to JPG" right-click menu entry, and usable from a
// command prompt:
//
//   heic2jpg [--quality 1-100] [--overwrite] [--quiet] file1.heic [file2.heic ...]
//   heic2jpg [options] C:\Photos       converts every .heic/.heif/.hif in a folder,
//                                      skipping photos that already have a .jpg
//
// The JPEG keeps the photo's EXIF data (date, camera, GPS) and colour profile.
// Rotation is applied to the pixels, so the EXIF orientation is reset to 1.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>

#include "../common/heic_image.h"
#include "../common/jpeg_exif.h"

#include <algorithm>
#include <cwchar>
#include <string>
#include <vector>

using namespace freeheic;

namespace {

template <class T>
struct Com {
    T* p = nullptr;
    ~Com() { if (p) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};

bool ReadFileBytes(const std::wstring& path, std::vector<uint8_t>* out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < (1ll << 30);
    if (ok) {
        out->resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        ok = ReadFile(h, out->data(), static_cast<DWORD>(out->size()), &read, nullptr) && read == out->size();
    }
    CloseHandle(h);
    return ok;
}

bool WriteFileBytes(const std::wstring& path, const std::vector<uint8_t>& data, bool overwrite, const FILETIME* mtime) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, overwrite ? CREATE_ALWAYS : CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) && written == data.size();
    if (ok && mtime) SetFileTime(h, nullptr, nullptr, mtime);  // keep the photo's date in Explorer
    CloseHandle(h);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

bool FileExists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool IsDirectory(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool HasHeicExtension(const std::wstring& name) {
    const size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    const std::wstring ext = name.substr(dot);
    return _wcsicmp(ext.c_str(), L".heic") == 0 || _wcsicmp(ext.c_str(), L".heif") == 0 ||
           _wcsicmp(ext.c_str(), L".hif") == 0;
}

std::wstring JpgPathFor(const std::wstring& input) {
    const size_t slash = input.find_last_of(L"\\/");
    const size_t dot = input.find_last_of(L'.');
    const bool hasExt = dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash);
    return (hasExt ? input.substr(0, dot) : input) + L".jpg";
}

// All HEIC files directly inside `folder` (not recursive), sorted by name.
std::vector<std::wstring> ListHeicFiles(const std::wstring& folder) {
    std::vector<std::wstring> result;
    std::wstring base = folder;
    if (!base.empty() && base.back() != L'\\' && base.back() != L'/') base += L'\\';
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((base + L"*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return result;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && HasHeicExtension(fd.cFileName))
            result.push_back(base + fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(result.begin(), result.end());
    return result;
}

// "C:\pics\IMG_1.heic" -> "C:\pics\IMG_1.jpg", or "IMG_1 (2).jpg" if taken.
std::wstring OutputPathFor(const std::wstring& input, bool overwrite) {
    std::wstring candidate = JpgPathFor(input);
    if (overwrite || !FileExists(candidate)) return candidate;
    const std::wstring base = candidate.substr(0, candidate.size() - 4);
    for (int i = 2; i < 10000; ++i) {
        candidate = base + L" (" + std::to_wstring(i) + L").jpg";
        if (!FileExists(candidate)) return candidate;
    }
    return std::wstring();
}

HRESULT EncodeJpeg(IWICImagingFactory* factory, const BgraImage& image, const std::vector<uint8_t>& icc, float quality,
                   std::vector<uint8_t>* out) {
    // JPEG has no alpha: flatten onto white and drop to 24-bit BGR.
    const UINT stride = image.width * 3;
    std::vector<BYTE> bgr(static_cast<size_t>(stride) * image.height);
    for (size_t i = 0, n = size_t(image.width) * image.height; i < n; ++i) {
        const uint8_t* s = &image.pixels[i * 4];
        BYTE* d = &bgr[i * 3];
        const unsigned a = image.hasAlpha ? s[3] : 255;
        for (int c = 0; c < 3; ++c) d[c] = BYTE((s[c] * a + 255 * (255 - a) + 127) / 255);
    }

    Com<IStream> stream;
    HRESULT hr = CreateStreamOnHGlobal(nullptr, TRUE, &stream);
    Com<IWICBitmapEncoder> encoder;
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.p, WICBitmapEncoderNoCache);

    Com<IWICBitmapFrameEncode> frame;
    Com<IPropertyBag2> props;
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &props);
    if (SUCCEEDED(hr)) {
        PROPBAG2 option = {};
        option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_R4;
        value.fltVal = quality;
        props->Write(1, &option, &value);
        hr = frame->Initialize(props.p);
    }
    if (SUCCEEDED(hr)) hr = frame->SetSize(image.width, image.height);
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
    if (SUCCEEDED(hr) && format != GUID_WICPixelFormat24bppBGR) hr = WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT;

    if (SUCCEEDED(hr) && !icc.empty()) {
        Com<IWICColorContext> color;
        if (SUCCEEDED(factory->CreateColorContext(&color)) &&
            SUCCEEDED(color->InitializeFromMemory(icc.data(), static_cast<UINT>(icc.size())))) {
            IWICColorContext* contexts[] = {color.p};
            frame->SetColorContexts(1, contexts);  // optional; ignore failure
        }
    }

    if (SUCCEEDED(hr)) hr = frame->WritePixels(image.height, stride, static_cast<UINT>(bgr.size()), bgr.data());
    if (SUCCEEDED(hr)) hr = frame->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    if (FAILED(hr)) return hr;

    HGLOBAL global = nullptr;
    hr = GetHGlobalFromStream(stream.p, &global);
    if (FAILED(hr)) return hr;
    STATSTG stat = {};
    hr = stream->Stat(&stat, STATFLAG_NONAME);
    if (FAILED(hr)) return hr;
    const BYTE* bytes = static_cast<const BYTE*>(GlobalLock(global));
    if (!bytes) return E_FAIL;
    out->assign(bytes, bytes + stat.cbSize.QuadPart);
    GlobalUnlock(global);
    return S_OK;
}

std::wstring Widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

std::wstring FileName(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

bool Convert(IWICImagingFactory* factory, const std::wstring& input, float quality, bool overwrite,
             std::wstring* error) {
    std::vector<uint8_t> data;
    if (!ReadFileBytes(input, &data)) { *error = L"could not read the file"; return false; }

    HeicFile file;
    std::string err;
    if (!file.Open(data.data(), data.size(), &err)) { *error = Widen(err); return false; }
    BgraImage image;
    if (!file.DecodePrimary(&image, &err)) { *error = Widen(err); return false; }

    std::vector<uint8_t> jpeg;
    HRESULT hr = EncodeJpeg(factory, image, file.GetIccProfile(), quality, &jpeg);
    if (FAILED(hr)) {
        wchar_t buf[64];
        swprintf(buf, 64, L"JPEG encoding failed (0x%08lX)", static_cast<unsigned long>(hr));
        *error = buf;
        return false;
    }
    std::vector<uint8_t> exif = file.GetExifForReencoding();
    if (!exif.empty()) InsertExifIntoJpeg(jpeg, exif);  // too-large EXIF is skipped

    FILETIME mtime = {};
    bool haveTime = false;
    WIN32_FILE_ATTRIBUTE_DATA attrs;
    if (GetFileAttributesExW(input.c_str(), GetFileExInfoStandard, &attrs)) {
        mtime = attrs.ftLastWriteTime;
        haveTime = true;
    }

    const std::wstring output = OutputPathFor(input, overwrite);
    if (output.empty() || !WriteFileBytes(output, jpeg, overwrite, haveTime ? &mtime : nullptr)) {
        *error = L"could not write " + FileName(output.empty() ? input : output);
        return false;
    }
    return true;
}

// Shows the standard Windows progress dialog for longer batches.
class Progress {
public:
    explicit Progress(size_t total) : total_(total) {
        if (total_ < 3) return;  // not worth a window
        if (FAILED(CoCreateInstance(CLSID_ProgressDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IProgressDialog,
                                    reinterpret_cast<void**>(&dialog_))))
            return;
        dialog_->SetTitle(L"FreeHEIC");
        dialog_->SetLine(1, L"Converting photos to JPG", FALSE, nullptr);
        dialog_->SetCancelMsg(L"Stopping after the current photo...", nullptr);
        dialog_->StartProgressDialog(nullptr, nullptr, PROGDLG_NORMAL | PROGDLG_AUTOTIME, nullptr);
    }
    ~Progress() {
        if (dialog_) {
            dialog_->StopProgressDialog();
            dialog_->Release();
        }
    }
    void Update(size_t done, const std::wstring& file) {
        if (!dialog_) return;
        dialog_->SetLine(2, FileName(file).c_str(), TRUE, nullptr);
        dialog_->SetProgress64(done, total_);
    }
    bool Cancelled() const { return dialog_ && dialog_->HasUserCancelled(); }

private:
    size_t total_;
    IProgressDialog* dialog_ = nullptr;
};

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    float quality = 0.92f;
    bool overwrite = false, quiet = false;
    std::vector<std::wstring> args;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--quality" && i + 1 < argc) {
            int q = _wtoi(argv[++i]);
            if (q >= 1 && q <= 100) quality = q / 100.0f;
        } else if (a == L"--overwrite") {
            overwrite = true;
        } else if (a == L"--quiet") {
            quiet = true;
        } else {
            args.push_back(a);
        }
    }
    LocalFree(argv);

    if (args.empty()) {
        if (!quiet)
            MessageBoxW(nullptr,
                        L"Usage: heic2jpg [--quality 1-100] [--overwrite] [--quiet] <photo.heic or folder> ...\n\n"
                        L"Or right-click .heic files or a folder in File Explorer and choose \"Convert to JPG\".",
                        L"FreeHEIC", MB_ICONINFORMATION);
        return 2;
    }

    // Expand folders. Photos found in a folder that already have a JPG next to
    // them are skipped, so converting a folder twice doesn't duplicate files.
    struct Job { std::wstring path; bool fromFolder; };
    std::vector<Job> jobs;
    bool anyFolder = false;
    for (const auto& a : args) {
        if (IsDirectory(a)) {
            anyFolder = true;
            for (auto& f : ListHeicFiles(a)) jobs.push_back({f, true});
        } else {
            jobs.push_back({a, false});
        }
    }
    if (jobs.empty()) {
        if (!quiet) MessageBoxW(nullptr, L"There are no HEIC photos in this folder.", L"FreeHEIC", MB_ICONINFORMATION);
        return 0;
    }

    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory,
                                  reinterpret_cast<void**>(&factory));
    if (FAILED(hr)) {
        CoUninitialize();
        return 1;
    }

    std::wstring failures;
    int failed = 0, converted = 0, skipped = 0;
    bool cancelled = false;
    {
        Progress progress(jobs.size());
        for (size_t i = 0; i < jobs.size(); ++i) {
            if (progress.Cancelled()) { cancelled = true; break; }
            const Job& job = jobs[i];
            progress.Update(i, job.path);
            if (job.fromFolder && !overwrite && FileExists(JpgPathFor(job.path))) {
                ++skipped;
                continue;
            }
            std::wstring error;
            bool ok = false;
            try {
                ok = Convert(factory, job.path, quality, overwrite, &error);
            } catch (...) {
                error = L"not enough memory";
            }
            if (ok) {
                ++converted;
            } else {
                ++failed;
                if (failed <= 10) failures += FileName(job.path) + L": " + error + L"\n";
            }
        }
        progress.Update(jobs.size(), L"");
    }
    factory->Release();
    CoUninitialize();

    if (!quiet) {
        if (failed) {
            if (failed > 10) failures += L"...and " + std::to_wstring(failed - 10) + L" more\n";
            MessageBoxW(nullptr, (L"Some photos could not be converted:\n\n" + failures).c_str(), L"FreeHEIC",
                        MB_ICONWARNING);
        } else if (anyFolder || cancelled) {
            std::wstring msg = L"Converted " + std::to_wstring(converted) + (converted == 1 ? L" photo" : L" photos") + L" to JPG.";
            if (skipped) msg += L"\n" + std::to_wstring(skipped) + L" already had a JPG and were skipped.";
            if (cancelled) msg += L"\nStopped before the end because you cancelled.";
            MessageBoxW(nullptr, msg.c_str(), L"FreeHEIC", MB_ICONINFORMATION);
        }
    }
    return failed ? 1 : 0;
}
