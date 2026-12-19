#include "Style.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace Lyrics {

bool ParseHexColor(std::string const& text, Rgb& out) {
    std::string s = text;
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() != 6) return false;
    for (char c : s)
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    auto channel = [&](size_t i) { return static_cast<float>(std::strtol(s.substr(i, 2).c_str(), nullptr, 16)) / 255.0f; };
    out.r = channel(0);
    out.g = channel(2);
    out.b = channel(4);
    return true;
}

std::string FormatHexColor(Rgb const& c) {
    auto to8 = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", to8(c.r), to8(c.g), to8(c.b));
    return buf;
}

}  // namespace Lyrics
