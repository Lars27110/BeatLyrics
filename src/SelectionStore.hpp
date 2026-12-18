#pragma once
// Remembers ONLY the user's choice per song (SimpMusic entry id
// + offset), never the lyrics text.
#include <optional>
#include <string>

namespace Lyrics {

struct Selection {
    std::string id;       // SimpMusic entry id
    std::string videoId;  // video id of the entry
    bool none = false;    // the user does not want lyrics for this song
    int offsetMs = 0;     // manual offset (+ = lyrics later)
};

class SelectionStore {
public:
    // `json` is the raw value saved in the mod's configuration.
    explicit SelectionStore(std::string json = "{}");

    std::optional<Selection> Get(std::string const& levelId) const;
    void Set(std::string const& levelId, Selection const& selection);
    void Erase(std::string const& levelId);
    std::string ToJson() const;

private:
    std::string _json;
};

}  // namespace Lyrics
