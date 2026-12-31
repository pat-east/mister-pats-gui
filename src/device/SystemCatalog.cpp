#include "SystemCatalog.h"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sys/stat.h>

#include "CoreIndex.h"

namespace {

// Only where the directory name is cryptic or differs from what people call the machine.
// Everything not listed keeps its directory name, which already reads fine ("Amiga", "SNES").
struct Alias {
    const char *dir;
    const char *name;
};

const Alias kNames[] = {
    {"PSX", "PlayStation"},          {"SMS", "Master System"},
    {"S32X", "Genesis 32X"},         {"TGFX16", "TurboGrafx-16"},
    {"TGFX16-CD", "TurboGrafx-16 CD"}, {"NEOGEO", "Neo Geo"},
    {"NeoGeo-CD", "Neo Geo CD"},     {"NGPC", "Neo Geo Pocket Color"},
    {"GBA2P", "Game Boy Advance (2 Player)"},
    {"GAMEBOY2P", "Game Boy (2 Player)"},
    {"GAMEBOY", "Game Boy"},         {"GBC", "Game Boy Color"},
    {"GBA", "Game Boy Advance"},     {"SGB", "Super Game Boy"},
    {"MegaDrive", "Mega Drive"},     {"MegaCD", "Mega CD"},
    {"MegaDuck", "Mega Duck"},       {"GameGear", "Game Gear"},
    {"GameGear2P", "Game Gear (2 Player)"},
    {"AtariLynx", "Atari Lynx"},     {"Atari2600", "Atari 2600"},
    {"ATARI5200", "Atari 5200"},     {"ATARI7800", "Atari 7800"},
    {"ATARI800", "Atari 800"},       {"AtariST", "Atari ST"},
    {"ODYSSEY2", "Magnavox Odyssey 2"}, {"VECTREX", "Vectrex"},
    {"VirtualBoy", "Virtual Boy"},   {"WonderSwan", "WonderSwan"},
    {"WonderSwanColor", "WonderSwan Color"},
    {"PokemonMini", "Pokemon Mini"}, {"NeoGeoPocket", "Neo Geo Pocket"},
    {"NeoGeoPocket-Color", "Neo Geo Pocket Color"},
    {"ChannelF", "Channel F"},       {"Coleco", "ColecoVision"},
    {"Astrocade", "Bally Astrocade"},{"CreatiVision", "VTech CreatiVision"},
    {"Intellivision", "Intellivision"}, {"CD-i", "CD-i"},
    {"N64", "Nintendo 64"},          {"NES", "NES"},
    {"snes", "SNES"},                {"SNES", "SNES"},
    {"C64", "Commodore 64"},         {"C128", "Commodore 128"},
    {"C16", "Commodore 16"},         {"VIC20", "Commodore VIC-20"},
    {"PET2001", "Commodore PET"},    {"Spectrum", "ZX Spectrum"},
    {"ZXNext", "ZX Spectrum Next"},  {"ZX81", "ZX81"},
    {"MACPLUS", "Macintosh Plus"},   {"MACLC", "Macintosh LC"},
    {"AO486", "PC (486)"},           {"PCXT", "PC (XT)"},
    {"X68000", "Sharp X68000"},      {"SharpMZ", "Sharp MZ"},
    {"TI-99_4A", "TI-99/4A"},        {"TRS-80", "TRS-80"},
    {"Amstrad PCW", "Amstrad PCW"},  {"Apple-II", "Apple II"},
    {"Apple-IIgs", "Apple IIgs"},    {"APPLE-I", "Apple I"},
    {"BBCMicro", "BBC Micro"},       {"AcornAtom", "Acorn Atom"},
    {"AcornElectron", "Acorn Electron"},
    {"SuperVision", "Super Vision"}, {"SuperAcan", "Super A'Can"},
    {"GameCom", "Game.com"},         {"GameNWatch", "Game & Watch"},
    {"Game and Watch", "Game & Watch"},
    {"PocketChallengeV2", "Pocket Challenge V2"},
    {"PocketStation", "PocketStation"},
    {"Casio_PV-1000", "Casio PV-1000"}, {"Casio_PV-2000", "Casio PV-2000"},
    {"Sord M5", "Sord M5"},          {"VC4000", "VC 4000"},
    {"Studio-II", "Studio II"},      {"Jaguar", "Atari Jaguar"},
    {"Saturn", "Saturn"},            {"3DO", "3DO"},
    {"mame", "MAME"},                {"hbmame", "HBMAME"},
};

// A games folder that belongs to a system with a different name. MiSTer's older Genesis core
// read games/Genesis, the MegaDrive core that replaced it reads games/MegaDrive, and plenty of
// libraries still have the first. Such a folder is that system in every respect: its key is the
// system's, and only CatalogEntry::dir says where the games really are.
struct FolderAlias {
    const char *dir;
    const char *key;
};

const FolderAlias kFolderAliases[] = {
    {"Genesis", "MegaDrive"},
};

// A system whose core is named differently from its games folder. MiSTer keeps the Amiga games
// in games/Amiga, and the core that plays them is called Minimig. The core is looked for under
// its own name after the folder's names have found nothing.
struct CoreAlias {
    const char *key;
    const char *core;
};

const CoreAlias kCoreAliases[] = {
    {"Amiga", "Minimig"},
};

// Extensions per system, lower case, no dot. A system not listed here falls back to the
// deny-list in looksLikeGame, which is permissive on purpose: a missing entry should mean
// "show the games anyway", not "show nothing".
struct Extensions {
    const char *dir;
    const char *list;   // comma separated
};

const Extensions kExtensions[] = {
    {"NES", "nes,fds,nsf"},              {"snes", "sfc,smc,bs"},
    {"SNES", "sfc,smc,bs"},              {"N64", "n64,z64,v64,ndd"},
    {"GAMEBOY", "gb"},                   {"GBC", "gbc,gb"},
    {"GBA", "gba"},                      {"SGB", "gb"},
    {"VirtualBoy", "vb"},                {"PokemonMini", "min"},
    {"MegaDrive", "md,gen,bin,smd"},     {"S32X", "32x,bin"},
    {"SMS", "sms,sg,bin"},               {"GameGear", "gg"},
    {"MegaCD", "cue,chd,iso"},           {"Saturn", "cue,chd"},
    {"PSX", "cue,chd,exe,iso"},          {"3DO", "cue,iso,chd"},
    {"CD-i", "cue,chd,iso"},             {"TGFX16", "pce,sgx,bin"},
    {"TGFX16-CD", "cue,chd,iso"},        {"NEOGEO", "neo,zip"},
    {"NeoGeo-CD", "cue,chd,iso"},        {"NeoGeoPocket", "ngp,npc"},
    {"NeoGeoPocket-Color", "ngc,npc"},   {"NGPC", "ngc,npc"},
    {"WonderSwan", "ws"},                {"WonderSwanColor", "wsc"},
    {"AtariLynx", "lnx"},                {"Atari2600", "a26,bin"},
    {"ATARI5200", "a52,car,bin"},        {"ATARI7800", "a78,bin"},
    {"ATARI800", "atr,xex,car,rom,bin"}, {"Jaguar", "j64,jag,rom,bin"},
    {"VECTREX", "vec,bin"},              {"Coleco", "col,bin,sg,rom"},
    {"Intellivision", "int,bin,rom"},    {"ODYSSEY2", "bin,rom"},
    {"ChannelF", "bin,rom"},             {"Astrocade", "bin,rom"},
    {"MegaDuck", "bin"},                 {"Gamate", "bin"},
    {"GameCom", "bin"},                  {"SuperVision", "sv,bin"},
    {"MSX", "rom,dsk,cas,mx1,mx2"},      {"MSX1", "rom,dsk,cas,mx1"},
    {"C64", "crt,d64,g64,t64,d81,tap"},   {"VIC20", "prg,crt,d64,tap"},
    {"C16", "prg,d64,tap"},              {"Amiga", "adf,hdf"},
    {"Spectrum", "tap,tzx,z80,trd,sna"}, {"ZX81", "p,o,80"},
    {"Amstrad", "dsk,cdt,sna"},          {"AtariST", "st,msa,dim"},
    {"X68000", "d88,dim,hdf"},           {"TRS-80", "dsk,cas"},
    {"BBCMicro", "ssd,dsd,uef"},         {"Apple-II", "dsk,do,po,nib"},
    {"mame", "zip"},                     {"hbmame", "zip"},
};

// Never a game, whatever the system.
const char *kIgnoredDirs[] = {
    "media", "artwork", "boxart", "images", "covers", "screenshots", "video", "videos",
    "manuals", "saves", "savestates", "cheats", "config", "System Volume Information",
    "$RECYCLE.BIN", "FOUND.000", "palettes", "docs",
};

// Files that turn up beside games and are plainly not games.
const char *kDeniedExtensions[] = {
    "png", "jpg", "jpeg", "gif", "bmp", "txt", "dat", "xml", "ini", "cfg", "sav", "srm",
    "state", "db", "nfo", "url", "html", "htm", "sqlite", "torrent", "mp3", "mp4", "wav",
    "log", "bak", "lic", "sbi", "md5", "sha1", "json", "csv", "pdf", "exe.bak",
};

struct SystemFile {
    const char *system;
    const char *name;
};

// Found among real scrape misses: these are boot media, blank disks or MiSTer utilities,
// even when their extension is also used by games. Scope every name to its system so a
// legitimate game with a generic name such as "Boot" elsewhere stays visible.
const SystemFile kSystemFiles[] = {
    {"Atari2600", "Diagnostic Cartridge (NA)"},
    {"ATARI800", "boot0"}, {"ATARI800", "boot1"}, {"ATARI800", "boot2"},
    {"ATARI800", "boot3"}, {"ATARI800", "sid_data"},
    {"C64", "CP-ClockF83_1.3"}, {"C64", "Empty"},
    {"MSX1", "boot"},
    {"AO486", "boot0"}, {"AO486", "boot1"}, {"AO486", "boot1_opensource"},
    {"AO486", "imgset"}, {"AO486", "MISTERFB"}, {"AO486", "misterfs"},
    {"AO486", "modem9x"}, {"AO486", "mpuctl"}, {"AO486", "sbctl"},
    {"AO486", "sysctl"}, {"AO486", "MFSLFN"},   // the long file name driver (drv/MFSLFN.INF and .VXD) that MiSTer added in December 2026
    {"X68000", "BLANK_disk_X68000"}, {"ZXNext", "boot"},
    {"Jaguar", "boot"}, {"Jaguar", "boot1"}, {"Jaguar", "boot2"},
    {"Intellivision", "boot0"}, {"Intellivision", "boot1"},
    {"Intellivision", "boot2"}, {"Intellivision", "boot3"},
    {"NES", "Nintendo NTF2 System Cartridge (U) (v1.1) [!]"},
    {"SCV", "boot"}, {"CreatiVision", "boot"},
    // Core support files that the games folders contain: a VideoBrain core ships only its boot ROM,
    // and a Marty core its ROM and database files, so these systems showed up with "1 game" / "3 games".
    {"VideoBrain", "boot"},
    {"Marty", "marty_db"}, {"Marty", "mrom"},
    // Support files found in the games folders of a real card that the generic patterns of
    // isSupportFilePattern() below do not cover (BIOS dumps, system ROMs, database and driver files).
    {"3DO", "kanji"}, {"ARCHIE", "riscos"}, {"Apple-IIgs", "Apple-IIgs"}, {"Amiga", "WheelDriverAkiko"},
    {"Amstrad", "cpc464nd"}, {"Jaguar", "eeprom"}, {"Jaguar", "memorytrack"}, {"PSX", "sbi"},
    {"MACPLUS", "Disk605"}, {"MACLC", "Disk605"}, {"MACLC", "341-0740_AppleLCTwistedPair"}, {"MACLC", "BlueSCSI Toolkit for MiSTer"}, {"NEOGEO", "uni-bios"}, {"NeoGeo-CD", "neocd"}, {"NeoGeo-CD", "top-sp1"},
    {"NeoGeo-CD", "uni-bioscd"}, {"N64", "N64-database"}, {"SNES", "bsx_bios"}, {"QL", "minerva+qlsd_ql"},
    {"SGB", "Super Game Boy"}, {"SGB", "Super Game Boy 2"}, {"TGFX16-CD", "cd_bios"}, {"TSConf", "SDCard"},
    {"TSConf", "alt_roms"}, {"Spectrum", "dsdd720k.dsk"}, {"TI-99_4A", "NVRAM"}, {"Sun-2", "Sun-2_mkidprom"},
    // Test and diagnostic ROMs (owner request 2026-12-12): hardware testers, controller tests and service cartridges are tools, not
    // games, and a list of games has no use for them. The ones found on the owner's card; "240p Test Suite" is matched on every
    // system by isSupportFilePattern().
    {"Atari2600", "Test Pattern (NA)"}, {"AtariLynx", "Lynx Diagnostic Cart V0.02 (1989)"},
    {"Jaguar", "Joypad-TeamTap Tester by Matthias Domin (2000) (PD)"},
    {"Jaguar", "Joypad-TeamTap Tester by Matthias Domin (2000) (PD) [a1]"},
    {"Jaguar", "Joypad-TeamTap Tester by Matthias Domin (2000) (PD) [a2]"},
    {"MegaDrive", "Joystick Test Program"}, {"MegaDrive", "SMB4MD"},
    {"NES", "Controller Test Program (J) [!]"}, {"NES", "HVC Kensa Cassette Controller Test (J) [!]"},
    {"NES", "Nintendo NTF2 Test Cartridge (U) (v1.0)"}, {"NES", "Nintendo NTF2 Test Cartridge (U) (v1.1)"},
    {"NES", "Nintendo World Class Service - Control Deck Test Cartridge (U) [!]"},
    {"NES", "Nintendo World Class Service - Joystick Test Cartridge (U)"},
    {"NES", "Nintendo World Class Service - Port Test Cartridge (U)"},
    {"NES", "Nintendo World Class Service - Power Pad Test Cartridge (U) [!]"}, {"NES", "U-Force Test (U)"},
};

std::string lower(const std::string &s) {
    std::string out = s;
    for (char &c : out)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}

std::string extensionOf(const std::string &filename) {
    const size_t dot = filename.find_last_of('.');
    if (dot == std::string::npos || dot + 1 >= filename.size()) return std::string();
    return lower(filename.substr(dot + 1));
}

// Support files of the cores that are never games, whatever the system (the owner's rule, built from the
// systems of a real card): boot ROMs ("boot", "boot0", "boot1_opensource", "boot.rom_rc196", "BOOT.ROM"),
// blank media ("Empty.d64", "empty_hdd.zip", "empty.rom", "blank.zip", "BLANK_disk_X68000", "BlankTape-4K"),
// core bitstreams in a games folder (any ".rbf", "NeXT_*"), helper scripts (".sh"), the save memory a core writes there
// (".nvr": a Mac's PRAM and the like, ".eep": an EEPROM) and the 240p Test Suite. A game that merely
// starts with these letters ("Bootleg", "Emptiness") is not matched: the name must end or continue with
// a separator after the prefix.
bool isSupportFilePattern(const std::string &base) {
    const std::string name = lower(base);
    auto prefixThenSeparator = [&](const char *prefix, bool digits) {
        const size_t n = std::strlen(prefix);
        if (name.compare(0, n, prefix) != 0) return false;
        size_t i = n;
        if (digits) while (i < name.size() && name[i] >= '0' && name[i] <= '9') ++i;
        return i == name.size() || name[i] == '.' || name[i] == '_' || name[i] == '-';
    };
    if (prefixThenSeparator("boot", true) || prefixThenSeparator("empty", false) ||
        prefixThenSeparator("blank", false) || name.compare(0, 10, "blanktape-") == 0) return true;
    // The "240p Test Suite" exists for many systems under slightly different names ("240p Test Suite", "240pTestSuite-NES").
    if (name.compare(0, 15, "240p test suite") == 0 || name.compare(0, 13, "240ptestsuite") == 0) return true;
    const std::string ext = extensionOf(name);
    if (ext == "rbf" || ext == "sh" || ext == "nvr" || ext == "eep") return true;
    return name.compare(0, 5, "next_") == 0;
}

std::vector<std::string> splitCommas(const std::string &s) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= s.size()) {
        const size_t comma = s.find(',', start);
        const std::string piece = s.substr(start, comma - start);
        if (!piece.empty()) out.push_back(piece);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return out;
}

