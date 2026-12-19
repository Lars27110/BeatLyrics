#pragma once

namespace TMPro {
class TMP_FontAsset;
}

namespace Lyrics::FontLoader {

// Writes the embedded Montserrat ExtraBold Italic file into the mod's data folder
// (only if it is missing or has a different size). Call once at startup.
void ExtractEmbedded();

// The TextMeshPro font asset built from that file, created on first use.
// Returns nullptr if it could not be created: callers then keep the game's font.
TMPro::TMP_FontAsset* Get();

}  // namespace Lyrics::FontLoader
