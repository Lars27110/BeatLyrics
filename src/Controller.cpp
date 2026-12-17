#include "Controller.hpp"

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

void Controller::Notify() {
    if (_services.onChanged) _services.onChanged();
}

std::string Controller::StatusText() const {
    switch (_status) {
        case Status::Idle: return "Paroles";
        case Status::Searching: return "Paroles : recherche...";
        case Status::Ready: return _automatic ? "Paroles : auto" : "Paroles : choisies";
        case Status::NeedsChoice: return "Paroles : a choisir";
        case Status::NoResult: return "Paroles : introuvables";
        case Status::NoSync: return "Paroles : non synchro";
        case Status::Error: return "Paroles : erreur reseau";
        case Status::Disabled: return "Paroles : desactivees";
    }
    return "Paroles";
}

void Controller::SetLevel(LevelMeta meta) {
    if (!meta.Valid()) return;
    bool same = meta.levelId == _level.levelId;
    _level = std::move(meta);
    // Même morceau (changement de difficulté) : on garde le résultat s'il est valable.
    if (same && _status != Status::Idle && _status != Status::Error && _status != Status::Searching) return;
    if (same && _status == Status::Searching) return;
    StartSearch();
}

void Controller::Refresh() {
    if (_level.Valid()) StartSearch();
}

void Controller::StartSearch() {
    ++_generation;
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
        // Pas de réseau inutile : l'utilisateur ne veut pas de paroles ici.
        _status = Status::Disabled;
        Notify();
        // On garde quand même la possibilité de les réactiver (SelectAutomatic relance la recherche).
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
        auto fetch = [&](std::string const& url) {
            std::string body;
            long status = services.httpGet(url, body);
            if (status == 200) {
                std::string err;
                if (Simp::ParseLyricsList(body, result.candidates, err)) result.anyOk = true;
                else result.error = err;
            } else if (status == 429) {
                result.rateLimited = true;
                result.error = "trop de requetes, reessaie dans un instant";
            } else if (status == 0) {
                result.networkFailed = true;
                result.error = "connexion impossible";
            } else if (status != 404) {
                result.error = "serveur HTTP " + std::to_string(status);
            } else {
                result.anyOk = true;  // 404 = simplement aucun résultat
            }
            return status;
        };

        for (auto const& q : BuildQueries(level)) {
            long status = fetch(Simp::BuildSearchUrl(q, 15));
            if (status == 429 || status == 0) break;
            // Assez de bons résultats après la première requête : inutile d'insister.
            std::vector<Candidate> probe = result.candidates;
            RankCandidates(level, probe);
            if (!probe.empty() && probe.front().hasSynced && probe.front().score >= 0.85) break;
        }

        // Le choix mémorisé n'apparaît pas dans la recherche : on le demande directement.
        if (!wantedId.empty() && !wantedVideoId.empty() && !result.rateLimited && !result.networkFailed) {
            bool found = std::any_of(result.candidates.begin(), result.candidates.end(),
                                     [&](Candidate const& c) { return c.id == wantedId; });
            if (!found) fetch(Simp::BuildVideoUrl(wantedVideoId));
        }

        if (!services.postToMain) return;
        services.postToMain([weak, generation, result = std::move(result)]() mutable {
            if (auto self = weak.lock()) self->ApplyResults(generation, std::move(result));
        });
    }).detach();
}

void Controller::ApplyResults(unsigned generation, SearchResult result) {
    if (generation != _generation) return;  // le joueur est passé à un autre morceau
    _candidates = std::move(result.candidates);
    RankCandidates(_level, _candidates);

    if (_candidates.empty()) {
        _status = result.anyOk ? Status::NoResult : Status::Error;
        _error = result.error;
        if (result.anyOk) _error.clear();
        Notify();
        return;
    }
    ApplySelection();
}

// Détermine le choix (mémorisé ou automatique), met à jour l'état et notifie.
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
    // Rien de particulier à retenir : on ne garde pas d'entrée.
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
        StartSearch();  // on n'avait rien cherché : on cherche maintenant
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
