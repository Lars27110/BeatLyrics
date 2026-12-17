#pragma once
// Normalisation des titres et classement des résultats de recherche.
// Aucune dépendance au jeu : testé sur PC (voir tests/).
#include <string>
#include <vector>

namespace Lyrics {

// Informations du morceau sélectionné dans Beat Saber.
struct LevelMeta {
    std::string levelId;
    std::string title;
    std::string subTitle;
    std::string artist;
    double durationSec = 0.0;
    bool Valid() const { return !levelId.empty() && !title.empty(); }
};

// Une entrée de la base SimpMusic. Les paroles ne sont gardées qu'en mémoire
// vive pendant que le morceau est sélectionné : rien n'est écrit sur le disque.
struct Candidate {
    std::string id;
    std::string videoId;
    std::string title;
    std::string artist;
    std::string album;
    int durationSec = 0;  // 0 = inconnue
    int votes = 0;
    bool hasSynced = false;
    bool hasPlain = false;
    std::string synced;  // LRC, en mémoire uniquement
    double score = 0.0;  // rempli par RankCandidates
};

// Minuscule, sans accents latins, sans ponctuation, sans (...)/[...] ni "feat. ...".
std::string NormalizeTitle(std::string const& s);

// Similarité de Dice sur les mots, 0..1.
double TokenDice(std::string const& a, std::string const& b);

double ScoreCandidate(LevelMeta const& level, Candidate const& candidate);

// Calcule le score de chaque entrée, retire les doublons (même id) et trie
// du meilleur au moins bon (les entrées synchronisées d'abord à score égal).
void RankCandidates(LevelMeta const& level, std::vector<Candidate>& candidates);

// Index de l'entrée à choisir automatiquement, -1 si aucune n'est assez sûre.
int PickAutomatic(std::vector<Candidate> const& ranked);

// Requêtes de recherche à essayer, de la plus précise à la plus large.
std::vector<std::string> BuildQueries(LevelMeta const& level);

// Écart de durée en secondes (paroles - morceau), ou un grand nombre si inconnu.
double DurationDelta(LevelMeta const& level, Candidate const& candidate);

}  // namespace Lyrics
