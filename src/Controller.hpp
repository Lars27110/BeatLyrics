#pragma once
// Core of the mod: search, ranking and selection of lyrics for the song
// picked in the menu. Pure C++ (tested on PC): the network, the main thread and
// saving are injected through `Services`.
#include "Lrc.hpp"
#include "Matcher.hpp"
#include "SelectionStore.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Lyrics {

enum class Status {
    Idle,         // no song
    Searching,    // searching SimpMusic
    Ready,        // lyrics are ready
    NeedsChoice,  // results exist but none is confident enough
    NoResult,     // nothing found
    NoSync,       // found, but without timing
    Error,        // network / server error
    Disabled,     // the user turned lyrics off for this song
};

struct Services {
    // Blocking, called on a worker thread. Returns the HTTP code (0 = network failure).
    std::function<long(std::string const& url, std::string& body)> httpGet;
    // Runs the function on the game's main thread.
    std::function<void(std::function<void()>)> postToMain;
    std::function<std::string()> loadSelections;
    std::function<void(std::string const&)> saveSelections;
    // Called (main thread) on every change visible to the UI.
    std::function<void()> onChanged;
    // Optional diagnostics (thread-safe), goes to the game log.
    std::function<void(std::string const&)> log;
};

class Controller : public std::enable_shared_from_this<Controller> {
public:
    static std::shared_ptr<Controller> Create(Services services);

    // Main thread. Does not restart the search if it is the same song and
    // the previous result is still valid.
    void SetLevel(LevelMeta meta);
    void Refresh();  // forces a new search

    Status GetStatus() const { return _status; }
    std::string StatusText() const;       // short text for the button
    std::string ErrorDetail() const { return _error; }
    LevelMeta const& Level() const { return _level; }
    std::vector<Candidate> const& Candidates() const { return _candidates; }
    int SelectedIndex() const { return _selected; }
    bool IsAutomatic() const { return _automatic; }
    int OffsetMs() const { return _offsetMs; }

    void SelectCandidate(int index);
    void SelectAutomatic();
    void SelectNone();
    void AdjustOffsetMs(int deltaMs);
    void ResetOffset();

    // Synced lyrics to display, or nullptr.
    std::shared_ptr<SyncedLyrics const> Current() const { return _current; }

private:
    explicit Controller(Services services) : _services(std::move(services)) {}

    struct SearchResult {
        std::vector<Candidate> candidates;
        bool anyOk = false;
        bool rateLimited = false;
        bool networkFailed = false;
        std::string error;
    };

    void StartSearch();
    void ApplyResults(unsigned generation, SearchResult result);
    void ApplySelection();
    void SetCurrentFromSelection();
    void PersistSelection();
    void Notify();
    void Log(std::string const& message) const;
    SelectionStore LoadStore() const;

    Services _services;
    LevelMeta _level;
    Status _status = Status::Idle;
    std::string _error;
    std::vector<Candidate> _candidates;
    int _selected = -1;
    bool _automatic = true;
    bool _disabled = false;
    int _offsetMs = 0;
    std::shared_ptr<SyncedLyrics const> _current;
    unsigned _generation = 0;
};

}  // namespace Lyrics
