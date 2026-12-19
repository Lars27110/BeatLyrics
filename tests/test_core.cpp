#include "../src/Controller.hpp"
#include "../src/LrcLib.hpp"
#include "../src/Lrc.hpp"
#include "../src/Matcher.hpp"
#include "../src/SelectionStore.hpp"
#include "../src/Style.hpp"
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
        if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } \
    } while (0)

static void TestLrc() {
    auto l = ParseLrc("\xEF\xBB\xBF[ar:Artist]\r\n[ti:Title]\r\n[00:12.50]Hello world\r\n[00:20.5][01:00.000]Chorus <00:21.00>word\r\n[00:30]\r\n[bad]x\r\n");
    CHECK(l.lines.size() == 4);
    CHECK(l.lines[0].time > 12.49 && l.lines[0].time < 12.51 && l.lines[0].text == "Hello world");
    CHECK(l.lines[1].text == "Chorus word");
    CHECK(l.lines[2].text.empty() && l.lines[2].time == 30.0);
    CHECK(l.lines[3].time == 60.0);
    CHECK(FindLineIndex(l, 5.0) == -1);
    CHECK(FindLineIndex(l, 12.5) == 0);
    CHECK(FindLineIndex(l, 25.0) == 1);
    CHECK(FindLineIndex(l, 31.0) == 2);          // empty line = break
    CHECK(FindLineIndex(l, 50.0) == -1);         // too long without a new line
    CHECK(FindLineIndex(l, 61.0) == 3);
    auto off = ParseLrc("[offset:+500]\n[00:10.00]a\n");
    CHECK(off.lines.size() == 1 && off.lines[0].time > 9.49 && off.lines[0].time < 9.51);
    CHECK(ParseLrc("").Empty());
    CHECK(ParseLrc("not lrc here\n[xx:yy]truc").Empty());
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

    // "Artist - Title" inside the level title
    LevelMeta combined{"l2", "Rick Astley - Never Gonna Give You Up", "", "", 214.0};
    std::vector<Candidate> c2 = {good};
    RankCandidates(combined, c2);
    CHECK(PickAutomatic(c2) == 0);

    // Nothing close: no automatic pick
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
      {"id":"a2","videoId":"v2","songTitle":"Empty","artistName":"X","plainLyric":"  ","syncedLyrics":null},
      {"id":"a3","videoId":"v3","songTitle":"Plain","artistName":"Y","plainLyric":"texte","syncedLyrics":""}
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
    SelectionStore broken("not json");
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
    bool Pump() {  // runs one "main thread" task
        std::unique_lock<std::mutex> l(m);
        if (!cv.wait_for(l, std::chrono::seconds(5), [this] { return !tasks.empty(); })) return false;
        auto f = std::move(tasks.front()); tasks.pop(); l.unlock(); f(); return true;
    }
};

