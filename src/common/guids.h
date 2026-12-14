// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later
//
// Every GUID FreeHEIC owns or registers against, in one place.

#pragma once

#include <windows.h>

namespace freeheic {

// ---- GUIDs owned by FreeHEIC (never change these once released) ----

// WIC decoder component.
// {56D452EB-3ECD-491F-A335-C82982CD5F1B}
constexpr GUID CLSID_FreeHeicWicDecoder = {0x56d452eb, 0x3ecd, 0x491f, {0xa3, 0x35, 0xc8, 0x29, 0x82, 0xcd, 0x5f, 0x1b}};

// Vendor id reported to WIC.
// {EF34F81B-595D-4966-B37C-7D48B2DFC61B}
constexpr GUID GUID_FreeHeicVendor = {0xef34f81b, 0x595d, 0x4966, {0xb3, 0x7c, 0x7d, 0x48, 0xb2, 0xdf, 0xc6, 0x1b}};

// Explorer thumbnail provider.
// {A8D4F638-2227-4004-8049-5A3F8130E701}
constexpr GUID CLSID_FreeHeicThumbnailProvider = {0xa8d4f638, 0x2227, 0x4004, {0x80, 0x49, 0x5a, 0x3f, 0x81, 0x30, 0xe7, 0x01}};

// Media Foundation HEVC video decoder.
// {0EC02B38-92C2-4872-A086-F8FFEBE1F5AE}
constexpr GUID CLSID_FreeHevcDecoderMft = {0x0ec02b38, 0x92c2, 0x4872, {0xa0, 0x86, 0xf8, 0xff, 0xeb, 0xe1, 0xf5, 0xae}};

// ---- Well-known Windows GUIDs (defined here so MinGW and old SDKs agree) ----

// Microsoft's container format id for HEIF. Reusing it lets apps that ask WIC
// for "a HEIF decoder" find ours too.
// {E1E62521-6787-405B-A339-500715B5763F}
constexpr GUID GUID_ContainerFormatHeif_ = {0xe1e62521, 0x6787, 0x405b, {0xa3, 0x39, 0x50, 0x07, 0x15, 0xb5, 0x76, 0x3f}};

// WIC "bitmap decoders" component category.
// {7ED96837-96F0-4812-B211-F13C24117ED3}
constexpr GUID CATID_WICBitmapDecoders_ = {0x7ed96837, 0x96f0, 0x4812, {0xb2, 0x11, 0xf1, 0x3c, 0x24, 0x11, 0x7e, 0xd3}};

// Shell interfaces, defined here because not every import library exports them.
constexpr IID IID_IThumbnailProvider_ = {0xe357fccd, 0xa995, 0x4576, {0xb0, 0x1f, 0x23, 0x46, 0x30, 0x15, 0x4e, 0x96}};
constexpr IID IID_IInitializeWithStream_ = {0xb824b49d, 0x22ac, 0x4161, {0xac, 0x8a, 0x99, 0x16, 0xe8, 0xfa, 0x3f, 0x7f}};

}  // namespace freeheic

// Shell extension handler slots (used as registry key names).
#define FREEHEIC_SHELLEX_THUMBNAIL L"{e357fccd-a995-4576-b01f-234630154e96}"
#define FREEHEIC_SHELLEX_PREVIEW L"{8895b1c6-b41f-4c1c-a562-0d564250836f}"
// "Windows Photo Viewer Image Preview" handler, which renders any WIC format.
#define FREEHEIC_WINDOWS_PHOTO_PREVIEW_HANDLER L"{FFE2A43C-56B9-4bf5-9A79-CC6D4285608A}"
