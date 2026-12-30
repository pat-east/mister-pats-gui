#include "api/GameFiles.h"
#include "api/Portable.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <set>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace api {
namespace {

std::string lower(std::string s) {
    for (char &c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::vector<std::string> listFolder(const std::string &dir) {
    std::vector<std::string> out;
    DIR *d = opendir(dir.c_str());
    if (!d) return out;
    while (const dirent *e = readdir(d)) {
        const std::string n = e->d_name;
        if (n != "." && n != "..") out.push_back(n);
    }
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}

bool regularFile(const std::string &path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// The files a cue sheet names (FILE "name" BINARY), as plain names.
std::vector<std::string> tracksOfCue(const std::string &cuePath) {
    std::vector<std::string> out;
    std::FILE *f = std::fopen(cuePath.c_str(), "rb");
    if (!f) return out;
    char line[1024];
    int lines = 0;
    while (std::fgets(line, sizeof line, f) && ++lines < 2000) {
        std::string text = line;
        size_t i = 0;
        while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
        if (lower(text.substr(i, 4)) != "file") continue;
        const size_t open = text.find('"', i), close = open == std::string::npos ? open : text.find('"', open + 1);
        if (open == std::string::npos || close == std::string::npos) continue;
        out.push_back(text.substr(open + 1, close - open - 1));
    }
    std::fclose(f);
    return out;
}

}  // namespace

bool plainName(const std::string &name, size_t maxLength) {
    if (name.empty() || name.size() > maxLength) return false;
    if (name == "." || name == ".." || name[0] == '.' || name.back() == '.' || name.back() == ' ') return false;
    for (unsigned char c : name) if (c < 32 || c == 127 || std::string("/\\<>:\"|?*").find(char(c)) != std::string::npos) return false;
    return true;
}

std::string extensionOf(const std::string &name) {
    const size_t slash = name.find_last_of('/');
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash) || dot == 0) return std::string();
    return lower(name.substr(dot));
}

std::string withoutExtension(const std::string &name) {
    const std::string ext = extensionOf(name);
    return ext.empty() ? name : name.substr(0, name.size() - ext.size());
}

std::string baseName(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string dirName(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

bool isDirectory(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool exists(const std::string &path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

FileResult renameGameFile(const std::string &path, const std::string &newName, std::string &newPath) {
    if (!plainName(newName)) return FileResult::Invalid;
    if (!exists(path)) return FileResult::NotFound;
    const std::string dir = dirName(path);
    const bool folder = isDirectory(path);
    const std::string target = dir + "/" + newName + (folder ? std::string() : extensionOf(path));
    if (target == path) { newPath = path; return FileResult::Ok; }
    // FAT does not tell "A" from "a": a name that differs only in case is the same file, so a rename to it is allowed.
    if (exists(target) && lower(target) != lower(path)) return FileResult::Exists;
    if (std::rename(path.c_str(), target.c_str()) != 0) return errno == EEXIST ? FileResult::Exists : FileResult::Failed;
    newPath = target;
    return FileResult::Ok;
}

FileResult deleteGameFiles(const std::string &path, std::vector<std::string> &removed) {
    removed.clear();
    if (!exists(path)) return FileResult::NotFound;
    if (!isDirectory(path)) {
        if (!regularFile(path)) return FileResult::Invalid;
        if (unlink(path.c_str()) != 0) return FileResult::Failed;
        removed.push_back(path);
        return FileResult::Ok;
    }
    const std::vector<std::string> entries = listFolder(path);
    std::set<std::string> doomed;
    static const std::set<std::string> images = {".iso", ".chd", ".img", ".mdf", ".mds", ".ccd", ".sub", ".gdi", ".cdi", ".nrg"};
    for (const std::string &name : entries) {
        const std::string ext = extensionOf(name);
        if (ext == ".cue") {
            doomed.insert(name);
            for (const std::string &track : tracksOfCue(path + "/" + name))
                if (plainName(track) && std::find(entries.begin(), entries.end(), track) != entries.end()) doomed.insert(track);
        } else if (images.count(ext)) doomed.insert(name);
    }
    for (const std::string &name : doomed) {
        const std::string file = path + "/" + name;
        if (!regularFile(file)) continue;
        if (unlink(file.c_str()) != 0) return FileResult::Failed;
        removed.push_back(file);
    }
    if (listFolder(path).empty() && rmdir(path.c_str()) == 0) removed.push_back(path);
    return FileResult::Ok;
}

bool insideArchive(const std::string &path) { return lower(path).find(".zip/") != std::string::npos && !exists(path); }

std::vector<std::string> gameFileList(const std::string &path) {
    std::vector<std::string> out;
    std::string file = path;
    const size_t zip = lower(path).find(".zip/");
    if (zip != std::string::npos && !exists(path)) file = path.substr(0, zip + 4);
    if (isDirectory(file)) {
        std::vector<std::string> entries = listFolder(file);
        std::sort(entries.begin(), entries.end());
        for (const std::string &name : entries)
            if (regularFile(file + "/" + name)) out.push_back(file + "/" + name);
        return out;
    }
    if (!regularFile(file)) return out;
    out.push_back(file);
    if (extensionOf(file) == ".cue")
        for (const std::string &track : tracksOfCue(file)) {
            const std::string full = dirName(file) + "/" + track;
            if (plainName(track) && regularFile(full) && std::find(out.begin(), out.end(), full) == out.end()) out.push_back(full);
        }
    return out;
}

bool copyFile(const std::string &from, const std::string &to) {
    const int in = open(from.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    const int out = open(to.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    if (out < 0) { close(in); return false; }
    char buffer[64 * 1024];
    bool ok = true;
    ssize_t n;
    while (ok && (n = read(in, buffer, sizeof buffer)) > 0) {
        for (ssize_t done = 0; ok && done < n;) {
            const ssize_t w = write(out, buffer + done, size_t(n - done));
            if (w <= 0) ok = false; else done += w;
        }
    }
    if (n < 0) ok = false;
    if (ok) ok = fdatasync(out) == 0;
    close(in);
    close(out);
    if (!ok) unlink(to.c_str());
    return ok;
}

}  // namespace api
