#include "Matcher.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <set>
#include <sstream>

namespace Lyrics {
namespace {

// Décode un caractère UTF-8 ; renvoie la longueur lue (>= 1).
size_t DecodeUtf8(std::string const& s, size_t i, uint32_t& cp) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) { cp = c; return 1; }
    if ((c >> 5) == 0x6 && i + 1 < s.size()) {
        cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
        return 2;
    }
    if ((c >> 4) == 0xE && i + 2 < s.size()) {
        cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
             (static_cast<unsigned char>(s[i + 2]) & 0x3F);
        return 3;
    }
    if ((c >> 3) == 0x1E && i + 3 < s.size()) {
        cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
             ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3F);
        return 4;
    }
    cp = c;
    return 1;
}

void AppendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// U+00C0..U+00FF -> lettre ASCII de base ('*' et '/' = symboles, traités comme séparateurs)
char FoldLatin1(uint32_t cp) {
    static const char table[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (cp < 0xC0 || cp > 0xFF) return 0;
    char c = table[cp - 0xC0];
    if (c == '*' || c == '/') return ' ';
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool IsUnicodePunct(uint32_t cp) {
    return (cp >= 0x2010 && cp <= 0x2027) || (cp >= 0x3000 && cp <= 0x303F) || cp == 0x00A0 || cp == 0xFF01 ||
           cp == 0xFF0C || cp == 0xFF1A || cp == 0x266A || cp == 0x266B || (cp >= 0x00A1 && cp <= 0x00BF);
}

// Retire (…) et […] — sauf si cela viderait la chaîne.
std::string StripBrackets(std::string const& s) {
    std::string out;
    int depth = 0;
    for (char c : s) {
        if (c == '(' || c == '[') { ++depth; out.push_back(' '); continue; }
        if ((c == ')' || c == ']') && depth > 0) { --depth; continue; }
        if (depth == 0) out.push_back(c);
    }
    return out;
}

std::vector<std::string> Split(std::string const& s) {
    std::vector<std::string> tokens;
    std::istringstream iss(s);
    std::string t;
    while (iss >> t) tokens.push_back(t);
    return tokens;
}

std::string Fold(std::string const& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp;
        size_t len = DecodeUtf8(s, i, cp);
        i += len;
        if (cp < 0x80) {
            if (std::isalnum(static_cast<int>(cp))) out.push_back(static_cast<char>(std::tolower(static_cast<int>(cp))));
            else out.push_back(' ');
        } else if (char f = FoldLatin1(cp)) {
            out.push_back(f);
        } else if (IsUnicodePunct(cp)) {
            out.push_back(' ');
        } else {
            AppendUtf8(out, cp);  // CJK, cyrillique, etc. : conservés tels quels
        }
    }
    return out;
}

// Coupe " feat ..." / " ft ..." / " featuring ..." (après normalisation).
std::string CutFeaturing(std::string const& norm) {
    auto tokens = Split(norm);
    std::string out;
    for (size_t i = 0; i < tokens.size(); ++i) {
        if (i > 0 && (tokens[i] == "feat" || tokens[i] == "ft" || tokens[i] == "featuring")) break;
        if (!out.empty()) out.push_back(' ');
        out += tokens[i];
    }
    return out;
}

std::string StripEditSuffix(std::string const& original) {
    // "Titre - Radio Edit" / "Titre - Remix" etc. : on garde le titre avant le tiret
    static const char* suffixes[] = {"radio edit", "remix", "version", "edit", "ost",     "remaster", "remastered",
                                     "mix",        "instrumental", "extended", "original"};
    size_t dash = original.rfind(" - ");
    if (dash == std::string::npos) return original;
    std::string tail = Fold(original.substr(dash + 3));
    for (auto* s : suffixes)
        if (tail.find(s) != std::string::npos) return original.substr(0, dash);
    return original;
}

}  // namespace

std::string NormalizeTitle(std::string const& s) {
    std::string stripped = StripBrackets(StripEditSuffix(s));
    std::string folded = CutFeaturing(Fold(stripped));
    if (folded.empty()) folded = CutFeaturing(Fold(s));  // tout était entre parenthèses
    return folded;
}

