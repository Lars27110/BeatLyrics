#include "LyricsDisplay.hpp"

#include "App.hpp"
#include "FontLoader.hpp"
#include "Settings.hpp"
#include "Style.hpp"
#include "main.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TMP_FontAsset.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextMeshProUGUI.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/AudioClip.hpp"
#include "UnityEngine/AudioSource.hpp"
#include "UnityEngine/Canvas.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/RenderMode.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/UI/Image.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/Helpers/getters.hpp"

#include <algorithm>
#include <cmath>

namespace Lyrics::Display {
namespace {

// The lyrics live on a world-space canvas. 1 canvas unit = 1 cm.
constexpr float kCanvasScale = 0.01f;
constexpr float kCanvasWidth = 1000.0f;  // 10 m

struct TextPair {
    TMPro::TextMeshProUGUI* text = nullptr;
    TMPro::TextMeshProUGUI* shadow = nullptr;
};

UnityEngine::GameObject* root = nullptr;
UnityEngine::UI::Image* background = nullptr;
TextPair previous, current, next;

int lastIndex = -2;
float fadeT = 1.0f;
unsigned appliedSettings = 0;
GlobalNamespace::AudioTimeSyncController* checkedFor = nullptr;
GlobalNamespace::AudioTimeSyncController* loggedFor = nullptr;
void const* checkedLyrics = nullptr;
bool durationOk = false;
bool shown = false;

// A destroyed Unity object can keep a non-null C++ pointer: always check.
bool Alive(UnityEngine::Object* object) {
    return object != nullptr && UnityEngine::Object::IsNativeObjectAlive(object);
}

UnityEngine::Color ColorOf(std::string const& hex, float fallbackR, float fallbackG, float fallbackB, float alpha) {
    Rgb c{fallbackR, fallbackG, fallbackB};
    ParseHexColor(hex, c);
    return UnityEngine::Color(c.r, c.g, c.b, alpha);
}

TMPro::TextMeshProUGUI* MakeText(UnityEngine::Transform* parent) {
    // BSML sets up the font, its material and the UI shader data the way the game's own menus do.
    TMPro::TextMeshProUGUI* tmp = BSML::Lite::CreateText(parent, StringW(""), 3.0f);
    tmp->set_raycastTarget(false);
    tmp->set_fontStyle(TMPro::FontStyles::Normal);  // BSML defaults to italic; Montserrat is italic already
    tmp->set_enableWordWrapping(true);
    tmp->set_enableAutoSizing(true);
    tmp->set_overflowMode(TMPro::TextOverflowModes::Overflow);
    return tmp;
}

TextPair MakePair(UnityEngine::Transform* parent) {
    TextPair p;
    p.shadow = MakeText(parent);  // drawn first = behind
    p.text = MakeText(parent);
    return p;
}

TMPro::TextAlignmentOptions AlignmentOption() {
    std::string a = Settings::Alignment();
    if (a == "Left") return TMPro::TextAlignmentOptions::Left;
    if (a == "Right") return TMPro::TextAlignmentOptions::Right;
    return TMPro::TextAlignmentOptions::Center;
}

void Place(TMPro::TextMeshProUGUI* t, float y, float maxSize, TMPro::TMP_FontAsset* font, TMPro::TextAlignmentOptions align) {
    if (!Alive(t)) return;
    if (font && Alive(font)) t->set_font(font);
    t->set_alignment(align);
    t->set_fontSizeMax(maxSize);
    t->set_fontSizeMin(maxSize * 0.45f);
    t->set_fontSize(maxSize);
    auto rect = t->get_rectTransform();
    rect->set_anchorMin({0.5f, 0.5f});
    rect->set_anchorMax({0.5f, 0.5f});
    rect->set_pivot({0.5f, 0.5f});
    rect->set_sizeDelta({kCanvasWidth - 100.0f, maxSize * 1.7f});
    rect->set_anchoredPosition({0.0f, y});
}

struct Metrics {
    float size, sideSize, previousY, nextY, top, bottom;
};

Metrics ComputeMetrics() {
    Metrics m;
    m.size = std::clamp(Settings::FontSize(), 0.5f, 8.0f) * 10.0f;  // font size in canvas units
    float side = std::clamp(Settings::SideLineSizePercent(), 30, 100) / 100.0f;
    float spacing = std::clamp(Settings::LineSpacing(), 0.5f, 2.0f);
    m.sideSize = m.size * side;
    m.nextY = -m.size * 1.30f * spacing;
    m.previousY = m.size * 1.15f * spacing;
    m.top = Settings::ShowPreviousLine() ? m.previousY + m.sideSize * 0.85f : m.size * 0.95f;
    m.bottom = Settings::ShowNextLine() ? m.nextY - m.sideSize * 0.85f : -m.size * 0.95f;
    return m;
}

void Layout() {
    if (!Alive(root)) return;
    auto m = ComputeMetrics();
    root->get_transform()->set_position({0.0f, Settings::Height(), Settings::Distance()});

    TMPro::TMP_FontAsset* font = Settings::UseCustomFont() ? FontLoader::Get() : BSML::Helpers::GetMainTextFont();
    auto align = AlignmentOption();
    float shadowOffset = std::max(1.0f, m.size * 0.05f);

    Place(current.text, 0.0f, m.size, font, align);
    Place(current.shadow, -shadowOffset, m.size, font, align);
    Place(next.text, m.nextY, m.sideSize, font, align);
    Place(next.shadow, m.nextY - shadowOffset, m.sideSize, font, align);
    Place(previous.text, m.previousY, m.sideSize, font, align);
    Place(previous.shadow, m.previousY - shadowOffset, m.sideSize, font, align);
    appliedSettings = Settings::Version();
}

void SetAlpha(float alpha);

bool EnsureObjects() {
    if (Alive(root) && Alive(current.text) && Alive(next.text) && Alive(previous.text)) return true;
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

    // Optional panel behind the text (created first so it is drawn first).
    auto* backgroundObject = UnityEngine::GameObject::New_ctor("Background");
    backgroundObject->get_transform()->SetParent(t, false);
    background = backgroundObject->AddComponent<UnityEngine::UI::Image*>();
    background->set_raycastTarget(false);
    // Default UI material: it honors the color and its transparency. Off unless the user turns it on.
    backgroundObject->SetActive(false);

    previous = MakePair(t);
    current = MakePair(t);
    next = MakePair(t);
    lastIndex = -2;
    Layout();
    SetAlpha(0.0f);
    Logger.info("Lyrics: display created (canvas={}, text={})", rect != nullptr, current.text != nullptr);
    return Alive(root) && Alive(current.text) && Alive(next.text) && Alive(previous.text);
}

// Colors, shadows and panel, with `alpha` as the fade-in factor.
void SetAlpha(float alpha) {
    bool shadowOn = Settings::Shadow();
    float shadowA = shadowOn ? std::clamp(Settings::ShadowOpacity(), 0.0f, 1.0f) * alpha : 0.0f;
    auto apply = [&](TextPair& pair, std::string const& hex, float r, float g, float b, float a) {
        if (Alive(pair.text)) pair.text->set_color(ColorOf(hex, r, g, b, a));
        if (Alive(pair.shadow)) pair.shadow->set_color(UnityEngine::Color(0.0f, 0.0f, 0.0f, shadowA * (a > 0.0f ? 1.0f : 0.0f)));
    };
    apply(current, Settings::CurrentColor(), 1.0f, 1.0f, 1.0f, alpha);
    apply(next, Settings::NextColor(), 0.78f, 0.80f, 0.86f, Settings::ShowNextLine() ? alpha * 0.9f : 0.0f);
    apply(previous, Settings::PreviousColor(), 0.60f, 0.63f, 0.71f, Settings::ShowPreviousLine() ? alpha * 0.8f : 0.0f);
    if (Alive(background)) {
        // A disabled panel is switched off completely (never a white square, never a covered text).
        background->get_gameObject()->SetActive(Settings::Background());
        background->set_color(UnityEngine::Color(0.0f, 0.0f, 0.0f, std::clamp(Settings::BackgroundOpacity(), 0.0f, 1.0f)));
    }
}

void SetTexts(std::string const& prevLine, std::string const& currentLine, std::string const& nextLine) {
    auto set = [](TextPair& pair, std::string const& s) {
        if (Alive(pair.text)) pair.text->set_text(StringW(s));
        if (Alive(pair.shadow)) pair.shadow->set_text(StringW(s));
    };
    set(previous, Settings::ShowPreviousLine() ? prevLine : std::string());
    set(current, currentLine);
    set(next, Settings::ShowNextLine() ? nextLine : std::string());

    // Size the panel to the text.
    if (Alive(background) && Settings::Background()) {
        auto m = ComputeMetrics();
        float width = 0.0f;
        auto widen = [&](TextPair& pair, std::string const& line) {
            if (!line.empty() && Alive(pair.text)) width = std::max(width, pair.text->get_preferredWidth());
        };
        widen(current, currentLine);
        widen(next, Settings::ShowNextLine() ? nextLine : std::string());
        widen(previous, Settings::ShowPreviousLine() ? prevLine : std::string());
        width = std::clamp(width + m.size * 1.2f, m.size * 6.0f, kCanvasWidth - 100.0f);
        auto rect = background->get_rectTransform();
        rect->set_anchorMin({0.5f, 0.5f});
        rect->set_anchorMax({0.5f, 0.5f});
        rect->set_pivot({0.5f, 0.5f});
        rect->set_sizeDelta({width, m.top - m.bottom + m.size * 0.3f});
        rect->set_anchoredPosition({0.0f, (m.top + m.bottom) / 2.0f});
    }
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
    background = nullptr;
    previous = current = next = TextPair{};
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

    // Safety: only show lyrics if the audio track matches the selected song
    // (avoids lyrics from another song, tutorial, etc.).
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

    // Time source. "Game" = the game's own song time (what the notes are timed against: it follows
    // pause, speed and latency compensation). "Audio" = the raw audio source position.
    bool useAudio = Settings::SyncMode() == "Audio" && audioAlive;
    double time = useAudio ? static_cast<double>(audio->get_time()) : static_cast<double>(atsc->get_songTime());
    if (loggedFor != atsc && time > 4.0) {
        loggedFor = atsc;
        Logger.info("Lyrics timing: songTime {:.3f} s, audioSource.time {:.3f} s, audioLatency {:.3f} s, mode {}",
                    static_cast<double>(atsc->get_songTime()), audioAlive ? static_cast<double>(audio->get_time()) : -1.0,
                    static_cast<double>(atsc->_audioLatency), useAudio ? "Audio" : "Game");
    }

    // Per-song delay + global delay. The fade-in is centered on the timestamp: a line starts
    // appearing half a fade early so that it is fully visible exactly when it should be.
    double fadeSeconds = std::max(0, Settings::FadeMs()) / 1000.0;
    double effective = time - controller->OffsetMs() / 1000.0 - Settings::GlobalOffsetMs() / 1000.0 + fadeSeconds / 2.0;
    int index = FindDisplayIndex(*lyrics, effective);  // never expires: the last lyric stays on screen

    if (!EnsureObjects()) return;
    if (!shown) {
        root->SetActive(true);
        shown = true;
        lastIndex = -2;
        Logger.info("Lyrics: display active ({} lines)", lyrics->lines.size());
    }
    if (appliedSettings != Settings::Version()) {
        Layout();
        lastIndex = -2;  // force the text to refresh
    }

    if (index != lastIndex) {
        lastIndex = index;
        fadeT = fadeSeconds <= 0.0 ? 1.0f : 0.0f;
        std::string prevLine, currentLine, nextLine;
        int nextIndex = NextTextIndex(*lyrics, index);
        if (index >= 0) {
            currentLine = lyrics->lines[static_cast<size_t>(index)].text;
            int prevIndex = PrevTextIndex(*lyrics, index);
            if (prevIndex >= 0) prevLine = lyrics->lines[static_cast<size_t>(prevIndex)].text;
        }
        // Before the first line the panel is already there, showing what is coming.
        if (nextIndex >= 0) nextLine = lyrics->lines[static_cast<size_t>(nextIndex)].text;
        SetTexts(prevLine, currentLine, nextLine);
        SetAlpha(fadeSeconds <= 0.0 ? 1.0f : 0.35f);
    }
    if (fadeT < 1.0f) {
        fadeT = std::min(1.0f, fadeT + static_cast<float>(UnityEngine::Time::get_unscaledDeltaTime() / fadeSeconds));
        SetAlpha(0.35f + 0.65f * fadeT);  // starts at 35 % so lines never blink out
    }
}

}  // namespace Lyrics::Display
