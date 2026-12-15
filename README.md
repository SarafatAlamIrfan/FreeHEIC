<p align="center">
  <img src="docs/images/banner.png" alt="FreeHEIC: see and open iPhone photos on Windows. Free and open source." width="100%">
</p>

<p align="center">
  <a href="https://github.com/SarafatAlamIrfan/FreeHEIC/releases/latest"><img src="https://img.shields.io/github/v/release/SarafatAlamIrfan/FreeHEIC?label=download&color=0e7490" alt="Latest release"></a>
  <a href="https://github.com/SarafatAlamIrfan/FreeHEIC/actions/workflows/build.yml"><img src="https://github.com/SarafatAlamIrfan/FreeHEIC/actions/workflows/build.yml/badge.svg" alt="Build status"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows 10 and 11">
  <a href="COPYING.LESSER"><img src="https://img.shields.io/badge/license-LGPL--3.0-green" alt="License: LGPL-3.0"></a>
</p>

iPhones and many Android phones save photos as **.heic** files. Windows can't show them out of the box: you get blank icons, and Windows asks you to buy the *HEVC Video Extension* from the Microsoft Store.

**FreeHEIC fixes that for free.** Install it once, and your HEIC photos get thumbnails in File Explorer, open in your usual apps, and can be converted to JPG with a right-click. It works offline, collects no data, and is open source.

<p align="center">
  <img src="docs/images/before-after.png" alt="Without FreeHEIC, HEIC files show blank icons. With FreeHEIC, they show photo thumbnails." width="100%">
</p>

## Download and install

