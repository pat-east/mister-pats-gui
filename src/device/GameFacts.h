#pragma once

// How the game facts of the two sources are combined and compared. One place for the GUI's filters (AppLibraryAdapter) and the API's (src/api),
// so both say the same about "two or more players" or "the 1990s".

#include <cstdlib>
#include <string>

#include "GameMeta.h"

namespace gamefacts {

// A rating of a handful of votes says little: it is used from this many votes on.
constexpr long kMinRatingVotes = 20;

inline int firstNumber(const std::string &text) { return text.empty() ? 0 : std::atoi(text.c_str()); }

// "1994" -> "1990s"; empty when the year is not a year.
inline std::string decadeOf(const std::string &year) {
    const int y = firstNumber(year);
    return y >= 1900 ? std::to_string(y / 10 * 10) + "s" : std::string();
}

// The libretro facts first, the gaps filled from LaunchBox; the rating only from LaunchBox with enough votes. False when nothing is known.
inline bool merge(bool haveLibretro, const GameMeta &libretro, bool haveLaunchBox, const GameMeta &launchBox, GameMeta &out) {
    if (!haveLibretro && !haveLaunchBox) return false;
    out = haveLibretro ? libretro : GameMeta();
    if (haveLaunchBox) {
        auto fill = [](std::string &to, const std::string &from) { if (to.empty()) to = from; };
        fill(out.developer, launchBox.developer);
        fill(out.publisher, launchBox.publisher);
        fill(out.genre, launchBox.genre);
        fill(out.year, launchBox.year);
        fill(out.players, launchBox.players);
        if (std::atol(launchBox.ratingVotes.c_str()) >= kMinRatingVotes) {
            out.rating = launchBox.rating;
            out.ratingVotes = launchBox.ratingVotes;
        }
    }
    return !out.empty();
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
