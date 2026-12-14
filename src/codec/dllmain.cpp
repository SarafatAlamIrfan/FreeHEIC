// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Entry points of FreeHeicCodec.dll: the WIC decoder and the thumbnail handler.
// Install with `regsvr32 FreeHeicCodec.dll` (as administrator), remove with
// `regsvr32 /u FreeHeicCodec.dll`.

#include "../common/com_util.h"
#include "../common/guids.h"
#include "thumbnail_provider.h"
#include "wic_decoder.h"

#include <cstring>

#include <string>

using namespace freeheic;

namespace {

const wchar_t* const kExtensions[] = {L".heic", L".heif", L".hif"};
const wchar_t kVersion[] = L"1.0.0.0";

// Major brands that mark an HEVC-coded HEIF file. WIC matches these bytes at
// offset 4 ("ftyp" + brand) to pick a decoder; QueryCapability double-checks.
// Generic brands (mif1, msf1) are listed because Samsung and others use them
// as the major brand; QueryCapability rejects AVIF files that share them.
const char* const kBrands[] = {"heic", "heix", "heim", "heis", "hevc", "hevx", "hevm", "hevs",
                               "mif1", "msf1", "mif2", "miaf"};

const wchar_t kApprovedKey[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved";
const wchar_t kKindMapKey[] = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\KindMap";

HRESULT SetHklmString(const wchar_t* key, const wchar_t* name, const std::wstring& value) {
    LONG rc = RegSetKeyValueW(HKEY_LOCAL_MACHINE, key, name, REG_SZ, value.c_str(),
                              static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    return HRESULT_FROM_WIN32(rc);
}

void DeleteHklmValue(const wchar_t* key, const wchar_t* name) { RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, key, name); }

HRESULT RegisterWicDecoder() {
    const std::wstring clsid = GuidToString(CLSID_FreeHeicWicDecoder);
    const std::wstring key = L"CLSID\\" + clsid;

    HRESULT hr = RegisterInprocServer(CLSID_FreeHeicWicDecoder, L"FreeHEIC Decoder", L"Both");
    if (FAILED(hr)) return hr;

    struct { const wchar_t* name; std::wstring value; } strings[] = {
        {L"FriendlyName", L"FreeHEIC Decoder"},
        {L"Author", L"FreeHEIC contributors"},
        {L"Description", L"Open-source HEIC/HEIF image decoder (libheif + libde265)"},
        {L"Vendor", GuidToString(GUID_FreeHeicVendor)},
        {L"ContainerFormat", GuidToString(GUID_ContainerFormatHeif_)},
        {L"Version", kVersion},
        {L"SpecVersion", L"1.0.0.0"},
        {L"ColorManagementVersion", L"1.0.0.0"},
        {L"Date", L"2026-12-15"},
        {L"MimeTypes", L"image/heic,image/heif,image/heic-sequence,image/heif-sequence"},
        {L"FileExtensions", L".heic,.heif,.hif"},
    };
    for (const auto& s : strings) {
        hr = RegSetString(key, s.name, s.value);
        if (FAILED(hr)) return hr;
    }
    const wchar_t* flags[] = {L"SupportAnimation", L"SupportChromakey", L"SupportLossless", L"SupportMultiframe"};
    for (const wchar_t* f : flags) {
        hr = RegSetDword(key, f, 0);
        if (FAILED(hr)) return hr;
    }

    hr = RegSetString(key + L"\\Formats\\" + GuidToString(GUID_WICPixelFormat32bppBGRA), nullptr, L"");
    if (SUCCEEDED(hr)) hr = RegSetString(key + L"\\Formats\\" + GuidToString(GUID_WICPixelFormat32bppBGR), nullptr, L"");
    if (FAILED(hr)) return hr;

    // Patterns: bytes 4..11 must be "ftyp" + brand.
    int index = 0;
    for (const char* brand : kBrands) {
        BYTE pattern[8] = {'f', 't', 'y', 'p'};
        memcpy(pattern + 4, brand, 4);
        BYTE mask[8];
        memset(mask, 0xFF, sizeof(mask));
        const std::wstring pkey = key + L"\\Patterns\\" + std::to_wstring(index++);
        hr = RegSetDword(pkey, L"Position", 4);
        if (SUCCEEDED(hr)) hr = RegSetDword(pkey, L"Length", sizeof(pattern));
        if (SUCCEEDED(hr)) hr = RegSetBinary(pkey, L"Pattern", pattern, sizeof(pattern));
        if (SUCCEEDED(hr)) hr = RegSetBinary(pkey, L"Mask", mask, sizeof(mask));
        if (SUCCEEDED(hr)) hr = RegSetDword(pkey, L"EndOfStream", 0);
        if (FAILED(hr)) return hr;
    }

    // Announce the decoder in the WIC decoder category.
    const std::wstring instance = L"CLSID\\" + GuidToString(CATID_WICBitmapDecoders_) + L"\\Instance\\" + clsid;
    hr = RegSetString(instance, L"CLSID", clsid);
    if (SUCCEEDED(hr)) hr = RegSetString(instance, L"FriendlyName", L"FreeHEIC Decoder");
    return hr;
}

const wchar_t kPreviousValue[] = L"FreeHEIC.Previous";

// Points a ShellEx slot at `clsid`, remembering any other handler that was
// there so unregistration can put it back.
HRESULT TakeOverHandlerSlot(const std::wstring& key, const std::wstring& clsid) {
    const std::wstring current = RegGetString(key, nullptr);
    if (!current.empty() && _wcsicmp(current.c_str(), clsid.c_str()) != 0)
        RegSetString(key, kPreviousValue, current);
    return RegSetString(key, nullptr, clsid);
}

// Undoes TakeOverHandlerSlot if the slot still points at `clsid`.
void ReleaseHandlerSlot(const std::wstring& key, const std::wstring& clsid) {
    if (_wcsicmp(RegGetString(key, nullptr).c_str(), clsid.c_str()) != 0) return;
    const std::wstring previous = RegGetString(key, kPreviousValue);
    if (previous.empty()) {
        RegDeleteKeyTree(key);
    } else {
        RegSetString(key, nullptr, previous);
        RegDeleteValueIfPresent(key, kPreviousValue);
    }
}

HRESULT RegisterThumbnailProvider() {
    const std::wstring clsid = GuidToString(CLSID_FreeHeicThumbnailProvider);
    HRESULT hr = RegisterInprocServer(CLSID_FreeHeicThumbnailProvider, L"FreeHEIC Thumbnail Provider", L"Apartment");
    if (FAILED(hr)) return hr;
    // Run in the isolated thumbnail host process (the default), so a crash on a
    // malformed file can't take down Explorer.
    SetHklmString(kApprovedKey, clsid.c_str(), L"FreeHEIC Thumbnail Provider");

    for (const wchar_t* ext : kExtensions) {
        const std::wstring e = ext;
        // SystemFileAssociations applies regardless of which app owns the extension.
        hr = TakeOverHandlerSlot(L"SystemFileAssociations\\" + e + L"\\ShellEx\\" FREEHEIC_SHELLEX_THUMBNAIL, clsid);
        if (FAILED(hr)) return hr;
        // The extension key itself wins over SystemFileAssociations, so set it too.
        hr = TakeOverHandlerSlot(e + L"\\ShellEx\\" FREEHEIC_SHELLEX_THUMBNAIL, clsid);
        if (FAILED(hr)) return hr;

        // Preview pane: reuse Windows' own photo preview handler, which draws any
        // format that has a WIC decoder. Don't replace an existing handler.
        const std::wstring previewKey = e + L"\\ShellEx\\" FREEHEIC_SHELLEX_PREVIEW;
        if (RegGetString(previewKey, nullptr).empty())
            RegSetString(previewKey, nullptr, FREEHEIC_WINDOWS_PHOTO_PREVIEW_HANDLER);

        // Make Explorer treat these as pictures (Pictures library, "Kind" column).
        RegSetString(L"SystemFileAssociations\\" + e, L"PerceivedType", L"image");
        if (RegGetString(e, L"PerceivedType").empty()) RegSetString(e, L"PerceivedType", L"image");
        if (RegGetString(e, L"Content Type").empty())
            RegSetString(e, L"Content Type", e == L".heic" ? L"image/heic" : L"image/heif");
        SetHklmString(kKindMapKey, ext, L"picture");
    }
    return S_OK;
}

void UnregisterAll() {
    const std::wstring decoder = GuidToString(CLSID_FreeHeicWicDecoder);
    const std::wstring thumb = GuidToString(CLSID_FreeHeicThumbnailProvider);

    RegDeleteKeyTree(L"CLSID\\" + GuidToString(CATID_WICBitmapDecoders_) + L"\\Instance\\" + decoder);
    UnregisterInprocServer(CLSID_FreeHeicWicDecoder);
    UnregisterInprocServer(CLSID_FreeHeicThumbnailProvider);
    DeleteHklmValue(kApprovedKey, thumb.c_str());

    for (const wchar_t* ext : kExtensions) {
        const std::wstring e = ext;
        // Only remove handler entries that still point at us.
        const std::wstring keys[] = {L"SystemFileAssociations\\" + e + L"\\ShellEx\\" FREEHEIC_SHELLEX_THUMBNAIL,
                                     e + L"\\ShellEx\\" FREEHEIC_SHELLEX_THUMBNAIL};
        for (const auto& k : keys) ReleaseHandlerSlot(k, thumb);
        // The preview handler and PerceivedType are Windows' own and harmless
        // to leave; Windows itself registers them once its HEIF extension is installed.
    }
}

}  // namespace

extern "C" BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (clsid == CLSID_FreeHeicWicDecoder) return CreateClassFactory<HeicWicDecoder>(riid, ppv);
    if (clsid == CLSID_FreeHeicThumbnailProvider) return CreateClassFactory<HeicThumbnailProvider>(riid, ppv);
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow() { return g_moduleRefs == 0 ? S_OK : S_FALSE; }

STDAPI DllRegisterServer() {
    HRESULT hr = RegisterWicDecoder();
    if (SUCCEEDED(hr)) hr = RegisterThumbnailProvider();
    if (FAILED(hr)) {
        UnregisterAll();
        return hr;
    }
    NotifyAssociationsChanged();
    return S_OK;
}

STDAPI DllUnregisterServer() {
    UnregisterAll();
    NotifyAssociationsChanged();
    return S_OK;
}
