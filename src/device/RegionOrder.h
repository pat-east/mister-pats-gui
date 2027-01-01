#pragma once

// Which region comes first where a game or a system has several (docs/CURATION.md, 12.4): one of six orders of PAL (eu), NTSC/U (us) and
// NTSC/J (jp), and with it the language of the descriptions and whether pictures follow the order or the game file. Set from the settings
// (Preferences), read by the services from any thread.

#include <algorithm>
#include <atomic>
#include <cctype>
#include <string>
#include <vector>

namespace regions {

constexpr int kOrderCount = 6, kLanguageCount = 6;
inline const char *orderCode(int i) {
    static const char *const codes[kOrderCount] = {"us,eu,jp", "us,jp,eu", "eu,us,jp", "eu,jp,us", "jp,us,eu", "jp,eu,us"};
    return codes[i >= 0 && i < kOrderCount ? i : 0];
}
inline const char *languageCode(int i) {
    static const char *const codes[kLanguageCount] = {"en", "de", "fr", "es", "it", "pt"};
    return codes[i >= 0 && i < kLanguageCount ? i : 0];
}

struct State {
    std::atomic<int> order{0}, language{0};
    std::atomic<bool> artFromFile{false};
};
inline State &state() { static State s; return s; }

// False: not one of the six, nothing changed.
inline bool setOrder(const std::string &code) {
    for (int i = 0; i < kOrderCount; ++i)
        if (code == orderCode(i)) { state().order = i; return true; }
    return false;
}
inline bool setLanguage(const std::string &code) {
    for (int i = 0; i < kLanguageCount; ++i)
        if (code == languageCode(i)) { state().language = i; return true; }
    return false;
}
inline std::string order() { return orderCode(state().order); }
inline std::string primary() { return order().substr(0, 2); }
inline std::string language() { return languageCode(state().language); }
inline bool artFromFile() { return state().artFromFile; }

// The order with `first` ("eu", "us", "jp") moved to the front.
inline std::string withFirst(const std::string &first) {
    std::string rest = order();
    const size_t at = rest.find(first);
    if (at == std::string::npos || first.size() != 2) return rest;
    if (at) rest = first + "," + rest.substr(0, at - 1) + rest.substr(at + 2);
    return rest;
}

// The lower is preferred: the first region 0, World 1, no region 2, the second 3, the third 4, any other 5. `codes` as a file name's
// tags give them (GameNames.h): "eu", "us,eu", "wor", "". A country of PAL counts as eu, Canada as us; several count with the best.
inline int rank(const std::string &codes) {
    if (codes.empty()) return 2;
    const std::string wanted = order();
    int best = 5;
    for (size_t at = 0, end; at <= codes.size(); at = end + 1) {
        end = std::min(codes.find(',', at), codes.size());
        std::string code = codes.substr(at, end - at);
        for (const char *pal : {"uk", "fr", "de", "es", "it", "au", "nl", "se"})
            if (code == pal) code = "eu";
        if (code == "ca") code = "us";
        const size_t place = code.size() == 2 ? wanted.find(code) : std::string::npos;
        const int own = code == "wor" ? 1 : place == std::string::npos ? 5 : place == 0 ? 0 : int(place / 3) + 2;
        best = std::min(best, own);
    }
    return best;
}

// The regions a name's tags give, "Game (USA, Europe) (Rev 1)" -> "us,eu".
inline std::string codesOfName(const std::string &name) {
    static const char *const kNames[][2] = {
        {"usa", "us"}, {"u", "us"}, {"europe", "eu"}, {"e", "eu"}, {"japan", "jp"}, {"j", "jp"}, {"world", "wor"}, {"w", "wor"}, {"france", "fr"},
        {"germany", "de"}, {"spain", "es"}, {"italy", "it"}, {"united kingdom", "uk"}, {"uk", "uk"}, {"australia", "au"}, {"canada", "ca"},
        {"netherlands", "nl"}, {"sweden", "se"}, {"brazil", "br"}, {"korea", "kr"}, {"china", "cn"}, {"asia", "asi"},
    };
    std::string codes;
    for (size_t open = name.find('('); open != std::string::npos; open = name.find('(', open + 1)) {
        const size_t close = name.find(')', open);
        if (close == std::string::npos) break;
        for (size_t at = open + 1, end; at < close; at = end + 1) {
            end = std::min(name.find(',', at), close);
            std::string part = name.substr(at, end - at);
            part.erase(0, part.find_first_not_of(' '));
            part.erase(part.find_last_not_of(' ') + 1);
            for (char &c : part) c = char(std::tolower(static_cast<unsigned char>(c)));
            for (const auto &known : kNames)
                if (part == known[0]) codes += (codes.empty() ? "" : ",") + std::string(known[1]);
        }
    }
    return codes;
}

// True when a picture of the regions `codes` is one of `wanted` ("eu", "us", "jp"): that region itself or World.
inline bool fits(const std::string &codes, const std::string &wanted) {
    for (size_t at = 0, end; at < codes.size(); at = end + 1) {
        end = std::min(codes.find(',', at), codes.size());
        std::string code = codes.substr(at, end - at);
        for (const char *pal : {"uk", "fr", "de", "es", "it", "au", "nl", "se"})
            if (code == pal) code = "eu";
        if (code == "ca") code = "us";
        if (code == wanted || code == "wor") return true;
    }
    return false;
}

inline int rankOfName(const std::string &name) { return rank(codesOfName(name)); }

// The region a game's picture is asked in: the first of the order, or with "Pictures follow: game file" the file's own (of several the one
// the order prefers). A file that names none follows the order.
inline std::string pictureRegion(const std::string &path) {
    if (!artFromFile()) return primary();
    const std::string codes = codesOfName(path.substr(path.find_last_of('/') + 1));
    std::string best;
    int bestRank = 99;
    for (size_t at = 0, end; at < codes.size(); at = end + 1) {
        end = std::min(codes.find(',', at), codes.size());
        const std::string code = codes.substr(at, end - at);
        if (rank(code) < bestRank) { best = code; bestRank = rank(code); }
    }
    return best.empty() ? primary() : best;
}

}  // namespace regions
