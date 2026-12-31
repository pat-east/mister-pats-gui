#pragma once

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "GameMeta.h"
#include "Paths.h"

class JsonValue;

// What the user's RomM server knows about the games of one system, kept on the card as one small file per system
// (`game-info-romm/<system>.tsv`), written by Settings -> Game data -> Game info (GameInfoJob) and read by the library's detail view, its
// filters, and the box art run (MediaScraper, the cover). As the user's own server it comes before every other source.
//
// A game is found by its file name, which is how RomM itself knows it: the name on the card first ("Super Mario World (USA).sfc"),
// else the same name without its extension (RomM may hold the .zip of a game the MiSTer has unpacked). Both are compared without
// case. A PC (486) game is found by the folder its MGL mounts (RommGameList). No title guessing: a game RomM does not have under its file name is not one of its games.
class RommIndex {
public:
    static constexpr const char *kDirectory = MISTER_PAT_ROOT "/game-info-romm";
    static std::string cacheFile(const std::string &directory, const std::string &systemKey);

    struct Entry {
        std::string fileName;   // fs_name: the file (or the folder of a multi-file game) on the server
        long long id = 0;       // the ROM's id on the server
        std::string cover;      // path_cover_large (on the server) or, without it, url_cover (the provider's copy); empty: none
        std::string overview;   // the summary, made plain and clipped
        GameMeta meta;          // developer, publisher, genre, year, players, rating (stars 0..5, one decimal)
    };

    // One item of GET /api/roms. False when it has no file name.
    static bool fromJson(const JsonValue &rom, Entry &out);

    // The file of entries; false when nothing could be written.
    static bool write(const std::string &file, const std::vector<Entry> &entries);

    bool load(const std::string &file);
    size_t size() const { return entries_.size(); }
    // The entry for a game, by its path on the card: the last part of the path (for "<archive>.zip/<inner>" also the archive's name),
    // with and without its extension. Null when RomM does not have it.
    const Entry *find(const std::string &gamePath) const;

    // The keys a file name is found by: the name in lower case, and the same without its extension.
    static std::string nameKey(const std::string &fileName);
    static std::string stemKey(const std::string &fileName);

    // The game folders an MGL mounts its files from: "dune 2" for path="media/dune 2/dune 2.vhd". No repeats, the first one first.
    static std::vector<std::string> mountedFolders(const std::string &mglText);

private:
    std::vector<Entry> entries_;
    std::unordered_map<std::string, size_t> byName_, byStem_;
};

// The games of the game list, to be matched with the ROMs of the server (RommImport). By file name as in RommIndex, and a game that is
// an MGL (PC (486)) also by the folder it mounts: RomM looks at games/AO486/media and knows "Dune II.mgl" only as the folder "dune 2".
// The MGLs are read here, once. A match by folder is stored under the MGL's own name, so RommIndex::find() needs no MGL.
class RommGameList {
public:
    void add(size_t system, const std::string &path);

    struct Match {
        size_t system = 0;
        std::vector<RommIndex::Entry> entries;   // what to store for the system: one per MGL that mounts the folder, and the ROM itself
    };
    // One Match per system that has the ROM; empty when none has.
    std::vector<Match> match(const RommIndex::Entry &rom) const;

private:
    std::unordered_map<std::string, std::vector<size_t>> byName_, byStem_;
    std::unordered_map<std::string, std::vector<std::pair<size_t, std::string>>> byFolder_;   // folder -> system, the MGL's file name
};
