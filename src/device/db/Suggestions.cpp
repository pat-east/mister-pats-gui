// What looks like one game in two entries, or like two games in one (docs/CURATION.md, "Suggestions"). Computed from titles and file names when
// asked for. Nothing here changes a game; only the user's "do not suggest this again" is stored.

#include "Database.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <map>
#include <set>

#include "../GameNames.h"
#include "Statement.h"

namespace db {
namespace {

constexpr const char *kScope = "suggestion";

std::string lowered(const std::string &in) {
    std::string out;
    for (char c : in) out += char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

void replaceAll(std::string &text, const std::string &from, const std::string &to) {
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) text.replace(at, from.size(), to);
}

// The title in lower case, without accents and apostrophes, "&" as "and".
std::string folded(const std::string &title) {
    std::string out = lowered(title);
    static const std::pair<const char *, const char *> kFold[] = {
        {"\xc3\xa9", "e"}, {"\xc3\xa8", "e"}, {"\xc3\xaa", "e"}, {"\xc3\xab", "e"}, {"\xc3\x89", "e"}, {"\xc3\xa0", "a"}, {"\xc3\xa1", "a"},
        {"\xc3\xa2", "a"}, {"\xc3\xa4", "a"}, {"\xc3\xb6", "o"}, {"\xc3\xb3", "o"}, {"\xc3\xb4", "o"}, {"\xc3\xbc", "u"}, {"\xc3\xba", "u"},
        {"\xc3\xbb", "u"}, {"\xc3\xad", "i"}, {"\xc3\xae", "i"}, {"\xc3\xaf", "i"}, {"\xc3\xa7", "c"}, {"\xc3\xb1", "n"},
        {"\xe2\x80\x99", ""},  {"'", ""},          {"&", " and "}};
    for (const auto &fold : kFold) replaceAll(out, fold.first, fold.second);
    return out;
}

// "Simpsons, The - ..." -> "the Simpsons - ...".
std::string articleInFront(const std::string &title) {
    for (const char *article : {"the", "an", "a"}) {
        const std::string tail = std::string(", ") + article;
        const size_t at = title.find(tail);
        if (at == std::string::npos) continue;
        const size_t end = at + tail.size();
        if (end < title.size() && std::isalnum(static_cast<unsigned char>(title[end]))) continue;
        return std::string(article) + " " + title.substr(0, at) + title.substr(end);
    }
    return title;
}

// The words joined; with `numerals`, roman ones from II to IX as digits (X is left: "Mega Man X").
std::string joined(const std::string &title, bool numerals) {
    static const std::map<std::string, std::string> kRoman = {{"ii", "2"}, {"iii", "3"}, {"iv", "4"}, {"v", "5"}, {"vi", "6"}, {"vii", "7"}, {"viii", "8"}, {"ix", "9"}};
    std::string out, word;
    const auto take = [&] {
        const auto found = numerals ? kRoman.find(word) : kRoman.end();
        out += found != kRoman.end() ? found->second : word;
        word.clear();
    };
    for (unsigned char c : title) {
        if (std::isalnum(c) || c >= 0x80) word += char(c);
        else take();
    }
    take();
    return out;
}

// Why two titles count as one; the first that applies.
std::string reasonFor(const std::string &a, const std::string &b) {
    if (gamenames::versionKey(a) == gamenames::versionKey(b)) return "same_title";
    if (joined(folded(a), false) == joined(folded(b), false)) return "spelling";
    if (joined(articleInFront(folded(a)), false) == joined(articleInFront(folded(b)), false)) return "article";
    return "numerals";
}

std::vector<std::string> tagsOf(const std::string &name) {
    std::vector<std::string> tags;
    for (size_t open = name.find('('); open != std::string::npos; open = name.find('(', open + 1)) {
        const size_t close = name.find(')', open);
        if (close == std::string::npos) break;
        tags.push_back(name.substr(open + 1, close - open - 1));
    }
    return tags;
}

bool startsWith(const std::string &text, const char *with) { return text.compare(0, std::char_traits<char>::length(with), with) == 0; }

bool isRegion(const std::string &tag) {
    static const std::set<std::string> kRegions = {"usa", "europe", "japan", "world", "germany", "france", "spain", "italy", "netherlands", "sweden", "uk",
                                                   "australia", "canada", "korea", "china", "taiwan", "brazil", "hong kong", "asia", "russia", "poland",
                                                   "hungary", "denmark", "norway", "finland", "belgium", "austria", "switzerland", "portugal", "greece",
                                                   "u", "e", "j", "g", "f", "unknown"};
    const std::string low = lowered(tag);
    for (size_t at = 0; at <= low.size();) {
        size_t comma = low.find(',', at);
        if (comma == std::string::npos) comma = low.size();
        const size_t a = low.find_first_not_of(' ', at);
        if (a >= comma || !kRegions.count(low.substr(a, comma - a))) return false;
        at = comma + 1;
    }
    return true;
}

bool isYear(const std::string &tag) {
    return tag.size() >= 4 && (startsWith(tag, "19") || startsWith(tag, "20")) && (std::isdigit(static_cast<unsigned char>(tag[2])) || tag[2] == 'x');
}

// A tag that says something else than who published the program: a release, a revision, a disk, a language.
bool isOtherTag(const std::string &tag) {
    const std::string low = lowered(tag);
    if (low.empty() || low == "-" || isRegion(tag) || isYear(tag)) return true;
    for (const char *start : {"rev", "beta", "proto", "demo", "sample", "unl", "pirate", "disk", "disc", "side", "tape", "part", "pal", "ntsc", "msu", "alt"})
        if (startsWith(low, start)) return true;
    if (low.size() > 1 && low[0] == 'v' && std::isdigit(static_cast<unsigned char>(low[1]))) return true;
    if (low.find("edition") != std::string::npos) return true;
    // Languages: "En", "En,Fr,De".
    for (size_t i = 0; i < low.size(); i += 3) {
        if (i + 2 > low.size() || !std::isalpha(static_cast<unsigned char>(low[i])) || !std::isalpha(static_cast<unsigned char>(low[i + 1]))) return false;
        if (i + 2 < low.size() && low[i + 2] != ',' && low[i + 2] != '+' && low[i + 2] != '-') return false;
    }
    return true;
}

// Who a file's name says made the program: the tag between title and region ("Lode Runner (Br0derbund) (USA)"), the one after the year (TOSEC),
// "Hack" for a hack or homebrew, empty when the name says none of these.
std::string publisherOf(const std::string &name) {
    const std::vector<std::string> tags = tagsOf(name);
    for (const std::string &tag : tags) {
        const std::string low = lowered(tag);
        for (size_t at = low.find("hack"); at != std::string::npos; at = low.find("hack", at + 1))
            if ((at == 0 || low[at - 1] == ' ') && (at + 4 == low.size() || low[at + 4] == ' ')) return "Hack";
        if (low.find("homebrew") != std::string::npos || low.find("aftermarket") != std::string::npos) return "Hack";
    }
    for (size_t i = 0; i < tags.size(); ++i)
        if (isYear(tags[i])) return i + 1 < tags.size() && !isOtherTag(tags[i + 1]) ? tags[i + 1] : std::string();
    for (size_t region = 0; region < tags.size(); ++region) {
        if (!isRegion(tags[region])) continue;
        for (size_t i = 0; i < region; ++i)
            if (!isOtherTag(tags[i])) return tags[i];
        break;
    }
    return std::string();
}

std::string shortHash(const std::string &text) {
    unsigned hash = 2166136261u;
    for (unsigned char c : text) hash = (hash ^ c) * 16777619u;
    char out[9];
    std::snprintf(out, sizeof out, "%08x", hash);
    return out;
}

bool hasMsu(const SuggestedGame &game) {
    for (const SuggestedFile &file : game.files)
        if (gamenames::isMsuName(file.name)) return true;
    return false;
}

// Which of two games is proposed as the base: without MSU-1 first, then the one with more files, then the fuller spelling.
bool betterBase(const SuggestedGame &a, const SuggestedGame &b) {
    if (hasMsu(a) != hasMsu(b)) return !hasMsu(a);
    if (a.files.size() != b.files.size()) return a.files.size() > b.files.size();
    if (a.title.size() != b.title.size()) return a.title.size() > b.title.size();
    return a.id < b.id;
}

void splitOf(const Suggestion &shell, const SuggestedGame &game, std::vector<Suggestion> &out) {
    std::map<std::string, std::vector<long long>> publishers;
    for (const SuggestedFile &file : game.files) publishers[publisherOf(file.name.substr(0, file.name.find_last_of('.')))].push_back(file.file);
    const size_t named = publishers.size() - publishers.count("") - publishers.count("Hack");
    const bool hack = publishers.count("Hack") && publishers.size() > 1;
    if (named < 2 && !hack) return;
    Suggestion suggestion = shell;
    suggestion.kind = "split";
    suggestion.reason = named >= 2 ? "publishers" : "hack";
    std::string labels;
    for (const auto &publisher : publishers) {
        labels += publisher.first + "\n";
        suggestion.groups.push_back({publisher.first, publisher.second, publisher.first.empty() ? game.title : game.title + " (" + publisher.first + ")"});
    }
    suggestion.id = "s-" + game.id + "-" + shortHash(labels);
    suggestion.games = {game};
    out.push_back(std::move(suggestion));
}

}  // namespace

std::vector<Suggestion> suggestions(Database &d) {
    std::vector<Suggestion> out;
    std::map<std::string, std::string> title, rev;
    std::set<std::string> merged, dismissed;
    {
        Statement s(d, "SELECT prp_scope, prp_owner, prp_name, prp_value FROM tbl_prop WHERE (prp_scope = 'game' AND prp_name IN ('title', 'rev', 'merged_into')) "
                       "OR prp_scope = 'suggestion'");
        while (s.row()) {
            const std::string scope = s.textAt(0), owner = s.textAt(1), name = s.textAt(2);
            if (scope == kScope) dismissed.insert(owner);
            else if (name == "title") title[owner] = s.textAt(3);
            else if (name == "rev") rev[owner] = s.textAt(3);
            else merged.insert(owner);
        }
    }
    // Games the user took apart are not proposed to be one again.
    std::set<std::pair<std::string, std::string>> apart;
    {
        Statement s(d, "SELECT e.ged_gam_id, e.ged_old_value FROM tbl_game_edit e WHERE e.ged_field = 'op' AND e.ged_new_value = 'split' AND NOT EXISTS "
                       "(SELECT 1 FROM tbl_game_edit u WHERE u.ged_batch_id = e.ged_batch_id AND u.ged_field = 'undone')");
        while (s.row()) apart.insert(std::minmax(s.textAt(0), s.textAt(1)));
    }
    for (const System &system : systems(d)) {
        if (system.key == "Arcade") continue;   // an .mra's name says its set; the list already groups the alternatives
        std::map<std::string, SuggestedGame> games;
        {
            Statement s(d, "SELECT f.gfl_gam_id, f.gfl_id, f.gfl_path FROM tbl_game g JOIN tbl_game_file f ON f.gfl_gam_id = g.gam_id "
                           "WHERE g.gam_sys_key = ? AND f.gfl_state = 'ok' ORDER BY f.gfl_gam_id, f.gfl_sort, f.gfl_id");
            s.text(system.key);
            while (s.row()) {
                const std::string id = s.textAt(0), path = s.textAt(2);
                if (merged.count(id)) continue;
                games[id].files.push_back({s.numberAt(1), path.substr(path.find_last_of('/') + 1)});
            }
        }
        if (games.empty()) continue;
        std::map<std::string, std::string> names, scanned;
        {
            Statement s(d, "SELECT f.gfd_gam_id, f.gfd_value FROM tbl_game g JOIN tbl_game_field f ON f.gfd_gam_id = g.gam_id "
                           "WHERE g.gam_sys_key = ? AND f.gfd_field = 'name'");
            s.text(system.key);
            while (s.row()) names[s.textAt(0)] = s.textAt(1);
        }
        {
            Statement s(d, "SELECT t.gtt_gam_id, t.gtt_title FROM tbl_game g JOIN tbl_game_title t ON t.gtt_gam_id = g.gam_id "
                           "WHERE g.gam_sys_key = ? AND t.gtt_source = 'scan' ORDER BY t.gtt_gam_id, t.gtt_seq");
            s.text(system.key);
            while (s.row()) scanned.emplace(s.textAt(0), s.textAt(1));
        }
        Suggestion shell;
        shell.systemKey = system.key;
        shell.system = system.name;
        std::map<std::string, std::vector<SuggestedGame *>> alike;
        for (auto &entry : games) {
            SuggestedGame &game = entry.second;
            game.id = entry.first;
            game.title = !names[game.id].empty() ? names[game.id] : !title[game.id].empty() ? title[game.id] : scanned[game.id];
            game.rev = std::atoll(rev[game.id].c_str());
            const std::string key = joined(articleInFront(folded(game.title)), true);
            if (!key.empty()) alike[key].push_back(&game);
            splitOf(shell, game, out);
        }
        for (auto &group : alike) {
            std::vector<SuggestedGame *> &same = group.second;
            if (same.size() < 2) continue;
            std::sort(same.begin(), same.end(), [](const SuggestedGame *a, const SuggestedGame *b) { return betterBase(*a, *b); });
            const SuggestedGame &base = *same.front();
            for (size_t i = 1; i < same.size(); ++i) {
                const SuggestedGame &other = *same[i];
                if (apart.count(std::minmax(base.id, other.id))) continue;
                Suggestion suggestion = shell;
                suggestion.kind = "merge";
                suggestion.reason = reasonFor(base.title, other.title);
                suggestion.id = "m-" + std::min(base.id, other.id) + "-" + std::max(base.id, other.id);
                suggestion.bothMsu = hasMsu(base) && hasMsu(other);
                suggestion.games = {base, other};
                out.push_back(std::move(suggestion));
            }
        }
    }
    for (Suggestion &suggestion : out) suggestion.dismissed = dismissed.count(suggestion.id) > 0;
    std::stable_sort(out.begin(), out.end(), [](const Suggestion &a, const Suggestion &b) {
        if (a.system != b.system) return lowered(a.system) < lowered(b.system);
        const std::string x = lowered(a.games.front().title), y = lowered(b.games.front().title);
        return x != y ? x < y : a.id < b.id;
    });
    return out;
}

Curate dismissSuggestion(Database &d, const std::string &id, bool dismissed) {
    bool known = false;
    for (const Suggestion &suggestion : suggestions(d)) known = known || suggestion.id == id;
    if (!known) return Curate::NoSuchGame;
    return setProp(d, kScope, id, "dismissed", dismissed ? "1" : "") ? Curate::Done : Curate::Failed;
}

}  // namespace db
