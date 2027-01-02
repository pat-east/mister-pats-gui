#include "api/ApiLibrary.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <chrono>
#include <random>
#include <set>
#include <strings.h>

#include "GameFacts.h"
#include "GameSearch.h"
#include "MiniJson.h"
#include "RegionOrder.h"
#include "api/JsonWriter.h"
#include "app/SystemNames.h"

namespace api {
namespace {

constexpr long kDefaultLimit = 50, kMaxLimit = 200;

std::string hashId(char prefix, const std::string &text) {
    uint64_t h = 1469598103934665603ULL;   // FNV-1a, 64 bit
    for (unsigned char c : text) { h ^= c; h *= 1099511628211ULL; }
    char buf[16];
    std::snprintf(buf, sizeof buf, "%c%012llx", prefix, static_cast<unsigned long long>(h & 0xffffffffffffULL));
    return buf;
}

void common(Response &r) {
    r.headers.push_back({"Cache-Control", "no-store"});
    r.headers.push_back({"X-Content-Type-Options", "nosniff"});
}

Response json(const JsonWriter &j) {
    Response r;
    r.body = j.str();
    common(r);
    return r;
}

std::vector<std::string> splitPath(const std::string &path) {
    std::vector<std::string> parts;
    size_t i = 0;
    while (i <= path.size()) {
        const size_t slash = path.find('/', i);
        const size_t end = slash == std::string::npos ? path.size() : slash;
        if (end > i) parts.push_back(path.substr(i, end - i));
        if (slash == std::string::npos) break;
        i = slash + 1;
    }
    return parts;
}

const std::string *param(const Request &r, const char *name) {
    const auto found = r.query.find(name);
    return found == r.query.end() ? nullptr : &found->second;
}

bool parseBool(const std::string &text, bool &out) {
    if (text == "true") { out = true; return true; }
    if (text == "false") { out = false; return true; }
    return false;
}

bool parseNumber(const std::string &text, long minimum, long maximum, long &out) {
    if (text.empty() || text.size() > 9) return false;
    for (char c : text) if (c < '0' || c > '9') return false;
    out = std::atol(text.c_str());
    return out >= minimum && out <= maximum;
}

Response badRequest(const std::string &detail) { return Api::problem(400, "invalid_request", "The request is not valid", detail); }

bool paging(const Request &request, long &offset, long &limit, Response &error) {
    offset = 0;
    limit = kDefaultLimit;
    if (const std::string *o = param(request, "offset")) if (!parseNumber(*o, 0, 100000000, offset)) { error = badRequest("offset must be 0 or more."); return false; }
    if (const std::string *l = param(request, "limit")) if (!parseNumber(*l, 1, kMaxLimit, limit)) { error = badRequest("limit must be 1 to 200."); return false; }
    return true;
}

void writeSystem(JsonWriter &j, const LibSystem &s) {
    j.beginObject().key("id").value(systemIdOf(s.name)).key("name").value(shownSystemName(s.name)).key("names").beginObject();
    for (const char *region : {"eu", "us", "jp"}) j.key(region).value(patsgui::regionalSystemName(s.name, region));
    j.endObject().key("group").value(s.group)
        .key("gameCount").value(s.gameCount).key("hidden").value(s.hidden).key("arcade").value(s.arcade).key("hasCore").value(s.hasCore).endObject();
}

bool hasAny(const LibGame &g, const std::set<std::string> &paths) {
    if (paths.count(g.path)) return true;
    for (const LibVersion &v : g.versions) if (paths.count(v.path)) return true;
    return false;
}

// What a list shows of one game. A search over every system holds these instead of the whole LibGame.
struct GameRow {
    const LibSystem *system;
    std::string path, title, year;
    long versionCount;
    bool favorite;
    double rank;   // sort=year or sort=rating; 0 in title order
    long seq;      // position in the walk over the systems, so equal titles keep one order from page to page
};

GameRow rowOf(const LibSystem &system, const LibGame &g, const std::set<std::string> &favorites) {
    return {&system, g.path, g.title, g.facts.year, long(g.versions.empty() ? 1 : g.versions.size()), hasAny(g, favorites), 0, 0};
}

void writeRow(JsonWriter &j, const GameRow &g) {
    j.beginObject().key("uid").value(gameUidOf(g.system->name, g.path)).key("systemId").value(systemIdOf(g.system->name)).key("gameId").value(gameIdOf(g.path)).key("title").value(g.title)
        .key("systemName").value(shownSystemName(g.system->name)).key("favorite").value(g.favorite)
        .key("versionCount").value(g.versionCount);
    if (!g.year.empty()) j.key("year").value(g.year);
    const std::string entry = entryIdOf(g.path);
    if (!entry.empty()) j.key("entryId").value(entry);
    j.endObject();
}

void writeGame(JsonWriter &j, const LibSystem &system, const LibGame &g, const std::set<std::string> &favorites) {
    writeRow(j, rowOf(system, g, favorites));
}

enum class Sort { Title, Year, Rating };

// Oldest year first, best rating first; games without the fact come last.
double rankOf(Sort sort, const LibFacts &f) {
    if (sort == Sort::Year) {
        const int year = gamefacts::firstNumber(f.year);
        return year > 0 ? year : 1e9;
    }
    if (sort == Sort::Rating) return f.rating.empty() ? 1e9 : -std::atof(f.rating.c_str());
    return 0;
}

// Titles compare as in the GUI: without case.
bool rowLess(const GameRow &a, const GameRow &b) {
    if (a.rank != b.rank) return a.rank < b.rank;
    const int c = strcasecmp(a.title.c_str(), b.title.c_str());
    return c != 0 ? c < 0 : a.seq < b.seq;
}

const LibSystem *findSystem(const std::vector<LibSystem> &all, const std::string &id) {
    for (const LibSystem &s : all) if (systemIdOf(s.name) == id) return &s;
    return nullptr;
}

Response notFound(const char *what) { return Api::problem(404, "not_found", what); }

Response page(const std::vector<GameRow> &items, long total, long offset, long limit, bool more, bool withMore) {
    JsonWriter j;
    j.beginObject().key("items").beginArray();
    for (const GameRow &item : items) writeRow(j, item);
    j.endArray().key("total").value(total).key("offset").value(offset).key("limit").value(limit);
    if (withMore) j.key("more").value(more);
    j.endObject();
    return json(j);
}

// The filters that need the game facts. A game without facts never passes one.
struct FactFilter {
    std::string genre, players, decade, developer, publisher, rating;
    bool active() const { return !(genre.empty() && players.empty() && decade.empty() && developer.empty() && publisher.empty() && rating.empty()); }
    bool passes(const LibFacts &f) const {
        if (!active()) return true;
        if (!f.known) return false;
        if (!genre.empty() && f.genre != genre) return false;
        if (!developer.empty() && f.developer != developer) return false;
        if (!publisher.empty() && f.publisher != publisher) return false;
        if (!decade.empty() && gamefacts::decadeOf(f.year) != decade) return false;
        if (!players.empty() && !gamefacts::playersMatch(f.players, players)) return false;
        if (!rating.empty() && !gamefacts::ratingMatch(f.rating, rating)) return false;
        return true;
    }
};

bool oneOf(const std::string &v, std::initializer_list<const char *> allowed) {
    for (const char *a : allowed) if (v == a) return true;
    return false;
}

bool parseFactFilter(const Request &request, FactFilter &out, Response &error) {
    auto text = [&](const char *name, std::string &to) {
        if (const std::string *v = param(request, name)) to = *v;
    };
    text("genre", out.genre); text("developer", out.developer); text("publisher", out.publisher);
    text("players", out.players); text("decade", out.decade); text("rating", out.rating);
    if (!out.players.empty() && !oneOf(out.players, {"1", "2+", "3+", "4+"})) { error = badRequest("players must be 1, 2+, 3+ or 4+."); return false; }
    if (!out.rating.empty() && !oneOf(out.rating, {"3+", "4+"})) { error = badRequest("rating must be 3+ or 4+."); return false; }
    if (!out.decade.empty()) {
        const std::string &d = out.decade;
        const bool ok = d.size() == 5 && d[4] == 's' && d[3] == '0' && std::isdigit(static_cast<unsigned char>(d[0])) && std::isdigit(static_cast<unsigned char>(d[1])) && std::isdigit(static_cast<unsigned char>(d[2]));
        if (!ok) { error = badRequest("decade looks like 1990s."); return false; }
    }
    return true;
}

Response systemGames(LibrarySource &source, const LibSystem &system, const Request &request, const LibraryHooks *hooks) {
    long offset, limit;
    Response error;
    if (!paging(request, offset, limit, error)) return error;
    int works = 0;   // 0 all, 1 working, 2 broken
    if (const std::string *w = param(request, "works")) {
        if (*w == "working") works = 1;
        else if (*w == "broken") works = 2;
        else if (*w != "all") return badRequest("works must be all, working or broken.");
    }
    std::set<std::string> good, bad;
    if (works != 0) {
        if (!system.arcade) return badRequest("works only applies to arcade systems.");
        if (!hooks || !hooks->arcade) return Api::problem(404, "not_found", "There is nothing here");
        if (!hooks->arcade(good, bad, error)) return error;
    }
    const std::vector<LibGame> games = source.gamesOf(system.name);
    const std::vector<std::string> fav = source.favoritePaths();
    const std::set<std::string> favorites(fav.begin(), fav.end());
    std::vector<GameRow> items;
    long total = 0;
    for (const LibGame &game : games) {
        // "Broken" is what the check saw and found wanting; a game the check has not seen is neither.
        if (works == 1 && !hasAny(game, good)) continue;
        if (works == 2 && !hasAny(game, bad)) continue;
        if (total >= offset && long(items.size()) < limit) items.push_back(rowOf(system, game, favorites));
        ++total;
    }
    return page(items, total, offset, limit, false, false);
}

// Accents folded to plain letters (UTF-8 Latin-1 range), so "Pokémon" finds "Pokemon".
std::string foldAccents(const std::string &text) {
    static const char *map = "aaaaaaaceeeeiiiidnooooo/ouuuuyts" "aaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0..U+00FF
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC3 && i + 1 < text.size()) {
            const unsigned char d = static_cast<unsigned char>(text[i + 1]);
            if (d >= 0x80 && d <= 0xBF && map[d - 0x80] != '/') { out.push_back(map[d - 0x80]); ++i; continue; }
        }
        out.push_back(text[i]);
    }
    return out;
}

