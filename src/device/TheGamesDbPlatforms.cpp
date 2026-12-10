#include "TheGamesDbPlatforms.h"

#include <strings.h>

#include <utility>

// Names are the exact platform labels shown by TheGamesDB. Unknown systems retain their
// local screenshot fallback; a similar name on another platform is never accepted.
const char *theGamesDbPlatformName(const std::string &key) {
    static const std::pair<const char *, const char *> names[] = {
        {"3DO", "3DO"}, {"AO486", "PC"}, {"Arcade", "Arcade"},
        {"ATARI5200", "Atari 5200"}, {"ATARI7800", "Atari 7800"},
        {"ATARI800", "Atari 800"}, {"Amiga", "Amiga"},
        {"AmigaCD32", "Amiga CD32"}, {"Amstrad", "Amstrad CPC"},
        {"Arcadia", "Emerson Arcadia 2001"}, {"Atari2600", "Atari 2600"},
        {"AtariLynx", "Atari Lynx"}, {"AtariST", "Atari ST"},
        {"C16", "Commodore 16"}, {"C64", "Commodore 64"},
        {"CD-i", "Philips CD-i"}, {"Casio_PV-1000", "Casio PV-1000"},
        {"ChannelF", "Fairchild Channel F"}, {"Coleco", "Colecovision"},
        {"CreatiVision", "VTech CreatiVision"}, {"FDS", "Famicom Disk System"},
        {"GAMEBOY", "Nintendo Game Boy"}, {"GAMEBOY2P", "Nintendo Game Boy"},
        {"GBA", "Nintendo Game Boy Advance"}, {"GBA2P", "Nintendo Game Boy Advance"},
        {"GBC", "Nintendo Game Boy Color"}, {"GameCom", "Game.com"},
        {"GameGear", "Sega Game Gear"}, {"GameGear2P", "Sega Game Gear"},
        {"Intellivision", "Intellivision"}, {"Jaguar", "Atari Jaguar"},
        {"MSX", "MSX"}, {"MSX1", "MSX"}, {"MegaCD", "Sega CD"},
        {"MegaDrive", "Sega Mega Drive"}, {"N64", "Nintendo 64"},
        {"NEOGEO", "Neo Geo"}, {"NES", "Nintendo Entertainment System (NES)"},
        {"NGPC", "Neo Geo Pocket Color"}, {"NeoGeo-CD", "Neo Geo CD"},
        {"NeoGeoPocket", "Neo Geo Pocket"},
        {"NeoGeoPocket-Color", "Neo Geo Pocket Color"},
        {"ODYSSEY2", "Magnavox Odyssey 2"}, {"PCXT", "PC"},
        {"PET2001", "Commodore PET"}, {"PSX", "Sony Playstation"},
        {"PokemonMini", "Nintendo Pokémon Mini"}, {"S32X", "Sega 32X"},
        {"SCV", "Epoch Super Cassette Vision"}, {"SG1000", "SEGA SG-1000"},
        {"SGB", "Nintendo Game Boy"}, {"SMS", "Sega Master System"},
        {"SNES", "Super Nintendo (SNES)"}, {"snes", "Super Nintendo (SNES)"},
        {"Saturn", "Sega Saturn"}, {"Spectrum", "Sinclair ZX Spectrum"},
        {"SuperVision", "Watara Supervision"},
        {"TGFX16", "TurboGrafx 16"}, {"TGFX16-CD", "TurboGrafx CD"},
        {"VECTREX", "Vectrex"}, {"Vectrex", "Vectrex"},
        {"VIC20", "Commodore VIC-20"}, {"VirtualBoy", "Nintendo Virtual Boy"},
        {"WonderSwan", "WonderSwan"}, {"WonderSwanColor", "WonderSwan Color"},
        {"X68000", "Sharp X68000"}, {"ZX81", "Sinclair ZX81"},
        {"ZXNext", "Sinclair ZX Spectrum"}
    };
    for (const auto &entry : names)
        if (strcasecmp(key.c_str(), entry.first) == 0) return entry.second;
    return nullptr;
}
