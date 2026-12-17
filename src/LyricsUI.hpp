#pragma once

namespace GlobalNamespace {
class StandardLevelDetailView;
}
namespace HMUI {
class ViewController;
}

namespace Lyrics::UI {

// Crée (une fois) le bouton "Paroles" sous le bouton Jouer et le replace.
void OnDetailViewEnabled(GlobalNamespace::StandardLevelDetailView* view);
void OnDetailViewDisabled();

// Replace le bouton (la mise en page du jeu peut changer après la sélection d'un morceau).
void RepositionButton();

// Met à jour le texte du bouton et la fenêtre de choix.
void Refresh();

// Page "Paroles" du menu des réglages.
void SettingsActivated(HMUI::ViewController* self, bool firstActivation, bool addedToHierarchy,
                       bool screenSystemEnabling);

}  // namespace Lyrics::UI
