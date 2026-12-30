#pragma once

// What a file name says: the title shown for a game, what tells its versions apart, and the region. Pure text in, text out, so that the
// library (which groups what it shows) and the database (which stores which files make one game) follow the same rules.

#include <string>
#include <vector>

namespace gamenames {

std::string trim(const std::string &s);
std::string stripTrailingSlash(const std::string &path);
std::string lastComponent(const std::string &path);
bool isDiscExtension(std::string extension);
bool isRegionFolderName(const std::string &name);

// The name of the entry a path gives: the file without its extension, on a disc system the folder.
std::string nameFor(const std::string &path, bool discBased, const std::vector<std::string> &systemDirs);
// The name without its trailing tags; the tags, in order, are added to `labels`.
std::string versionTitle(const std::string &name, std::vector<std::string> *labels);
// Lower case, spaces collapsed: titles with the same key are one game.
std::string versionKey(const std::string &title);
// The title an arcade alternative belongs to ("_alternatives/_Title/"), empty for another path.
std::string arcadeAlternativeTitle(const std::string &path);
// The region codes of the tags ("us", "eu", "jp", "wor", "fr", ...), several as "us,eu" in the order of the name; empty when unknown.
std::string regionsOf(const std::vector<std::string> &labels);
// What kind of release the tags say: "beta", "proto", "demo" or "sample"; empty for a release.
std::string releaseOf(const std::vector<std::string> &labels);
// The revision the tags name, comparable within one game: "Rev 2" and "Rev B" are 2, "v1.2" is 1002, 0 without one.
int revisionOf(const std::vector<std::string> &labels);

// "MSU1", "MSU-1", "MSU 1" or "MSU_1" in a name or path (the same rule as isMsuVersion in app/Library.h, which the device side must
// not include).
bool isMsuName(const std::string &name);

// A disk or tape image by its extension: several of them can be the parts of one game.
bool isDiskImage(const std::string &path);

}  // namespace gamenames
