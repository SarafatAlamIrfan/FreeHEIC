// FreeHEIC - open-source HEIC/HEVC support for Windows
// Copyright (C) 2026 FreeHEIC contributors
// SPDX-License-Identifier: LGPL-3.0-or-later

#pragma once

#include "heic_image.h"

namespace freeheic {

// Shrinks `src` so its longest side is at most `maxSide`, keeping the aspect
// ratio, using area averaging (a good-quality box filter for downscaling).
// Images already small enough are returned unchanged (copied).
BgraImage ScaleToFit(const BgraImage& src, uint32_t maxSide);

}  // namespace freeheic
