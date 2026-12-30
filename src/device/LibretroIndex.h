#pragma once

#include <atomic>
#include <map>
#include <string>
#include <vector>

class Downloader;

// Finds a game's artwork on the libretro thumbnail server.
//
// The server is a plain directory listing, and the approach here is the one Console Mode
// uses because it is the robust one: fetch the index of a platform once, then match names
// against what is actually there. Building the remote filename from a local title instead
// means reproducing libretro's escaping rules exactly, and being wrong silently.
//
// Matching starts with the normalised name — bracketed parts dropped, then letters and
// digits only. A few exact-key variants cover known ROM-set naming differences when that
// first lookup fails, without guessing from partial title similarity.
// Measured against a real 1734-title PlayStation library: 91% of games find a cover.
class LibretroIndex {
public:
    // The server's directory name for a MiSTer game directory, e.g. "PSX" ->
    // "Sony - PlayStation". Empty when the system has no thumbnails there.
    //
    // Every entry in the table was checked against the server's own list of platforms; nine
    // plausible-looking guesses turned out not to exist and were dropped rather than shipped.
    static std::string platformFor(const std::string &systemKey);
    // The platform to ask next when a system's own set has no cover for a game: the same game
    // often exists only under its sibling ("Mega Man 4" hacks on SNES, a Master System port on Mega Drive).
    // Empty when there is none.
    static std::string fallbackPlatformFor(const std::string &systemKey);

    // Fetches and parses the platform's box art listing, using the cached one when there is
    // one. Roughly 9000 names and 2.5 MB over the wire for a big platform, which is why its
    // names are kept in the cache database (db/Cache.h) rather than fetched per game.
    bool open(const std::string &platform, Downloader &downloader,
              const std::string &mediaFolder = "Named_Boxarts",
              const std::atomic<bool> *cancel = nullptr, bool requireVerifiedTls = false,
              bool allowGithubFallback = false);

    // Where the box art for `remoteName` (a name from match()) is downloaded from: the
    // thumbnail server, or GitHub's mirror when the index had to come from there.
    std::string imageUrl(const std::string &folder, const std::string &remoteName) const;
    bool usingGithub() const { return github_; }

    // The server's filename for a title, or empty when no exact or known variant matches.
    std::string match(const std::string &title) const;

    // The stricter lookup, for libraries where a bracketed part is the one thing that tells
    // two entries apart — an arcade game has a separate cover for every ROM revision
    // ("Killer Instinct (v1.5d)" against "(proto v4.7)"), and match() above would treat them
    // all as one title and pick whichever the server listed first. Compares the whole title,
    // brackets included, ignoring only case, runs of spaces, and the characters the server
    // cannot keep in a filename. Empty when there is no such title; try match() after it.
    std::string matchExact(const std::string &title) const;

    // Every entry of the list that is the same title as `title` in another region or revision (the same normalised key), the one match() picks
    // first. For the box art picker, which offers them all. At most `limit` names; empty when nothing matches.
    std::vector<std::string> matchAll(const std::string &title, size_t limit = 12) const;

    // Reads a platform listing already on disk — what open() does once it has the file, and
    // what a test can do without a network. `names`, if given, is filled with what it lists, one per line.
    bool parse(const std::string &htmlPath, std::string *names = nullptr);

    // The form matchExact() compares: lower case, spaces collapsed and trimmed, and every
    // character libretro replaces in filenames (& * / : ` < > ? \ |) mapped to '_'.
    static std::string exactKey(const std::string &title);

    size_t size() const { return byKey_.size(); }
    const std::string &platform() const { return platform_; }
    const std::string &lastError() const { return error_; }

    // Bracketed parts removed, then everything but letters and digits.
    static std::string normalise(const std::string &title);

    // USA before World before Europe before Japan, everything else last. Decides which entry
    // wins when several titles normalise to the same key.
    static int regionRank(const std::string &filename);
    // The cover to take for the game `match` names: the same game's of the region that comes first (RegionOrder.h), or `match` itself
    // when pictures follow the game file.
    std::string preferred(const std::string &match) const;

    // libretro's mirror keeps an alias as a symlink ("Axelay (USA) (Sample).png" -> "Axelay (USA).png"). GitHub's raw server serves such a file as the
    // text of its target, a few bytes, which is no picture. aliasTarget() reads that text: the target's file name when `content` is exactly one plain
    // "<name>.png" line (no folder, no "..", at most 200 bytes), else empty. aliasUrl() is the address of the target: `url` with its last component replaced.
    static std::string aliasTarget(const std::string &content);
    static std::string aliasUrl(const std::string &url, const std::string &target);

    static constexpr const char *kHost = "https://thumbnails.libretro.com";
    // libretro also keeps every thumbnail set as a repository, one per platform. Used only when
    // the thumbnail server cannot list or serve its files (it returned nothing on 2026-11-22).
    static constexpr const char *kGithubApi = "https://api.github.com/repos/libretro-thumbnails";
    static constexpr const char *kGithubRaw = "https://raw.githubusercontent.com/libretro-thumbnails";

private:
    void forget();
    void add(const std::string &name);
    bool load(const std::string &list);   // the names saved under this key
    std::string platform_;
    std::map<std::string, std::string> byKey_;   // normalised title -> server filename
    std::map<std::string, std::string> byExact_; // exactKey -> server filename
    std::multimap<std::string, std::string> allByKey_;   // normalised title -> every server filename with it
    // The loose forms of every title (see matchLoose in the .cpp), built the first time a title found nothing else.
    mutable std::map<std::string, std::vector<std::string>> loose_;
    mutable bool looseBuilt_ = false;
    std::string matchLoose(const std::string &title) const;
    std::string error_;
    bool github_ = false;   // the index was built from the GitHub mirror (see open())
};
