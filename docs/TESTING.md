# Release test checklist

Automated tests (CI) cover decoding, registration, the installer and uninstall. A release also gets this manual pass on real PCs, because Explorer, the Store extensions and real phone photos can't all be reproduced on a build server.

Test on at least: **Windows 11 x64**, **Windows 10 x64**, and if possible **Windows 11 on ARM**. Use real photos from a recent iPhone (including a portrait/rotated shot, a Live Photo, a burst and a 48 MP photo) and a Samsung phone, and an HEVC video from a phone.

## Install

- [ ] Installer starts without errors; component page shows three components; the default is "Photos, videos and Convert to JPG".
- [ ] After install, Start → FreeHEIC → *Check FreeHEIC installation* reports ALL GOOD.
- [ ] Run the check again, passing a real iPhone photo: it reports "Windows picked the FreeHEIC decoder" (or explains which other decoder is installed).

## File Explorer

- [ ] Thumbnails appear for `.heic` in Extra large, Large, Medium and Details views (press F5 if the folder was open).
- [ ] Portrait photos are upright in thumbnails.
- [ ] Preview pane (Alt+P) shows the photo.
- [ ] Details pane / Properties show *Type: HEIC file* (or similar); the Pictures library lists HEIC photos.
- [ ] A folder of 500+ photos scrolls without Explorer freezing; CPU settles once thumbnails are done.
- [ ] A deliberately damaged file (truncate a copy to half its size) shows a generic icon, without Explorer crashing.

## Opening photos

- [ ] Windows Photo Viewer (if enabled), Paint, Word (Insert → Pictures), and IrfanView 64-bit and 32-bit open the photos, upright and with correct colours.
- [ ] A photo with transparency shows transparency in Paint.NET.
- [ ] Wide-gamut (Display P3) iPhone photos don't look washed out in a colour-managed app.

## Convert to JPG

- [ ] Right-click one photo → (Show more options) → Convert to JPG: `photo.jpg` appears next to it, upright, with the original date in Explorer.
- [ ] Properties → Details of the JPG show camera model, date taken and GPS.
- [ ] Converting the same photo again creates `photo (2).jpg`.
- [ ] Select 10 photos → Convert to JPG: all 10 converted.
- [ ] Right-click a folder → *Convert HEIC photos to JPG*: a progress window appears for 3+ photos; a summary appears at the end; running it again reports them as skipped.
- [ ] Right-click inside an empty folder → *Convert HEIC photos here to JPG*: says there are no HEIC photos.
- [ ] Cancel in the progress window stops after the current photo.
- [ ] File names with non-English characters (e.g. `ছবি.heic`, `写真.heic`) convert correctly.

## Video (if the video component is installed)

- [ ] `FreeHeicCheck --video clip.mp4` with a phone HEVC video decodes all frames.
- [ ] Explorer shows thumbnails for HEVC `.mp4`/`.mov` files.
- [ ] A Media Foundation desktop app plays the video (e.g. the legacy Windows Media Player, `wmplayer.exe`).
- [ ] Seeking back and forth doesn't show corrupted frames for more than a moment.

## Upgrade and uninstall

- [ ] Installing a newer version over an older one keeps everything working, with no reboot prompt unless Explorer had the DLL loaded.
- [ ] Settings → Apps → FreeHEIC → Uninstall: thumbnails fall back to generic icons after F5; the right-click entries are gone; `C:\Program Files\FreeHEIC` is removed (perhaps after a restart if Explorer held the DLL).
- [ ] With Microsoft's *HEIF Image Extensions* installed alongside, nothing crashes and the check tool explains which decoder is in use.