// Letters and digits only, lower case, accents folded: the "FireRed" / "Fire Red" difference is gone.
std::string compactOf(const std::string &text) {
    std::string out;
    for (unsigned char c : foldAccents(text)) if (std::isalnum(c)) out.push_back(char(std::tolower(c)));
    return out;
}

// The query (4 letters or more, spaces ignored) starts at the beginning of a word of the title: "firered" in "Pokemon Fire Red".
bool compactAtWordStart(const std::string &title, const std::string &query) {
    const std::string q = compactOf(query);
    if (q.size() < 4) return false;
    const std::string folded = foldAccents(title);
    bool atStart = true;
    std::string rest;
    for (size_t i = 0; i < folded.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(folded[i]);
        if (!std::isalnum(c)) { atStart = true; continue; }
        if (atStart) {
            rest.clear();
            for (size_t j = i; j < folded.size(); ++j) if (std::isalnum(static_cast<unsigned char>(folded[j]))) rest.push_back(char(std::tolower(static_cast<unsigned char>(folded[j]))));
            if (rest.compare(0, q.size(), q) == 0) return true;
            atStart = false;
        }
    }
    return false;
}

Response search(LibrarySource &source, const Request &request) {
    long offset, limit;
    Response error;
    if (!paging(request, offset, limit, error)) return error;
    FactFilter facts;
    if (!parseFactFilter(request, facts, error)) return error;
    std::string query;
    if (const std::string *q = param(request, "q")) {
        query = *q;
        if (query.size() > 100) return badRequest("q is at most 100 characters.");
    }
    bool onlyFavorites = false, leaveOutFavorites = false, leaveOutRecent = false;
    if (const std::string *f = param(request, "favorite")) {
        bool value;
        if (!parseBool(*f, value)) return badRequest("favorite must be true or false.");
        onlyFavorites = value;
        leaveOutFavorites = !value;
    }
    if (const std::string *r = param(request, "recent")) {
        bool value;
        if (!parseBool(*r, value)) return badRequest("recent must be true or false.");
        if (value) return badRequest("recent=true is not offered; use false to leave out the recently played games.");
        leaveOutRecent = true;
    }
    Sort sort = Sort::Title;
    if (const std::string *s = param(request, "sort")) {
        if (*s == "year") sort = Sort::Year;
        else if (*s == "rating") sort = Sort::Rating;
        else if (*s != "title") return badRequest("sort must be title, year or rating.");
    }

    const std::vector<LibSystem> systems = source.systems();
    std::vector<const LibSystem *> chosen;
    if (const std::string *s = param(request, "system")) {
        const LibSystem *found = findSystem(systems, *s);
        if (!found) return notFound("There is no such system");
        chosen.push_back(found);
    } else {
        for (const LibSystem &s : systems) if (!s.hidden) chosen.push_back(&s);
    }
    const std::vector<std::string> fav = source.favoritePaths(), rec = source.recentPaths();
    const std::set<std::string> favorites(fav.begin(), fav.end()), recent(rec.begin(), rec.end());

    const bool searching = !query.empty();
    // The page is cut after sorting, over all systems. Only the games up to the end of the page are held (at most twice that while
    // walking), so the first pages of a big library stay small. A search ends at its cap: the first kSearchCap in the chosen order.
    const long keep = searching ? std::min(offset + limit, kSearchCap) : offset + limit;
    std::vector<GameRow> rows;
    auto trim = [&]() {
        if (long(rows.size()) <= keep) return;
        std::nth_element(rows.begin(), rows.begin() + keep, rows.end(), rowLess);
        rows.erase(rows.begin() + keep, rows.end());
    };
    long total = 0;
    for (const LibSystem *system : chosen) {
        for (const LibGame &game : source.gamesOf(system->name, facts.active() || sort != Sort::Title)) {
            const auto found = [&](const std::string &title) {
                return GameSearch::matches(foldAccents(title), system->name, foldAccents(query), true) || compactAtWordStart(title, query);
            };
            if (searching && !found(game.title) && std::none_of(game.former.begin(), game.former.end(), found)) continue;
            if (!facts.passes(game.facts)) continue;
            if (onlyFavorites && !hasAny(game, favorites)) continue;
            if (leaveOutFavorites && hasAny(game, favorites)) continue;
            if (leaveOutRecent && hasAny(game, recent)) continue;
            GameRow row = rowOf(*system, game, favorites);
            row.rank = rankOf(sort, game.facts);
            row.seq = total++;
            rows.push_back(std::move(row));
            if (long(rows.size()) >= 2 * keep) trim();
        }
    }
    trim();
    std::sort(rows.begin(), rows.end(), rowLess);
    rows.erase(rows.begin(), rows.begin() + std::min(offset, long(rows.size())));
    const bool more = searching && total > kSearchCap;
    if (more) total = kSearchCap;
    return page(rows, total, offset, limit, more, searching);
}

