#pragma once
#include <string>

namespace Lyrics::Http {

void Init();

// GET HTTPS bloquant (à appeler sur un fil de travail, jamais sur le fil du jeu).
// Renvoie le code HTTP, ou 0 si la connexion a échoué.
long Get(std::string const& url, std::string& body, long timeoutSeconds = 12);

}  // namespace Lyrics::Http
