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

}  // namespace gamenames