static std::string Json(std::string const& id, std::string const& title, std::string const& artist, int dur, bool synced) {
    return "{\"id\":\"" + id + "\",\"videoId\":\"v" + id + "\",\"songTitle\":\"" + title + "\",\"artistName\":\"" + artist +
           "\",\"durationSeconds\":" + std::to_string(dur) + ",\"plainLyric\":\"p\",\"syncedLyrics\":\"" +
           (synced ? "[00:01.00]one\\n[00:05.00]two" : "") + "\"}";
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
    CHECK(h.saved == "{}");  // nothing saved until the user picks something

    h.c->SetLevel(level);  // same song (other difficulty): no new search
    CHECK(h.c->GetStatus() == Status::Ready);

    h.c->SelectCandidate(1);
    CHECK(!h.c->IsAutomatic() && h.c->SelectedIndex() == 1);
    SelectionStore st(h.saved);
    CHECK(st.Get("lvl") && st.Get("lvl")->id == "2");
    CHECK(h.saved.find("[00:01") == std::string::npos);  // never any lyrics text on disk

    h.c->AdjustOffsetMs(500);
    CHECK(h.c->OffsetMs() == 500 && SelectionStore(h.saved).Get("lvl")->offsetMs == 500);

    h.c->SelectAutomatic();
    CHECK(h.c->IsAutomatic() && h.c->SelectedIndex() == 0);
    CHECK(SelectionStore(h.saved).Get("lvl")->id.empty());

    h.c->SelectNone();
    CHECK(h.c->GetStatus() == Status::Disabled && !h.c->Current());

    // New song: a late result from the previous search is ignored
    LevelMeta other{"lvl2", "Another Song", "", "Someone", 100.0};
    h.c->SetLevel(other);
    h.c->SetLevel(LevelMeta{"lvl3", "Yet Another", "", "Me", 90.0});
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
    CHECK(h.c->Candidates()[static_cast<size_t>(h.c->SelectedIndex())].id == "B");  // fetched via /v1/{videoId}
    CHECK(h.c->OffsetMs() == 120);

    Harness e;
    e.http = [](std::string const&, std::string&) -> long { return 0; };
    e.c->SetLevel(LevelMeta{"x", "Thing", "", "Stuff", 100.0});
    CHECK(e.Pump());
    CHECK(e.c->GetStatus() == Status::Error);

    Harness n;
    n.http = [](std::string const&, std::string& b) -> long { b = "{\"success\":false,\"error\":{\"code\":404,\"reason\":\"not found\"}}"; return 404; };
    n.c->SetLevel(LevelMeta{"x", "Thing", "", "Stuff", 100.0});
    CHECK(n.Pump());
    CHECK(n.c->GetStatus() == Status::NoResult);

    Harness r;
    r.http = [](std::string const&, std::string&) -> long { return 429; };
    r.c->SetLevel(LevelMeta{"x", "Thing", "", "Stuff", 100.0});
    CHECK(r.Pump());
    CHECK(r.c->GetStatus() == Status::Error && r.c->ErrorDetail().find("too many requests") == 0);
}


static std::string LrcJson(long id, std::string const& title, std::string const& artist, double dur, bool synced, bool instrumental = false) {
    return "{\"id\":" + std::to_string(id) + ",\"name\":\"" + title + "\",\"trackName\":\"" + title + "\",\"artistName\":\"" + artist +
           "\",\"albumName\":\"Album\",\"duration\":" + std::to_string(dur) + ",\"instrumental\":" + (instrumental ? "true" : "false") +
           ",\"plainLyrics\":" + (instrumental ? "null" : "\"plain text\"") + ",\"syncedLyrics\":" +
           (synced && !instrumental ? "\"[00:01.00]one\\n[00:05.00]two\"" : "null") + "}";
}

static void TestLrcLib() {
    CHECK(LrcLib::BuildSearchUrl("a b") == "https://lrclib.net/api/search?q=a%20b");
    CHECK(LrcLib::BuildFieldSearchUrl("t", "a") == "https://lrclib.net/api/search?track_name=t&artist_name=a");
    CHECK(LrcLib::BuildFieldSearchUrl("t", "") == "https://lrclib.net/api/search?track_name=t");
    CHECK(LrcLib::BuildGetByIdUrl("42") == "https://lrclib.net/api/get/42");
    std::vector<Candidate> out; std::string err;
    std::string body = "[" + LrcJson(7, "Demons", "Imagine Dragons", 176.6, true) + "," + LrcJson(8, "Beat", "DJ", 100, true, true) + "," + LrcJson(9, "Plain", "X", 90, false) + "]";
    CHECK(LrcLib::ParseSearch(body, out, err));
    CHECK(out.size() == 2);  // the instrumental one is dropped
    CHECK(out[0].id == "lrclib:7" && out[0].durationSec == 177 && out[0].hasSynced && out[0].source == "LRCLIB");
    CHECK(!out[1].hasSynced && out[1].hasPlain);
    std::vector<Candidate> one;
    CHECK(LrcLib::ParseSingle(LrcJson(5, "T", "A", 10, true), one, err) && one.size() == 1 && one[0].id == "lrclib:5");
    CHECK(!LrcLib::ParseSearch("{\"message\":\"x\"}", one, err));
    CHECK(!LrcLib::ParseSearch("nope", one, err));
}

