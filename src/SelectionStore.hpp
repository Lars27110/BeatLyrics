#pragma once
// Mémorise UNIQUEMENT le choix de l'utilisateur par morceau (identifiant de
// l'entrée SimpMusic + décalage), jamais le texte des paroles.
#include <optional>
#include <string>

namespace Lyrics {

struct Selection {
    std::string id;       // identifiant de l'entrée SimpMusic
    std::string videoId;  // identifiant vidéo de l'entrée
    bool none = false;    // l'utilisateur ne veut pas de paroles pour ce morceau
    int offsetMs = 0;     // décalage manuel (+ = paroles plus tard)
};

class SelectionStore {
public:
    // `json` est la valeur brute enregistrée dans la configuration du mod.
    explicit SelectionStore(std::string json = "{}");

    std::optional<Selection> Get(std::string const& levelId) const;
    void Set(std::string const& levelId, Selection const& selection);
    void Erase(std::string const& levelId);
    std::string ToJson() const;

private:
    std::string _json;
};

}  // namespace Lyrics
