#pragma once
// Parser for synced lyrics in LRC format. No dependency on the game:
// this module is tested on PC (see tests/).
#include <string>
#include <vector>

namespace Lyrics {

struct Line {
    double time = 0.0;  // seconds since the start of the track
    std::string text;   // empty = instrumental break
};

struct SyncedLyrics {
    std::vector<Line> lines;
    bool Empty() const { return lines.empty(); }
};

// Handles [mm:ss.xx], [mm:ss.xxx], [mm:ss], several timestamps per line,
// [offset:+/-ms], metadata tags ([ar:], [ti:]...) and word tags
// <mm:ss.xx> (enhanced LRC), which are removed from the text.
SyncedLyrics ParseLrc(std::string const& lrc);

// Index of the line active at time t (seconds), -1 if none.
// A line stops being shown after maxHoldSeconds without a new line.
int FindLineIndex(SyncedLyrics const& lyrics, double t, double maxHoldSeconds = 12.0);

}  // namespace Lyrics
