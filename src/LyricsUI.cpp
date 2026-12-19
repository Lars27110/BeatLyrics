#include "LyricsUI.hpp"

#include "App.hpp"
#include "Settings.hpp"
#include "main.hpp"

#include "GlobalNamespace/StandardLevelDetailView.hpp"
#include "HMUI/ViewController.hpp"
#include "Style.hpp"
#include "TMPro/FontStyles.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "TMPro/TextMeshProUGUI.hpp"
#include "TMPro/TextOverflowModes.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/UI/Button.hpp"
#include "UnityEngine/UI/LayoutElement.hpp"
#include "UnityEngine/Vector2.hpp"
#include "UnityEngine/Vector3.hpp"

#include "bsml/shared/BSML-Lite.hpp"
#include "bsml/shared/BSML/Components/ModalView.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <span>
#include <string_view>
#include <cstdio>
#include <string>
#include <vector>

namespace Lyrics::UI {
namespace {

constexpr int kRows = 5;
constexpr float kModalW = 100.0f;
constexpr float kModalH = 92.0f;

UnityEngine::UI::Button* openButton = nullptr;
UnityEngine::UI::Button* playButton = nullptr;
BSML::ModalView* modal = nullptr;
bool modalBuilt = false;

TMPro::TextMeshProUGUI* titleText = nullptr;
TMPro::TextMeshProUGUI* statusText = nullptr;
TMPro::TextMeshProUGUI* pageText = nullptr;
TMPro::TextMeshProUGUI* offsetText = nullptr;
UnityEngine::UI::Button* rows[kRows] = {};
UnityEngine::UI::Button* prevButton = nullptr;
UnityEngine::UI::Button* nextButton = nullptr;
int page = 0;

bool Alive(UnityEngine::Object* o) { return o != nullptr && UnityEngine::Object::IsNativeObjectAlive(o); }

// Places an element relative to the parent's center: (x, y) from the center, y pointing up.
void Place(UnityEngine::Component* c, float x, float y, float w, float h) {
    auto* rt = c->GetComponent<UnityEngine::RectTransform*>();
    if (!rt) return;
    rt->set_anchorMin({0.5f, 0.5f});
    rt->set_anchorMax({0.5f, 0.5f});
    rt->set_pivot({0.5f, 0.5f});
    rt->set_sizeDelta({w, h});
    rt->set_anchoredPosition({x, y});
}

TMPro::TextMeshProUGUI* ButtonLabel(UnityEngine::UI::Button* b) {
    return b->GetComponentInChildren<TMPro::TextMeshProUGUI*>();
}

void StyleButton(UnityEngine::UI::Button* b, float fontSize) {
    BSML::Lite::SetButtonTextSize(b, fontSize);
    if (auto* label = ButtonLabel(b)) {
        label->set_enableWordWrapping(false);
        label->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
    }
}

UnityEngine::UI::Button* MakeButton(UnityEngine::Transform* parent, std::string const& text, float x, float y, float w,
                                    float h, float fontSize, std::function<void()> onClick) {
    auto* b = BSML::Lite::CreateUIButton(parent, StringW(text), UnityEngine::Vector2(0, 0), UnityEngine::Vector2(w, h),
                                         std::move(onClick));
    // In a free-form window (no layout group), the size comes from the RectTransform.
    if (auto* le = b->GetComponent<UnityEngine::UI::LayoutElement*>()) {
        le->set_preferredWidth(w);
        le->set_preferredHeight(h);
    }
    Place(b, x, y, w, h);
    StyleButton(b, fontSize);
    return b;
}

TMPro::TextMeshProUGUI* MakeLabel(UnityEngine::Transform* parent, std::string const& text, float fontSize, float x, float y,
                                  float w, float h, TMPro::TextAlignmentOptions alignment) {
    auto* label = BSML::Lite::CreateText(parent, StringW(text), fontSize, UnityEngine::Vector2(x, y), UnityEngine::Vector2(w, h));
    label->set_fontStyle(TMPro::FontStyles::Normal);  // BSML makes text italic by default
    label->set_alignment(alignment);
    label->set_enableWordWrapping(false);
    label->set_overflowMode(TMPro::TextOverflowModes::Ellipsis);
    return label;
}

std::string Escape(std::string s) {
    for (auto& c : s)
        if (c == '<') c = '(';
    return s;
}

std::string FormatTime(int seconds) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d:%02d", seconds / 60, seconds % 60);
    return buf;
}

std::string FormatOffset(int ms) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%+d ms", ms);
    return buf;
}

