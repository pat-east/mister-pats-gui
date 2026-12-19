#include "DiscCoreInstaller.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#include "SafeFileWrite.h"
#include "DiscCorePackage.h"
#include "UpdateFiles.h"
#include "VerifiedDownloader.h"
#include "DebugLog.h"

namespace {

const char *kRoot = "/media/fat";
const char *kData = "/media/fat/mister-pat";

const char *stateName(DiscCoreInstaller::State state) {
    switch (state) {
    case DiscCoreInstaller::State::Idle: return "idle";
    case DiscCoreInstaller::State::Downloading: return "downloading";
    case DiscCoreInstaller::State::Verifying: return "verifying";
    case DiscCoreInstaller::State::Installing: return "installing";
    case DiscCoreInstaller::State::Ready: return "ready";
    case DiscCoreInstaller::State::Failed: return "failed";
    case DiscCoreInstaller::State::Cancelled: return "cancelled";
    }
    return "unknown";
}

const char *errorCategory(const std::string &error) {
    if (error.empty()) return "unspecified";
    if (error == "cancelled") return "cancelled";
    if (error.find("timed out") != std::string::npos) return "timeout";
    if (error.find("exceeds size limit") != std::string::npos) return "download-too-large";
    if (error.find("curl") != std::string::npos || error.find("download") != std::string::npos)
        return "download-failed";
    if (error.find("hash") != std::string::npos || error.find("SHA-256") != std::string::npos ||
        error.find("verification") != std::string::npos) return "integrity-check-failed";
    if (error.find("MGL archive") != std::string::npos || error.find("MGL entry") != std::string::npos ||
        error.find("MGL local header") != std::string::npos) return "mgl-archive-invalid";
    if (error.find("journal") != std::string::npos || error.find("recovery") != std::string::npos)
        return "recovery-failed";
    if (error.find("MiSTer.ini") != std::string::npos) return "mister-config-failed";
    if (error.find("backup") != std::string::npos) return "backup-failed";
    if (error.find("directory") != std::string::npos || error.find("staging") != std::string::npos)
        return "storage-setup-failed";
    if (error.find("managed") != std::string::npos || error.find("target") != std::string::npos ||
        error.find("publish") != std::string::npos || error.find("sync") != std::string::npos)
        return "file-install-failed";
    return "package-install-failed";
}

std::string safeLogDetail(const std::string &detail) {
    std::string out;
    out.reserve(std::min<size_t>(detail.size(), 256));
    for (size_t i = 0; i < detail.size();) {
        if (out.size() == 256) break;
        const unsigned char ch = static_cast<unsigned char>(detail[i]);
        if (ch == '/') {
            out += "[path]";
            while (i < detail.size() && !std::isspace(static_cast<unsigned char>(detail[i])) &&
                   detail[i] != ';' && detail[i] != ',') ++i;
            continue;
        }
        out.push_back(ch < 0x20 || ch == 0x7f ? ' ' : char(ch));
        ++i;
    }
    if (detail.size() > out.size()) out += " [truncated]";
    return out;
}

uint16_t le16(const unsigned char *p) { return uint16_t(p[0] | (uint16_t(p[1]) << 8)); }
uint32_t le32(const unsigned char *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
           (uint32_t(p[3]) << 24);
}

bool ensureDir(const std::string &path) {
    if (mkdir(path.c_str(), 0755) == 0 || errno == EEXIST) {
        struct stat st {};
        // Never follow a pre-existing symlink for staging, backups or managed MGLs.
        return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && !S_ISLNK(st.st_mode);
    }
    return false;
}

bool realDirectory(const std::string &path) {
    struct stat st {};
    return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && !S_ISLNK(st.st_mode);
}

bool backupName(const std::string &name) {
    const size_t dash = name.find('-');
    if (dash == std::string::npos || dash == 0 || dash + 1 == name.size()) return false;
    for (size_t i = 0; i < name.size(); ++i)
        if (i != dash && (name[i] < '0' || name[i] > '9')) return false;
    return true;
}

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

void pruneBackups(const std::string &root) {
    const int rootFd = openDirectoryNoFollow(root);
    if (rootFd < 0) return;
    const int listingFd = dup(rootFd);
    if (listingFd < 0) { close(rootFd); return; }
    DIR *dir = fdopendir(listingFd);
    if (!dir) { close(listingFd); close(rootFd); return; }
    std::vector<std::string> dirs;
    while (dirent *entry = readdir(dir)) {
        const std::string name = entry->d_name;
        if (!backupName(name)) continue;
        struct stat st {};
        if (fstatat(rootFd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISDIR(st.st_mode))
            dirs.push_back(name);
    }
    closedir(dir);
    std::sort(dirs.begin(), dirs.end());
    while (dirs.size() > 5) {
        const int victimFd = openat(rootFd, dirs.front().c_str(),
                                    O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (victimFd < 0) { dirs.erase(dirs.begin()); continue; }
        const int filesFd = dup(victimFd);
        if (filesFd < 0) { close(victimFd); break; }
        DIR *files = fdopendir(filesFd);
        if (!files) { close(filesFd); close(victimFd); break; }
        while (dirent *entry = readdir(files)) {
            if (!std::strcmp(entry->d_name, ".") || !std::strcmp(entry->d_name, "..")) continue;
            struct stat st {};
            if (fstatat(victimFd, entry->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode))
                unlinkat(victimFd, entry->d_name, 0);
        }
        closedir(files);
        close(victimFd);
        if (unlinkat(rootFd, dirs.front().c_str(), AT_REMOVEDIR) != 0) break;
        dirs.erase(dirs.begin());
    }
    close(rootFd);
}

bool writeExclusive(const std::string &path, const unsigned char *data, size_t size,
                    std::string &error) {
    const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0644);
    if (fd < 0) { error = "cannot create " + path + ": " + std::strerror(errno); return false; }
    size_t done = 0;
    while (done < size) {
        const ssize_t n = write(fd, data + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) { error = "cannot write " + path; break; }
        done += size_t(n);
    }
    if (error.empty() && fsync(fd) != 0) error = "cannot sync " + path;
    if (close(fd) != 0 && error.empty()) error = "cannot close " + path;
    if (!error.empty()) { unlink(path.c_str()); return false; }
    return true;
}

bool publishFile(const std::string &source, const std::string &target, unsigned mode,
                 std::string &error) {
    const size_t slash = target.find_last_of('/');
    if (slash == std::string::npos || slash + 1 == target.size()) {
        error = "invalid managed-file target";
        return false;
    }
    const std::string directoryPath = slash == 0 ? "/" : target.substr(0, slash);
    const std::string name = target.substr(slash + 1);
    const int directory = openDirectoryNoFollow(directoryPath);
    if (directory < 0) {
        error = "cannot open target directory safely: " + directoryPath;
        return false;
    }
    const int input = open(source.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (input < 0) {
        close(directory);
        error = "cannot open source file safely: " + source;
        return false;
    }
    struct stat sourceInfo {};
    if (fstat(input, &sourceInfo) != 0 || !S_ISREG(sourceInfo.st_mode)) {
        close(input);
        close(directory);
        error = "source is not a regular file: " + source;
        return false;
    }
    int output = -1;
    std::string temporary;
    for (unsigned attempt = 0; attempt < 16 && output < 0; ++attempt) {
        temporary = name + ".disc-new-" + std::to_string(getpid()) + "-" +
                    std::to_string(attempt);
        output = openat(directory, temporary.c_str(),
                        O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (output < 0 && errno != EEXIST) break;
    }
    if (output < 0) {
        close(input);
        close(directory);
        error = "cannot create managed-file staging entry: " + target;
        return false;
    }
    bool ok = true;
    char buffer[32768];
    for (;;) {
        const ssize_t count = read(input, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count < 0) { error = "cannot read source file: " + source; ok = false; break; }
        if (count == 0) break;
        size_t offset = 0;
        while (offset < size_t(count)) {
            const ssize_t written = write(output, buffer + offset, size_t(count) - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) { error = "cannot write managed-file staging entry: " + target; ok = false; break; }
            offset += size_t(written);
        }
        if (!ok) break;
    }
    if (ok && fchmod(output, mode) != 0) { error = "cannot set managed-file mode: " + target; ok = false; }
    if (ok && fsync(output) != 0) { error = "cannot sync managed-file staging entry: " + target; ok = false; }
    close(input);
    if (close(output) != 0 && ok) { error = "cannot close managed-file staging entry: " + target; ok = false; }
    if (ok && renameat(directory, temporary.c_str(), directory, name.c_str()) != 0) {
        error = "cannot publish managed file: " + target;
        ok = false;
    }
    if (ok && fsync(directory) != 0) { error = "cannot sync managed-file directory: " + directoryPath; ok = false; }
    if (!ok) unlinkat(directory, temporary.c_str(), 0);
    close(directory);
    return ok;
}

bool writeJournal(const std::string &path, const std::string &content, std::string &error) {
    const std::string temporary = path + ".new-" + std::to_string(getpid());
    unlink(temporary.c_str());
    if (!writeExclusive(temporary, reinterpret_cast<const unsigned char *>(content.data()),
                        content.size(), error)) return false;
    if (rename(temporary.c_str(), path.c_str()) != 0) {
        error = "cannot publish disc install recovery journal";
        unlink(temporary.c_str());
        return false;
    }
    const size_t slash = path.find_last_of('/');
    const std::string parent = slash == std::string::npos ? "." : path.substr(0, slash);
    const int directory = open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0 || fsync(directory) != 0) {
        if (directory >= 0) close(directory);
        error = "cannot sync disc install recovery journal";
        return false;
    }
    close(directory);
    return true;
}

bool extractEntry(const std::string &zipPath, const std::string &wanted,
                  const std::string &destination, size_t maxSize, std::string &error) {
    std::ifstream file(zipPath.c_str(), std::ios::binary);
    if (!file) { error = "cannot read downloaded MGL archive"; return false; }
    file.seekg(0, std::ios::end);
    const std::streamoff length = file.tellg();
    if (length < 22 || length > 1024 * 1024) { error = "invalid MGL archive size"; return false; }
    std::vector<unsigned char> zip(static_cast<size_t>(length));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(zip.data()), length);
    if (!file) { error = "short read from MGL archive"; return false; }
    size_t eocd = std::string::npos;
    for (size_t p = zip.size() - 22 + 1; p-- > 0;) {
        if (p + 22 <= zip.size() && !std::memcmp(zip.data() + p, "PK\x05\x06", 4)) {
            eocd = p; break;
        }
    }
    if (eocd == std::string::npos || eocd + 22 > zip.size()) {
        error = "MGL archive has no directory"; return false;
    }
    const uint16_t count = le16(zip.data() + eocd + 10);
    const uint32_t directorySize = le32(zip.data() + eocd + 12);
    const uint32_t directoryOffset = le32(zip.data() + eocd + 16);
    if (!count || directoryOffset > zip.size() || directorySize > zip.size() - directoryOffset) {
        error = "invalid MGL archive directory"; return false;
    }
    size_t pos = directoryOffset;
    uint32_t localOffset = 0, compressed = 0, uncompressed = 0, expectedCrc = 0;
    uint16_t method = 0, flags = 0;
    unsigned matches = 0;
    for (uint16_t i = 0; i < count; ++i) {
        if (pos + 46 > zip.size() || std::memcmp(zip.data() + pos, "PK\x01\x02", 4)) {
            error = "invalid MGL archive entry"; return false;
        }
        const uint16_t entryFlags = le16(zip.data() + pos + 8);
        const uint16_t entryMethod = le16(zip.data() + pos + 10);
        const uint32_t entryCrc = le32(zip.data() + pos + 16);
        const uint32_t entryCompressed = le32(zip.data() + pos + 20);
        const uint32_t entryUncompressed = le32(zip.data() + pos + 24);
        const uint16_t nameSize = le16(zip.data() + pos + 28);
        const uint16_t extraSize = le16(zip.data() + pos + 30);
        const uint16_t commentSize = le16(zip.data() + pos + 32);
        const uint32_t entryOffset = le32(zip.data() + pos + 42);
        if (pos + 46u + nameSize + extraSize + commentSize > zip.size()) {
            error = "truncated MGL archive entry"; return false;
        }
        const std::string name(reinterpret_cast<const char *>(zip.data() + pos + 46), nameSize);
        if (name == wanted) {
            ++matches;
            flags = entryFlags;
            method = entryMethod;
            expectedCrc = entryCrc;
            compressed = entryCompressed;
            uncompressed = entryUncompressed;
            localOffset = entryOffset;
        }
        pos += 46u + nameSize + extraSize + commentSize;
    }
    if (matches != 1 || (flags & 1) || (method != 0 && method != 8) ||
        uncompressed > maxSize || compressed > zip.size() || zip.size() < 30 ||
        localOffset > zip.size() - 30) {
        error = "missing, duplicated, encrypted or oversized disc MGL"; return false;
    }
    const unsigned char *local = zip.data() + localOffset;
    if (std::memcmp(local, "PK\x03\x04", 4)) { error = "invalid MGL local header"; return false; }
    const size_t dataOffset = size_t(localOffset) + 30u + le16(local + 26) + le16(local + 28);
    if (dataOffset > zip.size() || compressed > zip.size() - dataOffset) {
        error = "truncated MGL data"; return false;
    }
    std::vector<unsigned char> output(uncompressed ? uncompressed : 1);
    if (method == 0) {
        if (compressed != uncompressed) { error = "invalid stored MGL size"; return false; }
        std::copy(zip.begin() + dataOffset, zip.begin() + dataOffset + compressed, output.begin());
    } else {
        z_stream stream{};
        stream.next_in = zip.data() + dataOffset;
        stream.avail_in = compressed;
        stream.next_out = output.data();
        stream.avail_out = uncompressed;
        if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) { error = "cannot initialize MGL decoder"; return false; }
        const int status = inflate(&stream, Z_FINISH);
        inflateEnd(&stream);
        if (status != Z_STREAM_END || stream.total_out != uncompressed || stream.total_in != compressed) {
            error = "cannot decompress MGL entry"; return false;
        }
    }
    if (crc32(0, output.data(), uInt(uncompressed)) != expectedCrc) {
        error = "MGL entry checksum mismatch"; return false;
    }
    return writeExclusive(destination, output.data(), uncompressed, error);
}

std::string replaceScopedMain(const std::string &ini) {
    std::vector<std::string> lines;
    std::istringstream input(ini);
    std::string line;
    while (std::getline(input, line)) lines.push_back(line);
    bool inSection = false, foundSection = false, foundMain = false;
    size_t sectionEnd = lines.size();
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string clean = lines[i];
        const size_t comment = clean.find_first_of(";#");
        if (comment != std::string::npos) clean.erase(comment);
        size_t first = clean.find_first_not_of(" \t\r"), last = clean.find_last_not_of(" \t\r");
        clean = first == std::string::npos ? std::string() : clean.substr(first, last - first + 1);
        if (!clean.empty() && clean.front() == '[' && clean.back() == ']') {
            if (inSection && sectionEnd == lines.size()) sectionEnd = i;
            std::string section = clean.substr(1, clean.size() - 2);
            std::transform(section.begin(), section.end(), section.begin(), ::tolower);
            inSection = section == "cd-*";
            foundSection = foundSection || inSection;
            continue;
        }
        if (inSection) {
            const size_t equals = clean.find('=');
            if (equals != std::string::npos) {
                std::string key = clean.substr(0, equals);
                key.erase(std::remove_if(key.begin(), key.end(), [](unsigned char c) { return std::isspace(c); }), key.end());
                std::transform(key.begin(), key.end(), key.begin(), ::tolower);
                if (key == "main") { lines[i] = "main=MiSTer-disc"; foundMain = true; }
            }
        }
    }
    if (foundSection && !foundMain) lines.insert(lines.begin() + sectionEnd, "main=MiSTer-disc");
    if (!foundSection) {
        if (!lines.empty() && !lines.back().empty()) lines.emplace_back();
        lines.emplace_back("[CD-*]");
        lines.emplace_back("main=MiSTer-disc");
    }
    std::string out;
    for (const std::string &entry : lines) { out += entry; out.push_back('\n'); }
    if (!ini.empty() && ini.back() != '\n' && !out.empty()) out.pop_back();
    return out;
}

