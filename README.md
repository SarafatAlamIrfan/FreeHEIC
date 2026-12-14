# FreeHEIC

**Free, open-source HEIC photo and HEVC (H.265) video support for Windows 10 and 11.**

iPhones and many Android phones save photos as `.heic`. Out of the box, Windows can't show them, and asks you to buy the *HEVC Video Extension* from the Microsoft Store. FreeHEIC is a free alternative built on the open-source [libheif](https://github.com/strukturag/libheif) and [libde265](https://github.com/strukturag/libde265) decoders.

## What you get

| Feature | Where it works |
|---|---|
| **Thumbnails** for `.heic` / `.heif` / `.hif` | File Explorer (all views), file-open dialogs |
| **Preview pane** | File Explorer (Alt+P) |
| **Open HEIC photos** in apps | Any app that uses the Windows Imaging Component: Windows Photo Viewer, Paint, Office, Paint.NET, IrfanView, many others |
| **Convert to JPG** | Right-click a photo, a folder, or the empty space inside a folder |
| **HEVC/H.265 video decoding** | Apps that use Media Foundation (optional component) |
| **Installation check** | Start menu → FreeHEIC → *Check FreeHEIC installation* |

Photos open the right way up (rotation and mirroring are applied), transparency is kept, and colour profiles are passed on to apps. *Convert to JPG* keeps the date, camera and GPS data, and the file date.

Runs on x64 and ARM64 PCs, and includes 32-bit components for 32-bit apps.

## Install

1. Download `FreeHEIC-Setup-x.y.z.exe` from the [Releases](../../releases) page.
2. Run it. Pick **Photos, videos and Convert to JPG** (recommended) or **Photos only**.
3. Open a folder of HEIC photos. If it was already open, press **F5**.

To check everything works, open **Start → FreeHEIC → Check FreeHEIC installation**.

Silent install for IT departments:

```
FreeHEIC-Setup-1.0.0.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
FreeHEIC-Setup-1.0.0.exe /VERYSILENT /COMPONENTS="photos,convert"     (without the video decoder)
```

Uninstall from **Settings → Apps**. It removes everything it registered and restores any thumbnail handler it replaced.

## Things to know

- **The Windows 11 Photos app.** Microsoft's Photos app looks specifically for Microsoft's own extension and may keep showing *"The HEVC Video Extension is required"*. FreeHEIC can't change that check. Use any of the apps above, or set Windows Photo Viewer / another viewer as the default for `.heic`.
- **If Microsoft's HEIF Image Extension is installed** (it comes with Windows 11), Windows may still hand some apps to it first. Run the installation check: it shows which decoder Windows actually picks. If it says another decoder was picked and photos don't open, uninstall *HEIF Image Extensions* in **Settings → Apps** (you can reinstall it from the Store at any time).
- **Windows 11 right-click menu:** *Convert to JPG* is under **Show more options** (or Shift+F10). Selecting more than 15 files hides the entry; right-click the folder instead and choose **Convert HEIC photos to JPG**, which handles any number of photos and skips those already converted.
- **Video:** the HEVC decoder is software-only. It plays HD video well on modern CPUs. For 4K, a player with hardware decoding (such as VLC or mpv) is smoother. Media Foundation apps from the Store may not load third-party decoders. Windows "N" editions need the *Media Feature Pack* for any video playback; without it, the installer skips the video component.
- **Windows on ARM:** native ARM64 apps (Explorer, Paint, Office) and 32-bit apps are covered. x64 apps running under emulation are not yet.
- **Patents:** HEVC is covered by patents in some countries, which is why Microsoft charges for its extension. FreeHEIC is distributed as source code and free software, like libde265, FFmpeg and VLC. Whether a patent licence is needed where you live is for you to judge; this is not legal advice.

## Command line

```
heic2jpg photo.heic                     → photo.jpg (or "photo (2).jpg" if taken)
heic2jpg C:\Photos                      → every HEIC in the folder; skips ones already converted
heic2jpg --quality 95 --overwrite *.heic
heic2jpg --quiet ...                    no message boxes (for scripts)

FreeHeicCheck                           what's installed and what Windows uses
FreeHeicCheck photo.heic                + decode it the way apps do
FreeHeicCheck --video clip.mp4          + decode a video through Media Foundation
```

