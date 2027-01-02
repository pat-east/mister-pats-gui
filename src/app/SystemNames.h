#pragma once

// The name of a system as the screens show it (the Systems tab, the header of a system's game list, the line under a game's title).
// Lists, settings and playlists keep the catalog's names; only what is drawn changes. A system sold under another name elsewhere is
// called by the first region of the settings' order (systemRegion()). On the CRT displays (compactDisplay()) a long name does not fit a tile or a header and is cut ("Game Boy A..."), so
// they use a short name where this table has one; elsewhere, and for every name without an entry, it is the full name. Settings always
// show the full name, and so does search (it matches the catalog's name, never the short one).

#include <string>

namespace patsgui {

// The short name of a system for the CRT, or an empty string when there is none (the name is short enough or not in the table).
// `name` is the display name (the SystemId), compared without regard to case; the database key (C64, GBA) is accepted too.
std::string shortSystemName(const std::string &name);

// The name in the region in use; `name` itself for a system that is called the same everywhere.
std::string regionalSystemName(const std::string &name);

// The name in the given region ("eu", "us", "jp"), for callers that are not the screens (the API).
std::string regionalSystemName(const std::string &name, const std::string &region);

// What to show for a system: its regional name, or the short one when `asShortName` is set, the CRT displays are in use (compactDisplay()) and the table has one.
// Every screen outside Settings passes true; Settings pass nothing and keep the full name.
std::string getSystemName(const std::string &name, bool asShortName = false);

}  // namespace patsgui
