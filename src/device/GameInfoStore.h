#pragma once

#include <string>

class JsonValue;

// What the web services tell about one game besides its pictures: a description and a few facts.
// TheGamesDB and ScreenScraper each fill a part of their own, kept apart so one never overwrites
// the other. The parts are stored per game, for good (the screenshot cache, which is pruned,
// is not the place): `game-info/<key>.txt`, one `source.field=value` line each.
//
// What the screen shows is `merged()`: ScreenScraper first, TheGamesDB for what it lacks.
// Libretro and LaunchBox, which the library already reads, stay below both (see
// AppLibraryAdapter::detail()). No network and no threads in here, so the rules can be tested.
namespace GameInfoStore {

struct Info {
    std::string overview;    // the description
    std::string title;       // the name the service gives the game; used only when the user puts the service above the file name
    std::string developer, publisher, genre;
    std::string year;        // four digits
    std::string players;     // "1", "1-2"
    std::string rating;      // stars from 0 to 5, one decimal ("3.8"); empty = unknown
    std::string reference;   // the game id the user gave, when this answer is of that game; not information itself

    bool empty() const {
        return overview.empty() && developer.empty() && publisher.empty() && genre.empty() &&
               year.empty() && players.empty() && rating.empty();
    }
};

enum class Source { TheGamesDB, ScreenScraper };

// The folder and file of a game's stored information. `key` is gameScreenshotKey(system, title).
std::string directory();
std::string pathFor(const std::string &directory, const std::string &key);

// What `source` stored for the game. True when the game has a part of this source at all (also an
// empty one: "asked, nothing known"). `fetchedAt` is the time of that answer (0 when unknown).
bool load(const std::string &directory, const std::string &key, Source source, Info &out, long long *fetchedAt = nullptr);

// Stores the part of `source` and keeps the other source's part as it is.
bool save(const std::string &directory, const std::string &key, Source source, const Info &info, long long now);

// Text as the services send it, made plain: "&quot;", "&amp;", "&#039;" and the other character references are the characters they stand for,
// <br> is a line break and any other tag is dropped. Applied to everything that is read back, so entries stored before it was needed are right too.
std::string plainText(const std::string &text);

// A description that fits the reading panel: at most about 1200 characters, cut after a sentence when there is one in the last part, else
// at a word, with "...". Text already short enough comes back as it is.
std::string clipOverview(const std::string &text);

// The description in the user's order of the description sources (SourceOrder.h); every other field ScreenScraper first, TheGamesDB for the rest.
Info merged(const Info &screenScraper, const Info &theGamesDb);

// ScreenScraper's answer for one game (an entry of `jeux`). `region` is "eu", "us" or "jp": the
// release date of that region is preferred. The description is read in English, else in the first language given.
Info fromScreenScraper(const JsonValue &game, const std::string &region);

}  // namespace GameInfoStore
