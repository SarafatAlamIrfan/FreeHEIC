// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Minimal COM plumbing shared by the in-process servers (no ATL/WRL so the
// code also builds with MinGW).

#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <unknwn.h>

#include <atomic>
#include <new>
#include <string>

namespace freeheic {

// Count of live objects and server locks; drives DllCanUnloadNow.
extern std::atomic<long> g_moduleRefs;
extern HMODULE g_module;

inline void ModuleAddRef() { ++g_moduleRefs; }
inline void ModuleRelease() { --g_moduleRefs; }

// Smart pointer for COM interfaces.
template <class T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr& o) : p_(o.p_) { if (p_) p_->AddRef(); }
    ComPtr(ComPtr&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~ComPtr() { Reset(); }
    ComPtr& operator=(const ComPtr& o) {
        if (this != &o) { Reset(); p_ = o.p_; if (p_) p_->AddRef(); }
        return *this;
    }
    ComPtr& operator=(ComPtr&& o) noexcept {
        if (this != &o) { Reset(); p_ = o.p_; o.p_ = nullptr; }
        return *this;
    }
    void Reset() { if (p_) { p_->Release(); p_ = nullptr; } }
    void Attach(T* p) { Reset(); p_ = p; }
    T* Detach() { T* p = p_; p_ = nullptr; return p; }
    T* Get() const { return p_; }
    T** ReleaseAndGetAddressOf() { Reset(); return &p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
    // Stores a new reference in *out.
    void CopyTo(T** out) const { *out = p_; if (p_) p_->AddRef(); }

private:
    T* p_ = nullptr;
};

// Generic class factory: T must have a default constructor and implement
// IUnknown with a reference count starting at 1.
template <class T>
class ClassFactory final : public IClassFactory {
public:
    ClassFactory() { ModuleAddRef(); }
    ~ClassFactory() { ModuleRelease(); }

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++refs_; }
    STDMETHODIMP_(ULONG) Release() override {
        long r = --refs_;
        if (r == 0) delete this;
        return r;
    }
    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        T* obj = new (std::nothrow) T();
        if (!obj) return E_OUTOFMEMORY;
        HRESULT hr = obj->QueryInterface(riid, ppv);
        obj->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL lock) override {
        if (lock) ModuleAddRef(); else ModuleRelease();
        return S_OK;
    }

private:
    std::atomic<long> refs_{1};
};

template <class T>
HRESULT CreateClassFactory(REFIID riid, void** ppv) {
    auto* factory = new (std::nothrow) ClassFactory<T>();
    if (!factory) return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

// --- Registry helpers ---
// All subkeys are relative to HKEY_LOCAL_MACHINE\SOFTWARE\Classes, i.e. the
// machine-wide part of HKEY_CLASSES_ROOT. A name of nullptr means the default value.

std::wstring GuidToString(REFGUID guid);
std::wstring ModulePath();

HRESULT RegSetString(const std::wstring& subkey, const wchar_t* name, const std::wstring& value);
HRESULT RegSetDword(const std::wstring& subkey, const wchar_t* name, DWORD value);
HRESULT RegSetBinary(const std::wstring& subkey, const wchar_t* name, const void* data, DWORD size);
// Deletes a key and everything below it; a missing key is not an error.
HRESULT RegDeleteKeyTree(const std::wstring& subkey);
// Deletes a single value; a missing value is not an error.
HRESULT RegDeleteValueIfPresent(const std::wstring& subkey, const wchar_t* name);
// Reads a string value; returns an empty string on failure.
std::wstring RegGetString(const std::wstring& subkey, const wchar_t* name);

// Registers an in-process COM server for `clsid` pointing at this DLL.
HRESULT RegisterInprocServer(REFCLSID clsid, const std::wstring& friendlyName, const wchar_t* threadingModel);
HRESULT UnregisterInprocServer(REFCLSID clsid);

// Tells Explorer that file associations changed so thumbnails refresh.
void NotifyAssociationsChanged();

}  // namespace freeheic
