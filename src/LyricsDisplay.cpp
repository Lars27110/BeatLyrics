#include "LyricsDisplay.hpp"

#include "App.hpp"
#include "Settings.hpp"
#include "main.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TMP_FontAsset.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextMeshProUGUI.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/AudioClip.hpp"
#include "UnityEngine/Canvas.hpp"
#include "UnityEngine/RenderMode.hpp"
#include "UnityEngine/UI/CanvasScaler.hpp"
#include "UnityEngine/AudioSource.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/Helpers/getters.hpp"

#include <algorithm>
#include <cmath>

namespace Lyrics::Display {
namespace {

// The lyrics live on a world-space canvas (the same technique counter mods use).
// 1 canvas unit = 1 cm, so a font size of 30 is a 30 cm tall line.
constexpr float kCanvasScale = 0.01f;
constexpr float kCanvasWidth = 1000.0f;  // 10 m

UnityEngine::GameObject* root = nullptr;
TMPro::TextMeshProUGUI* currentText = nullptr;
TMPro::TextMeshProUGUI* currentShadow = nullptr;
TMPro::TextMeshProUGUI* nextText = nullptr;
TMPro::TextMeshProUGUI* nextShadow = nullptr;

int lastIndex = -2;
float fade = 1.0f;
unsigned appliedSettings = 0;
GlobalNamespace::AudioTimeSyncController* checkedFor = nullptr;
void const* checkedLyrics = nullptr;
bool durationOk = false;
bool shown = false;
GlobalNamespace::AudioTimeSyncController* loggedFor = nullptr;

// A destroyed Unity object can keep a non-null C++ pointer: always check.
bool Alive(UnityEngine::Object* object) {
    return object != nullptr && UnityEngine::Object::IsNativeObjectAlive(object);
}

TMPro::TextMeshProUGUI* MakeText(UnityEngine::Transform* parent) {
    // BSML sets up the font, its material and the UI shader data the way the game's own menus do.
    TMPro::TextMeshProUGUI* tmp = BSML::Lite::CreateText(parent, StringW(""), 3.0f);
    tmp->set_raycastTarget(false);
    tmp->set_fontStyle(TMPro::FontStyles::Normal);  // BSML defaults to italic
    tmp->set_alignment(TMPro::TextAlignmentOptions::Center);
    tmp->set_enableWordWrapping(true);
    tmp->set_enableAutoSizing(true);
    tmp->set_overflowMode(TMPro::TextOverflowModes::Overflow);
    return tmp;
}

void Layout() {
    if (!Alive(root)) return;
    float size = std::clamp(Settings::FontSize(), 0.5f, 8.0f) * 10.0f;  // font size in canvas units
    root->get_transform()->set_position({0.0f, Settings::Height(), Settings::Distance()});

    auto place = [&](TMPro::TextMeshProUGUI* t, float y, float maxSize) {
        if (!Alive(t)) return;
        t->set_fontSizeMax(maxSize);
        t->set_fontSizeMin(maxSize * 0.45f);
        t->set_fontSize(maxSize);
        auto rect = t->get_rectTransform();
        rect->set_anchorMin({0.5f, 0.5f});
        rect->set_anchorMax({0.5f, 0.5f});
        rect->set_pivot({0.5f, 0.5f});
        rect->set_sizeDelta({kCanvasWidth - 100.0f, maxSize * 1.7f});
        rect->set_anchoredPosition({0.0f, y});
    };
    float shadow = std::max(1.0f, size * 0.05f);
    place(currentText, 0.0f, size);
    place(currentShadow, -shadow, size);
    float nextY = -size * 1.35f;
    place(nextText, nextY, size * 0.62f);
    place(nextShadow, nextY - shadow, size * 0.62f);
    appliedSettings = Settings::Version();
}

void SetAlpha(float alpha);

bool EnsureObjects() {
    if (Alive(root) && Alive(currentText) && Alive(nextText)) return true;
    root = nullptr;
    // BSML's canvas has the UI layer and the extra shader channels the game's text shaders need
    // (a plain canvas makes the text look distorted).
    auto* go = BSML::Lite::CreateCanvas();
    go->set_name(StringW("LyricsDisplay"));
    root = go;
    auto* canvas = go->GetComponent<UnityEngine::Canvas*>();
    if (canvas) canvas->set_renderMode(UnityEngine::RenderMode::WorldSpace);
    auto* rect = go->GetComponent<UnityEngine::RectTransform*>();
    if (rect) {
        rect->set_sizeDelta({kCanvasWidth, 300.0f});
        rect->set_localScale({kCanvasScale, kCanvasScale, kCanvasScale});
    }
    auto* t = go->get_transform().ptr();
    currentShadow = MakeText(t);
    currentText = MakeText(t);
    nextShadow = MakeText(t);
    nextText = MakeText(t);
    lastIndex = -2;
    Layout();
    SetAlpha(0.0f);
    Logger.info("Lyrics: display created (canvas={}, text={})", rect != nullptr, currentText != nullptr);
    return Alive(root) && Alive(currentText) && Alive(nextText);
}

void SetAlpha(float alpha) {
    auto apply = [&](TMPro::TextMeshProUGUI* t, UnityEngine::Color c) {
        if (Alive(t)) t->set_color(c);
    };
    apply(currentText, {1.0f, 1.0f, 1.0f, alpha});
    apply(currentShadow, {0.0f, 0.0f, 0.0f, alpha * 0.8f});
    bool showNext = Settings::ShowNextLine();
    apply(nextText, {0.78f, 0.80f, 0.86f, showNext ? alpha * 0.85f : 0.0f});
    apply(nextShadow, {0.0f, 0.0f, 0.0f, showNext ? alpha * 0.65f : 0.0f});
}

void SetTexts(std::string const& current, std::string const& next) {
    auto set = [](TMPro::TextMeshProUGUI* t, std::string const& s) {
        if (Alive(t)) t->set_text(StringW(s));
    };
    set(currentText, current);
    set(currentShadow, current);
    bool showNext = Settings::ShowNextLine();
    set(nextText, showNext ? next : std::string());
    set(nextShadow, showNext ? next : std::string());
}

void Hide() {
    if (!shown && !Alive(root)) return;
    if (Alive(root)) root->SetActive(false);
    shown = false;
    lastIndex = -2;
}

}  // namespace

void Destroy() {
    if (Alive(root)) UnityEngine::Object::Destroy(root);
    root = nullptr;
    currentText = currentShadow = nextText = nextShadow = nullptr;
    checkedFor = nullptr;
    loggedFor = nullptr;
    checkedLyrics = nullptr;
    shown = false;
    lastIndex = -2;
}

void Tick(GlobalNamespace::AudioTimeSyncController* atsc) {
    if (!atsc) return;
    auto const& controller = App::GetController();
    if (!controller || !Settings::Enabled()) {
        Hide();
        return;
    }
    auto lyrics = controller->Current();
    if (!lyrics) {
        Hide();
        return;
    }

    auto audio = atsc->_audioSource;
    bool audioAlive = Alive(audio.ptr());

    // Safety: only show lyrics if the audio track matches the
    // selected song (avoids lyrics from another song, tutorial, etc.).
    if (checkedFor != atsc || checkedLyrics != lyrics.get()) {
        checkedFor = atsc;
        checkedLyrics = lyrics.get();
        durationOk = true;
        double expected = controller->Level().durationSec;
        if (audioAlive && expected > 0.0) {
            auto clip = audio->get_clip();
            if (Alive(clip.ptr())) {
                double actual = static_cast<double>(clip->get_length());
                // Custom levels sometimes report a slightly wrong duration: stay tolerant.
                durationOk = std::fabs(actual - expected) < 10.0;
                Logger.info("Lyrics: audio length {:.1f} s, selected song {:.1f} s -> {}", actual, expected,
                            durationOk ? "match" : "MISMATCH, lyrics hidden");
            }
        }
    }
    if (!durationOk) {
        Hide();
        return;
    }

    // The game's own song time: it is what the notes are timed against, so it already follows
    // the audio the player actually hears (pause, speed, latency compensation).
    double time = static_cast<double>(atsc->get_songTime());
    if (loggedFor != atsc && time > 4.0) {
        loggedFor = atsc;
        Logger.info("Lyrics timing: songTime {:.3f} s, audioSource.time {:.3f} s, audioLatency {:.3f} s", time,
                    audioAlive ? static_cast<double>(audio->get_time()) : -1.0, static_cast<double>(atsc->_audioLatency));
    }
    if (time >= static_cast<double>(atsc->get_songEndTime())) {
        Hide();
        return;
    }

    double effective = time - controller->OffsetMs() / 1000.0 - Settings::GlobalOffsetMs() / 1000.0;
    int index = FindLineIndex(*lyrics, effective);

    if (!EnsureObjects()) return;
    if (!shown) {
        root->SetActive(true);
        shown = true;
        Logger.info("Lyrics: display active ({} lines)", lyrics->lines.size());
    }
    if (appliedSettings != Settings::Version()) {
        Layout();
        lastIndex = -2;  // force the text to refresh
    }

    if (index != lastIndex) {
        lastIndex = index;
        fade = 0.0f;
        std::string current, next;
        if (index >= 0) {
            current = lyrics->lines[static_cast<size_t>(index)].text;
            // Next non-empty line
            for (size_t i = static_cast<size_t>(index) + 1; i < lyrics->lines.size(); ++i)
                if (!lyrics->lines[i].text.empty()) {
                    next = lyrics->lines[i].text;
                    break;
                }
        }
        SetTexts(current, next);
    }
    if (fade < 1.0f) {
        fade = std::min(1.0f, fade + UnityEngine::Time::get_unscaledDeltaTime() / 0.18f);
        SetAlpha(fade);
    }
}

}  // namespace Lyrics::Display
