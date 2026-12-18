#pragma once
#include <string>

namespace Lyrics::Http {

void Init();

// Blocking HTTPS GET (call it on a worker thread, never on the game thread).
// Returns the HTTP code, or 0 if the connection failed.
long Get(std::string const& url, std::string& body, long timeoutSeconds = 12);

}  // namespace Lyrics::Http