Response randomGame(LibrarySource &source, const Request &request, const LibraryHooks *hooks) {
    FactFilter facts;
    if (const std::string *pl = param(request, "players")) {
        if (!oneOf(*pl, {"1", "2+", "3+", "4+"})) return badRequest("players must be 1, 2+, 3+ or 4+.");
        facts.players = *pl;
    }
    std::set<std::string> listPaths, listSystems;
    bool inList = false;
    if (const std::string *pl = param(request, "playlist")) {
        if (!hooks || !hooks->playlist) return Api::problem(404, "not_found", "There is nothing here");
        Response error;
        if (!hooks->playlist(*pl, listPaths, listSystems, error)) return error;
        inList = true;
    }
    bool onlyFavorites = false;
    if (const std::string *f = param(request, "favorite")) {
        if (!parseBool(*f, onlyFavorites)) return badRequest("favorite must be true or false.");
    }
    const std::vector<LibSystem> systems = source.systems();
    std::vector<const LibSystem *> chosen;
    if (const std::string *s = param(request, "system")) {
        const LibSystem *found = findSystem(systems, *s);
        if (!found) return notFound("There is no such system");
        chosen.push_back(found);
    } else {
        for (const LibSystem &s : systems) if (!s.hidden) chosen.push_back(&s);
    }
    if (inList) {   // only the systems the list has games of are read
        std::vector<const LibSystem *> narrowed;
        for (const LibSystem *s : chosen) if (listSystems.count(s->name)) narrowed.push_back(s);
        chosen.swap(narrowed);
    }
    const std::vector<std::string> fav = source.favoritePaths();
    const std::set<std::string> favorites(fav.begin(), fav.end());
    // One pass, every game with the same chance (reservoir of one), so no list of the whole library is kept.
    static std::mt19937 rng(static_cast<unsigned>(std::chrono::steady_clock::now().time_since_epoch().count()));
    const LibSystem *pickedSystem = nullptr;
    LibGame picked;
    long seen = 0;
    for (const LibSystem *system : chosen) {
        for (LibGame &game : source.gamesOf(system->name, facts.active())) {
            if (onlyFavorites && !hasAny(game, favorites)) continue;
            if (inList && !hasAny(game, listPaths)) continue;
            if (!facts.passes(game.facts)) continue;
            ++seen;
            if (std::uniform_int_distribution<long>(1, seen)(rng) == 1) { pickedSystem = system; picked = std::move(game); }
        }
    }
    if (!pickedSystem) return notFound("No game matches");
    JsonWriter j;
    writeGame(j, *pickedSystem, picked, favorites);
    return json(j);
}

