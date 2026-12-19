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

// --- Style ---
// Use the embedded Montserrat ExtraBold Italic font (false = the game's own font).
bool UseCustomFont();
void SetUseCustomFont(bool value);
// Colors as "#RRGGBB".
std::string CurrentColor();
void SetCurrentColor(std::string const& hex);
std::string NextColor();
void SetNextColor(std::string const& hex);
std::string PreviousColor();
void SetPreviousColor(std::string const& hex);
bool Shadow();
void SetShadow(bool value);
float ShadowOpacity();  // 0..1
void SetShadowOpacity(float value);
bool Background();
void SetBackground(bool value);
float BackgroundOpacity();  // 0..1
void SetBackgroundOpacity(float value);
bool ShowPreviousLine();
void SetShowPreviousLine(bool value);
int SideLineSizePercent();  // size of previous/next lines relative to the current one
void SetSideLineSizePercent(int value);
float LineSpacing();  // 0.5 .. 2
void SetLineSpacing(float value);
int FadeMs();  // 0 = instant
void SetFadeMs(int value);
std::string Alignment();  // "Center" | "Left" | "Right"
void SetAlignment(std::string const& value);

// --- Sync ---
// "Game" = the game's song time (default), "Audio" = the raw audio source time.
std::string SyncMode();
void SetSyncMode(std::string const& value);

// Global offset (ms) applied to every song: + = lyrics later.
int GlobalOffsetMs();
void SetGlobalOffsetMs(int value);

// Lyrics choice per song (JSON: ids only, never any text).
std::string Selections();
void SetSelections(std::string const& json);

// Incremented on every change so the display refreshes.
unsigned Version();

}  // namespace Lyrics::Settings
