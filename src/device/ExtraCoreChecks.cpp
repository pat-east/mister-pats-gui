#include "ExtraCoreChecks.h"

#include <sys/stat.h>

#include "MraFile.h"

namespace extracores {
namespace {

bool regularFile(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

std::string withExtension(const std::string &name, const std::string &ext) {
    const size_t dot = name.rfind('.');
    return (dot == std::string::npos ? name : name.substr(0, dot)) + ext;
}

}  // namespace

std::string GameCheck::diskTarget() const { return diskNeeded ? diskFolder + "/" + diskName : std::string(); }
std::string GameCheck::romTarget() const { return romName.empty() ? std::string() : romFolder + "/" + romName; }

bool GameCheck::ready() const {
    return mraPresent && coreFound && romFound && romCrcOk && (!diskNeeded || diskFound);
}

std::string GameCheck::status() const {
    if (!mraPresent) return "Not installed";
    if (!coreFound) return "Needs to be installed again";
    if (!romFound) return "Needs " + romTarget();
    if (!romCrcOk) return "ROM set does not match: " + romTarget();
    if (diskNeeded && !diskFound)
        return chdFound ? "Needs " + diskTarget() + ", not the CHD" : "Needs " + diskTarget();
    return "Ready";
}

GameCheck checkGame(const Game &game, const std::string &root, const std::vector<std::string> &gameSearchRoots) {
    GameCheck check;
    check.romName = game.romZip;
    check.romFolder = game.romFolder;
    check.diskNeeded = !game.diskImage.empty();
    check.diskName = game.diskImage;
    check.diskFolder = game.diskFolder;

    ArcadeEntry entry;
    if (!MraFile::parse(root + "/" + game.mra, entry)) return check;
    check.mraPresent = true;
    entry.root = root;   // the volume the MRA lives on, whatever its folder depth

    MraFile::resolveCore(entry);
    check.coreFound = entry.coreFound;
    check.coreFile = entry.coreFile;

    MraFile::resolveRom(entry, gameSearchRoots);
    check.romFound = entry.romFound;
    check.romCrcOk = entry.romCrcOk;
    if (!entry.romName.empty()) check.romName = entry.romName;   // what the MRA itself asks for wins over the catalog's note

    if (check.diskNeeded) {
        for (const std::string &volume : gameSearchRoots) {
            const std::string folder = volume + "/" + game.diskFolder + "/";
            if (regularFile(folder + game.diskImage)) check.diskFound = true;
            if (regularFile(folder + withExtension(game.diskImage, ".chd"))) check.chdFound = true;
        }
    }
    return check;
}

}  // namespace extracores
