#pragma once
// Client de l'API publique de SimpMusic Lyrics (https://api-lyrics.simpmusic.org).
// Les paroles sont demandées en direct ; rien n'est enregistré sur le disque.
#include "Matcher.hpp"

#include <string>
#include <vector>

namespace Lyrics::Simp {

inline constexpr char const* kBaseUrl = "https://api-lyrics.simpmusic.org";

std::string UrlEncode(std::string const& s);
std::string BuildSearchUrl(std::string const& query, int limit);
std::string BuildVideoUrl(std::string const& videoId);

// Lit {"success":true,"data":[...]}. Renvoie false (et remplit `error`) si la
// réponse n'est pas exploitable. Les entrées sans aucun texte sont ignorées.
bool ParseLyricsList(std::string const& body, std::vector<Candidate>& out, std::string& error);

}  // namespace Lyrics::Simp
