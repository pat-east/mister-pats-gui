#pragma once

// The name of a system as the screens of the games show it (the Systems tab, the header of a system's game list, the line under a
// game's title). On the CRT displays (compactDisplay()) a long name does not fit a tile or a header and is cut ("Game Boy A..."), so
// they use a short name where this table has one; elsewhere, and for every name without an entry, it is the full name. Settings always
// show the full name, and so does search (it matches the full name, never the short one).

#include <string>

namespace patsgui {

// The short name of a system for the CRT, or an empty string when there is none (the name is short enough or not in the table).
// `name` is the display name (the SystemId), compared without regard to case; the database key (C64, GBA) is accepted too.
std::string shortSystemName(const std::string &name);

// What to show for a system: the short name when `asShortName` is set, the CRT displays are in use (compactDisplay()) and the table has one; otherwise `name`.
// Every screen outside Settings passes true; Settings pass nothing and keep the full name.
std::string getSystemName(const std::string &name, bool asShortName = false);

}  // namespace patsgui
