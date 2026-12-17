#include "../src/Controller.hpp"
#include "../src/Lrc.hpp"
#include "../src/Matcher.hpp"
#include "../src/SelectionStore.hpp"
#include "../src/SimpApi.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <queue>
#include <thread>

using namespace Lyrics;
static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) { std::printf("ECHEC %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } \
    } while (0)

static void TestLrc() {
    auto l = ParseLrc("\xEF\xBB\xBF[ar:Artiste]\r\n[ti:Titre]\r\n[00:12.50]Bonjour le monde\r\n[00:20.5][01:00.000]Refrain <00:21.00>mot\r\n[00:30]\r\n[bad]x\r\n");
    CHECK(l.lines.size() == 4);
    CHECK(l.lines[0].time > 12.49 && l.lines[0].time < 12.51 && l.lines[0].text == "Bonjour le monde");
    CHECK(l.lines[1].text == "Refrain mot");
    CHECK(l.lines[2].text.empty() && l.lines[2].time == 30.0);
    CHECK(l.lines[3].time == 60.0);
    CHECK(FindLineIndex(l, 5.0) == -1);
    CHECK(FindLineIndex(l, 12.5) == 0);
    CHECK(FindLineIndex(l, 25.0) == 1);
    CHECK(FindLineIndex(l, 31.0) == 2);          // ligne vide = pause
    CHECK(FindLineIndex(l, 50.0) == -1);         // trop longtemps sans nouvelle ligne
    CHECK(FindLineIndex(l, 61.0) == 3);
    auto off = ParseLrc("[offset:+500]\n[00:10.00]a\n");
    CHECK(off.lines.size() == 1 && off.lines[0].time > 9.49 && off.lines[0].time < 9.51);
    CHECK(ParseLrc("").Empty());
    CHECK(ParseLrc("pas de lrc ici\n[xx:yy]truc").Empty());
}

static void TestMatcher() {
    CHECK(NormalizeTitle("Café (feat. Someone) [Remix]") == "cafe");
    CHECK(NormalizeTitle("Song Name - Radio Edit") == "song name");
    CHECK(NormalizeTitle("Hello, World! feat. X") == "hello world");
    CHECK(NormalizeTitle("(Only Brackets)") == "only brackets");
    CHECK(NormalizeTitle("日本語 タイトル") == "日本語 タイトル");

    LevelMeta level{"custom_level_ABC", "Never Gonna Give You Up", "", "Rick Astley", 213.0};
    std::vector<Candidate> c;
    Candidate good; good.id = "1"; good.title = "Never Gonna Give You Up"; good.artist = "Rick Astley"; good.durationSec = 213; good.hasSynced = true;
    Candidate cover; cover.id = "2"; cover.title = "Never Gonna Give You Up (Cover)"; cover.artist = "Some Band"; cover.durationSec = 250; cover.hasSynced = true;
    Candidate other; other.id = "3"; other.title = "Totally Different"; other.artist = "Nobody"; other.durationSec = 100; other.hasSynced = true;
    Candidate plain; plain.id = "4"; plain.title = "Never Gonna Give You Up"; plain.artist = "Rick Astley"; plain.durationSec = 213; plain.hasPlain = true;
    Candidate dup = good;
    c = {other, cover, plain, good, dup};
    RankCandidates(level, c);
    CHECK(c.size() == 4);
    CHECK(c[0].id == "1");
    CHECK(c.back().id == "3");
    CHECK(PickAutomatic(c) == 0);

    // "Artiste - Titre" dans le titre du niveau
    LevelMeta combined{"l2", "Rick Astley - Never Gonna Give You Up", "", "", 214.0};
    std::vector<Candidate> c2 = {good};
    RankCandidates(combined, c2);
    CHECK(PickAutomatic(c2) == 0);

    // Rien de proche : pas de choix automatique
    std::vector<Candidate> c3 = {other};
    RankCandidates(level, c3);
    CHECK(PickAutomatic(c3) == -1);

    auto q = BuildQueries(level);
    CHECK(q.size() == 2 && q[0] == "never gonna give you up rick astley" && q[1] == "never gonna give you up");
    auto q2 = BuildQueries(combined);
    CHECK(!q2.empty() && q2.back() == "never gonna give you up");
}

static void TestSimp() {
    CHECK(Simp::UrlEncode("a b&é") == "a%20b%26%C3%A9");
    CHECK(Simp::BuildSearchUrl("demons", 5) == "https://api-lyrics.simpmusic.org/v1/search?q=demons&limit=5");
    std::vector<Candidate> out; std::string err;
    std::string body = R"({"type":"success","data":[
      {"id":"a1","videoId":"v1","songTitle":"Demons","artistName":"Imagine Dragons","albumName":null,"durationSeconds":177,"plainLyric":"x","syncedLyrics":"[00:01.00]hi","vote":3},
      {"id":"a2","videoId":"v2","songTitle":"Vide","artistName":"X","plainLyric":"  ","syncedLyrics":null},
      {"id":"a3","videoId":"v3","songTitle":"Brut","artistName":"Y","plainLyric":"texte","syncedLyrics":""}
    ],"success":true})";
    CHECK(Simp::ParseLyricsList(body, out, err));
    CHECK(out.size() == 2);
    CHECK(out[0].hasSynced && out[0].durationSec == 177 && out[0].votes == 3 && out[0].album.empty());
    CHECK(!out[1].hasSynced && out[1].hasPlain && out[1].synced.empty());
    std::vector<Candidate> o2;
    CHECK(!Simp::ParseLyricsList(R"({"type":"error","error":{"error":true,"code":404,"reason":"Lyrics not found"},"success":false})", o2, err));
    CHECK(err == "Lyrics not found");
    CHECK(!Simp::ParseLyricsList("<html>", o2, err));
}