constexpr size_t kMaxFilterValues = 200;

// GET /filters/{field}: the values the field offers, with the number of games, within one system or every visible one.
Response filterValues(LibrarySource &source, const std::string &field, const Request &request) {
    if (!oneOf(field, {"genre", "players", "decade", "developer", "publisher", "rating"})) return notFound("There is no such filter");
    const std::vector<LibSystem> systems = source.systems();
    std::vector<const LibSystem *> chosen;
    if (const std::string *s = param(request, "system")) {
        const LibSystem *found = findSystem(systems, *s);
        if (!found) return notFound("There is no such system");
        chosen.push_back(found);
    } else {
        for (const LibSystem &s : systems) if (!s.hidden) chosen.push_back(&s);
    }
    std::map<std::string, long> counts;
    for (const LibSystem *system : chosen) {
        for (const LibGame &game : source.gamesOf(system->name, true)) {
            const LibFacts &f = game.facts;
            if (!f.known) continue;
            if (field == "genre") { if (!f.genre.empty()) ++counts[f.genre]; }
            else if (field == "developer") { if (!f.developer.empty()) ++counts[f.developer]; }
            else if (field == "publisher") { if (!f.publisher.empty()) ++counts[f.publisher]; }
            else if (field == "decade") { const std::string d = gamefacts::decadeOf(f.year); if (!d.empty()) ++counts[d]; }
            else if (field == "players") {
                for (const char *w : {"1", "2+", "3+", "4+"}) if (!f.players.empty() && gamefacts::playersMatch(f.players, w)) ++counts[w];
            } else if (field == "rating") {
                for (const char *w : {"3+", "4+"}) if (gamefacts::ratingMatch(f.rating, w)) ++counts[w];
            }
        }
    }
    std::vector<std::pair<std::string, long>> sorted(counts.begin(), counts.end());
    if (field == "genre" || field == "developer" || field == "publisher")
        std::stable_sort(sorted.begin(), sorted.end(), [](const std::pair<std::string, long> &a, const std::pair<std::string, long> &b) { return a.second > b.second; });
    if (sorted.size() > kMaxFilterValues) sorted.resize(kMaxFilterValues);
    JsonWriter j;
    j.beginObject().key("items").beginArray();
    for (const auto &v : sorted) j.beginObject().key("value").value(v.first).key("games").value(v.second).endObject();
    j.endArray().endObject();
    return json(j);
}

// GET /library/taste: counts over the games in Favorites and Recently played, so a client does not read every game.
Response taste(LibrarySource &source, const Request &request) {
    long top = 8;
    if (const std::string *t = param(request, "top")) if (!parseNumber(*t, 1, 20, top)) return badRequest("top must be 1 to 20.");
    const std::vector<std::string> fav = source.favoritePaths(), rec = source.recentPaths();
    const std::set<std::string> favorites(fav.begin(), fav.end()), recent(rec.begin(), rec.end());
    std::set<std::string> wanted(favorites);
    wanted.insert(recent.begin(), recent.end());
    long basedFav = 0, basedRecent = 0, withFacts = 0, matched = 0;
    std::map<std::string, long> systems, genres, decades, players, developers;
    for (const LibSystem &system : source.systems()) {
        if (matched >= long(wanted.size()) && !wanted.empty()) break;
        for (const LibGame &game : source.gamesOf(system.name, true)) {
            bool inFav = favorites.count(game.path) > 0, inRecent = recent.count(game.path) > 0;
            for (const LibVersion &v : game.versions) { inFav = inFav || favorites.count(v.path) > 0; inRecent = inRecent || recent.count(v.path) > 0; }
            if (!inFav && !inRecent) continue;
            ++matched;
            if (inFav) ++basedFav;
            if (inRecent) ++basedRecent;
            ++systems[shownSystemName(system.name)];
            const LibFacts &f = game.facts;
            if (!f.known) continue;
            ++withFacts;
            if (!f.genre.empty()) ++genres[f.genre];
            if (!f.developer.empty()) ++developers[f.developer];
            const std::string d = gamefacts::decadeOf(f.year);
            if (!d.empty()) ++decades[d];
            const int n = gamefacts::firstNumber(f.players);
            if (n > 0) ++players[n >= 4 ? "4+" : std::to_string(n)];
        }
    }
    auto list = [&](JsonWriter &j, const char *key, const std::map<std::string, long> &counts) {
        std::vector<std::pair<std::string, long>> sorted(counts.begin(), counts.end());
        std::stable_sort(sorted.begin(), sorted.end(), [](const std::pair<std::string, long> &a, const std::pair<std::string, long> &b) { return a.second > b.second; });
        if (long(sorted.size()) > top) sorted.resize(size_t(top));
        j.key(key).beginArray();
        for (const auto &v : sorted) j.beginObject().key("value").value(v.first).key("count").value(v.second).endObject();
        j.endArray();
    };
    JsonWriter j;
    j.beginObject().key("basedOn").beginObject().key("favorites").value(basedFav).key("recent").value(basedRecent).endObject()
        .key("coverage").beginObject().key("withFacts").value(withFacts).endObject();
    list(j, "systems", systems);
    list(j, "genres", genres);
    list(j, "decades", decades);
    list(j, "players", players);
    list(j, "developers", developers);
    j.endObject();
    return json(j);
}

