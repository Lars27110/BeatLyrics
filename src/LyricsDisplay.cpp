#include "LyricsDisplay.hpp"

#include "App.hpp"
#include "Settings.hpp"
#include "main.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TMP_FontAsset.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextMeshPro.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/AudioClip.hpp"
#include "UnityEngine/AudioSource.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Time.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

#include "bsml/shared/Helpers/getters.hpp"

#include <algorithm>
#include <cmath>

namespace Lyrics::Display {
namespace {

UnityEngine::GameObject* root = nullptr;
TMPro::TextMeshPro* currentText = nullptr;
TMPro::TextMeshPro* currentShadow = nullptr;
TMPro::TextMeshPro* nextText = nullptr;
TMPro::TextMeshPro* nextShadow = nullptr;

int lastIndex = -2;
float fade = 1.0f;
unsigned appliedSettings = 0;
GlobalNamespace::AudioTimeSyncController* checkedFor = nullptr;
void const* checkedLyrics = nullptr;
bool durationOk = false;
bool shown = false;

// Un objet Unity détruit peut garder un pointeur C++ non nul : toujours vérifier.
bool Alive(UnityEngine::Object* object) {
    return object != nullptr && UnityEngine::Object::IsNativeObjectAlive(object);
}

TMPro::TextMeshPro* MakeText(UnityEngine::Transform* parent, char const* name) {
    auto* go = UnityEngine::GameObject::New_ctor(name);
    go->get_transform()->SetParent(parent);
    auto* tmp = go->AddComponent<TMPro::TextMeshPro*>();
    if (auto* font = BSML::Helpers::GetMainTextFont()) tmp->set_font(font);
    tmp->set_alignment(TMPro::TextAlignmentOptions::Center);
    tmp->set_enableWordWrapping(true);
    tmp->set_enableAutoSizing(true);
    tmp->set_overflowMode(TMPro::TextOverflowModes::Overflow);
    tmp->set_fontStyle(TMPro::FontStyles::Bold);
    tmp->set_text(StringW(""));
    return tmp;
}

void Layout() {
    if (!Alive(root)) return;
    float size = std::clamp(Settings::FontSize(), 0.5f, 8.0f);
    root->get_transform()->set_position({0.0f, Settings::Height(), Settings::Distance()});

    auto place = [&](TMPro::TextMeshPro* t, float y, float maxSize, float z) {
        if (!Alive(t)) return;
        t->set_fontSizeMax(maxSize);
        t->set_fontSizeMin(maxSize * 0.45f);
        t->set_fontSize(maxSize);
        t->get_rectTransform()->set_sizeDelta({10.0f, maxSize * 0.75f});
        t->get_transform()->set_localPosition({0.0f, y, z});
    };
    float shadow = size * 0.012f;
    place(currentText, 0.0f, size, 0.0f);
    place(currentShadow, -shadow, size, 0.01f);
    float nextY = -size * 0.34f;
    place(nextText, nextY, size * 0.62f, 0.0f);
    place(nextShadow, nextY - shadow, size * 0.62f, 0.01f);

    if (Alive(currentShadow)) currentShadow->set_color({0.0f, 0.0f, 0.0f, 0.0f});
    if (Alive(nextShadow)) nextShadow->set_color({0.0f, 0.0f, 0.0f, 0.0f});
    appliedSettings = Settings::Version();
}

bool EnsureObjects() {
    if (Alive(root) && Alive(currentText) && Alive(nextText)) return true;
    root = nullptr;
    auto* go = UnityEngine::GameObject::New_ctor("LyricsDisplay");
    root = go;
    auto* t = go->get_transform().ptr();
    currentShadow = MakeText(t, "CurrentShadow");
    currentText = MakeText(t, "Current");
    nextShadow = MakeText(t, "NextShadow");
    nextText = MakeText(t, "Next");
    lastIndex = -2;
    Layout();
    return Alive(root) && Alive(currentText) && Alive(nextText);
}

void SetAlpha(float alpha) {
    auto apply = [&](TMPro::TextMeshPro* t, UnityEngine::Color c) {
        if (Alive(t)) t->set_color(c);
    };
    apply(currentText, {1.0f, 1.0f, 1.0f, alpha});
    apply(currentShadow, {0.0f, 0.0f, 0.0f, alpha * 0.8f});
    bool showNext = Settings::ShowNextLine();
    apply(nextText, {0.78f, 0.80f, 0.86f, showNext ? alpha * 0.85f : 0.0f});
    apply(nextShadow, {0.0f, 0.0f, 0.0f, showNext ? alpha * 0.65f : 0.0f});
}

void SetTexts(std::string const& current, std::string const& next) {
    auto set = [](TMPro::TextMeshPro* t, std::string const& s) {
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

    // Sécurité : on n'affiche les paroles que si la piste audio correspond au
    // morceau sélectionné (évite les paroles d'un autre morceau, tutoriel, etc.).
    if (checkedFor != atsc || checkedLyrics != lyrics.get()) {
        checkedFor = atsc;
        checkedLyrics = lyrics.get();
        durationOk = true;
        double expected = controller->Level().durationSec;
        if (audioAlive && expected > 0.0) {
            auto clip = audio->get_clip();
            if (Alive(clip.ptr())) durationOk = std::fabs(static_cast<double>(clip->get_length()) - expected) < 2.0;
        }
        Logger.info("Paroles : piste {} le morceau sélectionné", durationOk ? "correspond à" : "ne correspond pas à");
    }
    if (!durationOk) {
        Hide();
        return;
    }

    // Position dans la piste audio d'origine : c'est la même référence que les
    // horodatages des paroles, quel que soit le décalage de la carte.
    double time = audioAlive ? static_cast<double>(audio->get_time()) : static_cast<double>(atsc->get_songTime());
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
    }
    if (appliedSettings != Settings::Version()) {
        Layout();
        lastIndex = -2;  // force le rafraîchissement du texte
    }

    if (index != lastIndex) {
        lastIndex = index;
        fade = 0.0f;
        std::string current, next;
        if (index >= 0) {
            current = lyrics->lines[static_cast<size_t>(index)].text;
            // Prochaine ligne non vide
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
