#pragma once

// How the game facts of the two sources are combined and compared. One place for the GUI's filters (AppLibraryAdapter) and the API's (src/api),
// so both say the same about "two or more players" or "the 1990s".

#include <cstdlib>
#include <string>

#include "GameMeta.h"
#include "SourceOrder.h"

namespace gamefacts {

// A rating of a handful of votes says little: it is used from this many votes on.
constexpr long kMinRatingVotes = 20;

inline int firstNumber(const std::string &text) { return text.empty() ? 0 : std::atoi(text.c_str()); }

// "1994" -> "1990s"; empty when the year is not a year.
inline std::string decadeOf(const std::string &year) {
    const int y = firstNumber(year);
    return y >= 1900 ? std::to_string(y / 10 * 10) + "s" : std::string();
}

// What each source says about one game; nullptr where it says nothing.
struct Answers {
    const GameMeta *libretro = nullptr, *launchBox = nullptr, *screenScraper = nullptr, *theGamesDb = nullptr;
    const GameMeta *of(const std::string &source) const {
        return source == "libretro" ? libretro : source == "launchbox" ? launchBox : source == "screenscraper" ? screenScraper
             : source == "thegamesdb" ? theGamesDb : nullptr;
    }
};

// Each fact from the first source that has it, in the user's order (SourceOrder.h). The rating has an order of its own; LaunchBox's counts only
// with enough votes. False when nothing is known.
inline bool resolve(const Answers &answers, GameMeta &out) {
    out = GameMeta();
    const auto fill = [](std::string &to, const std::string &from) { if (to.empty()) to = from; };
    for (const std::string &source : sources::order(sources::Kind::Facts)) {
        const GameMeta *facts = answers.of(source);
        if (!facts) continue;
        fill(out.developer, facts->developer);
        fill(out.publisher, facts->publisher);
        fill(out.genre, facts->genre);
        fill(out.year, facts->year);
        fill(out.players, facts->players);
    }
    for (const std::string &source : sources::order(sources::Kind::Rating)) {
        const GameMeta *facts = answers.of(source);
        if (!facts || facts->rating.empty()) continue;
        if (source == "launchbox" && std::atol(facts->ratingVotes.c_str()) < kMinRatingVotes) continue;
        out.rating = facts->rating;
        out.ratingVotes = facts->ratingVotes;
        break;
    }
    return !out.empty();
}

// The facts the lists know without looking a game up: libretro and LaunchBox.
inline bool merge(bool haveLibretro, const GameMeta &libretro, bool haveLaunchBox, const GameMeta &launchBox, GameMeta &out) {
    Answers answers;
    if (haveLibretro) answers.libretro = &libretro;
    if (haveLaunchBox) answers.launchBox = &launchBox;
    return resolve(answers, out);
}

// `wanted` is "1", "2+", "3+" or "4+".
inline bool playersMatch(const std::string &players, const std::string &wanted) {
    const int n = firstNumber(players), w = firstNumber(wanted);
    return !wanted.empty() && wanted.back() == '+' ? n >= w : n == w;
}

// `wanted` is "3+" or "4+": stars and up; a game without a rating never passes.
inline bool ratingMatch(const std::string &rating, const std::string &wanted) {
    return std::atof(rating.c_str()) >= double(firstNumber(wanted)) && !rating.empty();
}

}  // namespace gamefacts
