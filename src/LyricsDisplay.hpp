#pragma once

namespace GlobalNamespace {
class AudioTimeSyncController;
}

namespace Lyrics::Display {

// Appelé à chaque image pendant une partie (après AudioTimeSyncController.Update).
void Tick(GlobalNamespace::AudioTimeSyncController* audioTimeSync);

// Libère l'affichage (fin de partie / changement de scène).
void Destroy();

}  // namespace Lyrics::Display
