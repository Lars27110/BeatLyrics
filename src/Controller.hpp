#pragma once
// Coeur du mod : recherche, classement et sélection des paroles pour le morceau
// choisi dans le menu. Pur C++ (testé sur PC) : le réseau, le fil principal et
// la sauvegarde sont injectés via `Services`.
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
    Idle,         // aucun morceau
    Searching,    // recherche en cours sur SimpMusic
    Ready,        // des paroles sont prêtes
    NeedsChoice,  // des résultats existent mais aucun n'est assez sûr
    NoResult,     // rien trouvé
    NoSync,       // trouvé, mais sans synchronisation
    Error,        // erreur réseau / serveur
    Disabled,     // l'utilisateur a désactivé les paroles pour ce morceau
};

struct Services {
    // Bloquant, appelé sur un fil de travail. Renvoie le code HTTP (0 = échec réseau).
    std::function<long(std::string const& url, std::string& body)> httpGet;
    // Exécute la fonction sur le fil principal du jeu.
    std::function<void(std::function<void()>)> postToMain;
    std::function<std::string()> loadSelections;
    std::function<void(std::string const&)> saveSelections;
    // Appelé (fil principal) à chaque changement visible par l'interface.
    std::function<void()> onChanged;
};

class Controller : public std::enable_shared_from_this<Controller> {
public:
    static std::shared_ptr<Controller> Create(Services services);

    // Fil principal. Ne relance pas de recherche si c'est le même morceau et
    // que le résultat précédent est encore valable.
    void SetLevel(LevelMeta meta);
    void Refresh();  // force une nouvelle recherche

    Status GetStatus() const { return _status; }
    std::string StatusText() const;       // texte court pour le bouton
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

    // Paroles synchronisées à afficher, ou nullptr.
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
