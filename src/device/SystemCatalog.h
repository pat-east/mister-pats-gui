#pragma once

#include <string>
#include <vector>

class CoreIndex;

// One playable system, as found on disk.
struct CatalogEntry {
    std::string key;         // the system's directory name, e.g. "PSX" — filesystem-safe, names the db file (see keyFor)
    std::string name;        // what the user sees, e.g. "PlayStation"
    std::string group;       // "Consoles", "Computers", …, taken from where the core lives
    std::string core;        // e.g. "_Console/PSX"; empty when no installed core was found for a known system
    std::string root;        // the volume it was found on, e.g. "/media/usb0"
    std::string dir;         // the absolute game directory, as it is on the disk (games/Genesis for the key "MegaDrive")
    std::vector<std::string> extensions;   // empty means "anything not obviously not a game"
    bool discBased = false;  // games are folders holding a disc image, not single files
};

// Works out which systems exist by looking at what is actually on the drives, rather than
// carrying a list of every machine MiSTer supports.
//
// A system is present when a game directory with its name exists and a core of that name is
// installed. That second condition is what makes the result trustworthy: a stray folder is
// not a system. A folder of a system we know is listed without a core (CatalogEntry::core empty), so
// that the user can name the core; one we do not know is left out. The group comes from the
// core's own directory, so it needs no table at all.
class SystemCatalog {
public:
    // One readdir per candidate parent directory, no recursion. Cheap enough to run on a
    // marginally powered drive, which is the whole reason the index exists.
    //
    // A system found in two folders is listed once, with the folder that holds more entries. The other
    // one is put into `rivals` when given (complete entries, with the same key): entries are only a
    // guess at where the games are, and the scan, which reads the folders anyway, can tell for sure.
    static std::vector<CatalogEntry> discover(const std::vector<std::string> &roots,
                                              const CoreIndex &cores,
                                              std::vector<CatalogEntry> *rivals = nullptr);

    // The system a game directory belongs to, by its key: the directory name itself for almost all
    // of them ("PSX" -> "PSX"), and the usual name where a folder is known under a second one
    // ("Genesis" -> "MegaDrive"). Everything that is looked up per system (the game list file, the
    // extensions, the system files, the metadata tables) goes by this key, never by the folder.
    static std::string keyFor(const std::string &directoryName);

    // Whether a game directory is named after a system this program knows (it has a display name or a list of extensions).
    static bool isKnownSystem(const std::string &directoryName);

    // The pretty name for a game directory, e.g. "TGFX16" -> "TurboGrafx-16". Falls back to
    // the directory name, which is already readable for most systems.
    static std::string displayName(const std::string &directoryName);

    // Known ROM extensions, lower case and without the dot. Empty when the system is not in
    // the table, in which case `looksLikeGame` falls back to rejecting known non-game files.
    static std::vector<std::string> extensionsFor(const std::string &directoryName);

    // Whether a file inside a system's directory should be treated as a game.
    static bool looksLikeGame(const std::string &filename,
                              const std::vector<std::string> &extensions);

    // Known boot images, BIOS files and utilities that have ROM-like extensions.
    // `filename` may be a basename or a full path; matching is scoped to the system.
    static bool isSystemFile(const std::string &systemKey, const std::string &filename);

    // Directories that live inside a system's folder but never hold a game.
    static bool isIgnoredDirectory(const std::string &name);

    // Where games live, relative to a volume. Both layouts are in the wild.
    static std::vector<std::string> gameParents(const std::string &root);

    // The one exception to "a game is a file in the system's folder": PC (486). Its games come in packs (the 0MHz DOS collection,
    // Windows 3.1 and 95 sets): the disk images sit in games/AO486/media/<game>/, and the game itself is an MGL in a folder of the
    // MiSTer menu ("_DOS Games/Blockout.mgl") that mounts them in the right slots. So the games of this system are those MGLs, and
    // nothing in its own folder (images that only an MGL can mount, drivers, boot ROMs) is listed.
    static bool takesMglGames(const std::string &systemKey);
    // The menu folders of a volume that can hold such MGLs: every "_..." folder at its top except the core folders
    // (_Arcade, _Computer, _Console, _Utility), which hold cores and shortcuts, not games.
    static std::vector<std::string> mglGameFolders(const std::vector<std::string> &roots);
    // The MGLs in those folders (and two folder levels below) that start the ao486 core with at least one file, as full paths.
    static std::vector<std::string> mglGames(const std::vector<std::string> &roots);
    // Whether an MGL file starts the ao486 core and mounts at least one file (read: at most 16 KiB).
    static bool isPcMglGame(const std::string &path);
};
