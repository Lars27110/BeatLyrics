#pragma once
// Small helpers for the style settings (colors stored as "#RRGGBB").
#include <string>

namespace Lyrics {

struct Rgb {
    float r = 1.0f, g = 1.0f, b = 1.0f;
};

// Accepts "#RRGGBB" or "RRGGBB". Returns false (and leaves `out` untouched) on bad input.
bool ParseHexColor(std::string const& text, Rgb& out);
std::string FormatHexColor(Rgb const& color);

}  // namespace Lyrics
