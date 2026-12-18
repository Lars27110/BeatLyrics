#pragma once
// Mod settings, saved in the mod's configuration file.
#include <string>

namespace Lyrics::Settings {

void Load();

bool Enabled();
void SetEnabled(bool value);

bool ShowNextLine();
void SetShowNextLine(bool value);

// Height (m) and distance (m) of the text in front of the player, relative size.
float Height();
void SetHeight(float value);
float Distance();
void SetDistance(float value);
float FontSize();
void SetFontSize(float value);

// Global offset (ms) applied to every song: + = lyrics later.
int GlobalOffsetMs();
void SetGlobalOffsetMs(int value);

// Lyrics choice per song (JSON: ids only, never any text).
std::string Selections();
void SetSelections(std::string const& json);

// Incremented on every change so the display refreshes.
unsigned Version();

}  // namespace Lyrics::Settings
