#include "Launcher.h"

#include <strings.h>

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "Archive.h"
#include "CoreIndex.h"
#include "MraFile.h"
#include "GameLibrary.h"
#include "DebugLog.h"

namespace {

// In preference order. A .cue names its .bin tracks, so it must win over the raw track files
// that sit beside it; .chd is a single self-contained file and is just as good.
const char *kDiscExtensions[] = {"cue", "chd", "iso", "ccd"};

// A drive still settling right after boot can make stat()/opendir() fail on a path that is
// perfectly real; a handful of short retries tells that apart from the path genuinely not
// being there. This matters here specifically because the alternative — silently treating an
// unreadable folder as if it were already the disc image — starts a core with nothing behind
// it rather than failing visibly.
//
// Three seconds, matching the settle delay SystemsScreen already waits out before its own
// first read: opening a large system's list is itself a burst of stat() calls, and launching
// a game straight out of that list is exactly when the drive is least likely to have caught
// up yet.
constexpr int kResolveAttempts = 10;
constexpr int kResolveDelayUs = 300000;   // 300 ms; ten attempts is a three-second ceiling

int openDirectoryNoFollow(const std::string &path) {
    if (path.empty() || path.front() != '/') return -1;
    int directory = open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) return -1;
    size_t start = 1;
    while (start < path.size()) {
        const size_t slash = path.find('/', start);
        const std::string component = path.substr(start,
            slash == std::string::npos ? std::string::npos : slash - start);
        if (component.empty() || component == "." || component == "..") {
            close(directory);
            return -1;
        }
        const int next = openat(directory, component.c_str(),
                                O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        close(directory);
        if (next < 0) return -1;
        directory = next;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return directory;
}

bool readPhysicalMgl(const std::string &root, const std::string &relative,
                     std::string &contents) {
    contents.clear();
    if (relative.empty()) return false;
    int directory = openDirectoryNoFollow(root);
    if (directory < 0) return false;

    size_t start = 0;
    while (start < relative.size()) {
        const size_t slash = relative.find('/', start);
        const std::string component = relative.substr(start,
            slash == std::string::npos ? std::string::npos : slash - start);
        if (component.empty() || component == "." || component == "..") {
            close(directory);
            return false;
        }
        const bool final = slash == std::string::npos;
        const int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC |
                          (final ? 0 : O_DIRECTORY);
        const int next = openat(directory, component.c_str(), flags);
        close(directory);
        if (next < 0) return false;
        if (final) {
            struct stat info {};
            if (fstat(next, &info) != 0 || !S_ISREG(info.st_mode) ||
                info.st_size <= 0 || info.st_size > 16384) {
                close(next);
                return false;
            }
            char buffer[4096];
            for (;;) {
                const ssize_t count = read(next, buffer, sizeof(buffer));
                if (count < 0 && errno == EINTR) continue;
                if (count == 0) {
                    close(next);
                    return !contents.empty();
                }
                if (count < 0 || contents.size() + size_t(count) > 16384) {
                    close(next);
                    contents.clear();
                    return false;
                }
                contents.append(buffer, size_t(count));
            }
        }
        directory = next;
        start = slash + 1;
    }
    close(directory);
    return false;
}

std::string extensionOf(const std::string &name) {
    const size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return std::string();

    std::string ext = name.substr(dot + 1);
    for (char &c : ext)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return ext;
}

// MiSTer resolves MGL paths against the core's home directory. ConsoleMode's own files climb
// to the root instead of using absolute paths, and that is the form known to work.
std::string toMglPath(const std::string &absolutePath) {
    return "../../../../.." + absolutePath;
}

std::string xmlEscape(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        switch (c) {
        case '&':  out += "&amp;";  break;
        case '<':  out += "&lt;";   break;
        case '>':  out += "&gt;";   break;
        case '"':  out += "&quot;"; break;
        case '\'': out += "&apos;"; break;
        default:   out.push_back(c);
        }
    }
    return out;
}

} // namespace

