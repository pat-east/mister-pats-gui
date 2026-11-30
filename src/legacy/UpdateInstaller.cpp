#include "UpdateInstaller.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <functional>
#include <sstream>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <utility>
#include <unistd.h>

#include "MainBinary.h"
#include "UpdateFiles.h"
#include "Version.h"

namespace {

const std::string kRoot = UpdateFiles::kRoot;
const std::string kLock = kRoot + "/.update-lock";

InstallResult result(InstallResult::Code code, const std::string &message,
                     std::vector<std::string> paths = {}) {
    InstallResult out;
    out.code = code;
    out.message = message;
    out.paths = std::move(paths);
    return out;
}

bool parseOwner(const std::string &owner, pid_t &pid, std::string &boot) {
    const size_t line = owner.find('\n');
    if (line == std::string::npos || owner.compare(0, 4, "pid=") != 0 ||
        owner.compare(line + 1, 5, "boot=") != 0) return false;
    const std::string pidText = owner.substr(4, line - 4);
    if (pidText.empty()) return false;
    for (char ch : pidText) if (ch < '0' || ch > '9') return false;
    const long number = std::strtol(pidText.c_str(), nullptr, 10);
    if (number <= 0 || number > 2147483647) return false;
    boot = owner.substr(line + 6);
    if (boot.size() != 37 || boot.back() != '\n') return false;
    for (size_t i = 0; i < 36; ++i)
        if (!((boot[i] >= '0' && boot[i] <= '9') ||
              (boot[i] >= 'a' && boot[i] <= 'f') || boot[i] == '-')) return false;
    boot.pop_back();
    pid = pid_t(number);
    return true;
}

class UpdateLock {
public:
    ~UpdateLock() {
        if (!owned_) return;
        unlink((kLock + "/owner").c_str());
        rmdir(kLock.c_str());
    }
    bool acquire(std::string &error) {
        const std::string boot = UpdateFiles::bootId();
        if (boot.empty()) { error = "cannot read boot ID"; return false; }
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (mkdir(kLock.c_str(), 0700) == 0) {
                owned_ = true;
                const std::string owner = "pid=" + std::to_string(getpid()) + "\nboot=" + boot + "\n";
                return UpdateFiles::writeExclusive(kLock + "/owner", owner, 0600, error);
            }
            if (errno != EEXIST) {
                error = "cannot create update lock: " + std::string(std::strerror(errno));
                return false;
            }
            struct stat st {};
            if (lstat(kLock.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
                error = "unsafe update lock: " + kLock;
                return false;
            }
            std::string owner;
            pid_t pid = 0;
            std::string oldBoot;
            if (!UpdateFiles::readLimited(kLock + "/owner", 200, owner) ||
                !parseOwner(owner, pid, oldBoot)) {
                error = "invalid update lock: " + kLock;
                return false;
            }
            if (oldBoot == boot && (kill(pid, 0) == 0 || errno == EPERM)) {
                error = "update already running";
                return false;
            }
            if (unlink((kLock + "/owner").c_str()) != 0 || rmdir(kLock.c_str()) != 0) {
                error = "cannot remove stale update lock: " + kLock;
                return false;
            }
        }
        error = "cannot acquire update lock";
        return false;
    }
private:
    bool owned_ = false;
};

class Stage {
public:
    ~Stage() {
        if (path_.empty()) return;
        unlink((path_ + "/library.so").c_str());
        unlink((path_ + "/disc-index.tsv").c_str());
        unlink((path_ + "/DISC-INDEX-SOURCE.txt").c_str());
        rmdir(path_.c_str());
    }
    bool create(std::string &error) {
        const std::string parent = kRoot + "/.update-staging";
        if (mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST) {
            error = "cannot create " + parent;
            return false;
        }
        struct stat st {};
        if (lstat(parent.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
            error = "unsafe staging directory: " + parent;
            return false;
        }
        std::string pattern = parent + "/run-XXXXXX";
        std::vector<char> buffer(pattern.begin(), pattern.end());
        buffer.push_back('\0');
        if (!mkdtemp(buffer.data())) { error = "cannot create update staging"; return false; }
        path_ = buffer.data();
        return true;
    }
    std::string library() const { return path_ + "/library.so"; }
    std::string discIndex() const { return path_ + "/disc-index.tsv"; }
    std::string discIndexSource() const { return path_ + "/DISC-INDEX-SOURCE.txt"; }
    std::string backupScript() const { return path_ + "/backup-mister-pat.sh"; }
    std::string restoreScript() const { return path_ + "/restore-mister-pat.sh"; }
private:
    std::string path_;
};

bool retryable(const DownloadResult &download) {
    return download.code == DownloadResult::Code::Network ||
           download.code == DownloadResult::Code::Timeout;
}

bool validDiscIndex(const std::string &path) {
    std::ifstream input(path.c_str(), std::ios::binary);
    if (!input) return false;
    std::string line;
    size_t entries = 0;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') return false;
        if (line.empty() || line[0] == '#') continue;
        const size_t first = line.find('\t');
        const size_t second = first == std::string::npos ? first : line.find('\t', first + 1);
        if (first == std::string::npos || second == std::string::npos ||
            line.find('\t', second + 1) != std::string::npos ||
            (line.compare(0, first, "PSX") != 0 && line.compare(0, first, "SATURN") != 0) ||
            second == first + 1 || second + 1 == line.size()) return false;
        if (++entries > 100000) return false;
    }
    return input.eof() && entries > 0;
}

// The MiSTer Main of the same release (MiSTer_gui), after the library is committed: since 0.9.1 every update brings the newest Main,
// whatever library version was already installed. Never fatal: the library is what the update promised, so a Main that could not be
// installed is reported in the message and can be retried in Settings -> System -> MiSTer Main. Returns the sentence to append.
std::string updateMain(const ReleaseCandidate &candidate, const VerifiedDownloader &downloader, std::atomic<bool> &cancel,
                       const std::function<void(uint64_t)> &progress) {
    const auto hash = candidate.hashes.find("MiSTer_gui");
    if (hash == candidate.hashes.end()) return std::string();
    MainBinary::Paths paths;
    paths.root = kRoot;
    const MainBinary::Result done = MainBinary::install(paths, candidate.tag, hash->second, downloader, cancel, progress);
    switch (done.code) {
        case MainBinary::Result::Code::Installed: return "; MiSTer Main updated";
        case MainBinary::Result::Code::AlreadyCurrent: return std::string();
        case MainBinary::Result::Code::Cancelled: return "; MiSTer Main not updated (stopped)";
        case MainBinary::Result::Code::Failed: break;
    }
    return "; MiSTer Main not updated (" + done.message + ") \xE2\x80\x94 try Settings > System > MiSTer Main";
}

} // namespace

