#include "Lrc.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace Lyrics {
namespace {

std::string Trim(std::string const& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

// "mm:ss", "mm:ss.xx" or "mm:ss.xxx" -> seconds. false if it is not a timestamp.
bool ParseStamp(std::string const& s, double& out) {
    size_t colon = s.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    for (size_t i = 0; i < colon; ++i)
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    double minutes = std::atof(s.substr(0, colon).c_str());

    std::string rest = s.substr(colon + 1);
    if (rest.empty()) return false;
    size_t dot = rest.find_first_of(".:");
    std::string secPart = dot == std::string::npos ? rest : rest.substr(0, dot);
    std::string fracPart = dot == std::string::npos ? "" : rest.substr(dot + 1);
    if (secPart.empty()) return false;
    for (char c : secPart)
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    for (char c : fracPart)
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;

    double seconds = std::atof(secPart.c_str());
    double frac = 0.0;
    if (!fracPart.empty()) {
        double scale = 1.0;
        for (size_t i = 0; i < fracPart.size(); ++i) scale *= 10.0;
        frac = std::atof(fracPart.c_str()) / scale;
    }
    out = minutes * 60.0 + seconds + frac;
    return true;
}

// Removes <mm:ss.xx> tags (enhanced LRC) from the text.
std::string StripWordTags(std::string const& text) {
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '<') {
            size_t close = text.find('>', i);
            double ignored;
            if (close != std::string::npos && ParseStamp(text.substr(i + 1, close - i - 1), ignored)) {
                i = close + 1;
                continue;
            }
        }
        out.push_back(text[i++]);
    }
    return out;
}

}  // namespace

SyncedLyrics ParseLrc(std::string const& lrc) {
    SyncedLyrics result;
    double globalOffset = 0.0;  // seconds, added to every timestamp

    size_t pos = 0;
    // UTF-8 BOM
    if (lrc.size() >= 3 && static_cast<unsigned char>(lrc[0]) == 0xEF && static_cast<unsigned char>(lrc[1]) == 0xBB &&
        static_cast<unsigned char>(lrc[2]) == 0xBF)
        pos = 3;

    while (pos <= lrc.size()) {
        size_t end = lrc.find('\n', pos);
        if (end == std::string::npos) end = lrc.size();
        std::string line = lrc.substr(pos, end - pos);
        pos = end + 1;

        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = Trim(line);
        if (line.empty() || line[0] != '[') continue;

        std::vector<double> stamps;
        size_t i = 0;
        bool metadata = false;
        while (i < line.size() && line[i] == '[') {
            size_t close = line.find(']', i);
            if (close == std::string::npos) break;
            std::string tag = line.substr(i + 1, close - i - 1);
            double t;
            if (ParseStamp(tag, t)) {
                stamps.push_back(t);
            } else {
                size_t colon = tag.find(':');
                if (colon != std::string::npos) {
                    std::string key = Trim(tag.substr(0, colon));
                    std::string value = Trim(tag.substr(colon + 1));
                    std::transform(key.begin(), key.end(), key.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    if (key == "offset") globalOffset = std::atof(value.c_str()) / 1000.0;
                }
                metadata = true;
            }
            i = close + 1;
        }
        if (stamps.empty() || (metadata && stamps.empty())) continue;

        std::string text = Trim(StripWordTags(line.substr(i)));
        for (double t : stamps) result.lines.push_back({t, text});
    }

    if (globalOffset != 0.0)
        for (auto& l : result.lines) l.time -= globalOffset;  // LRC convention: positive offset = lyrics appear earlier

    std::stable_sort(result.lines.begin(), result.lines.end(),
                     [](Line const& a, Line const& b) { return a.time < b.time; });
    return result;
}

int FindLineIndex(SyncedLyrics const& lyrics, double t, double maxHoldSeconds) {
    auto const& lines = lyrics.lines;
    if (lines.empty()) return -1;
    // last line whose timestamp is <= t
    auto it = std::upper_bound(lines.begin(), lines.end(), t, [](double value, Line const& l) { return value < l.time; });
    if (it == lines.begin()) return -1;
    int index = static_cast<int>(it - lines.begin()) - 1;
    if (t - lines[index].time > maxHoldSeconds) return -1;
    return index;
}

int FindDisplayIndex(SyncedLyrics const& lyrics, double t) {
    auto const& lines = lyrics.lines;
    if (lines.empty()) return -1;
    auto it = std::upper_bound(lines.begin(), lines.end(), t, [](double value, Line const& l) { return value < l.time; });
    int index = static_cast<int>(it - lines.begin()) - 1;
    while (index >= 0 && lines[static_cast<size_t>(index)].text.empty()) --index;
    return index;
}

int NextTextIndex(SyncedLyrics const& lyrics, int index) {
    for (size_t i = static_cast<size_t>(index + 1); i < lyrics.lines.size(); ++i)
        if (!lyrics.lines[i].text.empty()) return static_cast<int>(i);
    return -1;
}

int PrevTextIndex(SyncedLyrics const& lyrics, int index) {
    for (int i = index - 1; i >= 0; --i)
        if (!lyrics.lines[static_cast<size_t>(i)].text.empty()) return i;
    return -1;
}

}  // namespace Lyrics
