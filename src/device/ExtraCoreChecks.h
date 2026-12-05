#pragma once

// Whether one game of an Extra core can be played at all, checked the way the Arcade scan checks an arcade game (docs/ARCADE.md):
// the MRA is parsed, the core is resolved as MiSTer's own loader does it (MraFile::resolveCore), the ROM zip is searched in MiSTer's
// own order (every USB drive first, the SD card last) and every part's CRC is compared (MraFile::resolveRom), and, where the game
// needs a hard disk image (the Killer Instinct case), the raw image is looked for in the same search order. A game is ready only when
// everything it needs is there. Nothing is read beyond zip central directories; no content is ever fetched.

#include <string>
#include <vector>

#include "ExtraCoreCatalog.h"

namespace extracores {

struct GameCheck {
    bool mraPresent = false;
    bool coreFound = false;
    bool romFound = false;        // every zip the MRA asks for was located
    bool romCrcOk = false;        // every part found matched the MRA's CRC
    bool diskNeeded = false;      // the game needs a raw hard disk image
    bool diskFound = false;
    bool chdFound = false;        // a CHD of the same name is there, but a raw image is needed
    std::string coreFile;         // the resolved core, e.g. "Arcade-KillerInstinct_20261119.rbf"
    std::string romName;          // the zip name(s) the MRA asks for, e.g. "kinst.zip"
    std::string romFolder;        // where it goes, e.g. "games/mame"
    std::string diskName;         // "kinst.img"
    std::string diskFolder;       // "games/kinst"

    // Where the disk image has to go, with its name: "games/kinst/kinst.img"; empty when none is needed.
    std::string diskTarget() const;
    // Where the ROM set has to go, with its name: "games/mame/kinst.zip".
    std::string romTarget() const;
    bool ready() const;
    // Plain words for the Status column: the first thing that is missing and where it goes (for example "Needs games/kinst/kinst.img"),
    // or "Ready". Empty `mraPresent` is "Not installed".
    std::string status() const;
};

// `root` is the card the MRA is installed on (e.g. "/media/fat"); `gameSearchRoots` are the volumes in MiSTer's game search order
// (MraFile::misterGameSearchOrder(MraFile::mountedRoots())). Tests pass their own scratch folders.
GameCheck checkGame(const Game &game, const std::string &root, const std::vector<std::string> &gameSearchRoots);

}  // namespace extracores
