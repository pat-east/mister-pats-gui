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
};

}  // namespace

std::string shortSystemName(const std::string &name) {
    for (const Entry &e : kShort)
        if (strcasecmp(name.c_str(), e.name) == 0) return e.shortName;
    return std::string();
}

std::string getSystemName(const std::string &name, bool asShortName) {
    if (!asShortName || !compactDisplay()) return name;
    const std::string shortName = shortSystemName(name);
    return shortName.empty() ? name : shortName;
}

}  // namespace patsgui