std::string RowText(Candidate const& c, double durationDelta, bool selected) {
    std::string out = selected ? "<b>> " : "";
    out += Escape(c.title) + " - " + Escape(c.artist) + "  ";
    char const* color = "#9a9a9a";
    if (durationDelta < 1e8) {
        double d = std::fabs(durationDelta);
        color = d <= 3.0 ? "#6cff6c" : (d <= 10.0 ? "#ffb84d" : "#ff6b6b");
    }
    out += std::string("<color=") + color + ">" + (c.durationSec > 0 ? FormatTime(c.durationSec) : "?:??") + "</color>";
    if (!c.source.empty()) out += " <color=#7aa7ff>" + Escape(c.source) + "</color>";
    if (!c.hasSynced) out += " <color=#9a9a9a>(not synced)</color>";
    if (selected) out += "</b>";
    return out;
}

void RefreshModal() {
    if (!modalBuilt || !Alive(modal)) return;
    auto const& controller = App::GetController();
    if (!controller) return;

    auto const& level = controller->Level();
    titleText->set_text(StringW("Lyrics - " + Escape(level.title)));

    std::string status;
    switch (controller->GetStatus()) {
        case Status::Searching: status = "Searching SimpMusic..."; break;
        case Status::Ready:
            status = controller->IsAutomatic() ? "Automatic pick (best match)" : "Manual pick";
            break;
        case Status::NeedsChoice: status = "No confident match: pick the right line"; break;
        case Status::NoResult: status = "No lyrics found for this song"; break;
        case Status::NoSync: status = "This entry has no timing information"; break;
        case Status::Error: status = "Error: " + Escape(controller->ErrorDetail()); break;
        case Status::Disabled: status = "Lyrics turned off for this song"; break;
        default: status = ""; break;
    }
    statusText->set_text(StringW(status));

    auto const& cands = controller->Candidates();
    int pages = std::max(1, static_cast<int>((cands.size() + kRows - 1) / kRows));
    page = std::clamp(page, 0, pages - 1);
    for (int i = 0; i < kRows; ++i) {
        int index = page * kRows + i;
        auto* row = rows[i];
        if (!Alive(row)) continue;
        bool exists = index < static_cast<int>(cands.size());
        row->get_gameObject()->SetActive(exists);
        if (exists) {
            auto const& c = cands[static_cast<size_t>(index)];
            if (auto* label = ButtonLabel(row))
                label->set_text(StringW(RowText(c, DurationDelta(level, c), controller->SelectedIndex() == index)));
        }
    }
    pageText->set_text(StringW("Page " + std::to_string(page + 1) + "/" + std::to_string(pages)));
    prevButton->set_interactable(page > 0);
    nextButton->set_interactable(page + 1 < pages);
    offsetText->set_text(StringW("Delay: " + FormatOffset(controller->OffsetMs())));
}