namespace {
// The best disc file type in one folder, sorted ("Disc 1" first); `subfolders` collects its folders when asked.
std::vector<std::string> discFilesIn(const std::string &folder, std::vector<std::string> *subfolders) {
    std::vector<std::string> found[sizeof(kDiscExtensions) / sizeof(kDiscExtensions[0])];
    DIR *dir = opendir(folder.c_str());
    if (!dir) return std::vector<std::string>();
    // One folder, so a handful of entries, nothing like walking the library.
    while (dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (name.empty() || name[0] == '.') continue;
        if (subfolders && entry->d_type == DT_DIR) subfolders->push_back(folder + "/" + name);
        const std::string ext = extensionOf(name);
        for (size_t i = 0; i < sizeof(found) / sizeof(found[0]); ++i)
            if (ext == kDiscExtensions[i]) found[i].push_back(folder + "/" + name);
    }
    closedir(dir);
    for (std::vector<std::string> &files : found) {
        if (files.empty()) continue;
        // Multi-disc sets name their files "... (Disc 1)", "... (Disc 2)"; sorting starts at one.
        std::sort(files.begin(), files.end());
        return files;
    }
    return std::vector<std::string>();
}
}  // namespace

std::vector<std::string> Launcher::discImages(const std::string &folder) {
    std::vector<std::string> subfolders;
    std::vector<std::string> discs = discFilesIn(folder, &subfolders);
    if (!discs.empty()) return discs;
    // No disc here: a multi-disc game kept as Game/Disc1/, Game/Disc2/. One level, like the scan.
    std::sort(subfolders.begin(), subfolders.end());
    for (const std::string &sub : subfolders) {
        const std::vector<std::string> inner = discFilesIn(sub, nullptr);
        if (!inner.empty()) discs.push_back(inner.front());
    }
    return discs;
}

namespace {

// True when the archive is there and holds the file (the drive may need a moment, as in resolveDisc).
bool inArchive(const std::string &archive, const std::string &member) {
    struct stat info {};
    for (int attempt = 0; stat(archive.c_str(), &info) != 0;) {
        if (++attempt >= kResolveAttempts) return false;
        usleep(kResolveDelayUs);
    }
    const std::vector<std::string> names = Archive::entries(archive);
    return std::find(names.begin(), names.end(), member) != names.end();
}

}  // namespace

std::string Launcher::resolveDisc(const std::string &path) {
    std::string archive, member;
    if (Archive::splitMember(path, archive, member)) return inArchive(archive, member) ? path : std::string();
    struct stat info {};
    int attempt = 0;
    while (stat(path.c_str(), &info) != 0) {
        if (++attempt >= kResolveAttempts) return std::string();
        usleep(kResolveDelayUs);
    }
    if (!S_ISDIR(info.st_mode)) return path;

    DIR *dir = nullptr;
    attempt = 0;
    while (!(dir = opendir(path.c_str()))) {
        if (++attempt >= kResolveAttempts) return std::string();
        usleep(kResolveDelayUs);
    }
    closedir(dir);

    const std::vector<std::string> discs = discImages(path);
    if (!discs.empty()) return discs.front();

    return path;
}

void Launcher::slotFor(const GameSystem &system, const std::string &romPath, int &index, char &type) {
    index = system.fileIndex;
    type = system.fileType;
    std::string key = system.dbKey;
    if (key.empty()) {   // no database entry: the core's own name ("_Computer/C64")
        const size_t slash = system.core.find_last_of('/');
        key = slash == std::string::npos ? system.core : system.core.substr(slash + 1);
    }
    for (char &c : key)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    // The GBA_accuracy build numbers its ROM line ("FS1,GBA"), the other GBA cores do not: the slot follows the core, not the system (#7).
    std::string core = system.core;
    for (char &c : core)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    if (core.find("gba_accuracy") != std::string::npos) { index = 1; type = 'f'; }
    if (key != "c64") return;
    const std::string ext = extensionOf(romPath);
    if (ext == "d64" || ext == "g64" || ext == "t64" || ext == "d81") { index = 0; type = 's'; }
    else if (ext == "crt" || ext == "tap") { index = 1; type = 'f'; }
}