// A title for matching: lower case, the (...) and [...] tags gone, punctuation as spaces, no leading article.
std::vector<std::string> titleWords(const std::string &title) {
    std::string clean;
    int depth = 0;
    for (unsigned char c : foldAccents(title)) {
        if (c == '(' || c == '[') { ++depth; continue; }
        if (c == ')' || c == ']') { if (depth > 0) --depth; continue; }
        if (depth > 0) continue;
        clean.push_back(c >= 0x80 || std::isalnum(c) ? char(std::tolower(c)) : ' ');
    }
    std::vector<std::string> words;
    std::string word;
    for (char c : clean + " ") {
        if (c == ' ') { if (!word.empty()) words.push_back(word); word.clear(); }
        else word.push_back(c);
    }
    if (words.size() > 1 && (words[0] == "the" || words[0] == "a" || words[0] == "an")) words.erase(words.begin());
    return words;
}

bool wordsEqual(const std::vector<std::string> &a, const std::vector<std::string> &b) { return a == b; }

// Every query word starts a word of the title (the GUI's rule, without the system name).
bool wordsStart(const std::vector<std::string> &query, const std::vector<std::string> &title) {
    for (const std::string &q : query) {
        bool found = false;
        for (const std::string &w : title) if (w.compare(0, q.size(), q) == 0) { found = true; break; }
        if (!found) return false;
    }
    return !query.empty();
}

// The title starts with the query's words, in order ("Super Mario World 2 - Yoshi's Island" for "Super Mario World").
bool startsWithWords(const std::vector<std::string> &query, const std::vector<std::string> &title) {
    if (query.empty() || title.size() < query.size()) return false;
    for (size_t i = 0; i + 1 < query.size(); ++i) if (title[i] != query[i]) return false;
    return title[query.size() - 1].compare(0, query.back().size(), query.back()) == 0;
}

constexpr size_t kMaxTitles = 50, kMatchesPerTitle = 5;

Response resolveGames(LibrarySource &source, const Request &request) {
    JsonValue body;
    std::string parseError;
    if (request.body.empty() || !parseJson(request.body, body, parseError) || !body.isObject()) return badRequest("Send a JSON object with a titles list.");
    const JsonValue &list = body["titles"];
    if (!list.isArray() || list.items.empty() || list.items.size() > kMaxTitles) return badRequest("titles must be a list of 1 to 50 titles.");
    std::vector<std::string> titles;
    std::vector<std::vector<std::string>> queries;
    std::vector<std::string> queryCompact;
    for (const JsonValue &t : list.items) {
        if (!t.isString() || t.text.empty() || t.text.size() > 120) return badRequest("Every title is a text of 1 to 120 characters.");
        titles.push_back(t.text);
        queries.push_back(titleWords(t.text));
        queryCompact.push_back(compactOf(t.text));
    }
    const std::vector<LibSystem> systems = source.systems();
    std::vector<const LibSystem *> chosen;
    const JsonValue &only = body["system"];
    if (only.isString()) {
        const LibSystem *found = findSystem(systems, only.text);
        if (!found) return notFound("There is no such system");
        chosen.push_back(found);
    } else {
        for (const LibSystem &s : systems) if (!s.hidden) chosen.push_back(&s);
    }
    const std::vector<std::string> fav = source.favoritePaths();
    const std::set<std::string> favorites(fav.begin(), fav.end());

    struct Hit { const LibSystem *system; LibGame game; };
    std::vector<std::vector<Hit>> exact(titles.size()), starts(titles.size()), fuzzy(titles.size());
    std::vector<long> found(titles.size(), 0);   // every match, also those beyond the five that are returned
    for (const LibSystem *system : chosen) {
        for (LibGame &game : source.gamesOf(system->name)) {
            const std::vector<std::string> words = titleWords(game.title);
            if (words.empty()) continue;
            for (size_t i = 0; i < titles.size(); ++i) {
                if (queries[i].empty()) continue;
                if (wordsEqual(queries[i], words) || (queryCompact[i].size() >= 4 && compactOf(game.title) == queryCompact[i])) { ++found[i]; if (exact[i].size() < kMatchesPerTitle) exact[i].push_back({system, game}); }
                else if (startsWithWords(queries[i], words)) { ++found[i]; if (starts[i].size() < kMatchesPerTitle) starts[i].push_back({system, game}); }
                else if (wordsStart(queries[i], words) || compactAtWordStart(game.title, titles[i])) { ++found[i]; if (fuzzy[i].size() < kMatchesPerTitle) fuzzy[i].push_back({system, game}); }
            }
        }
    }
    JsonWriter j;
    j.beginObject().key("items").beginArray();
    for (size_t i = 0; i < titles.size(); ++i) {
        j.beginObject().key("title").value(titles[i]).key("matches").beginArray();
        size_t n = 0;
        for (const Hit &h : exact[i]) if (n++ < kMatchesPerTitle) writeGame(j, *h.system, h.game, favorites);
        for (const Hit &h : starts[i]) if (n++ < kMatchesPerTitle) writeGame(j, *h.system, h.game, favorites);
        for (const Hit &h : fuzzy[i]) if (n++ < kMatchesPerTitle) writeGame(j, *h.system, h.game, favorites);
        j.endArray().key("total").value(found[i]).key("more").value(found[i] > long(kMatchesPerTitle)).endObject();
    }
    j.endArray().endObject();
    return json(j);
}

