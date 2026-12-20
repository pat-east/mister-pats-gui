#include "CoreIndex.h"
#include "MisterIni.h"
#include "MraFile.h"
#include "api/FileIni.h"

// The device's MiSTer.ini for the API: the files the GUI's MiSTer settings use.

namespace api {

std::shared_ptr<IniSource> makeIniSource() {
    FileIniPaths paths;
    paths.ini = MisterIni::kDefaultPath;
    paths.example = "/media/fat/MiSTer_example.ini";
    paths.backupDir = MisterIni::kDefaultBackupDir;
    paths.guard = IniGuard::defaultPaths();
    return std::make_shared<FileIni>(paths, IniGuard::systemClock(), [] { return CoreIndex::coreNames(MraFile::mountedRoots()); });
}

}  // namespace api
