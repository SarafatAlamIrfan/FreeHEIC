// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Entry points of FreeHevcDecoder.dll, the Media Foundation H.265 decoder.
// Install with `regsvr32 FreeHevcDecoder.dll` (as administrator), remove with
// `regsvr32 /u FreeHevcDecoder.dll`.

#include "../common/com_util.h"
#include "../common/guids.h"
#include "hevc_mft.h"

#include <vector>

using namespace freeheic;

namespace {
const wchar_t kName[] = L"FreeHEIC HEVC Video Decoder";
}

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
    if (clsid == CLSID_FreeHevcDecoderMft) return CreateClassFactory<HevcDecoderMft>(riid, ppv);
    return CLASS_E_CLASSNOTAVAILABLE;
}

STDAPI DllCanUnloadNow() { return g_moduleRefs == 0 ? S_OK : S_FALSE; }

STDAPI DllRegisterServer() {
    HRESULT hr = RegisterInprocServer(CLSID_FreeHevcDecoderMft, kName, L"Both");
    if (FAILED(hr)) return hr;

    std::vector<MFT_REGISTER_TYPE_INFO> inputs;
    for (size_t i = 0; i < kHevcInputFourccCount; ++i)
        inputs.push_back({MFMediaType_Video, MakeVideoSubtype(kHevcInputFourccs[i])});
    MFT_REGISTER_TYPE_INFO output = {MFMediaType_Video, MFVideoFormat_NV12};

    hr = MFTRegister(CLSID_FreeHevcDecoderMft, MFT_CATEGORY_VIDEO_DECODER, const_cast<LPWSTR>(kName), 0,
                     static_cast<UINT32>(inputs.size()), inputs.data(), 1, &output, nullptr);
    if (FAILED(hr)) UnregisterInprocServer(CLSID_FreeHevcDecoderMft);
    return hr;
}

STDAPI DllUnregisterServer() {
    MFTUnregister(CLSID_FreeHevcDecoderMft);
    UnregisterInprocServer(CLSID_FreeHevcDecoderMft);
    return S_OK;
}
