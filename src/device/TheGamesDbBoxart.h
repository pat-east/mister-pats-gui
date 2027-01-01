#pragma once

#include "SourceMatch.h"
#include <map>
#include <string>
#include <vector>

#include "MiniJson.h"

class Downloader;

// Finds and downloads the front box art of one game from TheGamesDB, for the box art run's fallback (libretro had nothing).
// Needs the user's own API key. Per title: a platform id (asked once per system and session), one title search filtered to the platform and
// one image list: two API calls, which is why the run keeps count of what TheGamesDB says is left of the monthly allowance and stops early.
// The matching is strict, as in the disc and screenshot lookups: the title must be the game's title or an alternate title of an entry on
// the system's own platform, compared without case, punctuation or accents; a similar name is never taken.
namespace TheGamesDbBoxart {

enum class Outcome {
    Found,          // the picture is in `destination`
    NoMatch,        // TheGamesDB has no such game on the platform, or no front cover for it (worth remembering)
    Failed,         // network, key or answer problem: nothing is remembered, the title is asked again next time
    LimitReached,   // the monthly allowance is (nearly) used: stop asking for this run
};

// ---- the parts that need no network (tested)
// The ids of the entries of `search` (an answer of Games/ByGameName with fields=alternates) whose title or alternate title matches `title`
// and that are on `platformId`, best first: the entry whose own title it is before one that lists it as an alternate, and within those a region that
// fits a "(USA)" / "(Europe)" / "(Japan)" in `title` before the others.
std::vector<std::string> matchingGameIds(const JsonValue &search, const std::string &platformId, const std::string &title);
// The file name of the front box art of the first of `ids` that has one (`images` is an answer of Games/Images, filtered to box art), and
// the base URL of the original size. False when none has a front cover.
bool pickFrontBoxart(const JsonValue &images, const std::vector<std::string> &ids, std::string &baseUrl, std::string &filename);
// The region of an entry of that answer as a code of RegionOrder.h ("eu", "us", "jp"), empty when it names none.
std::string regionOfGame(const JsonValue &search, const std::string &id);
// The remaining monthly allowance an answer reports, or -1.
long long remainingAllowance(const JsonValue &answer);

// One front cover the picker offers: where the picture is, a smaller copy for the thumbnail, and what tells it from the others (the entry's title when
// several entries match, e.g. a regional release; may be empty).
struct Cover { std::string url, thumbUrl, note; };
// Every front cover of the first `ids` (an answer of Games/Images, filtered to box art), in the order of `ids`; `titles` maps an id to its entry's title.
// False when the answer has no usable base address. Covers of a host other than cdn.thegamesdb.net are never listed.
bool listFrontBoxart(const JsonValue &images, const std::vector<std::string> &ids, const std::map<std::string, std::string> &titles, std::vector<Cover> &out);

// ---- the lookup
// `title` is the game's name the way the library shows it ("Einhander (USA)"). `note` says in plain words what happened (for the log).
// `onlyRegion` ("eu", "us", "jp"): only an entry of that region is taken (an entry the user named counts as it). `region`: that of the entry taken.
Outcome fetch(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &title,
              const std::string &destination, std::string &note, const std::string &refId = std::string(),
              const std::string &onlyRegion = std::string(), std::string *region = nullptr);

// For the picker: the same search as fetch(), but it lists every front cover of the matching entries and downloads none (`scratch`: a file path to
// use for the answers). Found: `out` has at least one cover.
Outcome candidates(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &title,
                   const std::string &scratch, std::vector<Cover> &out, std::string &note, const std::string &refId = std::string());
// For "which game is this": the entries whose name fits `query`, on the system's platform or on every one.
Outcome search(Downloader &downloader, const std::string &apiKey, const std::string &systemKey, const std::string &query, bool anyPlatform,
               const std::string &scratch, std::vector<SourceMatch> &out, std::string &note);

// The allowance TheGamesDB reported last (-1 = not known yet).
long long lastKnownAllowance();

}  // namespace TheGamesDbBoxart
