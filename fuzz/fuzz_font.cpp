// SPDX-License-Identifier: GPL-3.0-or-later
// Fonts from the game's archives (a map can bring its own): the cmap
// reader that tells Tome which letters a font has (core/font_coverage.*).
#include "core/font_coverage.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    tome::font_coverage::Coverage coverage;
    std::string error;
    if (tome::font_coverage::read(std::string_view(reinterpret_cast<const char*>(data), size), coverage, error)) {
        coverage.has(0x41);
        coverage.missing({0x20, 0x430, 0x4E2D, 0x10FFFF});
    }
    return 0;
}