static void TestStore() {
    SelectionStore s;
    CHECK(!s.Get("a"));
    s.Set("a", {"id1", "vid1", false, 250});
    s.Set("b", {"", "", true, 0});
    auto a = s.Get("a");
    CHECK(a && a->id == "id1" && a->videoId == "vid1" && !a->none && a->offsetMs == 250);
    CHECK(s.Get("b") && s.Get("b")->none);
    s.Set("a", {"id2", "vid2", false, 0});
    CHECK(s.Get("a")->id == "id2");
    SelectionStore s2(s.ToJson());
    CHECK(s2.Get("a") && s2.Get("a")->id == "id2");
    s2.Erase("a");
    CHECK(!s2.Get("a") && s2.Get("b"));
    SelectionStore broken("pas du json");
    CHECK(!broken.Get("a"));
    broken.Set("z", {"i", "v", false, 1});
    CHECK(broken.Get("z"));
}

struct Harness {
    std::mutex m; std::condition_variable cv; std::queue<std::function<void()>> tasks;
    std::string saved = "{}"; std::vector<std::string> urls; int changed = 0;
    std::function<long(std::string const&, std::string&)> http;
    std::shared_ptr<Controller> c;
    Harness() {
        Services s;
        s.httpGet = [this](std::string const& u, std::string& b) { { std::lock_guard<std::mutex> l(m); urls.push_back(u); } return http(u, b); };
        s.postToMain = [this](std::function<void()> f) { { std::lock_guard<std::mutex> l(m); tasks.push(std::move(f)); } cv.notify_all(); };
        s.loadSelections = [this] { return saved; };
        s.saveSelections = [this](std::string const& j) { saved = j; };
        s.onChanged = [this] { ++changed; };
        c = Controller::Create(s);
    }
    bool Pump() {  // exécute une tâche "fil principal"
        std::unique_lock<std::mutex> l(m);
        if (!cv.wait_for(l, std::chrono::seconds(5), [this] { return !tasks.empty(); })) return false;
        auto f = std::move(tasks.front()); tasks.pop(); l.unlock(); f(); return true;
    }
};

static std::string Json(std::string const& id, std::string const& title, std::string const& artist, int dur, bool synced) {
    return "{\"id\":\"" + id + "\",\"videoId\":\"v" + id + "\",\"songTitle\":\"" + title + "\",\"artistName\":\"" + artist +
           "\",\"durationSeconds\":" + std::to_string(dur) + ",\"plainLyric\":\"p\",\"syncedLyrics\":\"" +
           (synced ? "[00:01.00]un\\n[00:05.00]deux" : "") + "\"}";
}

