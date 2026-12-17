#include "SelectionStore.hpp"

#include "beatsaber-hook/shared/config/rapidjson-utils.hpp"
#include "beatsaber-hook/shared/rapidjson/include/rapidjson/stringbuffer.h"

namespace Lyrics {
namespace {

void Load(std::string const& json, rapidjson::Document& doc) {
    doc.Parse(json.c_str(), json.size());
    if (doc.HasParseError() || !doc.IsObject()) {
        doc.SetObject();
    }
}

std::string Dump(rapidjson::Document const& doc) {
    rapidjson::StringBuffer buffer;
    rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
    doc.Accept(writer);
    return std::string(buffer.GetString(), buffer.GetSize());
}

}  // namespace

SelectionStore::SelectionStore(std::string json) : _json(std::move(json)) {}

std::optional<Selection> SelectionStore::Get(std::string const& levelId) const {
    rapidjson::Document doc;
    Load(_json, doc);
    auto it = doc.FindMember(levelId.c_str());
    if (it == doc.MemberEnd() || !it->value.IsObject()) return std::nullopt;
    Selection s;
    auto const& o = it->value;
    if (auto m = o.FindMember("id"); m != o.MemberEnd() && m->value.IsString()) s.id = m->value.GetString();
    if (auto m = o.FindMember("vid"); m != o.MemberEnd() && m->value.IsString()) s.videoId = m->value.GetString();
    if (auto m = o.FindMember("none"); m != o.MemberEnd() && m->value.IsBool()) s.none = m->value.GetBool();
    if (auto m = o.FindMember("off"); m != o.MemberEnd() && m->value.IsInt()) s.offsetMs = m->value.GetInt();
    return s;
}

void SelectionStore::Set(std::string const& levelId, Selection const& selection) {
    rapidjson::Document doc;
    Load(_json, doc);
    auto& alloc = doc.GetAllocator();
    if (doc.HasMember(levelId.c_str())) doc.RemoveMember(levelId.c_str());

    rapidjson::Value entry(rapidjson::kObjectType);
    entry.AddMember("id", rapidjson::Value(selection.id.c_str(), alloc), alloc);
    entry.AddMember("vid", rapidjson::Value(selection.videoId.c_str(), alloc), alloc);
    entry.AddMember("none", selection.none, alloc);
    entry.AddMember("off", selection.offsetMs, alloc);
    doc.AddMember(rapidjson::Value(levelId.c_str(), alloc), entry, alloc);
    _json = Dump(doc);
}

void SelectionStore::Erase(std::string const& levelId) {
    rapidjson::Document doc;
    Load(_json, doc);
    if (doc.HasMember(levelId.c_str())) doc.RemoveMember(levelId.c_str());
    _json = Dump(doc);
}

std::string SelectionStore::ToJson() const { return _json; }

}  // namespace Lyrics
