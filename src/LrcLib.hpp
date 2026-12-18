#pragma once
// Client for the public LRCLIB API (https://lrclib.net/docs).
// Lyrics are requested live; nothing is written to disk.
#include "Matcher.hpp"

#include <string>
#include <vector>

namespace Lyrics::LrcLib {

inline constexpr char const* kBaseUrl = "https://lrclib.net";
inline constexpr char const* kIdPrefix = "lrclib:";

// /api/search?q=...
std::string BuildSearchUrl(std::string const& query);
// /api/search?track_name=...&artist_name=...
std::string BuildFieldSearchUrl(std::string const& track, std::string const& artist);
// /api/get/<numeric id>
std::string BuildGetByIdUrl(std::string const& numericId);

// A JSON array of tracks (search). Entries without any lyrics text are ignored.
bool ParseSearch(std::string const& body, std::vector<Candidate>& out, std::string& error);
// A single JSON track object (get by id).
bool ParseSingle(std::string const& body, std::vector<Candidate>& out, std::string& error);

}  // namespace Lyrics::LrcLib