1. **[Download the latest FreeHEIC-Setup.exe](https://github.com/SarafatAlamIrfan/FreeHEIC/releases/latest)**. It's under **Assets** on the release page.
2. Run it. Windows may show **"Windows protected your PC"** because the installer isn't code-signed yet. Click **More info**, then **Run anyway**.
3. Click **Yes** when Windows asks for permission, keep the recommended option, and click **Install**.
4. Open a folder with HEIC photos. If a folder was already open, press **F5** to refresh it.

That's it. Nothing needs restarting.

**Requirements:** Windows 10 (version 1809 or newer) or Windows 11, on a 64-bit Intel/AMD or ARM PC.

## What you can do

### See your photos in File Explorer
Thumbnails show in every view (Large icons, Details, and so on), and the **preview pane** (press **Alt + P**) shows the full photo. Portrait photos appear the right way up.

### Open them in your apps
HEIC photos open in programs that use Windows' built-in image system, for example:

- **Paint** and **Paint.NET**
- **Windows Photo Viewer** (where enabled)
- **Microsoft Word, PowerPoint and Outlook** (*Insert → Pictures*)
- **IrfanView** and many other viewers and editors

Colours, transparency and rotation are kept.

### Convert to JPG
For websites, older phones, or people who can't open HEIC:

| To convert… | Do this |
|---|---|
| **One photo** | Right-click it → **Convert to JPG** |
| **A few photos** (up to 15) | Select them, right-click → **Convert to JPG** |
| **A whole folder** | Right-click the folder → **Convert HEIC photos to JPG** |
| **Everything in the folder you're in** | Right-click an empty spot → **Convert HEIC photos here to JPG** |

The JPG appears next to the original, and the original isn't changed. The JPG keeps the date taken, camera details and location, plus the file date. Converting a folder a second time skips photos that already have a JPG. Large folders show a progress window with a **Cancel** button.

> **On Windows 11**, these entries are under **Show more options** in the right-click menu. You can also press **Shift + F10** to open that menu directly.

### Play HEVC (H.265) videos
FreeHEIC also includes an HEVC video decoder for apps that use Windows Media Foundation, such as the classic Windows Media Player (`wmplayer`). It also lets Explorer show thumbnails for HEVC videos. It's optional: you can untick it during installation.

## Check that it works

Open **Start → FreeHEIC → Check FreeHEIC installation**. It shows what's installed and which decoders Windows actually uses, and ends with **ALL GOOD** or an explanation of what's wrong.

To test a specific photo, open Command Prompt and run:

```
"C:\Program Files\FreeHEIC\FreeHeicCheck.exe" "C:\path\to\photo.heic"
```

## Troubleshooting

<details>
<summary><b>I still see blank icons instead of thumbnails</b></summary>

1. Press **F5** in the folder.
2. If that doesn't help, clear the thumbnail cache: press **Start**, type **Disk Cleanup**, open it, tick only **Thumbnails**, and click **OK**.
3. Run **Check FreeHEIC installation** (see above). If it reports another thumbnail handler, see the next question.
</details>

<details>
<summary><b>The Windows 11 "Photos" app still says "HEVC Video Extension is required"</b></summary>

The Photos app checks specifically for Microsoft's own paid extension, so FreeHEIC can't change that message. Everything else works. To open HEIC photos with a double-click:

1. Right-click a .heic file → **Open with** → **Choose another app**.
2. Pick **Paint**, **Windows Photo Viewer** or another viewer, and tick **Always**.
</details>

<details>
<summary><b>The check says "Windows picked a different decoder"</b></summary>

Microsoft's *HEIF Image Extensions* (preinstalled on Windows 11) can take over HEIC files before FreeHEIC, and without the paid HEVC extension it can't decode them. If photos don't open in your apps, uninstall **HEIF Image Extensions** from **Settings → Apps → Installed apps**. You can reinstall it from the Microsoft Store at any time.
</details>

<details>
<summary><b>"Convert to JPG" is missing from the right-click menu</b></summary>

- On Windows 11, click **Show more options** first.
- With more than 15 files selected, Windows hides the entry. Right-click the **folder** instead and choose **Convert HEIC photos to JPG**.
- If you unticked "Convert to JPG" during installation, run the installer again and tick it.
</details>

<details>
<summary><b>The video part wasn't installed</b></summary>

Windows "N" editions don't include Media Foundation, which video playback needs. Install the **Media Feature Pack** (Settings → Apps → Optional features → Add a feature) and run the FreeHEIC installer again.
</details>

<details>
<summary><b>Does it work on Windows on ARM (Surface, Snapdragon laptops)?</b></summary>

Yes. File Explorer, Paint, Office and other native ARM apps are covered, and so are 32-bit apps. Older 64-bit Intel apps running under emulation can't use FreeHEIC yet.
</details>

## Uninstall

**Settings → Apps → Installed apps → FreeHEIC → Uninstall.** This removes everything FreeHEIC added and restores any thumbnail handler it replaced. Your photos and any JPGs you made aren't touched.

## For IT administrators

```
FreeHEIC-Setup-1.0.0.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
FreeHEIC-Setup-1.0.0.exe /VERYSILENT /COMPONENTS="photos,convert"      (no video decoder)
"C:\Program Files\FreeHEIC\unins000.exe" /VERYSILENT                    (uninstall)
```

The converter also works from scripts:

```
heic2jpg photo.heic                       → photo.jpg (or "photo (2).jpg" if that name is taken)
heic2jpg C:\Photos                        → every HEIC in the folder; skips ones already converted
heic2jpg --quality 95 --overwrite a.heic  → JPEG quality 1–100 (default 92), replace existing
heic2jpg --quiet ...                      → no message boxes; exit code 0 = success
```

## Privacy and safety

- FreeHEIC has **no network code**. It never connects to the internet and collects nothing.
- The source code is public, and every release is built by GitHub Actions from this repository.
- Damaged or malicious files are rejected safely. The file-reading code is tested against thousands of deliberately corrupted files on every change. To report a security problem, see [SECURITY.md](SECURITY.md).

---

## For developers

### How it works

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
| `src/tools/` | `heic2jpg.exe` and `FreeHeicCheck.exe` |
| `installer/` | Inno Setup script |
| `tests/` | Unit tests, fuzzer, test files |
| `docs/` | Release test checklist, README images |

Design rules:
- **No exceptions cross COM boundaries.** The code runs inside Explorer and other apps, so every entry point turns failures, including out-of-memory, into an error code.
- **Damaged files fail cleanly.** Images over 256 megapixels (64 MP in 32-bit apps) are refused rather than exhausting memory.
- **Thumbnails run in Explorer's isolated thumbnail process**, so an unexpected crash can't take Explorer down.
- **Static linking:** the DLLs depend only on Windows system libraries.

### Building

Requirements: Visual Studio 2022 (C++ workload), CMake 3.21+ and [vcpkg](https://github.com/microsoft/vcpkg).

```bat
cmake -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%\scripts\buildsystems\vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build --config Release
ctest --test-dir build -C Release

:: Try it without the installer (from an administrator prompt):
regsvr32 build\Release\FreeHeicCodec.dll
regsvr32 build\Release\FreeHevcDecoder.dll
build\Release\FreeHeicCheck.exe tests\data\rotated_exif.heic
```

For the other architectures, use `-A Win32` with `x86-windows-static`, or `-A ARM64` with `arm64-windows-static`. The installer is built with Inno Setup 6.3+:
`iscc /DAppVersion=1.0.0 /DDistDir=..\dist installer\FreeHEIC.iss` (with the binaries in `dist\x64`, `dist\x86` and `dist\arm64`).

The decoding core also builds and tests on Linux:

```sh
sudo apt install libheif-dev libde265-dev libheif-plugin-libde265 ninja-build
cmake -B build -G Ninja -DFREEHEIC_TESTS_ONLY=ON && cmake --build build && ctest --test-dir build
```

### Continuous integration and releases

Every push runs `.github/workflows/build.yml`:

1. **Linux:** unit tests and fuzzing with AddressSanitizer and UBSan.
2. **Windows x64, x86 and ARM64:** MSVC builds. On x64 and x86, the components are registered and tested end to end: WIC decoding, thumbnails, Media Foundation video, and Convert to JPG including EXIF. They're then unregistered and checked for leftovers.
3. **Installer:** built, installed silently, tested, uninstalled, and checked for leftovers.

**To publish a release,** create one on GitHub (**Releases → Draft a new release**, with a new tag such as `v1.1.0`) or push a `v*` tag. The workflow builds everything and attaches the installer and a zip of the binaries to the release within about 10 minutes.

### Code signing

Until the installer is signed, Windows SmartScreen warns on download. Open-source projects can get free signing from [SignPath Foundation](https://signpath.org/); add the signing step to the `installer` job.

### Contributing

Bug reports with a sample file are the most helpful, but only attach photos you're happy to share publicly. Please run the tests before sending a pull request. [docs/TESTING.md](docs/TESTING.md) has the manual checklist used before each release.

## Legal

FreeHEIC is licensed under the **GNU Lesser General Public License v3.0 or later** (see `COPYING.LESSER` and `COPYING`). It includes [libheif](https://github.com/strukturag/libheif) and [libde265](https://github.com/strukturag/libde265), both LGPL-3.0; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

HEVC is covered by patents in some countries, which is why Microsoft charges for its extension. FreeHEIC is free software, like libde265, FFmpeg and VLC, and comes without a patent licence. Whether one is needed where you live is for you to judge; this is not legal advice.

FreeHEIC is an independent project, not affiliated with Microsoft or Apple.
