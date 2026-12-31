#pragma once

#include <string>
#include <vector>

// The saved game list follows the Extra Cores. After an Extra Core was installed, updated or removed (or its game files were put in
// place), a game that can start is listed in the library and one that cannot is not, without a scan: only these games' own .mra files are
// looked at (the same core / ROM zip / CRC check the Arcade scan uses) and only the Arcade lists they belong to are amended in place
// (GameDatabase::amendArcade). A full "Build game list" stays what it was and would find the same games.
namespace extracores {

struct LibrarySync {
    bool changed = false;     // a file of the saved list was written: the library should reload it
    std::string error;        // set when writing failed
    size_t listed = 0, unlisted = 0;
};

// `mraPaths`: the absolute paths of the .mra files of the Extra Core games (installed or not). Does nothing when there is no saved game
// list yet (the first scan will find them) and when every game is listed exactly when it can start. Blocking, but small: a few files
// read, a few written; call it from a worker.
LibrarySync syncLibrary(const std::vector<std::string> &mraPaths, bool skipVerification = false);

}  // namespace extracores