// The file type of a version ("sfc", "cue"), empty for a folder; never a path.
std::string formatOf(const std::string &path) {
    const size_t slash = path.find_last_of('/'), dot = path.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash) || dot + 1 >= path.size() || path.size() - dot - 1 > 5) return std::string();
    std::string ext = path.substr(dot + 1);
    for (char &c : ext) {
        if (!std::isalnum(static_cast<unsigned char>(c))) return std::string();
        c = char(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext;
}

constexpr int kMaxScreenshots = 4;

// Everything about one game: facts, its system, the pictures that exist on the card (as links), every ROM or disc.
Response gameDetail(LibrarySource &source, const LibSystem &system, const std::string &gameId) {
    for (const LibGame &game : source.gamesOf(system.name, true)) {
        if (!isGameId(game.path, gameId)) continue;
        const std::vector<std::string> fav = source.favoritePaths();
        const std::set<std::string> favorites(fav.begin(), fav.end());
        bool favorite = favorites.count(game.path) > 0;
        for (const LibVersion &v : game.versions) favorite = favorite || favorites.count(v.path) > 0;
        const std::string uid = gameUidOf(system.name, game.path);
        const std::string base = "/api/v1/games/" + uid + "/artworks/";
        JsonWriter j;
        j.beginObject().key("uid").value(uid).key("systemId").value(systemIdOf(system.name)).key("gameId").value(gameId).key("title").value(game.title)
            .key("systemName").value(shownSystemName(system.name)).key("favorite").value(favorite)
            .key("versionCount").value(long(game.versions.empty() ? 1 : game.versions.size()));
        const std::string entry = entryIdOf(game.path);
        if (!entry.empty()) j.key("entryId").value(entry);
        j.key("system");
        writeSystem(j, system);
        j.key("discBased").value(false);
        LibFacts facts = game.facts;
        source.sourceFacts(system.name, game, facts);
        if (!facts.year.empty()) j.key("year").value(facts.year);
        if (!facts.players.empty()) j.key("players").value(facts.players);
        if (!facts.rating.empty()) j.key("rating").value(facts.rating);
        if (!facts.rating.empty() && !facts.ratingVotes.empty()) j.key("ratingVotes").value(facts.ratingVotes);
        if (!facts.developer.empty()) j.key("developer").value(facts.developer);
        if (!facts.publisher.empty()) j.key("publisher").value(facts.publisher);
        if (!facts.genre.empty()) j.key("genre").value(facts.genre);
        const std::string overview = source.overview(system.name, game);
        if (!overview.empty()) j.key("overview").value(overview);
        std::vector<int> have;
        for (int n = 1; n <= kMaxScreenshots; ++n)
            if (source.hasArt(system.name, game, "screenshot", n - 1)) have.push_back(n);
        j.key("screenshotCount").value(long(have.size()));
        j.key("artworks").beginObject();
        if (source.hasArt(system.name, game, "cover", 0)) j.key("boxart").value(base + "boxart");
        else j.key("boxart").null();
        j.key("screenshots").beginArray();
        for (int n : have) j.value(base + "screenshots/" + std::to_string(n));
        j.endArray().endObject();
        j.key("versions").beginArray();
        auto version = [&](const std::string &path, const std::string &label) {
            j.beginObject().key("id").value(versionIdOf(path)).key("label").value(label);
            const std::string format = formatOf(path);
            if (!format.empty()) j.key("format").value(format);
            const long long size = source.fileSize(path);
            if (size >= 0) j.key("sizeBytes").value((long long)(size));
            j.endObject();
        };
        if (game.versions.empty()) version(game.path, "Standard");
        for (const LibVersion &v : game.versions) version(v.path, v.label);
        j.endArray().endObject();
        return json(j);
    }
    return notFound("There is no such game");
}

// A picture of a game as the answer. kind: "cover" or "screenshot".
Response picture(LibrarySource &source, const LibSystem &system, const std::string &gameId, const std::string &kind, const std::string &size, int index) {
    for (const LibGame &game : source.gamesOf(system.name, false)) {
        if (!isGameId(game.path, gameId)) continue;
        std::string bytes, mime;
        Response out;
        if (!source.art(system.name, game, kind, size, index, bytes, mime))
            return notFound(kind == "screenshot" ? "The game has no such screenshot on the card" : "The game has no cover on the card");
        out.status = 200;
        out.contentType = mime;
        out.body = std::move(bytes);
        out.headers.push_back({"Cache-Control", "private, max-age=3600"});
        out.headers.push_back({"X-Content-Type-Options", "nosniff"});
        return out;
    }
    return notFound("There is no such game");
}

}  // namespace