bool isDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

// A cheap way to tell a real library from a stray leftover: how many entries sit directly
// inside it. No recursion, no per-file stat — just enough to compare two candidates.
int countEntries(const std::string &path) {
    DIR *d = opendir(path.c_str());
    if (!d) return 0;

    int count = 0;
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") continue;
        ++count;
    }
    closedir(d);
    return count;
}

} // namespace

bool SystemCatalog::isKnownSystem(const std::string &directoryName) {
    const std::string key = CoreIndex::normalise(keyFor(directoryName));
    if (key == "MAME" || key == "HBMAME") return false;   // the ROM sets of the arcade; arcade games bring their own cores
    for (const Alias &alias : kNames)
        if (CoreIndex::normalise(alias.dir) == key) return true;
    for (const Extensions &e : kExtensions)
        if (CoreIndex::normalise(e.dir) == key) return true;
    return false;
}

std::string SystemCatalog::displayName(const std::string &directoryName) {
    for (const Alias &alias : kNames)
        if (directoryName == alias.dir) return alias.name;
    return directoryName;
}

std::string SystemCatalog::keyFor(const std::string &directoryName) {
    const std::string name = CoreIndex::normalise(directoryName);
    for (const FolderAlias &alias : kFolderAliases)
        if (name == CoreIndex::normalise(alias.dir)) return alias.key;
    // A folder that differs from a system only in how it is written (games/Neogeo) is that system, spelled as the catalog does. One
    // the catalog has in this very spelling stays ("snes" beside "SNES").
    for (const Alias &alias : kNames)
        if (directoryName == alias.dir) return directoryName;
    for (const Extensions &e : kExtensions)
        if (directoryName == e.dir) return directoryName;
    for (const Alias &alias : kNames)
        if (name == CoreIndex::normalise(alias.dir)) return alias.dir;
    for (const Extensions &e : kExtensions)
        if (name == CoreIndex::normalise(e.dir)) return e.dir;
    return directoryName;
}