InstallResult UpdateInstaller::install(const ReleaseCandidate &candidate,
                                       const VerifiedDownloader &downloader,
                                       std::atomic<bool> &cancel, const Progress &progress) {
    std::string error;
    UpdateLock lock;
    if (!lock.acquire(error)) return result(InstallResult::Code::RetryableError, error);
    struct stat st {};
    if (!UpdateFiles::regularFile(kRoot + "/MiSTer_gui") ||
        !UpdateFiles::regularFile(kRoot + "/mister-gui"))
        return result(InstallResult::Code::RepairRequired,
                      "loader or MiSTer main binary needs repair");
    UpdateFiles::LibrarySelection selection;
    if (!UpdateFiles::librarySelection(selection, error))
        return result(InstallResult::Code::RepairRequired, error);
    Version running;
    if (!parseVersion(kAppVersion, running) ||
        compareVersions(running, selection.selectedVersion) != 0)
        return result(InstallResult::Code::RepairRequired,
                      "running GUI differs from selected library; restart first");
    if (compareVersions(candidate.version, running) <= 0)
        return result(InstallResult::Code::RetryableError, "release is not newer");

    const std::string name = libraryName(candidate.version);
    const auto hash = candidate.hashes.find(name);
    if (hash == candidate.hashes.end())
        return result(InstallResult::Code::RepairRequired, "missing library hash");
    const std::string destination = kRoot + "/" + name;
    bool libraryAlreadyInstalled = false;
    if (lstat(destination.c_str(), &st) == 0) {
        if (!S_ISREG(st.st_mode) || !UpdateFiles::sameHash(destination, hash->second, error))
            return result(InstallResult::Code::RepairRequired,
                          error.empty() ? "installed library differs: " + destination : error,
                          {destination});
        libraryAlreadyInstalled = true;
    }
    if (!libraryAlreadyInstalled && errno != ENOENT)
        return result(InstallResult::Code::RepairRequired,
                      "cannot inspect " + destination, {destination});
    const auto indexHash = candidate.hashes.find("disc-index.tsv");
    const auto sourceHash = candidate.hashes.find("DISC-INDEX-SOURCE.txt");
    if (indexHash == candidate.hashes.end() || sourceHash == candidate.hashes.end())
        return result(InstallResult::Code::RepairRequired, "missing disc index or attribution hash");
    Stage stage;
    if (!stage.create(error)) return result(InstallResult::Code::RetryableError, error);
    const auto backupHash = candidate.hashes.find("backup-mister-pat.sh");
    const auto restoreHash = candidate.hashes.find("restore-mister-pat.sh");
    const bool hasBackupScripts = backupHash != candidate.hashes.end() &&
                                  restoreHash != candidate.hashes.end();
    if ((backupHash == candidate.hashes.end()) != (restoreHash == candidate.hashes.end()))
        return result(InstallResult::Code::RepairRequired, "incomplete backup script metadata");
    if (hasBackupScripts) {
        for (const auto &script : {std::pair<std::string, std::string>("backup-mister-pat.sh", stage.backupScript()),
                                   std::pair<std::string, std::string>("restore-mister-pat.sh", stage.restoreScript())}) {
            const std::string expectedHash = script.first == "backup-mister-pat.sh"
                                                 ? backupHash->second : restoreHash->second;
            const std::string url = "https://raw.githubusercontent.com/pat-east/mister-pats-gui/" +
                                    candidate.tag + "/tools/" + script.first;
            DownloadResult transfer = downloader.fetch(url, script.second, 16u * 1024u, 20, cancel, {});
            if (!transfer.ok() || !UpdateFiles::sameHash(script.second, expectedHash, error, &cancel))
                return result(cancel.load() ? InstallResult::Code::Cancelled
                                            : InstallResult::Code::RetryableError,
                              error.empty() ? transfer.error : error);
            std::ifstream input(script.second.c_str());
            std::string firstLine;
            std::getline(input, firstLine);
            if (firstLine != "#!/bin/sh")
                return result(InstallResult::Code::RetryableError, "invalid backup script");
        }
    }
    DownloadResult indexTransfer;
    for (int attempt = 0; attempt < 2; ++attempt) {
        indexTransfer = downloader.fetch(
            releaseAssetUrl(candidate.tag, "disc-index.tsv"), stage.discIndex(),
            2u * 1024u * 1024u, 30, cancel,
            [&](uint64_t bytes) {
                if (progress) progress(InstallStep::Downloading, bytes);
            });
        if (indexTransfer.ok() || !retryable(indexTransfer)) break;
    }
    if (!indexTransfer.ok())
        return result(indexTransfer.code == DownloadResult::Code::Cancelled
                          ? InstallResult::Code::Cancelled
                          : InstallResult::Code::RetryableError, indexTransfer.error);
    if (!validDiscIndex(stage.discIndex()) ||
        !UpdateFiles::sameHash(stage.discIndex(), indexHash->second, error, &cancel))
        return result(cancel.load() ? InstallResult::Code::Cancelled
                                    : InstallResult::Code::RetryableError,
                      error.empty() ? "invalid or unverifiable disc index" : error);
    DownloadResult sourceTransfer = downloader.fetch(
        releaseAssetUrl(candidate.tag, "DISC-INDEX-SOURCE.txt"), stage.discIndexSource(),
        16u * 1024u, 20, cancel, {});
    if (!sourceTransfer.ok() || !UpdateFiles::sameHash(stage.discIndexSource(), sourceHash->second,
                                                       error, &cancel))
        return result(cancel.load() ? InstallResult::Code::Cancelled
                                   : InstallResult::Code::RetryableError,
                      error.empty() ? sourceTransfer.error : error);
    if (cancel.load()) return result(InstallResult::Code::Cancelled, "cancelled");
    const auto installDiscAssets = [&]() {
        const std::string installedSource = std::string(kRoot) + "/DISC-INDEX-SOURCE.txt";
        const std::string sourceTemporary = installedSource + ".new-" + std::to_string(getpid());
        unlink(sourceTemporary.c_str());
        if (!UpdateFiles::copyFile(stage.discIndexSource(), sourceTemporary, 0644, error) ||
            !UpdateFiles::sameHash(sourceTemporary, sourceHash->second, error) ||
            rename(sourceTemporary.c_str(), installedSource.c_str()) != 0) {
            unlink(sourceTemporary.c_str());
            if (error.empty()) error = "cannot install disc index attribution";
            return false;
        }
        const std::string installedIndex = std::string(kRoot) + "/disc-index.tsv";
        const std::string indexTemporary = installedIndex + ".new-" + std::to_string(getpid());
        unlink(indexTemporary.c_str());
        if (!UpdateFiles::copyFile(stage.discIndex(), indexTemporary, 0644, error) ||
            !UpdateFiles::sameHash(indexTemporary, indexHash->second, error) ||
            rename(indexTemporary.c_str(), installedIndex.c_str()) != 0) {
            unlink(indexTemporary.c_str());
            if (error.empty()) error = "cannot install disc index";
            return false;
        }
        return true;
    };
    const auto installBackupScripts = [&]() {
        if (!hasBackupScripts) return true;
        const std::string tools = kRoot + "/tools";
        if (mkdir(tools.c_str(), 0755) != 0 && errno != EEXIST) {
            error = "cannot create tools directory";
            return false;
        }
        struct stat toolsStat {};
        if (lstat(tools.c_str(), &toolsStat) != 0 || !S_ISDIR(toolsStat.st_mode)) {
            error = "unsafe tools directory";
            return false;
        }
        for (const auto &script : {std::pair<std::string, std::string>("backup-mister-pat.sh", stage.backupScript()),
                                   std::pair<std::string, std::string>("restore-mister-pat.sh", stage.restoreScript())}) {
            const std::string destination = tools + "/" + script.first;
            const std::string temporary = destination + ".new-" + std::to_string(getpid());
            const std::string expectedHash = script.first == "backup-mister-pat.sh"
                                                 ? backupHash->second : restoreHash->second;
            unlink(temporary.c_str());
            if (!UpdateFiles::copyFile(script.second, temporary, 0755, error) ||
                !UpdateFiles::sameHash(temporary, expectedHash, error) ||
                rename(temporary.c_str(), destination.c_str()) != 0) {
                unlink(temporary.c_str());
                if (error.empty()) error = "cannot install " + script.first;
                return false;
            }
        }
        return true;
    };
    if (libraryAlreadyInstalled) {
        if (!installDiscAssets() || !installBackupScripts())
            return result(cancel.load() ? InstallResult::Code::Cancelled
                                        : InstallResult::Code::RetryableError, error);
        const std::string mainNote = updateMain(candidate, downloader, cancel, [&](uint64_t bytes) {
            if (progress) progress(InstallStep::Downloading, bytes);
        });
        return result(InstallResult::Code::Installed,
                      "v" + versionText(candidate.version) + " already installed; disc index refreshed" + mainNote +
                          (selection.pinned ? "; version pin remains active" : "; restart MiSTer"));
    }
    DownloadResult transfer;
    for (int attempt = 0; attempt < 2; ++attempt) {
        transfer = downloader.fetch(releaseAssetUrl(candidate.tag, name), stage.library(),
                                    64u * 1024u * 1024u, 120, cancel,
                                    [&](uint64_t bytes) {
                                        if (progress) progress(InstallStep::Downloading, bytes);
                                    });
        if (transfer.ok() || !retryable(transfer)) break;
    }
    if (!transfer.ok())
        return result(transfer.code == DownloadResult::Code::Cancelled
                          ? InstallResult::Code::Cancelled
                          : InstallResult::Code::RetryableError, transfer.error);
    if (progress) progress(InstallStep::Verifying, transfer.bytes);
    if (cancel.load()) return result(InstallResult::Code::Cancelled, "cancelled");
    if (!UpdateFiles::isElf(stage.library()) ||
        !UpdateFiles::sameHash(stage.library(), hash->second, error, &cancel))
        return result(cancel.load() ? InstallResult::Code::Cancelled
                                    : InstallResult::Code::RetryableError,
                      error.empty() ? "invalid GUI library" : error);
    struct statvfs space {};
    if (statvfs(kRoot.c_str(), &space) != 0 ||
        uint64_t(space.f_bavail) * uint64_t(space.f_frsize) < transfer.bytes + 1024u * 1024u)
        return result(InstallResult::Code::RetryableError, "not enough free space for GUI library");
    if (cancel.load()) return result(InstallResult::Code::Cancelled, "cancelled");
    const std::string temporary = destination + ".new-" + std::to_string(getpid());
    unlink(temporary.c_str());
    if (!UpdateFiles::copyFile(stage.library(), temporary, 0755, error) ||
        !UpdateFiles::sameHash(temporary, hash->second, error, &cancel)) {
        unlink(temporary.c_str());
        return result(cancel.load() ? InstallResult::Code::Cancelled
                                    : InstallResult::Code::RetryableError, error);
    }
    if (cancel.load()) { unlink(temporary.c_str()); return result(InstallResult::Code::Cancelled, "cancelled"); }
    if (progress) progress(InstallStep::Installing, transfer.bytes);
    // The sole commit is publishing an immutable, verified versioned library.
    if (lstat(destination.c_str(), &st) == 0 || errno != ENOENT) {
        unlink(temporary.c_str());
        return result(InstallResult::Code::RepairRequired,
                      "library name became occupied: " + destination, {destination});
    }
    if (!installDiscAssets() || !installBackupScripts()) {
        unlink(temporary.c_str());
        return result(cancel.load() ? InstallResult::Code::Cancelled
                                    : InstallResult::Code::RetryableError, error);
    }
    if (rename(temporary.c_str(), destination.c_str()) != 0) {
        unlink(temporary.c_str());
        return result(InstallResult::Code::RetryableError,
                      "cannot publish " + destination + ": " + std::strerror(errno));
    }
    sync();
    // The library is published; now the Main of the same release (see updateMain).
    const std::string mainNote = updateMain(candidate, downloader, cancel, [&](uint64_t bytes) {
        if (progress) progress(InstallStep::Downloading, bytes);
    });
    return result(InstallResult::Code::Installed,
                  "v" + versionText(candidate.version) + " installed" + mainNote +
                      (selection.pinned ? "; version pin remains active" : " — restart MiSTer"));
}