std::string Launcher::buildMgl(const std::string &core, const std::string &romPath, int fileIndex, char fileType) {
    // "_Console/Atari 2600" is a shortcut MGL of the distribution, no rbf: its own rbf and set name go into this MGL.
    const std::string shortcut = CoreIndex::shortcutLines(core, MraFile::mountedRoots());
    std::string content = "<mistergamedescription>\n" + (shortcut.empty() ? "\t<rbf>" + xmlEscape(core) + "</rbf>\n" : shortcut);

    if (!romPath.empty()) {
        content += std::string("\t<file delay=\"2\" type=\"") + fileType + "\" index=\"" +
                   std::to_string(fileIndex) + "\" path=\"" + xmlEscape(toMglPath(romPath)) +
                   "\"/>\n";
    }
    content += "</mistergamedescription>\n";
    return content;
}

bool Launcher::writeMgl(const std::string &core, const std::string &romPath, int fileIndex,
                        char fileType) {
    const std::string content = buildMgl(core, romPath, fileIndex, fileType);

    std::ofstream out(kMglPath, std::ios::trunc);
    if (!out) {
        error_ = std::string("cannot write ") + kMglPath;
        return false;
    }
    out << content;
    mgl_ = content;
    return true;
}

bool Launcher::prepare(const GameSystem &system, const Game &game, Prepared &out) {
    error_.clear();
    if (system.isArcade) {
        struct stat info {};
        if (stat(game.path.c_str(), &info) != 0) { error_ = game.path + " is gone"; return false; }
        out.isMra = true;
        out.value = game.path;
        return true;
    }
    if (isMglGame(game.path)) {   // the pack's own MGL, as it is
        std::string text;
        if (std::ifstream in{game.path, std::ios::binary}) {
            text.resize(16384);
            in.read(&text[0], std::streamsize(text.size()));
            text.resize(size_t(in.gcount()));
        }
        if (text.find("<rbf>") == std::string::npos && text.find("<RBF>") == std::string::npos) { error_ = "cannot read " + game.path; return false; }
        out.isMra = false;
        out.value = text;
        return true;
    }
    if (!system.launchable() || system.discBased) { error_ = "not prepared: " + system.name; return false; }

    std::string archive, member;
    struct stat info {};
    if (Archive::splitMember(game.path, archive, member) ? !inArchive(archive, member) : stat(game.path.c_str(), &info) != 0) {
        error_ = game.path + " is gone";
        return false;
    }
    std::string romPath = game.path;
    if (game.isArchive()) {
        const std::string inner = Archive::findRom(game.path, system.romExts);
        if (inner.empty()) { error_ = "no ROM inside " + game.name; return false; }
        romPath += "/" + inner;
    }
    out.isMra = false;
    int index = 0;
    char type = 'f';
    slotFor(system, romPath, index, type);
    out.value = buildMgl(coreFor(system), romPath, index, type);
    return true;
}

bool Launcher::sendCommand(const std::string &command) {
    if (dryRun_) {
        std::printf("launcher: dry run, would send \"%s\" for\n%s", command.c_str(),
                    mgl_.c_str());
        return true;
    }

    const int fifoFd = open(kCommandFifo, O_WRONLY | O_CLOEXEC);
    FILE *fifo = fifoFd >= 0 ? fdopen(fifoFd, "w") : nullptr;
    if (!fifo) {
        if (fifoFd >= 0) close(fifoFd);
        error_ = std::string("cannot open ") + kCommandFifo +
                 " - is the MiSTer binary running?";
        return false;
    }

    std::fprintf(fifo, "%s\n", command.c_str());
    std::fclose(fifo);
    return true;
}

std::string Launcher::coreFor(const GameSystem &system) const {
    if (!resolveCore_ || system.core.empty() || system.coreChosen) return system.core;   // a core chosen by hand is not swapped for another
    const std::string chosen = resolveCore_(system.core);
    return chosen.empty() ? system.core : chosen;
}

