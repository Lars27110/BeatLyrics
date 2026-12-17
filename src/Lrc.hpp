#pragma once
// Analyse des paroles synchronisées au format LRC. Aucune dépendance au jeu :
// ce module est testé sur PC (voir tests/).
#include <string>
#include <vector>

namespace Lyrics {

struct Line {
    double time = 0.0;  // secondes depuis le début de la piste
    std::string text;   // vide = pause instrumentale
};

struct SyncedLyrics {
    std::vector<Line> lines;
    bool Empty() const { return lines.empty(); }
};

// Gère [mm:ss.xx], [mm:ss.xxx], [mm:ss], plusieurs horodatages par ligne,
// [offset:±ms], les balises de métadonnées ([ar:], [ti:]...) et les balises
// de mots <mm:ss.xx> (LRC étendu), qui sont retirées du texte.
SyncedLyrics ParseLrc(std::string const& lrc);

// Indice de la ligne active à l'instant t (secondes), -1 si aucune.
// Une ligne n'est plus affichée après maxHoldSeconds sans nouvelle ligne.
int FindLineIndex(SyncedLyrics const& lyrics, double t, double maxHoldSeconds = 12.0);

}  // namespace Lyrics
