#pragma once
// Title normalization and ranking of search results.
// No dependency on the game: tested on PC (see tests/).
#include <string>
#include <vector>

namespace Lyrics {

// Information about the song selected in Beat Saber.
struct LevelMeta {
    std::string levelId;
    std::string title;
    std::string subTitle;
    std::string artist;
    double durationSec = 0.0;
    bool Valid() const { return !levelId.empty() && !title.empty(); }
};

// An entry from the SimpMusic database. Lyrics are only kept in memory
// while the song is selected: nothing is written to disk.
struct Candidate {
    std::string id;
    std::string videoId;
    std::string title;
    std::string artist;
    std::string album;
    std::string source;  // "LRCLIB" or "SimpMusic"
    int durationSec = 0;  // 0 = unknown
    int votes = 0;
    bool hasSynced = false;
    bool hasPlain = false;
    std::string synced;  // LRC, in memory only
    double score = 0.0;  // filled in by RankCandidates
};

// Lowercase, no Latin accents, no punctuation, no (...)/[...] and no "feat. ...".
std::string NormalizeTitle(std::string const& s);

// Dice similarity on words, 0..1.
double TokenDice(std::string const& a, std::string const& b);

double ScoreCandidate(LevelMeta const& level, Candidate const& candidate);

// Scores every entry, removes duplicates (same id) and sorts
// from best to worst (synced entries first on equal score).
void RankCandidates(LevelMeta const& level, std::vector<Candidate>& candidates);

// Index of the entry to pick automatically, -1 if none is confident enough.
int PickAutomatic(std::vector<Candidate> const& ranked);

// Search queries to try, from the most precise to the broadest.
std::vector<std::string> BuildQueries(LevelMeta const& level);

// Duration difference in seconds (lyrics - song), or a huge number if unknown.
double DurationDelta(LevelMeta const& level, Candidate const& candidate);

}  // namespace Lyrics
