#include "Http.hpp"

#include "libcurl/shared/curl.h"

#include <dirent.h>

#include <fstream>
#include <iterator>
#include <mutex>

#include "main.hpp"

namespace Lyrics::Http {
namespace {

// Android n'a pas de fichier de certificats racine classique : il stocke un
// certificat par fichier dans un dossier. On les lit une fois, on les assemble
// en un seul bloc PEM et on le donne à libcurl (CURLOPT_CAINFO_BLOB).
std::string const& CaBundle() {
    static std::string pem = [] {
        std::string result;
        char const* directories[] = {"/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts"};
        for (auto* directory : directories) {
            DIR* handle = opendir(directory);
            if (!handle) continue;
            while (auto* entry = readdir(handle)) {
                std::string name = entry->d_name;
                if (name.size() < 2 || name.substr(name.size() - 2) != ".0") continue;
                std::ifstream file(std::string(directory) + "/" + name, std::ios::binary);
                if (!file) continue;
                result.append(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                result.push_back('\n');
            }
            closedir(handle);
            if (!result.empty()) break;
        }
        return result;
    }();
    return pem;
}

size_t WriteBody(void* contents, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    size_t length = size * nmemb;
    // Garde-fou : une réponse de paroles ne dépasse jamais quelques centaines de Ko.
    if (out->size() + length > 8u * 1024u * 1024u) return 0;
    try {
        out->append(static_cast<char*>(contents), length);
    } catch (...) {
        return 0;
    }
    return length;
}

}  // namespace

void Init() {
    static std::once_flag once;
    std::call_once(once, [] {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        if (CaBundle().empty()) Logger.warn("Aucun magasin de certificats Android trouvé : HTTPS risque d'échouer");
    });
}

long Get(std::string const& url, std::string& body, long timeoutSeconds) {
    CURL* curl = curl_easy_init();
    if (!curl) return 0;

    curl_slist* headers = curl_slist_append(nullptr, "Accept: application/json");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeoutSeconds);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 6L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "BeatSaberLyricsQuest/1.0 (BeatSaber/1.40.8)");
    auto const& pem = CaBundle();
    if (!pem.empty()) {
        curl_blob blob{const_cast<char*>(pem.data()), pem.size(), CURL_BLOB_NOCOPY};
        curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &blob);
    }
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

    CURLcode code = curl_easy_perform(curl);
    long status = 0;
    if (code == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    else Logger.warn("GET échoué : {} ({})", static_cast<int>(code), curl_easy_strerror(code));

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return status;
}

}  // namespace Lyrics::Http