void BuildModal(UnityEngine::Transform* parent) {
    modal = BSML::Lite::CreateModal(parent, UnityEngine::Vector2(kModalW, kModalH), nullptr, true);
    auto* t = modal->get_transform().ptr();

    titleText = MakeLabel(t, "Lyrics", 4.2f, 0, 40, 92, 6, TMPro::TextAlignmentOptions::Center);
    titleText->set_fontStyle(TMPro::FontStyles::Bold);
    statusText = MakeLabel(t, "", 3.0f, 0, 34, 92, 5, TMPro::TextAlignmentOptions::Center);
    statusText->set_color({0.7f, 0.7f, 0.75f, 1.0f});

    for (int i = 0; i < kRows; ++i) {
        float y = 26.0f - 9.0f * static_cast<float>(i);
        rows[i] = MakeButton(t, "", 0, y, 94, 8, 2.8f, [i]() {
            auto const& controller = App::GetController();
            if (controller) controller->SelectCandidate(page * kRows + i);
        });
    }

    prevButton = MakeButton(t, "<", -34, -20, 14, 7, 3.4f, []() { --page; RefreshModal(); });
    nextButton = MakeButton(t, ">", 34, -20, 14, 7, 3.4f, []() { ++page; RefreshModal(); });
    pageText = MakeLabel(t, "Page 1/1", 3.2f, 0, -20, 40, 6, TMPro::TextAlignmentOptions::Center);

    offsetText = MakeLabel(t, "Delay: +0 ms", 3.0f, -34, -29, 30, 6, TMPro::TextAlignmentOptions::Left);
    auto nudge = [](int ms) {
        return [ms]() {
            if (auto const& c = App::GetController()) c->AdjustOffsetMs(ms);
        };
    };
    MakeButton(t, "-100", -6, -29, 11, 7, 2.8f, nudge(-100));
    MakeButton(t, "-10", 6, -29, 11, 7, 2.8f, nudge(-10));
    MakeButton(t, "+10", 18, -29, 11, 7, 2.8f, nudge(10));
    MakeButton(t, "+100", 30, -29, 11, 7, 2.8f, nudge(100));
    MakeButton(t, "0", 42, -29, 9, 7, 2.8f, []() {
        if (auto const& c = App::GetController()) c->ResetOffset();
    });

    MakeButton(t, "Auto", -36, -39, 22, 8, 3.2f, []() {
        if (auto const& c = App::GetController()) c->SelectAutomatic();
    });
    MakeButton(t, "None", -12, -39, 22, 8, 3.2f, []() {
        if (auto const& c = App::GetController()) c->SelectNone();
    });
    MakeButton(t, "Retry", 12, -39, 22, 8, 3.2f, []() {
        if (auto const& c = App::GetController()) c->Refresh();
    });
    MakeButton(t, "Close", 36, -39, 22, 8, 3.2f, []() {
        if (Alive(modal)) modal->Hide();
    });
    modalBuilt = true;
}

void OpenModal(UnityEngine::Transform* parent) {
    if (!Alive(modal) || !modalBuilt) {
        modalBuilt = false;
        BuildModal(parent);
    }
    page = 0;
    // Jump straight to the page of the current choice
    if (auto const& c = App::GetController(); c && c->SelectedIndex() >= 0) page = c->SelectedIndex() / kRows;
    RefreshModal();
    modal->Show();
}

}  // namespace

void RepositionButton() {
    if (!Alive(openButton) || !Alive(playButton)) return;
    auto* playRect = playButton->GetComponent<UnityEngine::RectTransform*>();
    auto* myRect = openButton->GetComponent<UnityEngine::RectTransform*>();
    if (!playRect || !myRect) return;

    auto rect = playRect->get_rect();
    float width = std::max(rect.get_width(), 20.0f);
    float height = 8.0f;
    myRect->set_anchorMin({0.5f, 0.5f});
    myRect->set_anchorMax({0.5f, 0.5f});
    myRect->set_pivot({0.5f, 0.5f});
    myRect->set_sizeDelta({width, height});

    // Just below the Play button, centered on it (independent of the Play button's pivot).
    auto center = rect.get_center();
    float y = rect.get_yMin() - 1.5f - height / 2.0f;
    myRect->set_position(playRect->TransformPoint(UnityEngine::Vector3(center.x, y, 0.0f)));
}