bool recoverInterruptedInstall(std::string &error) {
    const std::string journal = std::string(kData) + "/disc-install-journal";
    struct stat journalStat {};
    if (lstat(journal.c_str(), &journalStat) != 0) {
        if (errno == ENOENT) return true;
        error = "cannot inspect interrupted disc-install journal";
        return false;
    }
    DebugLog::warn("disc installer: interrupted transaction found; restoring saved files");
    std::string data;
    if (!S_ISREG(journalStat.st_mode) || !UpdateFiles::readLimited(journal, 128, data)) {
        error = "invalid interrupted disc-install journal; refusing another install";
        return false;
    }
    const size_t firstNl = data.find('\n');
    const size_t secondNl = firstNl == std::string::npos ? firstNl : data.find('\n', firstNl + 1);
    if (firstNl == std::string::npos || secondNl != data.size() - 1 ||
        data.compare(0, 7, "backup=") != 0 ||
        data.compare(firstNl + 1, 6, "files=") != 0) {
        error = "malformed interrupted disc-install journal";
        return false;
    }
    const std::string backupNameText = data.substr(7, firstNl - 7);
    const std::string flags = data.substr(firstNl + 7, secondNl - firstNl - 7);
    if (!backupName(backupNameText) || flags.size() != 3 ||
        flags.find_first_not_of("01") != std::string::npos) {
        error = "unsafe interrupted disc-install journal";
        return false;
    }
    const std::string backupRoot = std::string(kData) + "/backups/disc-drive";
    if (!realDirectory(kRoot) || !realDirectory(kData) ||
        !realDirectory(std::string(kData) + "/backups") || !realDirectory(backupRoot) ||
        !realDirectory(std::string(kRoot) + "/_Disc_Cores")) {
        error = "unsafe directory in interrupted disc-install recovery path";
        return false;
    }
    const std::string backupDir = std::string(kData) + "/backups/disc-drive/" + backupNameText;
    if (!realDirectory(backupDir)) {
        error = "missing or unsafe interrupted disc-install backup directory";
        return false;
    }
    const std::string targets[] = {std::string(kRoot) + "/MiSTer-disc",
        std::string(kRoot) + "/_Disc_Cores/PlayStation.mgl",
        std::string(kRoot) + "/_Disc_Cores/Saturn.mgl"};
    const char *names[] = {"MiSTer-disc", "PlayStation.mgl", "Saturn.mgl"};
    for (size_t i = 0; i < 3; ++i) {
        const std::string target = targets[i];
        if (flags[i] == '0') {
            if (unlink(target.c_str()) != 0 && errno != ENOENT) {
                error = "cannot recover managed disc file " + target;
                return false;
            }
            continue;
        }
        const std::string backup = backupDir + "/" + names[i];
        struct stat backupStat {};
        if (lstat(backup.c_str(), &backupStat) != 0 || !S_ISREG(backupStat.st_mode)) {
            error = "missing managed-file backup required for recovery: " + backup;
            return false;
        }
        if (!publishFile(backup, target, unsigned(backupStat.st_mode & 0777), error))
            return false;
    }
    const std::string iniBackup = backupDir + "/MiSTer.ini";
    struct stat iniStat {};
    if (lstat(iniBackup.c_str(), &iniStat) != 0 || !S_ISREG(iniStat.st_mode)) {
        error = "missing MiSTer.ini backup required for recovery";
        return false;
    }
    const std::string iniPath = std::string(kRoot) + "/MiSTer.ini";
    if (!publishFile(iniBackup, iniPath, unsigned(iniStat.st_mode & 0777), error)) return false;
    // Make every restored file and rename durable before removing the only recovery record.
    sync();
    if (unlink(journal.c_str()) != 0) {
        error = "restored files but could not remove recovery journal";
        return false;
    }
    sync();
    DebugLog::info("disc installer: interrupted transaction recovery completed");
    return true;
}

