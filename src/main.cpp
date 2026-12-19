#include "main.hpp"

#include "App.hpp"
#include "FontLoader.hpp"
#include "Http.hpp"
#include "LyricsDisplay.hpp"
#include "LyricsUI.hpp"
#include "Settings.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/BeatmapLevel.hpp"
#include "GlobalNamespace/StandardLevelDetailView.hpp"

#include "bsml/shared/BSML.hpp"
#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "songcore/shared/SongCore.hpp"

#include <string>

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

Configuration& getConfig() {
    static Configuration config(modInfo);
    return config;
}

namespace {

void OnLevelSelected(SongCore::API::LevelSelect::LevelWasSelectedEventArgs const& args) {
    auto* level = args.beatmapLevel;
    if (!level) return;
    Lyrics::LevelMeta meta;
    meta.levelId = static_cast<std::string>(level->levelID);
    meta.title = static_cast<std::string>(level->songName);
    meta.subTitle = static_cast<std::string>(level->songSubName);
    meta.artist = static_cast<std::string>(level->songAuthorName);
    meta.durationSec = static_cast<double>(level->songDuration);
    Lyrics::Logger.info("level selected: '{}' by '{}', {} s", meta.title, meta.artist, meta.durationSec);
    if (auto const& controller = Lyrics::App::GetController()) controller->SetLevel(std::move(meta));
    // The game re-lays out the panel after a selection: reposition the button afterwards.
    BSML::MainThreadScheduler::ScheduleNextFrame([]() { Lyrics::UI::RepositionButton(); });
}

}  // namespace

// The "Lyrics" button appears together with the song details panel.
MAKE_HOOK_MATCH(StandardLevelDetailView_OnEnable, &GlobalNamespace::StandardLevelDetailView::OnEnable, void,
                GlobalNamespace::StandardLevelDetailView* self) {
    StandardLevelDetailView_OnEnable(self);
    Lyrics::UI::OnDetailViewEnabled(self);
}

MAKE_HOOK_MATCH(StandardLevelDetailView_OnDisable, &GlobalNamespace::StandardLevelDetailView::OnDisable, void,
                GlobalNamespace::StandardLevelDetailView* self) {
    Lyrics::UI::OnDetailViewDisabled();
    StandardLevelDetailView_OnDisable(self);
}

// During a song: reads the audio track position and shows the right line.
MAKE_HOOK_MATCH(AudioTimeSyncController_Update, &GlobalNamespace::AudioTimeSyncController::Update, void,
                GlobalNamespace::AudioTimeSyncController* self) {
    AudioTimeSyncController_Update(self);
    Lyrics::Display::Tick(self);
}

MAKE_HOOK_MATCH(AudioTimeSyncController_OnDestroy, &GlobalNamespace::AudioTimeSyncController::OnDestroy, void,
                GlobalNamespace::AudioTimeSyncController* self) {
    Lyrics::Display::Destroy();
    AudioTimeSyncController_OnDestroy(self);
}

MOD_EXTERN_FUNC void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    Paper::Logger::RegisterFileContextId(Lyrics::Logger.tag);
    Lyrics::Logger.info("BeatLyrics setup done (v{})", VERSION);
}

MOD_EXTERN_FUNC void late_load() noexcept {
    il2cpp_functions::Init();
    Lyrics::Settings::Load();
    BSML::Init();
    Lyrics::Http::Init();
    Lyrics::FontLoader::ExtractEmbedded();

    Lyrics::Services services;
    services.httpGet = [](std::string const& url, std::string& body) { return Lyrics::Http::Get(url, body); };
    services.postToMain = [](std::function<void()> f) { BSML::MainThreadScheduler::Schedule(std::move(f)); };
    services.loadSelections = []() { return Lyrics::Settings::Selections(); };
    services.saveSelections = [](std::string const& json) { Lyrics::Settings::SetSelections(json); };
    services.onChanged = []() { Lyrics::UI::Refresh(); };
    services.log = [](std::string const& m) { Lyrics::Logger.info("{}", m); };
    Lyrics::App::SetController(Lyrics::Controller::Create(std::move(services)));

    SongCore::API::LevelSelect::GetLevelWasSelectedEvent() += OnLevelSelected;
    BSML::Register::RegisterSettingsMenu("Lyrics", &Lyrics::UI::SettingsGeneral, false);
    BSML::Register::RegisterSettingsMenu("Lyrics style", &Lyrics::UI::SettingsStyle, false);
    BSML::Register::RegisterSettingsMenu("Lyrics sync", &Lyrics::UI::SettingsSync, false);

    INSTALL_HOOK(Lyrics::Logger, StandardLevelDetailView_OnEnable);
    INSTALL_HOOK(Lyrics::Logger, StandardLevelDetailView_OnDisable);
    INSTALL_HOOK(Lyrics::Logger, AudioTimeSyncController_Update);
    INSTALL_HOOK(Lyrics::Logger, AudioTimeSyncController_OnDestroy);

    Lyrics::Logger.info("BeatLyrics loaded");
}