std::string shownSystemName(const std::string &name) { return patsgui::regionalSystemName(name, regions::primary()); }

std::string systemIdOf(const std::string &name) {
    std::string id;
    for (unsigned char c : name) {
        if (std::isalnum(c) && c < 0x80) id.push_back(char(std::tolower(c)));
        else if (!id.empty() && id.back() != '-') id.push_back('-');
    }
    while (!id.empty() && id.back() == '-') id.pop_back();
    return id.empty() ? std::string("system") : id;
}

namespace {
std::function<FileIds(const std::string &)> idSource;
}

void setIdSource(std::function<FileIds(const std::string &path)> source) { idSource = std::move(source); }
std::string gameIdOf(const std::string &path) {
    const std::string known = idSource ? idSource(path).game : std::string();
    return known.empty() ? hashId('g', path) : "g" + known;
}
std::string gameUidOf(const std::string &systemName, const std::string &path) { return systemIdOf(systemName) + "." + gameIdOf(path); }
std::string versionIdOf(const std::string &path) {
    const std::string known = idSource ? idSource(path).rom : std::string();
    return known.empty() ? hashId('v', path) : "v" + known;
}
bool isGameId(const std::string &path, const std::string &id) {
    if (gameIdOf(path) == id || hashId('g', path) == id) return true;
    if (!idSource) return false;
    for (const std::string &former : idSource(path).former)
        if ("g" + former == id) return true;
    return false;
}
std::string entryIdOf(const std::string &path) { return idSource ? idSource(path).game : std::string(); }
bool isVersionId(const std::string &path, const std::string &id) { return versionIdOf(path) == id || hashId('v', path) == id; }

void writeGameJson(JsonWriter &j, const LibSystem &system, const LibGame &game, const std::set<std::string> &favorites) { writeGame(j, system, game, favorites); }

Response libraryOverview(LibrarySource &source, bool scanRunning) {
    const std::vector<LibSystem> systems = source.systems();
    const bool info = source.gameInfoAvailable();
    // `games` are the titles as the lists show them (versions of one title are one game); `files` are the files on the card. Both are given so a
    // reader does not take one for the other. The facts are read once per system for the coverage.
    long files = 0, games = 0, withFacts = 0, withRating = 0;
    std::vector<long> listed;
    for (const LibSystem &s : systems) {
        files += s.gameCount;
        long n = 0;
        for (const LibGame &g : source.gamesOf(s.name, info)) {
            ++n;
            if (g.facts.known) ++withFacts;
            if (!g.facts.rating.empty()) ++withRating;
        }
        listed.push_back(n);
        games += n;
    }
    JsonWriter j;
    j.beginObject().key("systems").value(long(systems.size())).key("games").value(games).key("files").value(files).key("bySystem").beginArray();
    for (size_t i = 0; i < systems.size(); ++i)
        j.beginObject().key("systemId").value(systemIdOf(systems[i].name)).key("name").value(shownSystemName(systems[i].name)).key("games").value(listed[i]).key("files").value(systems[i].gameCount).endObject();
    j.endArray();
    if (info) j.key("coverage").beginObject().key("games").value(games).key("withFacts").value(withFacts).key("withRating").value(withRating).endObject();
    j.key("gameInfoAvailable").value(info)
        .key("jobs").beginObject().key("scan").value(scanRunning ? "running" : "idle").key("artwork").value("idle").key("gameinfo").value("idle").endObject()
        .endObject();
    return json(j);
}

// GET /library/missing-boxart: the games without a cover file on the card, system by system (the hidden systems only when asked for).
Response missingBoxart(LibrarySource &source, const Request &request) {
    long offset, limit;
    Response error;
    if (!paging(request, offset, limit, error)) return error;
    bool includeHidden = false;
    if (const std::string *h = param(request, "includeHidden"))
        if (!parseBool(*h, includeHidden)) return badRequest("includeHidden must be true or false.");
    const std::vector<LibSystem> all = source.systems();
    std::vector<const LibSystem *> chosen;
    if (const std::string *only = param(request, "system")) {
        const LibSystem *s = findSystem(all, *only);
        if (!s) return notFound("There is no such system");
        chosen.push_back(s);
    } else {
        for (const LibSystem &s : all) if (includeHidden || !s.hidden) chosen.push_back(&s);
    }
    const std::vector<std::string> fav = source.favoritePaths();
    const std::set<std::string> favorites(fav.begin(), fav.end());
    std::vector<std::pair<const LibSystem *, LibGame>> items;
    long total = 0, games = 0;
    for (const LibSystem *system : chosen) {
        const std::vector<LibGame> list = source.gamesOf(system->name);
        const std::vector<bool> has = source.hasCovers(system->name, list);
        games += long(list.size());
        for (size_t i = 0; i < list.size(); ++i) {
            if (i < has.size() && has[i]) continue;
            if (total >= offset && long(items.size()) < limit) items.push_back({system, list[i]});
            ++total;
        }
    }
    JsonWriter j;
    j.beginObject().key("items").beginArray();
    for (const auto &item : items) writeGame(j, *item.first, item.second, favorites);
    j.endArray().key("total").value(total).key("offset").value(offset).key("limit").value(limit).key("gamesChecked").value(games).key("systemsChecked").value(long(chosen.size())).endObject();
    return json(j);
}