void OnDetailViewEnabled(GlobalNamespace::StandardLevelDetailView* view) {
    if (!view) return;
    auto actionButton = view->_actionButton;
    if (!Alive(actionButton.ptr())) return;
    playButton = actionButton.ptr();

    if (!Alive(openButton)) {
        modal = nullptr;
        modalBuilt = false;
        auto parent = playButton->get_transform()->get_parent();
        openButton = BSML::Lite::CreateUIButton(parent, StringW("Lyrics"), []() {
            if (Alive(playButton)) OpenModal(playButton->get_transform()->get_parent()->get_parent());
        });
        if (auto* le = openButton->get_gameObject()->GetComponent<UnityEngine::UI::LayoutElement*>())
            le->set_ignoreLayout(true);
        else
            openButton->get_gameObject()->AddComponent<UnityEngine::UI::LayoutElement*>()->set_ignoreLayout(true);
        StyleButton(openButton, 3.2f);
        Logger.info("Lyrics: button created under the Play button");
    }
    Refresh();
    RepositionButton();
    // The game finishes its layout after activation: reposition once it is stable.
    BSML::MainThreadScheduler::ScheduleAfterTime(0.15f, []() { RepositionButton(); });
}

void OnDetailViewDisabled() {
    if (Alive(modal)) modal->Hide();
}

void Refresh() {
    if (Alive(openButton)) {
        if (auto const& controller = App::GetController()) BSML::Lite::SetButtonText(openButton, StringW(controller->StatusText()));
        else BSML::Lite::SetButtonText(openButton, StringW("Lyrics"));
    }
    RefreshModal();
}

namespace {

struct ColorPreset {
    char const* name;
    char const* hex;
};
constexpr ColorPreset kPresets[] = {
    {"White", "#FFFFFF"}, {"Yellow", "#FFE45C"}, {"Orange", "#FF9F43"}, {"Red", "#FF5C5C"},
    {"Pink", "#FF7EC8"},  {"Purple", "#B388FF"}, {"Blue", "#5CA8FF"},   {"Cyan", "#5CE6FF"},
    {"Green", "#6CFF8A"}, {"Light gray", "#C7CCDB"}, {"Gray", "#9AA0B4"}, {"Black", "#000000"},
};

// A page is a scrolling list of controls: keep each page short, like the pages of other mods.
struct Page {
    UnityW<UnityEngine::Transform> t;

    void Toggle(char const* label, bool value, void (*set)(bool)) {
        BSML::Lite::CreateToggle(t, StringW(label), value, [set](bool v) { set(v); });
    }
    void Number(char const* label, int decimals, float step, float value, float min, float max, std::function<void(float)> set) {
        BSML::Lite::CreateIncrementSetting(t, StringW(label), decimals, step, value, min, max, std::move(set));
    }
    void Choice(char const* label, std::string const& current, std::span<std::string_view> values, std::function<void(std::string)> set) {
        BSML::Lite::CreateDropdown(t, StringW(label), StringW(current), values, [set](StringW v) { set(static_cast<std::string>(v)); });
    }
    void Color(char const* label, std::string const& hex, void (*set)(std::string const&)) {
        static std::array<std::string_view, std::size(kPresets) + 1> names = [] {
            std::array<std::string_view, std::size(kPresets) + 1> n{};
            for (size_t i = 0; i < std::size(kPresets); ++i) n[i] = kPresets[i].name;
            n[std::size(kPresets)] = "Custom";
            return n;
        }();
        std::string current = "Custom";
        for (auto const& p : kPresets)
            if (hex == p.hex) current = p.name;
        BSML::Lite::CreateDropdown(t, StringW(label), StringW(current), std::span<std::string_view>(names), [set](StringW v) {
            std::string chosen = static_cast<std::string>(v);
            for (auto const& p : kPresets)
                if (chosen == p.name) set(p.hex);  // "Custom" keeps the current color
        });
    }
};

Page StartPage(HMUI::ViewController* self) {
    auto* container = BSML::Lite::CreateScrollableSettingsContainer(self->get_transform());
    return Page{container->get_transform()};
}

std::array<std::string_view, 3> alignments{"Center", "Left", "Right"};
std::array<std::string_view, 2> syncModes{"Game", "Audio"};

}  // namespace

