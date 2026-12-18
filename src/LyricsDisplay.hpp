#pragma once

namespace GlobalNamespace {
class AudioTimeSyncController;
}

namespace Lyrics::Display {

// Called every frame during a song (after AudioTimeSyncController.Update).
void Tick(GlobalNamespace::AudioTimeSyncController* audioTimeSync);

// Releases the display (end of song / scene change).
void Destroy();

}  // namespace Lyrics::Display
