# Third-party software in FreeHEIC

FreeHEIC's binaries include the following libraries, linked statically. Both are free software under the GNU Lesser General Public License version 3. Their complete source code is available from the links below; the exact versions used are pinned in `.github/workflows/build.yml` (vcpkg commit) and can be rebuilt from this repository with the instructions in `README.md`. You may replace them with modified versions by rebuilding FreeHEIC from source.

| Library | Version | Licence | Source |
|---|---|---|---|
| libheif | 1.23.7 | LGPL-3.0-or-later (core) | https://github.com/strukturag/libheif |
| libde265 | 1.1.3 | LGPL-3.0 | https://github.com/strukturag/libde265 |

FreeHEIC builds libheif **without** its x265 encoder (GPL) and without any AV1 or JPEG plugins: only HEIC decoding through libde265 is included.

The full texts of the GNU LGPL v3 and GNU GPL v3 are in `COPYING.LESSER` and `COPYING`.

## Patent notice

HEVC (H.265) is covered by patents in some countries. This software is provided as free software, without any patent licence. Users and distributors are responsible for determining whether a licence is required in their jurisdiction.
