#pragma once

// The catalog of Extra cores: community cores that the official distribution does not carry, installed from their authors'
// releases (concept: _vnext/EXTRA-CORES.md). The catalog is data, curated by the project owner and shipped inside the
// release: every entry pins one tested upstream version, and every file it installs with its size and SHA-256. Nothing here
// ever follows "latest", and no entry can name a ROM, BIOS or other game data: the catalog only *describes* what the user
// has to bring (`games`).

#include <cstdint>
#include <string>
#include <vector>

namespace extracores {

// One file the GUI installs, below the card's root (`dest` is relative to /media/fat).
struct File {
    std::string url;      // https, pinned to a commit or tag, never a branch
    std::string sha256;   // 64 lowercase hex digits
    uint64_t size = 0;    // bytes, exact
    std::string dest;     // e.g. "_Extra/cores/Arcade-KillerInstinct_20261119.rbf"
};

// One playable game of an entry (Killer Instinct and Killer Instinct 2 are two games of one core). Describes the data the
// user has to supply; it is checked, never fetched.
struct Game {
    std::string id;           // "kinst"
    std::string title;        // "Killer Instinct"
    std::string mra;          // dest of the entry's .mra for this game (its ROM zips are checked by CRC through the Arcade scan)
    std::string romZip;       // "kinst.zip": shown to the user
    std::string romFolder;    // "games/mame": where the zip goes
    std::string diskImage;    // "kinst.img": a raw image, optional (empty: none)
    std::string diskFolder;   // "games/kinst"
    std::string diskHint;     // plain words: what the image is and how it is made
};

struct Entry {
    std::string id;           // "killer-instinct": a folder name below mister-pat/extras
    std::string title;
    std::string summary;      // one line
    std::string year, maker;  // shown in the list
    std::string license;
    std::string source;       // the author's repository (shown, not fetched)
    std::string version;      // the pinned upstream version, e.g. "20261119"
    std::string tested;       // "2026-12-01"
    std::string requirement;  // plain words, for example the SDRAM note; empty: none
    std::vector<File> files;
    std::vector<Game> games;
    std::vector<std::string> notes;   // plain words from the author's README
};

// True when `dest` is a plain path below the card's root: relative, no "..", no empty parts, only the characters of
// ordinary file names, and inside one of the folders an extra core may write to.
bool validDestination(const std::string &dest);

// Parses and validates a catalog. A single bad entry rejects the whole catalog: a half-trusted catalog is worse than none.
// Entries may share a file (Killer Instinct and Killer Instinct 2 share their core); a shared destination must name the very same
// file (URL, size, SHA-256) in every entry. Checks: ids and versions are safe names, every URL is https and shell-safe, every SHA-256 is 64 hex digits, sizes are
// positive and below 64 MB, destinations are valid and unique, every game's MRA is one of the entry's files.
bool parseCatalog(const std::string &json, std::vector<Entry> &out, std::string &error);

// The catalog that ships with this release (ExtraCoreData.h).
const std::vector<Entry> &builtInCatalog();

}  // namespace extracores