std::vector<std::string> SystemCatalog::extensionsFor(const std::string &directoryName) {
    for (const Extensions &e : kExtensions)
        if (directoryName == e.dir) return splitCommas(e.list);

    // Try again case-insensitively, since drives disagree about "snes" versus "SNES".
    const std::string key = CoreIndex::normalise(directoryName);
    for (const Extensions &e : kExtensions)
        if (CoreIndex::normalise(e.dir) == key) return splitCommas(e.list);

    return std::vector<std::string>();
}

bool SystemCatalog::isIgnoredDirectory(const std::string &name) {
    if (name.empty() || name[0] == '.') return true;
    for (const char *ignored : kIgnoredDirs)
        if (strcasecmp(name.c_str(), ignored) == 0) return true;
    return false;
}

bool SystemCatalog::looksLikeGame(const std::string &filename,
                                  const std::vector<std::string> &extensions) {
    const std::string ext = extensionOf(filename);
    if (ext.empty()) return false;

    // A zip is a game on every system: the launcher reads the ROM out of it.
    if (ext == "zip") return true;

    if (!extensions.empty()) {
        for (const std::string &candidate : extensions)
            if (ext == candidate) return true;
        return false;
    }

    // Unknown system: keep everything that is not obviously something else. Being wrong in
    // this direction shows a stray file in the list; being wrong the other way hides games.
    for (const char *denied : kDeniedExtensions)
        if (ext == denied) return false;
    return true;
}

