#include "LrcLib.hpp"

#include "SimpApi.hpp"

#include "beatsaber-hook/shared/config/rapidjson-utils.hpp"

#include <cctype>
#include <cmath>

namespace Lyrics::LrcLib {
namespace {

std::string GetString(rapidjson::Value const& obj, char const* key) {
    auto it = obj.FindMember(key);
    if (it == obj.MemberEnd() || !it->value.IsString()) return {};
    return std::string(it->value.GetString(), it->value.GetStringLength());
}

bool HasText(std::string const& s) {
    for (char c : s)
        if (!std::isspace(static_cast<unsigned char>(c))) return true;
    return false;
}

// Appends the track if it has lyrics. Returns false only if the value is not a track object.
bool ReadTrack(rapidjson::Value const& item, std::vector<Candidate>& out) {
    if (!item.IsObject()) return false;
    Candidate c;
    auto idIt = item.FindMember("id");
    if (idIt == item.MemberEnd()) return false;
    if (idIt->value.IsInt64()) c.id = std::string(kIdPrefix) + std::to_string(idIt->value.GetInt64());
    else if (idIt->value.IsString()) c.id = std::string(kIdPrefix) + idIt->value.GetString();
    else return false;

    c.title = GetString(item, "trackName");
    if (c.title.empty()) c.title = GetString(item, "name");
    c.artist = GetString(item, "artistName");
    c.album = GetString(item, "albumName");
    auto dur = item.FindMember("duration");
    if (dur != item.MemberEnd() && dur->value.IsNumber())
        c.durationSec = static_cast<int>(std::lround(dur->value.GetDouble()));
    c.synced = GetString(item, "syncedLyrics");
    c.hasSynced = HasText(c.synced);
    if (!c.hasSynced) c.synced.clear();
    c.hasPlain = HasText(GetString(item, "plainLyrics"));  // the plain text is not kept
    c.source = "LRCLIB";
    if (c.hasSynced || c.hasPlain) out.push_back(std::move(c));  // instrumentals have neither
    return true;
}

}  // namespace

std::string BuildSearchUrl(std::string const& query) {
    return std::string(kBaseUrl) + "/api/search?q=" + Simp::UrlEncode(query);
}

std::string BuildFieldSearchUrl(std::string const& track, std::string const& artist) {
    std::string url = std::string(kBaseUrl) + "/api/search?track_name=" + Simp::UrlEncode(track);
    if (!artist.empty()) url += "&artist_name=" + Simp::UrlEncode(artist);
    return url;
}

std::string BuildGetByIdUrl(std::string const& numericId) {
    return std::string(kBaseUrl) + "/api/get/" + Simp::UrlEncode(numericId);
}

bool ParseSearch(std::string const& body, std::vector<Candidate>& out, std::string& error) {
    rapidjson::Document doc;
    doc.Parse(body.c_str(), body.size());
    if (doc.HasParseError()) {
        error = "unreadable response";
        return false;
    }
    if (!doc.IsArray()) {
        error = "unexpected response";
        return false;
    }
    for (auto const& item : doc.GetArray()) ReadTrack(item, out);
    return true;
}

bool ParseSingle(std::string const& body, std::vector<Candidate>& out, std::string& error) {
    rapidjson::Document doc;
    doc.Parse(body.c_str(), body.size());
    if (doc.HasParseError() || !doc.IsObject()) {
        error = "unreadable response";
        return false;
    }
    if (!ReadTrack(doc, out)) {
        error = "unexpected response";
        return false;
    }
    return true;
}

}  // namespace Lyrics::LrcLib
