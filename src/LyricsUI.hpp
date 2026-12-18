#pragma once

namespace GlobalNamespace {
class StandardLevelDetailView;
}
namespace HMUI {
class ViewController;
}

namespace Lyrics::UI {

// Creates (once) the "Lyrics" button under the Play button and repositions it.
void OnDetailViewEnabled(GlobalNamespace::StandardLevelDetailView* view);
void OnDetailViewDisabled();

// Repositions the button (the game's layout can change after a song is selected).
void RepositionButton();

// Updates the button text and the selection window.
void Refresh();

// "Lyrics" page of the settings menu.
void SettingsActivated(HMUI::ViewController* self, bool firstActivation, bool addedToHierarchy,
                       bool screenSystemEnabling);

}  // namespace Lyrics::UI
