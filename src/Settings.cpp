#include "Settings.hpp"

#include "main.hpp"

namespace Lyrics::Settings {
namespace {

unsigned version = 1;

template <typename T>
T Read(char const* key, T fallback);

template <>
bool Read<bool>(char const* key, bool fallback) {
    auto& doc = getConfig().config;
    if (!doc.IsObject()) return fallback;
    auto it = doc.FindMember(key);
    return it != doc.MemberEnd() && it->value.IsBool() ? it->value.GetBool() : fallback;
}

template <>
float Read<float>(char const* key, float fallback) {
    auto& doc = getConfig().config;
    if (!doc.IsObject()) return fallback;
    auto it = doc.FindMember(key);
    return it != doc.MemberEnd() && it->value.IsNumber() ? static_cast<float>(it->value.GetDouble()) : fallback;
}

template <>
int Read<int>(char const* key, int fallback) {
    auto& doc = getConfig().config;
    if (!doc.IsObject()) return fallback;
    auto it = doc.FindMember(key);
    return it != doc.MemberEnd() && it->value.IsInt() ? it->value.GetInt() : fallback;
}

template <>
std::string Read<std::string>(char const* key, std::string fallback) {
    auto& doc = getConfig().config;
    if (!doc.IsObject()) return fallback;
    auto it = doc.FindMember(key);
    return it != doc.MemberEnd() && it->value.IsString() ? std::string(it->value.GetString(), it->value.GetStringLength())
                                                          : fallback;
}

void Assign(rapidjson::Value& v, bool b) { v.SetBool(b); }
void Assign(rapidjson::Value& v, int i) { v.SetInt(i); }
void Assign(rapidjson::Value& v, float f) { v.SetDouble(static_cast<double>(f)); }

template <typename T>
void Write(char const* key, T value) {
    auto& doc = getConfig().config;
    if (!doc.IsObject()) doc.SetObject();
    auto& alloc = doc.GetAllocator();
    auto it = doc.FindMember(key);
    if (it != doc.MemberEnd()) {
        Assign(it->value, value);
    } else {
        rapidjson::Value v;
        Assign(v, value);
        doc.AddMember(rapidjson::Value(key, alloc), v, alloc);
    }
    getConfig().Write();
    ++version;
}

void WriteString(char const* key, std::string const& value) {
    auto& doc = getConfig().config;
    if (!doc.IsObject()) doc.SetObject();
    auto& alloc = doc.GetAllocator();
    rapidjson::Value v(value.c_str(), static_cast<rapidjson::SizeType>(value.size()), alloc);
    auto it = doc.FindMember(key);
    if (it != doc.MemberEnd()) {
        it->value = v;
    } else {
        doc.AddMember(rapidjson::Value(key, alloc), v, alloc);
    }
    getConfig().Write();
    ++version;
}

}  // namespace

void Load() {
    getConfig().Load();
    if (!getConfig().config.IsObject()) getConfig().config.SetObject();
    ++version;
}

bool Enabled() { return Read<bool>("enabled", true); }
void SetEnabled(bool value) { Write<bool>("enabled", value); }

bool ShowNextLine() { return Read<bool>("showNextLine", true); }
void SetShowNextLine(bool value) { Write<bool>("showNextLine", value); }

float Height() { return Read<float>("height", 2.9f); }
void SetHeight(float value) { Write<float>("height", value); }

float Distance() { return Read<float>("distance", 8.0f); }
void SetDistance(float value) { Write<float>("distance", value); }

float FontSize() { return Read<float>("fontSize", 3.0f); }
void SetFontSize(float value) { Write<float>("fontSize", value); }

int GlobalOffsetMs() { return Read<int>("globalOffsetMs", 0); }
void SetGlobalOffsetMs(int value) { Write<int>("globalOffsetMs", value); }

bool UseCustomFont() { return Read<bool>("useCustomFont", true); }
void SetUseCustomFont(bool value) { Write<bool>("useCustomFont", value); }
std::string CurrentColor() { return Read<std::string>("currentColor", "#FFFFFF"); }
void SetCurrentColor(std::string const& hex) { WriteString("currentColor", hex); }
std::string NextColor() { return Read<std::string>("nextColor", "#C7CCDB"); }
void SetNextColor(std::string const& hex) { WriteString("nextColor", hex); }
std::string PreviousColor() { return Read<std::string>("previousColor", "#9AA0B4"); }
void SetPreviousColor(std::string const& hex) { WriteString("previousColor", hex); }
bool Shadow() { return Read<bool>("shadow", true); }
void SetShadow(bool value) { Write<bool>("shadow", value); }
float ShadowOpacity() { return Read<float>("shadowOpacity", 0.8f); }
void SetShadowOpacity(float value) { Write<float>("shadowOpacity", value); }
bool Background() { return Read<bool>("background", false); }
void SetBackground(bool value) { Write<bool>("background", value); }
float BackgroundOpacity() { return Read<float>("backgroundOpacity", 0.35f); }
void SetBackgroundOpacity(float value) { Write<float>("backgroundOpacity", value); }
bool ShowPreviousLine() { return Read<bool>("showPreviousLine", false); }
void SetShowPreviousLine(bool value) { Write<bool>("showPreviousLine", value); }
int SideLineSizePercent() { return Read<int>("sideLineSize", 62); }
void SetSideLineSizePercent(int value) { Write<int>("sideLineSize", value); }
float LineSpacing() { return Read<float>("lineSpacing", 1.0f); }
void SetLineSpacing(float value) { Write<float>("lineSpacing", value); }
int FadeMs() { return Read<int>("fadeMs", 150); }
void SetFadeMs(int value) { Write<int>("fadeMs", value); }
std::string Alignment() { return Read<std::string>("alignment", "Center"); }
void SetAlignment(std::string const& value) { WriteString("alignment", value); }
std::string SyncMode() { return Read<std::string>("syncMode", "Game"); }
void SetSyncMode(std::string const& value) { WriteString("syncMode", value); }

std::string Selections() { return Read<std::string>("selections", "{}"); }
void SetSelections(std::string const& json) { WriteString("selections", json); }

unsigned Version() { return version; }

}  // namespace Lyrics::Settings