Both are in `C:\Program Files\FreeHEIC`.

## How it works

```
                   ┌──────────────── FreeHeicCodec.dll ───────────────┐
 Paint, Office,    │  WIC decoder ─┐                                   │
 Photo Viewer ───▶ │               ├─▶ heic_image (libheif + libde265) │
 Explorer ───────▶ │  Thumbnails ──┘                                   │
                   └───────────────────────────────────────────────────┘
 Media Foundation  ┌─────────────── FreeHevcDecoder.dll ──────────────┐
 apps ───────────▶ │  IMFTransform ─▶ hevc_stream (libde265) ─▶ NV12   │
                   └───────────────────────────────────────────────────┘
 Right-click menu ─▶ heic2jpg.exe ─▶ heic_image ─▶ WIC JPEG encoder (+EXIF)
```

| Path | Contents |
|---|---|
| `src/common/` | Platform-neutral decoding (`heic_image`, `hevc_stream`, scaling, EXIF), COM and registry helpers |
| `src/codec/` | WIC decoder, Explorer thumbnail provider, their registration |
| `src/video/` | Media Foundation HEVC decoder (MFT) and its registration |
| `src/tools/` | `heic2jpg.exe`, `FreeHeicCheck.exe` |
| `installer/` | Inno Setup script |
| `tests/` | Unit tests, fuzzer, test files |

Design rules:

- **No exceptions cross COM boundaries.** Code runs inside Explorer and other apps, so every entry point turns failures, including running out of memory, into an error code.
- **Damaged files fail cleanly.** Malformed input is rejected; images over 256 megapixels are refused instead of exhausting memory. The parsers are fuzzed with sanitizers in CI.
- **Thumbnails run in Explorer's isolated thumbnail process**, so even an unexpected crash can't take Explorer down.
- **Static linking:** the DLLs depend only on Windows system libraries.

## Building

Requirements: Visual Studio 2022 (C++ workload), CMake 3.21+, [vcpkg](https://github.com/microsoft/vcpkg).

```bat
cmake -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build --config Release
ctest --test-dir build -C Release

:: Try it without the installer (administrator prompt):
regsvr32 build\Release\FreeHeicCodec.dll
regsvr32 build\Release\FreeHevcDecoder.dll
build\Release\FreeHeicCheck.exe tests\data\rotated_exif.heic
```

Use `-A Win32` / `x86-windows-static` or `-A ARM64` / `arm64-windows-static` for the other architectures. The installer is built with Inno Setup 6.3+: `iscc /DAppVersion=1.0.0 /DDistDir=..\dist installer\FreeHEIC.iss`, where `dist\x64`, `dist\x86` and `dist\arm64` hold the binaries.

The decoding core also builds on Linux for testing:

```sh
sudo apt install libheif-dev libde265-dev libheif-plugin-libde265 ninja-build
cmake -B build -G Ninja -DFREEHEIC_TESTS_ONLY=ON && cmake --build build && ctest --test-dir build
```

### Continuous integration

`.github/workflows/build.yml` runs on every push and pull request:

1. Linux: unit tests and fuzzing with AddressSanitizer + UBSan.
2. Windows x64, x86, ARM64: MSVC builds. On x64 and x86, the components are registered and tested end to end with `FreeHeicCheck` (WIC decoding, thumbnails, Media Foundation video, Convert to JPG with EXIF), then unregistered and checked for leftovers.
3. Installer: built, installed silently, tested, uninstalled, and checked for leftovers.

Push a tag such as `v1.0.0` to publish a GitHub release with the installer and a zip of the binaries.

### Code signing

Unsigned installers trigger a SmartScreen warning ("Windows protected your PC" → *More info* → *Run anyway*) until the download builds reputation. For a smoother experience, sign the binaries and the installer. Free signing for open-source projects is available from [SignPath Foundation](https://signpath.org/); add the signing step to the `installer` job.

## Contributing

Bug reports with a sample file are the most useful kind; please only attach photos you're happy to share publicly. Before sending a pull request, run the tests. See [docs/TESTING.md](docs/TESTING.md) for the manual checklist used before releases.

## Licence

FreeHEIC is licensed under the **GNU Lesser General Public License v3.0 or later** (see `COPYING.LESSER` and `COPYING`). It includes libheif (LGPL-3.0) and libde265 (LGPL-3.0); see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
