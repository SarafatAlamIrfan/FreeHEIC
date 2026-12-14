// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "com_util.h"

#include <shlobj.h>

namespace freeheic {

std::atomic<long> g_moduleRefs{0};
HMODULE g_module = nullptr;

namespace {

const wchar_t kClassesRoot[] = L"SOFTWARE\\Classes\\";

std::wstring Full(const std::wstring& subkey) { return kClassesRoot + subkey; }

HRESULT SetValue(const std::wstring& subkey, const wchar_t* name, DWORD type, const void* data, DWORD size) {
    HKEY key = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, Full(subkey).c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                              KEY_SET_VALUE, nullptr, &key, nullptr);
    if (rc != ERROR_SUCCESS) return HRESULT_FROM_WIN32(rc);
    rc = RegSetValueExW(key, name, 0, type, static_cast<const BYTE*>(data), size);
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(rc);
}

}  // namespace

std::wstring GuidToString(REFGUID guid) {
    wchar_t buf[64] = {};
    StringFromGUID2(guid, buf, 64);
    return buf;
}

std::wstring ModulePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(g_module, &path[0], static_cast<DWORD>(path.size()));
        if (n == 0) return std::wstring();
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

HRESULT RegSetString(const std::wstring& subkey, const wchar_t* name, const std::wstring& value) {
    return SetValue(subkey, name, REG_SZ, value.c_str(), static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

HRESULT RegSetDword(const std::wstring& subkey, const wchar_t* name, DWORD value) {
    return SetValue(subkey, name, REG_DWORD, &value, sizeof(value));
}

HRESULT RegSetBinary(const std::wstring& subkey, const wchar_t* name, const void* data, DWORD size) {
    return SetValue(subkey, name, REG_BINARY, data, size);
}

HRESULT RegDeleteKeyTree(const std::wstring& subkey) {
    LONG rc = RegDeleteTreeW(HKEY_LOCAL_MACHINE, Full(subkey).c_str());
    if (rc == ERROR_FILE_NOT_FOUND) return S_OK;
    if (rc != ERROR_SUCCESS) return HRESULT_FROM_WIN32(rc);
    // RegDeleteTree leaves the (now empty) key itself.
    rc = RegDeleteKeyW(HKEY_LOCAL_MACHINE, Full(subkey).c_str());
    return (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND) ? S_OK : HRESULT_FROM_WIN32(rc);
}

HRESULT RegDeleteValueIfPresent(const std::wstring& subkey, const wchar_t* name) {
    HKEY key = nullptr;
    LONG rc = RegOpenKeyExW(HKEY_LOCAL_MACHINE, Full(subkey).c_str(), 0, KEY_SET_VALUE, &key);
    if (rc == ERROR_FILE_NOT_FOUND) return S_OK;
    if (rc != ERROR_SUCCESS) return HRESULT_FROM_WIN32(rc);
    rc = RegDeleteValueW(key, name);
    RegCloseKey(key);
    return (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND) ? S_OK : HRESULT_FROM_WIN32(rc);
}

std::wstring RegGetString(const std::wstring& subkey, const wchar_t* name) {
    wchar_t buf[512] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t);
    LONG rc = RegGetValueW(HKEY_LOCAL_MACHINE, Full(subkey).c_str(), name, RRF_RT_REG_SZ, nullptr, buf, &size);
    return rc == ERROR_SUCCESS ? std::wstring(buf) : std::wstring();
}

HRESULT RegisterInprocServer(REFCLSID clsid, const std::wstring& friendlyName, const wchar_t* threadingModel) {
    const std::wstring key = L"CLSID\\" + GuidToString(clsid);
    HRESULT hr = RegSetString(key, nullptr, friendlyName);
    if (SUCCEEDED(hr)) hr = RegSetString(key + L"\\InProcServer32", nullptr, ModulePath());
    if (SUCCEEDED(hr)) hr = RegSetString(key + L"\\InProcServer32", L"ThreadingModel", threadingModel);
    return hr;
}

HRESULT UnregisterInprocServer(REFCLSID clsid) {
    return RegDeleteKeyTree(L"CLSID\\" + GuidToString(clsid));
}

void NotifyAssociationsChanged() {
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

}  // namespace freeheic