bool libraryRoute(LibrarySource &source, const Request &request, Response &out, const LibraryHooks *hooks) {
    const std::vector<std::string> p = splitPath(request.path);   // api, v1, ...
    if (p.size() < 3 || p[0] != "api" || p[1] != "v1") return false;
    const std::string &top = p[2];
    const bool tasteRequest = top == "library" && p.size() == 4 && p[3] == "taste";
    const bool missingRequest = top == "library" && p.size() == 4 && p[3] == "missing-boxart";
    if (top != "systems" && top != "games" && top != "filters" && !tasteRequest && !missingRequest) return false;

    if (top == "games" && p.size() == 4 && p[3] == "resolve") {
        if (request.method != "POST") {
            out = Api::problem(405, "invalid_request", "This address only answers POST");
            out.headers.push_back({"Allow", "POST"});
        } else out = resolveGames(source, request);
        return true;
    }
    if (request.method != "GET") {
        out = Api::problem(405, "invalid_request", "This address only answers GET");
        out.headers.push_back({"Allow", "GET"});
        return true;
    }
    if (tasteRequest) { out = taste(source, request); return true; }
    if (missingRequest) { out = missingBoxart(source, request); return true; }
    if (top == "filters") {
        out = p.size() == 4 ? filterValues(source, p[3], request) : notFound("There is nothing here");
        return true;
    }
    if (top == "systems") {
        if (p.size() == 3) {
            bool includeHidden = true;
            if (const std::string *h = param(request, "includeHidden"))
                if (!parseBool(*h, includeHidden)) { out = badRequest("includeHidden must be true or false."); return true; }
            // In the order of the names shown, as the Systems tab has them.
            std::vector<LibSystem> listed = source.systems();
            std::stable_sort(listed.begin(), listed.end(), [](const LibSystem &a, const LibSystem &b) {
                return strcasecmp(shownSystemName(a.name).c_str(), shownSystemName(b.name).c_str()) < 0;
            });
            JsonWriter j;
            j.beginObject().key("items").beginArray();
            for (const LibSystem &s : listed) if (includeHidden || !s.hidden) writeSystem(j, s);
            j.endArray().endObject();
            out = json(j);
            return true;
        }
        const std::vector<LibSystem> systems = source.systems();
        const LibSystem *system = findSystem(systems, p[3]);
        if (!system) { out = notFound("There is no such system"); return true; }
        if (p.size() == 4) { JsonWriter j; writeSystem(j, *system); out = json(j); return true; }
        if (p.size() == 5 && p[4] == "games") { out = systemGames(source, *system, request, hooks); return true; }
        if (p.size() == 5 && p[4] == "art") { out = notFound("System pictures are drawn by the GUI; there is no file to serve"); return true; }
        out = notFound("There is nothing here");
        return true;
    }
    if (p.size() == 3) { out = search(source, request); return true; }
    if (p.size() == 4 && p[3] == "random") { out = randomGame(source, request, hooks); return true; }
    // By uid: /games/{uid}, /games/{uid}/artworks/boxart, /games/{uid}/artworks/screenshots/{1-4}.
    if (p.size() == 4 || (p.size() >= 6 && p[4] == "artworks")) {
        const size_t dot = p[3].find_last_of('.');
        const std::vector<LibSystem> systems = source.systems();
        const LibSystem *system = dot == std::string::npos ? nullptr : findSystem(systems, p[3].substr(0, dot));
        if (!system) { out = notFound("There is no such game"); return true; }
        const std::string gameId = p[3].substr(dot + 1);
        if (p.size() == 4) { out = gameDetail(source, *system, gameId); return true; }
        std::string size = "grid";
        if (const std::string *s = param(request, "size")) size = *s;
        if (size != "small" && size != "grid" && size != "home" && size != "detail") { out = badRequest("size must be small, grid, home or detail."); return true; }
        if (p.size() == 6 && p[5] == "boxart") { out = picture(source, *system, gameId, "cover", size, 0); return true; }
        if (p.size() == 7 && p[5] == "screenshots") {
            long n = 0;
            if (!parseNumber(p[6], 1, kMaxScreenshots, n)) { out = badRequest("The screenshot number is 1 to 4."); return true; }
            out = picture(source, *system, gameId, "screenshot", size, int(n - 1));
            return true;
        }
        out = notFound("There is nothing here");
        return true;
    }
    if ((p.size() == 6 && p[5] == "art") || (p.size() == 7 && p[5] == "screenshots")) {
        const std::vector<LibSystem> systems = source.systems();
        const LibSystem *system = findSystem(systems, p[3]);
        if (!system) { out = notFound("There is no such system"); return true; }
        std::string size = "grid";
        if (const std::string *s = param(request, "size")) size = *s;
        if (size != "small" && size != "grid" && size != "home" && size != "detail") { out = badRequest("size must be small, grid, home or detail."); return true; }
        int index = 0;
        if (p.size() == 7) {
            if (p[6].empty() || p[6].size() > 3 || p[6].find_first_not_of("0123456789") != std::string::npos) { out = badRequest("The index is a number from 0."); return true; }
            index = std::atoi(p[6].c_str());
        }
        out = picture(source, *system, p[4], p.size() == 7 ? "screenshot" : "cover", size, index);
        return true;
    }
    if (p.size() == 5) {
        const std::vector<LibSystem> systems = source.systems();
        const LibSystem *system = findSystem(systems, p[3]);
        if (!system) { out = notFound("There is no such system"); return true; }
        out = gameDetail(source, *system, p[4]);
        return true;
    }
    out = notFound("There is nothing here");
    return true;
}

}  // namespace api
