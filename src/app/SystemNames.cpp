#include "app/SystemNames.h"

#include <strings.h>

#include "app/Library.h"
namespace patsgui {
namespace {

// Display names (and the database keys, which some folders use as the name) that are longer than a CRT tile shows, about eleven characters.
// Chosen by the owner: C64, GBA, TGFX-16, SMS. A name that fits is not listed.
struct Entry { const char *name; const char *shortName; };
const Entry kShort[] = {
    {"Commodore 64", "C64"}, {"C64", "C64"},
    {"Commodore 128", "C128"}, {"C128", "C128"},
    {"Commodore 16", "C16"}, {"Commodore VIC-20", "VIC-20"}, {"Commodore PET", "PET"},
    {"Game Boy Advance", "GBA"}, {"Game Boy Color", "GBC"},
    {"Master System", "SMS"},
    {"TurboGrafx-16", "TGFX-16"}, {"TurboGrafx16", "TGFX-16"}, {"TGFX16", "TGFX-16"}, {"TurboGrafx-16 / PC Engine", "TGFX-16"},
    {"TurboGrafx-16 CD", "TGFX-16 CD"}, {"TurboGrafx16-CD", "TGFX-16 CD"}, {"TGFX16-CD", "TGFX-16 CD"},
    {"Nintendo 64", "N64"},
    {"Macintosh Plus", "Mac Plus"},
    {"Atari Jaguar", "Jaguar"},
    {"ColecoVision", "Coleco"},
    {"Neo Geo Pocket Color", "NGP Color"}, {"Neo Geo Pocket", "NGP"},
    {"WonderSwan Color", "WS Color"},
    {"Pokemon Mini", "Poke Mini"},
    {"Sinclair ZX Spectrum", "ZX Spectrum"},
    {"Intellivision", "Intelliv."},
    {"Super Cassette Vision", "SCV"},
    {"Sega 32X", "32X"},
    {"Mega Drive 32X", "32X"}, {"PC Engine CD", "PCE CD"}, {"Super Famicom", "SFC"}, {"Videopac G7000", "Videopac"},
};

// The catalog's name (SystemCatalog.cpp) and what the machine is called with PAL, NTSC/U and NTSC/J (docs/CURATION.md, 12.4).
struct Regional { const char *name, *pal, *ntscU, *ntscJ; };
const Regional kRegional[] = {
    {"Mega Drive", "Mega Drive", "Genesis", "Mega Drive"},
    {"Mega CD", "Mega-CD", "Sega CD", "Mega-CD"},
    {"Genesis 32X", "Mega Drive 32X", "Genesis 32X", "Super 32X"},
    {"TurboGrafx-16", "PC Engine", "TurboGrafx-16", "PC Engine"},
    {"TurboGrafx-16 CD", "PC Engine CD", "TurboGrafx-CD", "PC Engine CD"},
    {"NES", "NES", "NES", "Famicom"},
    {"SNES", "SNES", "SNES", "Super Famicom"},
    {"Magnavox Odyssey 2", "Videopac G7000", "Odyssey 2", "Odyssey 2"},
};

}  // namespace

std::string shortSystemName(const std::string &name) {
    for (const Entry &e : kShort)
        if (strcasecmp(name.c_str(), e.name) == 0) return e.shortName;
    return std::string();
}

std::string regionalSystemName(const std::string &name, const std::string &region) {
    for (const Regional &r : kRegional)
        if (strcasecmp(name.c_str(), r.name) == 0) return region == "us" ? r.ntscU : region == "jp" ? r.ntscJ : r.pal;
    return name;
}

std::string regionalSystemName(const std::string &name) { return regionalSystemName(name, systemRegion()); }

std::string getSystemName(const std::string &name, bool asShortName) {
    const std::string shown = regionalSystemName(name);
    if (!asShortName || !compactDisplay()) return shown;
    const std::string shortName = shortSystemName(shown);
    return shortName.empty() ? shown : shortName;
}

}  // namespace patsgui
