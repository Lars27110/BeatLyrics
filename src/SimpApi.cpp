#include "SimpApi.hpp"

#include "beatsaber-hook/shared/config/rapidjson-utils.hpp"

#include <cctype>

namespace Lyrics::Simp {
namespace {

std::string GetString(rapidjson::Value const& obj, char const* key) {
    auto it = obj.FindMember(key);
    if (it == obj.MemberEnd() || !it->value.IsString()) return {};
    return std::string(it->value.GetString(), it->value.GetStringLength());
}

int GetInt(rapidjson::Value const& obj, char const* key) {
    auto it = obj.FindMember(key);
    if (it == obj.MemberEnd()) return 0;
    if (it->value.IsInt()) return it->value.GetInt();
    if (it->value.IsInt64()) return static_cast<int>(it->value.GetInt64());
    if (it->value.IsDouble()) return static_cast<int>(it->value.GetDouble());
    return 0;
}

bool HasText(std::string const& s) {
    for (char c : s)
        if (!std::isspace(static_cast<unsigned char>(c))) return true;
    return false;
}

}  // namespace

std::string UrlEncode(std::string const& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out.push_back(static_cast<char>(c));
        else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

std::string BuildSearchUrl(std::string const& query, int limit) {
    return std::string(kBaseUrl) + "/v1/search?q=" + UrlEncode(query) + "&limit=" + std::to_string(limit);
}

std::string BuildVideoUrl(std::string const& videoId) {
    return std::string(kBaseUrl) + "/v1/" + UrlEncode(videoId);
}

bool ParseLyricsList(std::string const& body, std::vector<Candidate>& out, std::string& error) {
    rapidjson::Document doc;
    doc.Parse(body.c_str(), body.size());
    if (doc.HasParseError() || !doc.IsObject()) {
        error = "unreadable response";
        return false;
    }
    auto success = doc.FindMember("success");
    if (success != doc.MemberEnd() && success->value.IsBool() && !success->value.GetBool()) {
        auto err = doc.FindMember("error");
        error = "server error";
        if (err != doc.MemberEnd() && err->value.IsObject()) {
            std::string reason = GetString(err->value, "reason");
            if (!reason.empty()) error = reason;
        }
        return false;
    }
    auto data = doc.FindMember("data");
    if (data == doc.MemberEnd() || !data->value.IsArray()) {
        error = "unexpected response";
        return false;
    }
    for (auto const& item : data->value.GetArray()) {
        if (!item.IsObject()) continue;
        Candidate c;
        c.id = GetString(item, "id");
        c.videoId = GetString(item, "videoId");
        c.title = GetString(item, "songTitle");
        c.artist = GetString(item, "artistName");
        c.album = GetString(item, "albumName");
        c.durationSec = GetInt(item, "durationSeconds");
        c.votes = GetInt(item, "vote");
        c.synced = GetString(item, "syncedLyrics");
        c.hasSynced = HasText(c.synced);
        if (!c.hasSynced) c.synced.clear();
        c.hasPlain = HasText(GetString(item, "plainLyric"));  // the plain text is not kept
        c.source = "SimpMusic";
        if (!c.hasSynced && !c.hasPlain) continue;
        out.push_back(std::move(c));
    }
    return true;
}

}  // namespace Lyrics::Simp