// Page 1: what is shown, where, and how big.
void SettingsGeneral(HMUI::ViewController* self, bool firstActivation, bool, bool) {
    if (!firstActivation) return;
    auto p = StartPage(self);
    p.Toggle("Show lyrics", Settings::Enabled(), Settings::SetEnabled);
    p.Toggle("Show next line", Settings::ShowNextLine(), Settings::SetShowNextLine);
    p.Toggle("Show previous line", Settings::ShowPreviousLine(), Settings::SetShowPreviousLine);
    p.Number("Height (m)", 1, 0.1f, Settings::Height(), 0.5f, 5.0f, [](float v) { Settings::SetHeight(v); });
    p.Number("Distance (m)", 1, 0.5f, Settings::Distance(), 2.0f, 20.0f, [](float v) { Settings::SetDistance(v); });
    p.Number("Text size", 2, 0.25f, Settings::FontSize(), 1.0f, 8.0f, [](float v) { Settings::SetFontSize(v); });
    p.Number("Side lines size (%)", 0, 5.0f, static_cast<float>(Settings::SideLineSizePercent()), 30.0f, 100.0f,
             [](float v) { Settings::SetSideLineSizePercent(static_cast<int>(std::lround(v))); });
    p.Number("Line spacing", 1, 0.1f, Settings::LineSpacing(), 0.5f, 2.0f, [](float v) { Settings::SetLineSpacing(v); });
    p.Choice("Alignment", Settings::Alignment(), std::span<std::string_view>(alignments),
             [](std::string v) { Settings::SetAlignment(v); });
}

// Page 2: font, colors, shadow, background.
void SettingsStyle(HMUI::ViewController* self, bool firstActivation, bool, bool) {
    if (!firstActivation) return;
    auto p = StartPage(self);
    p.Toggle("Montserrat font", Settings::UseCustomFont(), Settings::SetUseCustomFont);
    p.Color("Current line color", Settings::CurrentColor(), Settings::SetCurrentColor);
    p.Color("Next line color", Settings::NextColor(), Settings::SetNextColor);
    p.Color("Previous line color", Settings::PreviousColor(), Settings::SetPreviousColor);
    p.Toggle("Text shadow", Settings::Shadow(), Settings::SetShadow);
    p.Number("Shadow opacity", 1, 0.1f, Settings::ShadowOpacity(), 0.0f, 1.0f, [](float v) { Settings::SetShadowOpacity(v); });
    p.Toggle("Background panel", Settings::Background(), Settings::SetBackground);
    p.Number("Background opacity", 2, 0.05f, Settings::BackgroundOpacity(), 0.0f, 1.0f,
             [](float v) { Settings::SetBackgroundOpacity(v); });
}

// Page 3: timing.
void SettingsSync(HMUI::ViewController* self, bool firstActivation, bool, bool) {
    if (!firstActivation) return;
    auto p = StartPage(self);
    p.Choice("Sync clock (Game / Audio)", Settings::SyncMode(), std::span<std::string_view>(syncModes),
             [](std::string v) { Settings::SetSyncMode(v); });
    p.Number("Global delay (ms)", 0, 10.0f, static_cast<float>(Settings::GlobalOffsetMs()), -3000.0f, 3000.0f,
             [](float v) { Settings::SetGlobalOffsetMs(static_cast<int>(std::lround(v))); });
    p.Number("Fade time (ms)", 0, 50.0f, static_cast<float>(Settings::FadeMs()), 0.0f, 1000.0f,
             [](float v) { Settings::SetFadeMs(static_cast<int>(std::lround(v))); });
    auto* note = BSML::Lite::CreateText(p.t, StringW("A positive delay shows the lyrics later. The delay of a single song is set in the Lyrics window under the Play button."), 2.8f);
    note->set_fontStyle(TMPro::FontStyles::Normal);
}

}  // namespace Lyrics::UI
