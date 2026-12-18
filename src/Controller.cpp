#include "Controller.hpp"

#include "LrcLib.hpp"
#include "SimpApi.hpp"

#include <algorithm>
#include <thread>

namespace Lyrics {

std::shared_ptr<Controller> Controller::Create(Services services) {
    return std::shared_ptr<Controller>(new Controller(std::move(services)));
}

SelectionStore Controller::LoadStore() const {
    return SelectionStore(_services.loadSelections ? _services.loadSelections() : std::string("{}"));
}

void Controller::Log(std::string const& message) const {
    if (_services.log) _services.log(message);
}

void Controller::Notify() {
    if (_services.onChanged) _services.onChanged();
}

std::string Controller::StatusText() const {
    switch (_status) {
        case Status::Idle: return "Lyrics";
        case Status::Searching: return "Lyrics: searching...";
        case Status::Ready: return _automatic ? "Lyrics: auto" : "Lyrics: chosen";
        case Status::NeedsChoice: return "Lyrics: pick one";
        case Status::NoResult: return "Lyrics: not found";
        case Status::NoSync: return "Lyrics: not synced";
        case Status::Error: return "Lyrics: network error";
        case Status::Disabled: return "Lyrics: off";
    }
    return "Lyrics";
}

void Controller::SetLevel(LevelMeta meta) {
    if (!meta.Valid()) return;
    bool same = meta.levelId == _level.levelId;
    _level = std::move(meta);
    // Same song (difficulty change): keep the previous result if it is still valid.
    if (same && _status != Status::Idle && _status != Status::Error && _status != Status::Searching) return;
    if (same && _status == Status::Searching) return;
    StartSearch();
}

void Controller::Refresh() {
    if (_level.Valid()) StartSearch();
}

void Controller::StartSearch() {
    ++_generation;
    Log("search: '" + _level.title + "' by '" + _level.artist + "' (" + std::to_string(static_cast<int>(_level.durationSec)) + " s)");
    _status = Status::Searching;
    _error.clear();
    _candidates.clear();
    _selected = -1;
    _current.reset();
    auto store = LoadStore();
    auto saved = store.Get(_level.levelId);
    _offsetMs = saved ? saved->offsetMs : 0;
    _disabled = saved && saved->none;
    Notify();

    if (_disabled) {
        // No pointless network call: the user does not want lyrics for this song.
        _status = Status::Disabled;
        Notify();
        // Lyrics can still be turned back on (SelectAutomatic restarts the search).
        return;
    }

    unsigned generation = _generation;
    LevelMeta level = _level;
    std::string wantedVideoId = saved && !saved->none ? saved->videoId : std::string();
    std::string wantedId = saved && !saved->none ? saved->id : std::string();
    auto services = _services;
    std::weak_ptr<Controller> weak = shared_from_this();

    std::thread([services, weak, generation, level, wantedVideoId, wantedId]() {
        SearchResult result;
        using Parser = bool (*)(std::string const&, std::vector<Candidate>&, std::string&);
        auto fetch = [&](std::string const& url, Parser parse) {
            std::string body;
            long status = services.httpGet(url, body);
            if (services.log)
                services.log("GET " + url + " -> HTTP " + std::to_string(status) + ", " + std::to_string(body.size()) + " bytes");
            if (status == 200) {
                std::string err;
                if (parse(body, result.candidates, err)) result.anyOk = true;
                else result.error = err;
            } else if (status == 429) {
                result.rateLimited = true;
                result.error = "too many requests, try again in a moment";
            } else if (status == 0) {
                result.networkFailed = true;
                result.error = "cannot connect";
            } else if (status != 404) {
                result.error = "server HTTP " + std::to_string(status);
            } else {
                result.anyOk = true;  // 404 = simply no result
            }
            return status;
        };
        auto confident = [&]() {
            std::vector<Candidate> probe = result.candidates;
            RankCandidates(level, probe);
            return !probe.empty() && probe.front().hasSynced && probe.front().score >= 0.85;
        };

        auto queries = BuildQueries(level);

        // 1) LRCLIB first: the biggest synced-lyrics database.
        {
            std::string title = NormalizeTitle(level.title);
            std::string artist = NormalizeTitle(level.artist);
            long status = fetch(LrcLib::BuildFieldSearchUrl(title, artist), LrcLib::ParseSearch);
            if (status != 429 && status != 0 && !confident()) {
                for (auto const& q : queries) {
                    status = fetch(LrcLib::BuildSearchUrl(q), LrcLib::ParseSearch);
                    if (status == 429 || status == 0 || confident()) break;
                }
            }
        }

        // 2) SimpMusic as a fallback when LRCLIB did not give a confident match.
        if (!confident()) {
            for (auto const& q : queries) {
                long status = fetch(Simp::BuildSearchUrl(q, 15), Simp::ParseLyricsList);
                if (status == 429 || status == 0 || confident()) break;
            }
        }

        // 3) The saved choice is not in the results: request it directly.
        if (!wantedId.empty()) {
            bool found = std::any_of(result.candidates.begin(), result.candidates.end(),
                                     [&](Candidate const& c) { return c.id == wantedId; });
            if (!found) {
                std::string prefix = LrcLib::kIdPrefix;
                if (wantedId.rfind(prefix, 0) == 0) fetch(LrcLib::BuildGetByIdUrl(wantedId.substr(prefix.size())), LrcLib::ParseSingle);
                else if (!wantedVideoId.empty()) fetch(Simp::BuildVideoUrl(wantedVideoId), Simp::ParseLyricsList);
            }
        }

        if (!services.postToMain) return;
        services.postToMain([weak, generation, result = std::move(result)]() mutable {
            if (auto self = weak.lock()) self->ApplyResults(generation, std::move(result));
        });
    }).detach();
}

void Controller::ApplyResults(unsigned generation, SearchResult result) {
    if (generation != _generation) return;  // the player moved on to another song
    _candidates = std::move(result.candidates);
    RankCandidates(_level, _candidates);
    Log("results: " + std::to_string(_candidates.size()) + " candidate(s)" + (result.error.empty() ? "" : ", error: " + result.error));

    if (_candidates.empty()) {
        _status = result.anyOk ? Status::NoResult : Status::Error;
        _error = result.error;
        if (result.anyOk) _error.clear();
        Notify();
        return;
    }
    ApplySelection();
}

// Works out the choice (saved or automatic), updates the state and notifies.
void Controller::ApplySelection() {
    auto saved = LoadStore().Get(_level.levelId);
    _selected = -1;
    _automatic = true;
    if (saved && !saved->id.empty()) {
        for (size_t i = 0; i < _candidates.size(); ++i)
            if (_candidates[i].id == saved->id) {
                _selected = static_cast<int>(i);
                _automatic = false;
                break;
            }
    }
    if (_selected < 0) {
        _automatic = true;
        _selected = PickAutomatic(_candidates);
    }
    SetCurrentFromSelection();
    if (_selected >= 0)
        Log("selected: '" + _candidates[static_cast<size_t>(_selected)].title + "' by '" + _candidates[static_cast<size_t>(_selected)].artist + "' score " + std::to_string(_candidates[static_cast<size_t>(_selected)].score) + (_automatic ? " (auto)" : " (saved choice)") + ", status " + std::to_string(static_cast<int>(_status)));
    else
        Log("no confident match, status " + std::to_string(static_cast<int>(_status)));
    Notify();
}

void Controller::SetCurrentFromSelection() {
    _current.reset();
    if (_disabled) {
        _status = Status::Disabled;
        return;
    }
    if (_selected < 0) {
        _status = Status::NeedsChoice;
        return;
    }
    auto const& c = _candidates[static_cast<size_t>(_selected)];
    if (!c.hasSynced) {
        _status = Status::NoSync;
        return;
    }
    auto parsed = std::make_shared<SyncedLyrics>(ParseLrc(c.synced));
    if (parsed->Empty()) {
        _status = Status::NoSync;
        return;
    }
    _current = parsed;
    _status = Status::Ready;
}

void Controller::PersistSelection() {
    if (!_services.saveSelections) return;
    auto store = LoadStore();
    Selection s;
    if (auto old = store.Get(_level.levelId)) s = *old;
    s.offsetMs = _offsetMs;
    s.none = _disabled;
    if (!_automatic && _selected >= 0) {
        s.id = _candidates[static_cast<size_t>(_selected)].id;
        s.videoId = _candidates[static_cast<size_t>(_selected)].videoId;
    } else if (_automatic) {
        s.id.clear();
        s.videoId.clear();
    }
    // Nothing worth remembering: do not keep an entry.
    if (s.id.empty() && !s.none && s.offsetMs == 0) store.Erase(_level.levelId);
    else store.Set(_level.levelId, s);
    _services.saveSelections(store.ToJson());
}

void Controller::SelectCandidate(int index) {
    if (index < 0 || index >= static_cast<int>(_candidates.size())) return;
    _disabled = false;
    _automatic = false;
    _selected = index;
    SetCurrentFromSelection();
    PersistSelection();
    Notify();
}

void Controller::SelectAutomatic() {
    bool wasDisabled = _disabled;
    _disabled = false;
    _automatic = true;
    PersistSelection();
    if (wasDisabled && _candidates.empty()) {
        StartSearch();  // nothing had been searched yet: search now
        return;
    }
    _selected = PickAutomatic(_candidates);
    SetCurrentFromSelection();
    Notify();
}

void Controller::SelectNone() {
    _disabled = true;
    _current.reset();
    _status = Status::Disabled;
    PersistSelection();
    Notify();
}

void Controller::AdjustOffsetMs(int deltaMs) {
    _offsetMs = std::clamp(_offsetMs + deltaMs, -30000, 30000);
    PersistSelection();
    Notify();
}

void Controller::ResetOffset() {
    _offsetMs = 0;
    PersistSelection();
    Notify();
}

}  // namespace Lyrics