bool installOne(const std::string &staged, const std::string &target, unsigned mode,
                std::string &error) {
    return publishFile(staged, target, mode, error);
}

} // namespace

DiscCoreInstaller::DiscCoreInstaller() {
    std::string recoveryError;
    if (!recoverInterruptedInstall(recoveryError)) {
        recoveryBlocked_ = true;
        DebugLog::error("disc installer: startup recovery failed; package actions are disabled");
        snapshot_ = {State::Failed, "Disc package recovery needs attention: " + recoveryError, 0};
    }
    lookupPending_ = !recoveryBlocked_;
    worker_ = std::thread(&DiscCoreInstaller::workerLoop, this);
}

DiscCoreInstaller::~DiscCoreInstaller() {
    cancel_.store(true);
    { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; }
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

bool DiscCoreInstaller::start() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (recoveryBlocked_ || pending_ || snapshot_.state == State::Downloading || snapshot_.state == State::Verifying ||
            snapshot_.state == State::Installing) return false;
        cancel_.store(false);
        pending_ = true;
        snapshot_ = {State::Downloading, "Preparing download…", 0};
    }
    DebugLog::info("disc installer: package installation requested");
    wake_.notify_one();
    return true;
}

std::string DiscCoreInstaller::latestVersion() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return latestVersion_;
}