MainBinary::Result UpdateInstaller::installMain(const std::string &tag, const std::string &hash, const VerifiedDownloader &downloader,
                                                std::atomic<bool> &cancel, const std::function<void(uint64_t)> &progress) {
    std::string error;
    UpdateLock lock;
    if (!lock.acquire(error)) {
        MainBinary::Result r;
        r.message = "An update is already running";
        r.detail = error;
        return r;
    }
    MainBinary::Paths paths;
    paths.root = kRoot;
    return MainBinary::install(paths, tag, hash, downloader, cancel, progress);
}

bool UpdateInstaller::removeVersionPin(const Version &expectedSelected,
                                       const Version &expectedNewest, std::string &error) {
    UpdateLock lock;
    if (!lock.acquire(error)) return false;
    UpdateFiles::LibrarySelection selection;
    if (!UpdateFiles::librarySelection(selection, error)) return false;
    if (!selection.pinned || compareVersions(selection.selectedVersion, expectedSelected) != 0) {
        error = "version pin changed; review the startup selection";
        return false;
    }
    if (compareVersions(selection.newestVersion, expectedNewest) != 0) {
        error = "installed versions changed; review the restart destination";
        return false;
    }
    const std::string link = kRoot + "/mister-pats-gui.so";
    if (unlink(link.c_str()) != 0) {
        error = "cannot remove version pin: " + std::string(std::strerror(errno));
        return false;
    }
    sync();
    return true;
}
