#pragma once

#include <string>
#include <vector>

// The cores installed on the SD card, by name.
//
// Two things fall out of this that the catalogue would otherwise have to be told: whether a
// system is playable at all (no core, no point listing it) and which group it belongs to,
// because MiSTer already sorts its cores into _Console, _Computer, _Handheld and so on.
class CoreIndex {
public:
    // Cores normally live on the SD card, but nothing stops someone putting them on a USB
    // volume, so every mounted root is looked at. Passing the roots in also lets the index be
    // exercised against a drive mounted somewhere else entirely.
    void scan(const std::vector<std::string> &roots);

    // Relative path as an MGL wants it, e.g. "_Console/PSX". Empty when nothing matches.
    // `names` are tried in order, each first exactly and then by prefix, which catches
    // "GAMEBOYCOLOR" against a core called "GBC".
    std::string find(const std::vector<std::string> &names) const;

    // One core a system can be played with: all dated builds of one name and one variant, as one entry.
    // "GBA_20261024_512d970_DB9.rbf" is the core "GBA", variant "DB9", beside the plain "GBA" of the same name.
    struct Build {
        std::string name;      // "GBA"
        std::string variant;   // "DB9"; empty for the plain core
        std::string label;     // what the user sees: "GBA", "GBA (DB9)"
        std::string date;      // of the newest build, "20261024"; empty when the file carries none
        std::string id;        // stable and readable, for saving a choice: "_Console/GBA (DB9)"
        std::string path;      // what an MGL names: "_Console/GBA" (Main takes the newest file), or the newest file itself ("_Console/GBA_20261024_512d970_DB9")
                               // where one name has several variants, because Main would pick between them by commit hash
        std::string group;     // "Consoles"
    };

    // Every core once per name and variant, sorted by label. Arcade cores are not part of the index.
    std::vector<Build> builds() const;

    // The build with this id (see Build::id); null when it is not installed.
    const Build *buildById(const std::vector<Build> &builds, const std::string &id) const;

    // The label a name and variant are shown with: "GBA", "GBA (DB9)".
    static std::string labelOf(const std::string &name, const std::string &variant);

    // The folder of the RetroAchievements cores (relative to a volume). Their cores are builds of their own, "NES (RetroAchievements)", that a
    // system can be given; they are never found by name for a system.
    static const char *retroAchievementsDirectory() { return "mister-pat/retroachievements/cores"; }

    // The distribution has MGL files in _Console that only point at a core ("Atari 2600.mgl": the Atari7800 core, set name Atari2600). A core path
    // like "_Console/Atari 2600" is no rbf, so Main finds nothing for it. When `<volume>/<core>.mgl` exists, this gives its <rbf> and <setname> as the
    // lines of an MGL (what has to stand in the generated MGL instead of <rbf><core>), else an empty string.
    static std::string shortcutLines(const std::string &core, const std::vector<std::string> &roots);

    // "_Console/PSX" -> "Consoles". Empty for a path that carries no group.
    static std::string groupOf(const std::string &relPath);

    // Uppercase letters and digits only, so "ATARI 2600", "Atari2600" and "atari-2600" match.
    static std::string normalise(const std::string &s);

    // The names of the cores (the rbf name without the date: "SNES", "PSX"), sorted, each once. Arcade cores are left out (see
    // [arcade] and [arcade_vertical], see AppMisterSettings). This is what a MiSTer.ini section for a core is called ("[SNES]").
    static std::vector<std::string> coreNames(const std::vector<std::string> &roots);

    size_t size() const { return cores_.size(); }
    bool empty() const { return cores_.empty(); }

private:
    struct Entry {
        std::string key;      // normalised core name
        std::string relPath;  // e.g. "_Console/SNES"
        std::string dir;      // "_Console"
        std::string name;     // "SNES"
        std::string variant;  // "DB9"
        std::string date;     // "20261024"
        std::string stem;     // the file without its extension: "SNES_20261024_512d970_DB9"
        std::string group;    // "Consoles"; "RetroAchievements" for the cores of that program
        bool manual = false;  // only for the user to choose: never what a system is matched with by name
        bool shortcut = false;  // an .mgl file that points at an rbf ("Atari 2600.mgl"), not a core file itself
    };

    // What an MGL names for this entry (see Build::path).
    std::string pathOf(const Entry &entry) const;

    std::vector<Entry> cores_;
};