void Launcher::rememberStarted(const std::string &system, const std::string &path, const std::string &title) const {
    if (dryRun_) return;
    auto oneLine = [](std::string text) { for (char &c : text) if (c == '\n' || c == '\r') c = ' '; return text; };
    const std::string temporary = std::string(kPlayingFile) + ".new";
    if (FILE *f = std::fopen(temporary.c_str(), "w")) {
        std::fprintf(f, "%s\n%s\n%s\n", oneLine(system).c_str(), oneLine(path).c_str(), oneLine(title).c_str());
        std::fclose(f);
        if (std::rename(temporary.c_str(), kPlayingFile) != 0) std::remove(temporary.c_str());
    }
}

bool Launcher::launchGame(const GameSystem &system, const Game &game) {
    error_.clear();

    // An arcade game is an .mra, and a DOS game a .mgl of its own (_DOS Games): MiSTer is told to load the file as it is.
    if (system.isArcade || isMglGame(game.path)) {
        if (!launchArcade(game.path, game.name)) return false;
        rememberStarted(system.name, game.path, game.name);
        return true;
    }

    if (!system.launchable()) {
        error_ = "no core found for " + system.name;
        return false;
    }

    std::string romPath = resolveDisc(game.path);
    if (romPath.empty()) {
        error_ = "could not read " + game.name + " - no disc image found, or the drive it is "
                 "on did not respond";
        return false;
    }

    if (game.isArchive()) {
        const std::string inner = Archive::findRom(game.path, system.romExts);
        if (inner.empty()) {
            error_ = "no ROM inside " + game.name + ".zip";
            return false;
        }
        romPath += "/" + inner;
    }

    int index = 0;
    char type = 'f';
    slotFor(system, romPath, index, type);
    if (!writeMgl(coreFor(system), romPath, index, type)) return false;
    if (!sendCommand(std::string("load_core ") + kMglPath)) return false;
    rememberStarted(system.name, game.path, game.name);
    return true;
}

