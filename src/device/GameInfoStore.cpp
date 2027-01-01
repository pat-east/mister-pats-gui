#include "GameInfoStore.h"
#include "RegionOrder.h"
#include "SourceOrder.h"

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#include "MiniJson.h"
#include "Paths.h"
#include "SafeFileWrite.h"
#include "ScreenScraperNames.h"

namespace GameInfoStore {
namespace {

const char *prefix(Source source) { return source == Source::TheGamesDB ? "tgdb." : "ss."; }

std::string escape(const std::string &text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') continue;
        else out += c;
    }
    return out;
}

std::string unescape(const std::string &text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            ++i;
            out += text[i] == 'n' ? '\n' : text[i];
        } else out += text[i];
    }
    return out;
}

struct Line { std::string name, value; };

std::vector<Line> readLines(const std::string &path) {
    std::vector<Line> lines;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        lines.push_back({line.substr(0, eq), unescape(line.substr(eq + 1))});
    }
    return lines;
}

struct Field { const char *name; std::string Info::*member; };
const Field kFields[] = {
    {"overview", &Info::overview}, {"title", &Info::title}, {"developer", &Info::developer}, {"publisher", &Info::publisher}, {"genre", &Info::genre},
    {"year", &Info::year},         {"players", &Info::players},     {"rating", &Info::rating},
};

std::string keep(const std::string &text, size_t limit) {
    return text.size() <= limit ? text : text.substr(0, limit);
}

// The text of an entry of a list of {"langue"/"region", "text"} by the order of the preferred languages.
std::string byLanguage(const JsonValue &list, const char *preferred) {
    std::string first;
    for (const JsonValue &entry : list.items) {
        const std::string text = entry["text"].asString();
        if (text.empty()) continue;
        if (entry["langue"].asString() == preferred) return text;
        if (first.empty() || entry["langue"].asString() == "en") first = text;   // else English, else whatever there is
    }
    return first;
}

int regionRank(const std::string &region, const std::string &preferred) {
    return region == preferred ? 0 : 1 + regions::rank(region);
}

}  // namespace

namespace {
void appendUtf8(std::string &out, unsigned cp) {
    if (cp < 0x80) out += char(cp);
    else if (cp < 0x800) { out += char(0xC0 | (cp >> 6)); out += char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out += char(0xE0 | (cp >> 12)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
    else { out += char(0xF0 | (cp >> 18)); out += char(0x80 | ((cp >> 12) & 0x3F)); out += char(0x80 | ((cp >> 6) & 0x3F)); out += char(0x80 | (cp & 0x3F)); }
}
}  // namespace

std::string plainText(const std::string &text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '<') {
            const size_t end = text.find('>', i);
            if (end != std::string::npos && end - i <= 40) {
                std::string tag = text.substr(i + 1, end - i - 1);
                for (char &x : tag) x = char(std::tolower(static_cast<unsigned char>(x)));
                if (tag.compare(0, 2, "br") == 0 || tag.compare(0, 2, "p ") == 0 || tag == "p" || tag == "/p") out += '\n';
                i = end;
                continue;
            }
        }
        if (c == '&') {
            const size_t end = text.find(';', i);
            if (end != std::string::npos && end - i <= 10) {
                const std::string name = text.substr(i + 1, end - i - 1);
                std::string value;
                if (name == "quot") value = "\"";
                else if (name == "amp") value = "&";
                else if (name == "lt") value = "<";
                else if (name == "gt") value = ">";
                else if (name == "apos") value = "'";
                else if (name == "nbsp") value = " ";
                else if (name == "hellip") value = "\xE2\x80\xA6";
                else if (name == "ndash") value = "\xE2\x80\x93";
                else if (name == "mdash") value = "\xE2\x80\x94";
                else if (name.size() > 1 && name[0] == '#') {
                    const bool hex = name[1] == 'x' || name[1] == 'X';
                    const std::string digits = name.substr(hex ? 2 : 1);
                    char *stop = nullptr;
                    const unsigned long cp = digits.empty() ? 0 : std::strtoul(digits.c_str(), &stop, hex ? 16 : 10);
                    if (stop && *stop == '\0' && cp > 0 && cp < 0x110000) appendUtf8(value, static_cast<unsigned>(cp));
                }
                if (!value.empty()) { out += value; i = end; continue; }
            }
        }
        out += c;
    }
    // Runs of blank lines and trailing space left by dropped tags.
    std::string tidy;
    for (char c : out) {
        if (c == '\n' && tidy.size() >= 2 && tidy[tidy.size() - 1] == '\n' && tidy[tidy.size() - 2] == '\n') continue;
        tidy += c;
    }
    while (!tidy.empty() && (tidy.back() == '\n' || tidy.back() == ' ')) tidy.pop_back();
    return tidy;
}

