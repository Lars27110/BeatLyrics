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

std::string Selections() { return Read<std::string>("selections", "{}"); }
void SetSelections(std::string const& json) { WriteString("selections", json); }

unsigned Version() { return version; }

}  // namespace Lyrics::Settings
