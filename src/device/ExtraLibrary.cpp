#include "ExtraLibrary.h"

#include <set>
#include <sys/stat.h>

#include "DebugLog.h"
#include "GameDatabase.h"
#include "MraFile.h"

namespace extracores {

LibrarySync syncLibrary(const std::vector<std::string> &mraPaths, bool skipVerification) {
    LibrarySync result;
    const std::unique_ptr<GameDatabase> list = GameDatabase::open();
    GameDatabase &db = *list;
    if (!db.exists() || !db.load()) return result;   // no saved game list: the first scan finds these games

    const std::vector<std::string> searchOrder = MraFile::misterGameSearchOrder(MraFile::mountedRoots());
    const std::vector<std::string> listedNow = db.pathsFor("Arcade");
    const std::set<std::string> listed(listedNow.begin(), listedNow.end());

    ArcadeChange change;
    for (const std::string &path : mraPaths) {
        bool wanted = false;
        ArcadeEntry entry;
        struct stat st {};
        if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) && MraFile::parse(path, entry)) {
            MraFile::resolveCore(entry);
            MraFile::resolveRom(entry, searchOrder);
            wanted = skipVerification || entry.mightWork();   // what the scan lists: the library lists what works, the Extra Cores page explains the rest
        }
        const bool isListed = listed.count(path) != 0;
        if (wanted && !isListed) change.add.push_back({path, entry.manufacturer, entry.category});
        else if (!wanted && isListed) change.remove.push_back(path);
    }
    result.listed = change.add.size();
    result.unlisted = change.remove.size();
    if (change.add.empty() && change.remove.empty()) return result;

    if (!db.amendArcade(change, &result.changed)) {
        result.error = db.lastError();
        DebugLog::warn("extra cores: the game list could not be updated: " + result.error);
        return result;
    }
    DebugLog::info("extra cores: game list updated, " + std::to_string(result.listed) + " listed, " + std::to_string(result.unlisted) + " taken out");
    return result;
}

}  // namespace extracores