void DiscCoreInstaller::lookupLatest() {
    { std::lock_guard<std::mutex> lock(mutex_); lookupPending_ = true; }
    wake_.notify_one();
}

void DiscCoreInstaller::cancel() {
    if (busy()) DebugLog::info("disc installer: cancellation requested");
    cancel_.store(true);
}

DiscCoreInstaller::Snapshot DiscCoreInstaller::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

bool DiscCoreInstaller::busy() const {
    const State state = snapshot().state;
    return state == State::Downloading || state == State::Verifying || state == State::Installing;
}

bool DiscCoreInstaller::recoveryBlocked() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return recoveryBlocked_;
}

void DiscCoreInstaller::workerLoop() {
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || pending_ || lookupPending_; });
            if (stopping_) return;
            if (!pending_) {
                lookupPending_ = false;
                lock.unlock();
                DiscCorePackage::Latest latest;
                std::string lookupError;
                const bool found = DiscCorePackage::fetchLatest(latest, lookupError, cancel_);
                lock.lock();
                if (found) latestVersion_ = latest.version;
                DebugLog::info(found ? "disc installer: latest release is v" + latest.version
                                     : "disc installer: release lookup failed: " + safeLogDetail(lookupError));
                continue;
            }
            pending_ = false;
        }
        std::string error;
        const bool ok = installPackage(error);
        State finalState;
        State failedDuring;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (stopping_) return;
            failedDuring = snapshot_.state;
            finalState = ok ? State::Ready : cancel_.load() ? State::Cancelled : State::Failed;
            snapshot_.state = finalState;
            snapshot_.message = ok ? std::string("Disc package v") + latestVersion_ + " installed" :
                cancel_.load() ? "Download cancelled; installed files unchanged" : error;
        }
        std::string logLine = std::string("disc installer: operation ") + stateName(finalState);
        if (!ok) {
            logLine += std::string("; stage=") + stateName(failedDuring) +
                       "; category=" + errorCategory(error) +
                       "; detail=" + safeLogDetail(error);
        }
        DebugLog::write(ok ? DebugLog::Level::Info : finalState == State::Cancelled ? DebugLog::Level::Warning :
                        DebugLog::Level::Error, logLine);
    }
}