static void TestControllerLrcLib() {
    // LRCLIB answers confidently: SimpMusic must not even be called.
    Harness h;
    h.http = [](std::string const& url, std::string& body) -> long {
        if (url.find("lrclib.net/api/search") != std::string::npos)
            body = "[" + LrcJson(1, "Demons", "Imagine Dragons", 177, true) + "]";
        return 200;
    };
    h.c->SetLevel(LevelMeta{"lvl", "Demons", "", "Imagine Dragons", 177.0});
    CHECK(h.Pump());
    CHECK(h.c->GetStatus() == Status::Ready && h.c->Candidates().size() == 1 && h.c->Candidates()[0].source == "LRCLIB");
    for (auto const& u : h.urls) CHECK(u.find("simpmusic") == std::string::npos);

    // LRCLIB has nothing: fall back to SimpMusic.
    Harness f;
    f.http = [](std::string const& url, std::string& body) -> long {
        if (url.find("lrclib.net") != std::string::npos) { body = "[]"; return 200; }
        body = "{\"success\":true,\"data\":[" + Json("1", "Demons", "Imagine Dragons", 177, true) + "]}";
        return 200;
    };
    f.c->SetLevel(LevelMeta{"lvl", "Demons", "", "Imagine Dragons", 177.0});
    CHECK(f.Pump());
    CHECK(f.c->GetStatus() == Status::Ready && f.c->Candidates()[0].source == "SimpMusic");

    // A saved LRCLIB choice that is not in the results is fetched by id.
    Harness r;
    SelectionStore pre; pre.Set("lvl", {"lrclib:99", "", false, 0}); r.saved = pre.ToJson();
    r.http = [](std::string const& url, std::string& body) -> long {
        if (url.find("/api/get/99") != std::string::npos) { body = LrcJson(99, "Demons", "Cover", 178, true); return 200; }
        if (url.find("lrclib.net/api/search") != std::string::npos) body = "[" + LrcJson(1, "Demons", "Imagine Dragons", 177, true) + "]";
        return 200;
    };
    r.c->SetLevel(LevelMeta{"lvl", "Demons", "", "Imagine Dragons", 177.0});
    CHECK(r.Pump());
    CHECK(!r.c->IsAutomatic() && r.c->Candidates()[static_cast<size_t>(r.c->SelectedIndex())].id == "lrclib:99");
}

static void TestDisplayAndStyle() {
    auto l = ParseLrc("[00:10.00]first\n[00:20.00]second\n[00:30.00]\n[00:50.00]third\n");
    CHECK(FindDisplayIndex(l, 5.0) == -1);          // before the first line
    CHECK(FindDisplayIndex(l, 10.0) == 0);
    CHECK(FindDisplayIndex(l, 25.0) == 1);
    CHECK(FindDisplayIndex(l, 35.0) == 1);          // instrumental break: the last lyric stays
    CHECK(FindDisplayIndex(l, 400.0) == 3);         // never expires, even long after the end
    CHECK(NextTextIndex(l, -1) == 0 && NextTextIndex(l, 1) == 3 && NextTextIndex(l, 3) == -1);
    CHECK(PrevTextIndex(l, 3) == 1 && PrevTextIndex(l, 0) == -1);
    CHECK(FindDisplayIndex(SyncedLyrics{}, 1.0) == -1);

    Rgb c;
    CHECK(ParseHexColor("#FF8000", c) && c.r == 1.0f && c.g > 0.50f && c.g < 0.51f && c.b == 0.0f);
    CHECK(FormatHexColor(c) == "#FF8000");
    CHECK(ParseHexColor("c7ccdb", c) && FormatHexColor(c) == "#C7CCDB");
    Rgb keep{0.1f, 0.2f, 0.3f};
    CHECK(!ParseHexColor("#12", keep) && !ParseHexColor("#GGGGGG", keep) && keep.r == 0.1f);
}

int main() {
    TestLrc(); TestDisplayAndStyle(); TestLrcLib(); TestControllerLrcLib(); TestMatcher(); TestSimp(); TestStore(); TestController(); TestControllerRestoreAndErrors();
    if (failures == 0) std::printf("ALL TESTS PASS\n");
    return failures == 0 ? 0 : 1;
}
