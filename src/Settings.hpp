#pragma once
// Réglages du mod, enregistrés dans le fichier de configuration du mod.
#include <string>

namespace Lyrics::Settings {

void Load();

bool Enabled();
void SetEnabled(bool value);

bool ShowNextLine();
void SetShowNextLine(bool value);

// Hauteur (m) et distance (m) du texte devant le joueur, taille relative.
float Height();
void SetHeight(float value);
float Distance();
void SetDistance(float value);
float FontSize();
void SetFontSize(float value);

// Décalage global (ms) appliqué à tous les morceaux : + = paroles plus tard.
int GlobalOffsetMs();
void SetGlobalOffsetMs(int value);

// Choix de paroles par morceau (JSON : identifiants uniquement, jamais de texte).
std::string Selections();
void SetSelections(std::string const& json);

// Incrémenté à chaque changement, pour que l'affichage se remette à jour.
unsigned Version();

}  // namespace Lyrics::Settings