static void TestController() {
    Harness h;
    h.http = [](std::string const& url, std::string& body) -> long {
        if (url.find("/v1/search?q=") != std::string::npos)
            body = "{\"type\":\"success\",\"success\":true,\"data\":[" + Json("1", "Demons", "Imagine Dragons", 177, true) + "," +
                   Json("2", "Demons", "Cover Band", 200, true) + "]}";
        else if (url.find("/v1/vB") != std::string::npos)
            body = "{\"type\":\"success\",\"success\":true,\"data\":[" + Json("B", "Demons", "Autre", 178, true) + "]}";
        return 200;
    };
    LevelMeta level{"lvl", "Demons", "", "Imagine Dragons", 177.0};
    h.c->SetLevel(level);
    CHECK(h.c->GetStatus() == Status::Searching);
    CHECK(h.Pump());
    CHECK(h.c->GetStatus() == Status::Ready && h.c->IsAutomatic() && h.c->SelectedIndex() == 0);
    CHECK(h.c->Current() && h.c->Current()->lines.size() == 2);
    CHECK(h.saved == "{}");  // rien de mémorisé tant que l'utilisateur ne choisit rien

    h.c->SetLevel(level);  // même morceau (autre difficulté) : pas de nouvelle recherche
    CHECK(h.c->GetStatus() == Status::Ready);

    h.c->SelectCandidate(1);
    CHECK(!h.c->IsAutomatic() && h.c->SelectedIndex() == 1);
    SelectionStore st(h.saved);
    CHECK(st.Get("lvl") && st.Get("lvl")->id == "2");
    CHECK(h.saved.find("[00:01") == std::string::npos);  // jamais de texte de paroles sur disque

    h.c->AdjustOffsetMs(500);
    CHECK(h.c->OffsetMs() == 500 && SelectionStore(h.saved).Get("lvl")->offsetMs == 500);

    h.c->SelectAutomatic();
    CHECK(h.c->IsAutomatic() && h.c->SelectedIndex() == 0);
    CHECK(SelectionStore(h.saved).Get("lvl")->id.empty());

    h.c->SelectNone();
    CHECK(h.c->GetStatus() == Status::Disabled && !h.c->Current());

    // Nouveau morceau : la recherche précédente en retard est ignorée
    LevelMeta other{"lvl2", "Autre Chanson", "", "Quelqu'un", 100.0};
    h.c->SetLevel(other);
    h.c->SetLevel(LevelMeta{"lvl3", "Encore Une", "", "Moi", 90.0});
    int drained = 0; while (drained < 2 && h.Pump()) ++drained;
    CHECK(h.c->Level().levelId == "lvl3");
}

static void TestControllerRestoreAndErrors() {
    Harness h;
    h.saved = SelectionStore().ToJson();
    SelectionStore pre; pre.Set("lvl", {"B", "vB", false, 120}); h.saved = pre.ToJson();
    h.http = [](std::string const& url, std::string& body) -> long {
        if (url.find("/v1/search?q=") != std::string::npos)
            body = "{\"success\":true,\"data\":[" + Json("1", "Demons", "Imagine Dragons", 177, true) + "]}";
        else if (url.find("/v1/vB") != std::string::npos)
            body = "{\"success\":true,\"data\":[" + Json("B", "Demons", "Autre", 178, true) + "]}";
        return 200;
    };
    h.c->SetLevel(LevelMeta{"lvl", "Demons", "", "Imagine Dragons", 177.0});
    CHECK(h.Pump());
    CHECK(h.c->GetStatus() == Status::Ready && !h.c->IsAutomatic());
    CHECK(h.c->Candidates()[static_cast<size_t>(h.c->SelectedIndex())].id == "B");  // récupéré via /v1/{videoId}
    CHECK(h.c->OffsetMs() == 120);

    Harness e;
    e.http = [](std::string const&, std::string&) -> long { return 0; };
    e.c->SetLevel(LevelMeta{"x", "Truc", "", "Machin", 100.0});
    CHECK(e.Pump());
    CHECK(e.c->GetStatus() == Status::Error);

    Harness n;
    n.http = [](std::string const&, std::string& b) -> long { b = "{\"success\":false,\"error\":{\"code\":404,\"reason\":\"not found\"}}"; return 404; };
    n.c->SetLevel(LevelMeta{"x", "Truc", "", "Machin", 100.0});
    CHECK(n.Pump());
    CHECK(n.c->GetStatus() == Status::NoResult);

    Harness r;
    r.http = [](std::string const&, std::string&) -> long { return 429; };
    r.c->SetLevel(LevelMeta{"x", "Truc", "", "Machin", 100.0});
    CHECK(r.Pump());
    CHECK(r.c->GetStatus() == Status::Error && r.c->ErrorDetail().find("trop de requetes") == 0);
}

int main() {
    TestLrc(); TestMatcher(); TestSimp(); TestStore(); TestController(); TestControllerRestoreAndErrors();
    if (failures == 0) std::printf("TOUS LES TESTS PASSENT\n");
    return failures == 0 ? 0 : 1;
}
