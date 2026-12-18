#pragma once
// Client for the public SimpMusic Lyrics API (https://api-lyrics.simpmusic.org).
// Lyrics are requested live; nothing is written to disk.
#include "Matcher.hpp"

#include <string>
#include <vector>

namespace Lyrics::Simp {

inline constexpr char const* kBaseUrl = "https://api-lyrics.simpmusic.org";

std::string UrlEncode(std::string const& s);
std::string BuildSearchUrl(std::string const& query, int limit);
std::string BuildVideoUrl(std::string const& videoId);

// Reads {"success":true,"data":[...]}. Returns false (and fills `error`) if the
// response is unusable. Entries without any text are ignored.
bool ParseLyricsList(std::string const& body, std::vector<Candidate>& out, std::string& error);

}  // namespace Lyrics::Simp