double TokenDice(std::string const& a, std::string const& b) {
    auto ta = Split(a), tb = Split(b);
    if (ta.empty() || tb.empty()) return 0.0;
    std::set<std::string> sa(ta.begin(), ta.end()), sb(tb.begin(), tb.end());
    size_t inter = 0;
    for (auto const& t : sa)
        if (sb.count(t)) ++inter;
    return 2.0 * static_cast<double>(inter) / static_cast<double>(sa.size() + sb.size());
}

double DurationDelta(LevelMeta const& level, Candidate const& c) {
    if (c.durationSec <= 0 || level.durationSec <= 0.0) return 1e9;
    return static_cast<double>(c.durationSec) - level.durationSec;
}

static double DurationScore(double delta) {
    if (delta > 1e8) return 0.4;  // inconnue : neutre
    double d = std::fabs(delta);
    if (d <= 2.0) return 1.0;
    if (d <= 5.0) return 0.8;
    if (d <= 10.0) return 0.5;
    if (d <= 20.0) return 0.2;
    return 0.0;
}

double ScoreCandidate(LevelMeta const& level, Candidate const& c) {
    std::string lt = NormalizeTitle(level.title);
    std::string la = NormalizeTitle(level.artist);
    std::string ct = NormalizeTitle(c.title);
    std::string ca = NormalizeTitle(c.artist);

    // Beaucoup de niveaux perso s'appellent "Artiste - Titre" : on teste aussi cette forme.
    double titleScore = std::max(TokenDice(lt, ct), TokenDice(lt, ca + " " + ct));
    if (!lt.empty() && !ct.empty() && (lt.find(ct) != std::string::npos || ct.find(lt) != std::string::npos))
        titleScore = std::max(titleScore, 0.85);

    double artistScore = 0.5;  // inconnu : neutre
    if (!la.empty() && !ca.empty()) {
        artistScore = TokenDice(la, ca);
        if (artistScore < 0.99 && (la.find(ca) != std::string::npos || ca.find(la) != std::string::npos))
            artistScore = std::max(artistScore, 0.8);
        // l'artiste est parfois collé dans le titre du niveau
        artistScore = std::max(artistScore, TokenDice(lt, ca) * 0.8);
    }

    double score = 0.55 * titleScore + 0.25 * artistScore + 0.20 * DurationScore(DurationDelta(level, c));
    if (c.hasSynced) score += 0.05;
    score += 0.03 * std::min(std::max(c.votes, 0), 20) / 20.0;
    return score;
}

void RankCandidates(LevelMeta const& level, std::vector<Candidate>& candidates) {
    std::set<std::string> seen;
    std::vector<Candidate> unique;
    for (auto& c : candidates) {
        std::string key = c.id.empty() ? c.videoId + "|" + c.title : c.id;
        if (!seen.insert(key).second) continue;
        c.score = ScoreCandidate(level, c);
        unique.push_back(std::move(c));
    }
    std::stable_sort(unique.begin(), unique.end(), [](Candidate const& a, Candidate const& b) {
        if (std::fabs(a.score - b.score) > 1e-9) return a.score > b.score;
        if (a.hasSynced != b.hasSynced) return a.hasSynced;
        return a.votes > b.votes;
    });
    candidates = std::move(unique);
}

int PickAutomatic(std::vector<Candidate> const& ranked) {
    constexpr double kMinScore = 0.62;
    for (size_t i = 0; i < ranked.size(); ++i)
        if (ranked[i].hasSynced && ranked[i].score >= kMinScore) return static_cast<int>(i);
    return -1;
}

std::vector<std::string> BuildQueries(LevelMeta const& level) {
    std::vector<std::string> queries;
    auto add = [&](std::string const& q) {
        if (q.empty()) return;
        if (std::find(queries.begin(), queries.end(), q) == queries.end()) queries.push_back(q);
    };
    std::string title = NormalizeTitle(level.title);
    std::string artist = NormalizeTitle(level.artist);
    add(artist.empty() ? title : title + " " + artist);
    add(title);
    size_t dash = level.title.find(" - ");  // "Artiste - Titre"
    if (dash != std::string::npos) add(NormalizeTitle(level.title.substr(dash + 3)));
    if (queries.size() > 3) queries.resize(3);
    return queries;
}

}  // namespace Lyrics