std::string clipOverview(const std::string &text) {
    constexpr size_t kLimit = 1200;
    if (text.size() <= kLimit) return text;
    std::string cut = text.substr(0, kLimit);
    const size_t sentence = cut.find_last_of(".!?");
    if (sentence != std::string::npos && sentence >= kLimit * 6 / 10) return cut.substr(0, sentence + 1);
    const size_t space = cut.find_last_of(' ');
    if (space != std::string::npos && space > 0) cut.resize(space);
    return cut + "...";
}

std::string directory() { return std::string(MISTER_PAT_ROOT) + "/game-info"; }

std::string pathFor(const std::string &dir, const std::string &key) {
    return dir + "/" + ScreenScraperNames::fileSafe(key) + ".txt";
}

bool load(const std::string &dir, const std::string &key, Source source, Info &out, long long *fetchedAt) {
    out = Info();
    if (fetchedAt) *fetchedAt = 0;
    const std::string mine = prefix(source);
    bool found = false;
    for (const Line &line : readLines(pathFor(dir, key))) {
        if (line.name.compare(0, mine.size(), mine) != 0) continue;
        found = true;
        const std::string field = line.name.substr(mine.size());
        if (field == "fetched") { if (fetchedAt) *fetchedAt = std::strtoll(line.value.c_str(), nullptr, 10); continue; }
        if (field == "reference") out.reference = line.value;
        for (const Field &f : kFields)
            if (field == f.name) out.*(f.member) = plainText(line.value);
    }
    return found;
}

bool save(const std::string &dir, const std::string &key, Source source, const Info &info, long long now) {
    const std::string path = pathFor(dir, key);
    const std::string mine = prefix(source);
    std::ostringstream out;
    for (const Line &line : readLines(path))
        if (line.name.compare(0, mine.size(), mine) != 0) out << line.name << '=' << escape(line.value) << '\n';
    out << mine << "fetched=" << now << '\n';
    if (!info.reference.empty()) out << mine << "reference=" << escape(info.reference) << '\n';
    for (const Field &f : kFields)
        if (!(info.*(f.member)).empty()) out << mine << f.name << '=' << escape(info.*(f.member)) << '\n';
    return SafeFileWrite::atomicWrite(path, out.str());
}

Info merged(const Info &screenScraper, const Info &theGamesDb) {
    Info out = screenScraper;
    for (const Field &f : kFields)
        if ((out.*(f.member)).empty()) out.*(f.member) = theGamesDb.*(f.member);
    out.overview.clear();
    for (const std::string &source : sources::order(sources::Kind::Description)) {
        const Info &from = source == "thegamesdb" ? theGamesDb : screenScraper;
        if (from.overview.empty()) continue;
        out.overview = from.overview;
        break;
    }
    return out;
}

Info fromScreenScraper(const JsonValue &game, const std::string &region) {
    Info info;
    for (const JsonValue &name : game["noms"].items) {   // the name of the asked region, else the world's, else the first
        const std::string text = name["text"].asString(), of = name["region"].asString();
        if (!text.empty() && (info.title.empty() || of == "wor" || of == region)) info.title = keep(plainText(text), 120);
        if (of == region && !text.empty()) break;
    }
    info.overview = clipOverview(plainText(byLanguage(game["synopsis"], regions::language().c_str())));
    info.developer = keep(game["developpeur"]["text"].asString(), 120);
    info.publisher = keep(game["editeur"]["text"].asString(), 120);
    info.players = keep(game["joueurs"]["text"].asString(), 20);

    std::vector<std::string> genres;
    for (const JsonValue &genre : game["genres"].items) {
        const std::string name = byLanguage(genre["noms"], regions::language().c_str());
        if (name.empty()) continue;
        bool seen = false;
        for (const std::string &g : genres) seen = seen || g == name;
        if (!seen) genres.push_back(name);
    }
    for (size_t i = 0; i < genres.size() && i < 2; ++i) info.genre += (i ? ", " : "") + keep(genres[i], 60);

    int bestRank = 99;
    for (const JsonValue &date : game["dates"].items) {
        const std::string text = date["text"].asString();
        if (text.size() < 4 || text.find_first_not_of("0123456789", 0) < 4) continue;
        const int rank = regionRank(date["region"].asString(), region);
        if (rank < bestRank) { bestRank = rank; info.year = text.substr(0, 4); }
    }

    // ScreenScraper rates from 0 to 20; the library shows stars from 1 to 5.
    const long long note = game["note"]["text"].asInteger();
    if (note > 0 && note <= 20) {
        char text[16];
        std::snprintf(text, sizeof(text), "%.1f", double(note) / 4.0);
        info.rating = text;
    }
    return info;
}

}  // namespace GameInfoStore