bool SystemCatalog::isSystemFile(const std::string &systemKey, const std::string &filename) {
    const size_t slash = filename.find_last_of('/');
    const std::string base = filename.substr(slash == std::string::npos ? 0 : slash + 1);
    const size_t dot = base.find_last_of('.');
    const std::string stem = dot == std::string::npos ? base : base.substr(0, dot);

    // MiSTer's own launch/test ROMs appear under many otherwise unrelated systems, while
    // BIOS dumps are explicitly tagged in ROM sets. Neither is a game in any system.
    if (strcasecmp(stem.c_str(), "mister-boot") == 0 ||
        strcasecmp(stem.c_str(), "mister-demo") == 0 ||
        strncasecmp(base.c_str(), "[BIOS] ", 7) == 0) return true;

    if (isSupportFilePattern(base)) return true;

    const char *key = systemKey.c_str();
    for (const Alias &alias : kNames) {
        if (strcasecmp(key, alias.name) == 0) {
            key = alias.dir;
            break;
        }
    }

    for (const SystemFile &file : kSystemFiles) {
        if (strcasecmp(key, file.system) != 0) continue;
        if (strcasecmp(base.c_str(), file.name) == 0 ||
            strcasecmp(stem.c_str(), file.name) == 0) return true;
    }
    return false;
}

