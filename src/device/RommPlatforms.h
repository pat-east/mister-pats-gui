#pragma once

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <utility>
#include <vector>

// Which systems of the game list a platform of the RomM server is. ROMs are matched by file name, and many games have the same name on
// several systems ("Klax" on the Master System and the Amiga), so the names alone would put a platform the user has no system for into
// another one. Used by RommImport.
namespace rommplatforms {

inline std::string plain(const std::string &text) {
    std::string out;
    for (unsigned char c : text) if (std::isalnum(c)) out += char(std::tolower(c));
    return out;
}

// The system keys RomM's short names (slugs, without punctuation) stand for, where the two are not the same word.
inline const std::multimap<std::string, std::string> &aliases() {
    static const std::multimap<std::string, std::string> list = {
        {"famicom", "NES"}, {"fds", "NES"}, {"familycomputer", "NES"}, {"familycomputerdisksystem", "NES"}, {"nintendoentertainmentsystem", "NES"},
        {"sfam", "SNES"}, {"sfc", "SNES"}, {"superfamicom", "SNES"}, {"satellaview", "SNES"}, {"supernintendoentertainmentsystem", "SNES"},
        {"genesis", "MegaDrive"}, {"genesisslashmegadrive", "MegaDrive"}, {"segamegadrivegenesis", "MegaDrive"}, {"megadrive", "Genesis"}, {"genesisslashmegadrive", "Genesis"},
        {"mastersystem", "SMS"}, {"segamastersystem", "SMS"}, {"sega32", "S32X"}, {"sega32x", "S32X"}, {"segacd", "MegaCD"}, {"segagamegear", "GameGear"},
        {"gb", "GAMEBOY"}, {"gameboycolor", "GBC"}, {"gameboyadvance", "GBA"}, {"nintendo64", "N64"}, {"ps", "PSX"}, {"ps1", "PSX"}, {"playstation", "PSX"},
        {"tg16", "TGFX16"}, {"turbografx161", "TGFX16"}, {"turbografx16slashpcengine", "TGFX16"}, {"turbografxcd", "TGFX16-CD"}, {"supergrafx", "TGFX16"},
        {"neogeoaes", "NEOGEO"}, {"neogeomvs", "NEOGEO"}, {"neogeocd", "NeoGeo-CD"}, {"neogeopocket", "NGP"}, {"neogeopocketcolor", "NGPC"},
        {"amiga", "MinimigUSERIO2"}, {"amiga", "Minimig"}, {"dos", "AO486"}, {"lynx", "AtariLynx"}, {"colecovision", "Coleco"},
        {"gandw", "GameNWatch"}, {"gandw", "Game And Watch"}, {"gamewatch", "GameNWatch"}, {"gamewatch", "Game And Watch"}, {"philipscdi", "CD-i"}, {"cdi", "CD-i"},
        {"rcastudioii", "Studio-II"}, {"3dointeractivemultiplayer", "3DO"}, {"virtualboy", "VirtualBoy"}, {"odyssey2", "Odyssey2"}, {"odyssey2slashvideopacg7000", "Odyssey2"},
        {"zxs", "Spectrum"}, {"acpc", "Amstrad"}, {"vic20", "VIC20"}, {"commodorec64128max", "C64"},
    };
    return list;
}

// "GBA_accuracy", "GameGear2P" and "PSX_DualSDRAM" are cores of GBA, GameGear and PSX; "GBC" is not one of "GB".
inline bool isCoreOf(const std::string &key, const std::string &system) {
    if (key.size() < system.size() || system.empty()) return false;
    for (size_t i = 0; i < system.size(); ++i)
        if (std::tolower((unsigned char)key[i]) != std::tolower((unsigned char)system[i])) return false;
    return key.size() == system.size() || key[system.size()] == '_' || (std::isdigit((unsigned char)key[system.size()]) && !std::isdigit((unsigned char)system.back()));
}

// `platform`: every name the server has for it (slug, name, display name). `key`, `name`: the system's in the game list.
inline bool sameSystem(const std::vector<std::string> &platform, const std::string &key, const std::string &name) {
    for (const std::string &raw : platform) {
        const std::string p = plain(raw);
        if (p.empty()) continue;
        if (p == plain(key) || p == plain(name) || isCoreOf(key, p)) return true;
        const auto range = aliases().equal_range(p);
        for (auto it = range.first; it != range.second; ++it)
            if (plain(it->second) == plain(key) || isCoreOf(key, it->second)) return true;
    }
    return false;
}

struct System { std::string key, name; };

// `hits`: system -> how many of the platform's ROMs it has by file name; `roms`: how many the platform has in all. The systems that are
// the platform by name. None is: the one with the most, but only when it has at least half of the platform's ROMs (a core folder with a name of its
// own); a few games of the same name are another system.
inline std::vector<size_t> systemsFor(const std::vector<std::string> &platform, size_t roms, const std::map<size_t, size_t> &hits, const std::vector<System> &systems) {
    std::vector<size_t> out;
    for (const auto &h : hits)
        if (h.second && sameSystem(platform, systems[h.first].key, systems[h.first].name)) out.push_back(h.first);
    if (!out.empty() || hits.empty()) return out;
    const auto best = std::max_element(hits.begin(), hits.end(), [](const std::pair<const size_t, size_t> &a, const std::pair<const size_t, size_t> &b) { return a.second < b.second; });
    if (best->second >= 3 && best->second * 2 >= roms) out.push_back(best->first);
    return out;
}

}  // namespace rommplatforms
