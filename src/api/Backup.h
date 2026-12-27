#pragma once

// The GUI's settings archive for the API: the same seven files as Settings -> System -> Back up GUI settings and tools/restore-mister-pat.sh, a tar.gz.
// Download builds it in memory (the files are small); the two ScreenScraper/TheGamesDB key files only go in when asked.

#include <string>
#include <vector>

namespace api {

// The archive of the files in `root`. includeKeys adds the two files with the online services' keys. False with `error` when nothing is there to save.
// A file that is also in `lists` (storage::backupLists(); empty: none) is taken from there.
bool backupArchive(const std::string &root, bool includeKeys, std::string &bytes, std::string &error, const std::string &lists = {});
// Runs the script of Settings -> System (it writes the archive to the one connected USB drive) and returns the archive's path.
bool backupToUsb(const std::string &script, std::string &path, std::string &error, const std::string &lists = {});
// The file names inside a tar.gz, empty when it is not one or holds a name outside the whitelist or a name twice.
std::vector<std::string> backupNames(const std::string &archiveFile);
bool backupNameKnown(const std::string &name);
bool backupNameHoldsKeys(const std::string &name);

}  // namespace api