bool DiscCoreInstaller::installPackage(std::string &error) {
    if (!recoverInterruptedInstall(error)) return false;
    const std::string stagingParent = std::string(kData) + "/disc-install-staging";
    if (!ensureDir(std::string(kData)) || !ensureDir(stagingParent)) {
        error = "cannot create the disc package staging directory"; return false;
    }
    std::string pattern = stagingParent + "/run-XXXXXX";
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');
    char *made = mkdtemp(buffer.data());
    if (!made) { error = "cannot create temporary disc package directory"; return false; }
    const std::string stage(made);
    const std::string mainFile = stage + "/MiSTer-disc";
    const std::string zipFile = stage + "/Disc-Cores-MGLs.zip";
    {
    VerifiedDownloader downloader;
    auto setState = [this](State state, const std::string &message, uint64_t bytes) {
        bool changed;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            changed = snapshot_.state != state;
            snapshot_ = {state, message, bytes};
        }
        if (changed)
            DebugLog::info(std::string("disc installer: state=") + stateName(state));
    };
    setState(State::Downloading, "Looking up the latest version…", 0);
    DiscCorePackage::Latest latest;
    if (!DiscCorePackage::fetchLatest(latest, error, cancel_)) {
        if (!cancel_.load()) error = "download failed: " + error;
        goto cleanup;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        latestVersion_ = latest.version;
    }
    DebugLog::info("disc installer: downloading Physical-Disc Main binary v" + latest.version);
    DownloadResult result = downloader.fetch(latest.mainUrl, mainFile, 5u * 1024u * 1024u,
        120, cancel_, [&](uint64_t bytes) { setState(State::Downloading, "Downloading MiSTer-disc…", bytes); });
    if (!result.ok()) { error = result.error; goto cleanup; }
    DebugLog::info("disc installer: downloading PlayStation/Saturn MGL archive");
    result = downloader.fetch(latest.zipUrl, zipFile, 256u * 1024u, 60, cancel_,
        [&](uint64_t bytes) { setState(State::Downloading, "Downloading Disc MGLs…", bytes); });
    if (!result.ok()) { error = result.error; goto cleanup; }
    setState(State::Verifying, "Verifying official package…", 0);
    if (cancel_.load()) { error = "cancelled"; goto cleanup; }
    if (!UpdateFiles::isElf(mainFile) ||
        !UpdateFiles::sameHash(mainFile, latest.mainHash, error, &cancel_) ||
        !UpdateFiles::sameHash(zipFile, latest.zipHash, error, &cancel_)) {
        if (error.empty()) error = "downloaded package verification failed";
        goto cleanup;
    }
    DebugLog::info("disc installer: release checksums passed; extracting the two managed MGLs");
    if (!extractEntry(zipFile, "_Disc_Cores/PlayStation.mgl", stage + "/PlayStation.mgl", 16384, error) ||
        !extractEntry(zipFile, "_Disc_Cores/Saturn.mgl", stage + "/Saturn.mgl", 16384, error)) goto cleanup;
    setState(State::Installing, "Saving backups and installing…", 0);
    DebugLog::info("disc installer: creating backups and recovery journal");
    if (cancel_.load()) { error = "cancelled"; goto cleanup; }

    const std::string iniPath = std::string(kRoot) + "/MiSTer.ini";
    struct stat iniStat {};
    if (lstat(iniPath.c_str(), &iniStat) != 0 || !S_ISREG(iniStat.st_mode)) {
        error = "MiSTer.ini is missing or not a regular file; no files were changed";
        goto cleanup;
    }
    std::ifstream iniInput(iniPath.c_str(), std::ios::binary);
    if (!iniInput) { error = "cannot read MiSTer.ini; no files were changed"; goto cleanup; }
    const std::string ini((std::istreambuf_iterator<char>(iniInput)), std::istreambuf_iterator<char>());
    const std::string backupRoot = std::string(kData) + "/backups/disc-drive";
    const std::string stamp = std::to_string(time(nullptr)) + "-" + std::to_string(getpid());
    const std::string backupDir = backupRoot + "/" + stamp;
    const std::string iniBackupDir = backupRoot + "/mister-ini";
    if (!ensureDir(std::string(kData) + "/backups") || !ensureDir(backupRoot) ||
        !ensureDir(backupDir) || !ensureDir(iniBackupDir)) {
        error = "cannot create disc package backup directory"; goto cleanup;
    }
    pruneBackups(backupRoot);
    const std::string targets[] = {std::string(kRoot) + "/MiSTer-disc",
        std::string(kRoot) + "/_Disc_Cores/PlayStation.mgl",
        std::string(kRoot) + "/_Disc_Cores/Saturn.mgl"};
    const std::string sources[] = {mainFile, stage + "/PlayStation.mgl", stage + "/Saturn.mgl"};
    std::vector<bool> existed;
    std::vector<unsigned> fileModes;
    for (size_t i = 0; i < 3; ++i) {
        if (i == 0 && !ensureDir(std::string(kRoot) + "/_Disc_Cores")) {
            error = "cannot create _Disc_Cores"; goto cleanup;
        }
        struct stat st {};
        if (lstat(targets[i].c_str(), &st) == 0) {
            if (!S_ISREG(st.st_mode)) { error = "managed target is not a regular file: " + targets[i]; goto cleanup; }
            existed.push_back(true);
            fileModes.push_back(unsigned(st.st_mode & 0777));
            if (!UpdateFiles::copyFile(targets[i], backupDir + "/" +
                    (i == 0 ? "MiSTer-disc" : i == 1 ? "PlayStation.mgl" : "Saturn.mgl"),
                    fileModes.back(), error)) goto cleanup;
        } else if (errno == ENOENT) { existed.push_back(false); fileModes.push_back(0); }
        else { error = "cannot inspect managed target: " + targets[i]; goto cleanup; }
    }
    if (!SafeFileWrite::backupBeforeWrite(iniPath, iniBackupDir, 30)) {
        error = "cannot back up MiSTer.ini; no files were changed"; goto cleanup;
    }
    if (!UpdateFiles::copyFile(iniPath, backupDir + "/MiSTer.ini", unsigned(iniStat.st_mode & 0777), error))
        goto cleanup;
    // The journal must never outlive the backups it names.
    sync();
    {
        std::string journal = "backup=" + stamp + "\nfiles=";
        for (bool present : existed) journal.push_back(present ? '1' : '0');
        journal.push_back('\n');
        if (!writeJournal(std::string(kData) + "/disc-install-journal", journal, error)) {
            error += "; no files were changed";
            goto cleanup;
        }
    }
    size_t installed = 0;
    for (; installed < 3; ++installed) {
        const unsigned mode = installed == 0 ? 0755 : 0644;
        if (!installOne(sources[installed], targets[installed], mode, error)) break;
    }
    if (installed != 3 || !SafeFileWrite::atomicWrite(iniPath, replaceScopedMain(ini))) {
        if (installed == 3 && error.empty()) error = "cannot update scoped MiSTer.ini setting";
        std::string rollbackError;
        if (!recoverInterruptedInstall(rollbackError)) error += "; rollback failed: " + rollbackError;
        goto cleanup;
    }
    // Persist all installed files and MiSTer.ini before committing by deleting the journal.
    sync();
    if (unlink((std::string(kData) + "/disc-install-journal").c_str()) != 0) {
        error = "package installed, but recovery journal could not be removed";
        sync();
        goto cleanup;
    }
    sync();
    {
        DiscCorePackage::Record record;
        record.version = latest.version;
        std::string hashError;
        if (UpdateFiles::sha256(sources[0], record.mainHash, hashError, nullptr) &&
            UpdateFiles::sha256(sources[1], record.psxHash, hashError, nullptr) &&
            UpdateFiles::sha256(sources[2], record.saturnHash, hashError, nullptr))
            DiscCorePackage::saveRecord(record, hashError);
        if (!hashError.empty())
            DebugLog::warn("disc installer: package record not written: " + safeLogDetail(hashError));
    }
    rmdir(stage.c_str());
    return true;
    }

cleanup:
    unlink(mainFile.c_str()); unlink(zipFile.c_str());
    unlink((stage + "/PlayStation.mgl").c_str()); unlink((stage + "/Saturn.mgl").c_str());
    rmdir(stage.c_str());
    return false;
}
