#pragma once

#include <string>

// MiSTer's Main finds a game's cheats by the ROM's file name ("<cheats dir>/<ROM name>.zip") and then by the ROM's CRC32. An MSU-1 patched SNES ROM
// ("Axelay (USA) (MSU1).sfc") has neither the name nor the CRC of the original, so its cheats are never found. This puts a copy of the original game's
// cheat file under the MSU-1 version's name (FAT cannot hold a symlink), which is the first thing Main looks for.
namespace MsuCheats {

// "Axelay (USA) (MSU1)" -> "Axelay (USA)": the name without its MSU-1 tag. Empty when the name has no tag in a group of its own
// ("(MSU1)", "[MSU-1]") or nothing is left of it.
std::string originalName(const std::string &stem);

// Copies "<cheatDir>/<original>.zip" (or "<original> [<CRC32>].zip", how the cheat packs name them) to "<cheatDir>/<MSU-1 stem>.zip" for the ROM's file name and, for an archived ROM, the name of the file in it.
// Never overwrites; does nothing when the original has no cheats or the copy exists. `innerRom` may be empty. Returns the number of files written.
int link(const std::string &cheatDir, const std::string &romPath, const std::string &innerRom);

}  // namespace MsuCheats