// A disk of the Commodore 64 that is a program to start: not a save disk, not a cartridge or tape.
bool Launcher::wantsAutoStart(const GameSystem &system, const std::string &romPath) {
    int index = 0;
    char type = 'f';
    slotFor(system, romPath, index, type);
    if (type != 's') return false;
    std::string key = system.dbKey;
    if (key.empty()) {
        const size_t slash = system.core.find_last_of('/');
        key = slash == std::string::npos ? system.core : system.core.substr(slash + 1);
    }
    for (char &c : key) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (key != "c64") return false;
    std::string name = romPath.substr(romPath.find_last_of('/') == std::string::npos ? 0 : romPath.find_last_of('/') + 1);
    for (char &c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    return name.find("save") == std::string::npos;
}

// Seconds the core needs to show the DolphinDOS prompt after the start, and to load the first program.
std::vector<std::string> Launcher::autoStartKeys() {
    return {"wait:7", "l", "o", "a", "d", "shift+2", "shift+8", "shift+2", "comma", "8", "comma", "1", "enter",
            "wait:5", "r", "u", "n", "enter"};
}

bool Launcher::autoStartDisk(const GameSystem &system, const std::string &romPath) {
    if (dryRun_ || !wantsAutoStart(system, romPath)) return false;
    char self[1024];
    const ssize_t length = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (length <= 0) return false;
    self[length] = '\0';
    // Everything the child needs is ready before the fork, because the GUI has threads.
    std::vector<std::string> words = {"mister-gui", "--type-keys"};
    for (const std::string &key : autoStartKeys()) words.push_back(key);
    std::vector<char *> argv;
    for (std::string &word : words) argv.push_back(&word[0]);
    argv.push_back(nullptr);
    const pid_t first = fork();
    if (first < 0) return false;
    if (first == 0) {
        setsid();
        const pid_t second = fork();
        if (second != 0) _exit(second < 0 ? 1 : 0);
        const int null = open("/dev/null", O_RDWR);
        if (null >= 0) { dup2(null, 0); dup2(null, 1); dup2(null, 2); }
        for (int fd = 3; fd < 256; ++fd) close(fd);
        execv(self, argv.data());
        _exit(127);
    }
    int status = 0;
    waitpid(first, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool Launcher::launchArcade(const std::string &mraPath, const std::string &name) {
    error_.clear();
    mgl_.clear();

    struct stat info {};
    if (stat(mraPath.c_str(), &info) != 0) {
        error_ = "could not read " + name + " - " + mraPath + " is gone";
        return false;
    }

    return sendCommand(std::string("load_core ") + mraPath);
}

bool Launcher::isMglGame(const std::string &path) {
    return path.size() > 4 && strcasecmp(path.c_str() + path.size() - 4, ".mgl") == 0;
}

bool Launcher::launchCore(const GameSystem &system) {
    error_.clear();

    // Arcade has no core of its own to start — each game names one.
    if (system.isArcade) {
        error_ = "Arcade has no core of its own - pick a game";
        return false;
    }

    if (!system.launchable()) {
        error_ = "no core found for " + system.name;
        return false;
    }

    if (!writeMgl(coreFor(system), std::string(), system.fileIndex, system.fileType)) return false;
    return sendCommand(std::string("load_core ") + kMglPath);
}

bool Launcher::launchPhysicalDisc(const std::string &mglPath) {
    error_.clear();
    mgl_.clear();
    DebugLog::info("physical-disc launch: validating selected MGL");
    const std::string root = "/media/fat/_Disc_Cores/";
    const std::string nestedRoot = "/media/fat/mgl/_Disc_Cores/";
    if (mglPath.compare(0, root.size(), root) != 0 &&
        mglPath.compare(0, nestedRoot.size(), nestedRoot) != 0) {
        error_ = "physical-disc MGL is outside the installed disc-core folder";
        DebugLog::error("physical-disc launch: selected MGL is outside the managed folders");
        return false;
    }
    size_t componentStart = 0;
    while (componentStart < mglPath.size()) {
        const size_t slash = mglPath.find('/', componentStart);
        const std::string component = mglPath.substr(componentStart,
            slash == std::string::npos ? std::string::npos : slash - componentStart);
        if (component == "." || component == "..") {
            error_ = "physical-disc MGL path contains a traversal component";
            DebugLog::error("physical-disc launch: rejected path traversal in MGL path");
            return false;
        }
        if (slash == std::string::npos) break;
        componentStart = slash + 1;
    }
    for (unsigned char ch : mglPath) {
        const bool safe = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                          (ch >= '0' && ch <= '9') || ch == '/' || ch == '_' ||
                          ch == '-' || ch == '.';
        if (!safe) {
            error_ = "physical-disc MGL path contains unsupported characters";
            DebugLog::error("physical-disc launch: rejected unsafe MGL path characters");
            return false;
        }
    }
    const bool nested = mglPath.compare(0, nestedRoot.size(), nestedRoot) == 0;
    const std::string &selectedRoot = nested ? nestedRoot : root;
    const std::string rootWithoutSlash = selectedRoot.substr(0, selectedRoot.size() - 1);
    if (!readPhysicalMgl(rootWithoutSlash, mglPath.substr(selectedRoot.size()), mgl_)) {
        error_ = "physical-disc MGL cannot be opened safely or exceeds 16 KiB: " + mglPath;
        DebugLog::error("physical-disc launch: selected MGL could not be opened safely");
        return false;
    }
    if (mgl_.empty() || mgl_.find("<mistergamedescription") == std::string::npos ||
        mgl_.find("<rbf>") == std::string::npos || mgl_.find("</rbf>") == std::string::npos) {
        error_ = "physical-disc MGL is invalid: " + mglPath;
        mgl_.clear();
        DebugLog::error("physical-disc launch: selected MGL failed structural validation");
        return false;
    }
    const bool sent = sendCommand(std::string("load_core ") + mglPath);
    if (sent) DebugLog::info("physical-disc launch: load_core command sent to MiSTer");
    else DebugLog::error("physical-disc launch: could not send load_core command to MiSTer");
    return sent;
}