std::vector<std::string> SystemCatalog::gameParents(const std::string &root) {
    // "<volume>/games/<System>" is the usual layout; "<volume>/<System>" also occurs, and
    // both can be in use on the same drive.
    return {root + "/games", root};
}

std::vector<CatalogEntry> SystemCatalog::discover(const std::vector<std::string> &roots,
                                                  const CoreIndex &cores,
                                                  std::vector<CatalogEntry> *rivals) {
    std::vector<CatalogEntry> found;

    for (const std::string &root : roots) {
        for (const std::string &parent : gameParents(root)) {
            DIR *d = opendir(parent.c_str());
            if (!d) continue;

            while (dirent *entry = readdir(d)) {
                const std::string name = entry->d_name;
                if (name.empty() || name[0] == '.' || name[0] == '_' || name[0] == '$')
                    continue;
                if (isIgnoredDirectory(name) || name == "games") continue;

                const std::string dir = parent + "/" + name;
                if (!isDirectory(dir)) continue;

                // The core decides. Without one the folder may be anything at all, and a
                // system nobody can start is not worth a tile. A folder known under a second
                // name (games/Genesis) is started by a core of its own name when there is one,
                // and by its system's core otherwise.
                const std::string key = keyFor(name);
                std::vector<std::string> coreNames = {name, key, displayName(key)};
                for (const CoreAlias &alias : kCoreAliases)
                    if (CoreIndex::normalise(alias.key) == CoreIndex::normalise(key)) coreNames.push_back(alias.core);
                const std::string core = cores.find(coreNames);
                // No core found: a folder of a system we know is still a system, one the user can give a core (CoreAssociations). Any
                // other folder may be anything at all and is left out.
                if (core.empty() && !isKnownSystem(name)) continue;

                CatalogEntry system;
                system.key = key;
                system.name = displayName(key);
                system.group = CoreIndex::groupOf(core);
                system.core = core;
                system.root = root;
                system.dir = dir;
                system.extensions = extensionsFor(key);
                for (const std::string &ext : system.extensions)
                    if (ext == "cue" || ext == "chd" || ext == "iso") system.discBased = true;

                // The same system can turn up twice: under both `gameParents()` of one root,
                // under two folder names (games/Genesis beside games/MegaDrive), or — since
                // only one external drive is meant to be attached at a time — as a stray
                // leftover folder on the SD card beside the real library on a USB drive.
                // Keeping whichever was found first would silently drop the real library
                // behind an empty-looking stub the moment the SD card happens to be scanned
                // before the drive; keeping whichever holds more instead makes that choice
                // about content, not about scan order. The other one is handed on as a rival:
                // a folder holding nothing but a mounted share has a single entry, and loses
                // here to a folder of three support files.
                const auto existing = std::find_if(
                    found.begin(), found.end(), [&](const CatalogEntry &e) {
                        return CoreIndex::normalise(e.key) == CoreIndex::normalise(key);
                    });
                if (existing != found.end()) {
                    if (countEntries(dir) <= countEntries(existing->dir)) {
                        if (rivals) rivals->push_back(system);
                        continue;
                    }
                    if (rivals) rivals->push_back(*existing);
                    found.erase(existing);
                }

                found.push_back(system);
            }
            closedir(d);
        }
    }

    // Two directories can mean the same machine — "NGPC" and "NeoGeoPocket-Color" are both
    // the Neo Geo Pocket Color. Usually only one of them holds games and the empty one never
    // reaches the database, but when both do, two tiles with the same caption are no use.
    // The later one keeps its directory name so the two can be told apart.
    std::vector<std::string> used;
    for (CatalogEntry &system : found) {
        if (std::find(used.begin(), used.end(), system.name) != used.end())
            system.name = system.key;
        used.push_back(system.name);
    }

    std::sort(found.begin(), found.end(), [](const CatalogEntry &a, const CatalogEntry &b) {
        if (a.group != b.group) return a.group < b.group;
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    return found;
}

// ---- PC (486): the MGLs of the game packs --------------------------------------------------------------------------------------------------

bool SystemCatalog::takesMglGames(const std::string &systemKey) {
    return CoreIndex::normalise(systemKey) == "AO486";
}

std::vector<std::string> SystemCatalog::mglGameFolders(const std::vector<std::string> &roots) {
    static const char *const kCoreFolders[] = {"_Arcade", "_Computer", "_Console", "_Utility"};
    std::vector<std::string> folders;
    for (const std::string &root : roots) {
        if (root.empty()) continue;
        DIR *d = opendir(root.c_str());
        if (!d) continue;
        std::vector<std::string> found;
        while (dirent *entry = readdir(d)) {
            const std::string name = entry->d_name;
            if (name.size() < 2 || name[0] != '_') continue;
            bool core = false;
            for (const char *folder : kCoreFolders)
                if (strcasecmp(name.c_str(), folder) == 0) core = true;
            if (core) continue;
            const std::string dir = root + "/" + name;
            if (isDirectory(dir)) found.push_back(dir);
        }
        closedir(d);
        std::sort(found.begin(), found.end());
        for (const std::string &dir : found)
            if (std::find(folders.begin(), folders.end(), dir) == folders.end()) folders.push_back(dir);
    }
    return folders;
}

bool SystemCatalog::isPcMglGame(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::string text(16384, '\0');
    in.read(&text[0], std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    const std::string low = lower(text);
    const size_t open = low.find("<rbf>");
    const size_t close = open == std::string::npos ? std::string::npos : low.find("</rbf>", open);
    if (close == std::string::npos || low.find("<file", close) == std::string::npos) return false;
    std::string rbf = low.substr(open + 5, close - open - 5);
    const size_t slash = rbf.find_last_of('/');
    if (slash != std::string::npos) rbf = rbf.substr(slash + 1);
    return CoreIndex::normalise(rbf).compare(0, 5, "AO486") == 0;
}

std::vector<std::string> SystemCatalog::mglGames(const std::vector<std::string> &roots) {
    std::vector<std::string> games;
    std::vector<std::pair<std::string, int>> pending;
    for (const std::string &folder : mglGameFolders(roots)) pending.push_back({folder, 0});
    while (!pending.empty()) {
        const std::pair<std::string, int> current = pending.back();
        pending.pop_back();
        DIR *d = opendir(current.first.c_str());
        if (!d) continue;
        while (dirent *entry = readdir(d)) {
            const std::string name = entry->d_name;
            if (name.empty() || name[0] == '.') continue;
            const std::string full = current.first + "/" + name;
            if (extensionOf(name) == "mgl") {
                if (isPcMglGame(full)) games.push_back(full);
            } else if (current.second < 2 && !isIgnoredDirectory(name) && isDirectory(full)) {
                pending.push_back({full, current.second + 1});
            }
        }
        closedir(d);
    }
    return games;
}
