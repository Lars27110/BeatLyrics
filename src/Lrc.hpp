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

// Index of the last line WITH text whose timestamp is <= t, or -1 before the first line.
// Never expires and skips empty (instrumental) lines, so the last lyric stays visible.
int FindDisplayIndex(SyncedLyrics const& lyrics, double t);

// First line with text after `index` (use -1 to get the very first one), or -1.
int NextTextIndex(SyncedLyrics const& lyrics, int index);
// Last line with text before `index`, or -1.
int PrevTextIndex(SyncedLyrics const& lyrics, int index);

}  // namespace Lyrics
