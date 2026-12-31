#pragma once

// The file work of install, rename and delete, with no device in it: name rules, renaming a game's file or folder, deleting the files of a game.
// Nothing here is recursive, and nothing touches a file it was not told about.

#include <string>
#include <vector>

namespace api {

// A plain name for a file or a folder: 1 to `maxLength` bytes, no slash, no "..", no control character, none of the characters FAT cannot take,
// no leading dot or trailing dot or space.
bool plainName(const std::string &name, size_t maxLength = 200);
// The extension with the dot, lower case ("" when there is none).
std::string extensionOf(const std::string &name);
std::string withoutExtension(const std::string &name);
std::string baseName(const std::string &path);
std::string dirName(const std::string &path);
bool isDirectory(const std::string &path);
bool exists(const std::string &path);

enum class FileResult { Ok, NotFound, Exists, Invalid, Failed };

// Renames the file `path` (the extension stays) or the folder `path` to `newName`. `newPath` is the new location.
FileResult renameGameFile(const std::string &path, const std::string &newName, std::string &newPath);

// Deletes the files that belong to the game at `path`: the file itself, or for a folder the cue sheets and the tracks they name, the disc images, then the
// folder if nothing is left in it. Never recursive. `removed` is filled with what went.
FileResult deleteGameFiles(const std::string &path, std::vector<std::string> &removed);

// The files that make up the game at `path`, as full paths: a folder's files (not its subfolders), a cue sheet and the tracks it names, otherwise the file
// itself (or, for a game listed inside a zip, the zip). Empty when nothing is there.
std::vector<std::string> gameFileList(const std::string &path);
// True for a ROM inside an archive ("<zip>.zip/<name>"): it is no file of its own.
bool insideArchive(const std::string &path);

// Copies a file (a BIOS to its backup) in blocks; the target is made new and must not exist.
bool copyFile(const std::string &from, const std::string &to);

}  // namespace api
