#include "ExtraCoreInstaller.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <set>
#include <ftw.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "SafeFileWrite.h"
#include "UpdateFiles.h"
#include "VerifiedDownloader.h"

namespace extracores {
namespace {

constexpr const char *kRecordHeader = "mister-pat extra-core 1";

std::string join(const std::string &a, const std::string &b) { return a + "/" + b; }
std::string extrasDir(const std::string &root) { return join(root, "mister-pat/extras"); }

bool makeDirs(const std::string &path) {
    if (path.empty()) return false;
    std::string current;
    size_t i = 0;
    while (i <= path.size()) {
        size_t slash = path.find('/', i);
        if (slash == std::string::npos) slash = path.size();
        current = path.substr(0, slash);
        if (!current.empty()) {
            struct stat st {};
            if (stat(current.c_str(), &st) != 0) {
                if (mkdir(current.c_str(), 0755) != 0 && errno != EEXIST) return false;
            } else if (!S_ISDIR(st.st_mode)) {
                return false;
            }
        }
        i = slash + 1;
    }
    return true;
}

std::string parentOf(const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

// -1: missing; otherwise the size of a regular file; -2: there, and not a regular file (a link, a folder)
long long sizeOf(const std::string &path) {
    struct stat st {};
    if (lstat(path.c_str(), &st) != 0) return -1;
    if (!S_ISREG(st.st_mode)) return -2;
    return static_cast<long long>(st.st_size);
}

int removeVisitor(const char *path, const struct stat *, int, struct FTW *) { return remove(path); }
void removeTree(const std::string &path) {
    struct stat st {};
    if (lstat(path.c_str(), &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) { unlink(path.c_str()); return; }
    nftw(path.c_str(), removeVisitor, 16, FTW_DEPTH | FTW_PHYS);
}

struct Record {
    bool present = false;
    std::string version;
    std::vector<std::pair<std::string, std::string>> files;   // dest, sha256
    const std::string *hashOf(const std::string &dest) const {
        for (const auto &f : files)
            if (f.first == dest) return &f.second;
        return nullptr;
    }
};

bool hex64(const std::string &s) {
    if (s.size() != 64) return false;
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

Record readRecord(const std::string &path) {
    Record r;
    std::ifstream in(path);
    if (!in) return r;
    std::string line;
    if (!std::getline(in, line) || line != kRecordHeader) return r;
    r.present = true;
    while (std::getline(in, line)) {
        if (line.compare(0, 8, "version ") == 0) { r.version = line.substr(8); continue; }
        if (line.size() > 66 && hex64(line.substr(0, 64)) && line[64] == ' ' && line[65] == ' ') {
            const std::string dest = line.substr(66);
            if (validDestination(dest)) r.files.emplace_back(dest, line.substr(0, 64));
        }
    }
    return r;
}

bool writeRecord(const std::string &path, const Entry &entry) {
    std::ostringstream out;
    out << kRecordHeader << "\nid " << entry.id << "\nversion " << entry.version << "\n";
    for (const File &f : entry.files) out << f.sha256 << "  " << f.dest << "\n";
    return SafeFileWrite::atomicWrite(path, out.str());
}

// Hashes with a per-call cache; empty string when it cannot be read.
struct Hasher {
    const std::atomic<bool> *cancel;
    std::map<std::string, std::string> cache;
    std::string of(const std::string &path) {
        auto it = cache.find(path);
        if (it != cache.end()) return it->second;
        std::string hash, error;
        if (!UpdateFiles::sha256(path, hash, error, cancel)) hash.clear();
        return cache[path] = hash;
    }
};

FileState stateOf(const std::string &root, const File &f, Hasher &hasher) {
    const std::string path = join(root, f.dest);
    const long long size = sizeOf(path);
    if (size == -1) return FileState::Missing;
    if (size < 0 || static_cast<uint64_t>(size) != f.size) return FileState::Different;
    return hasher.of(path) == f.sha256 ? FileState::Identical : FileState::Different;
}

// Destinations that the records of the *other* entries list (shared files: Killer Instinct and Killer Instinct 2 share their core).
std::set<std::string> ownedByOthers(const std::string &root, const std::string &id) {
    std::set<std::string> dests;
    DIR *dir = opendir(extrasDir(root).c_str());
    if (!dir) return dests;
    while (const dirent *e = readdir(dir)) {
        const std::string name = e->d_name;
        if (name.empty() || name[0] == '.' || name == id) continue;
        const Record other = readRecord(join(extrasDir(root), name + "/INSTALLED"));
        for (const auto &f : other.files) dests.insert(f.first);
    }
    closedir(dir);
    return dests;
}

Result finish(Outcome o, const std::string &message) {
    Result r;
    r.outcome = o;
    r.message = message;
    return r;
}

}  // namespace

std::string recordPath(const std::string &root, const std::string &id) { return join(extrasDir(root), id + "/INSTALLED"); }
std::string stagePath(const std::string &root, const std::string &id) { return join(extrasDir(root), ".stage/" + id); }
std::string previousPath(const std::string &root, const std::string &id) { return join(extrasDir(root), id + "/previous"); }

Fetch defaultFetch() {
    return [](const File &file, const std::string &destination, const std::atomic<bool> &cancel,
              const std::function<void(uint64_t)> &progress, std::string &error) {
        VerifiedDownloader downloader;
        const DownloadResult r = downloader.fetch(file.url, destination, file.size + 1024, 300, cancel, progress);
        if (!r.ok()) error = r.error;
        return r.ok();
    };
}

Status inspect(const Entry &entry, const std::string &root, const std::atomic<bool> *cancel) {
    Status status;
    const Record record = readRecord(recordPath(root, entry.id));
    Hasher hasher{cancel, {}};

    size_t identical = 0, missing = 0, different = 0;
    for (const File &f : entry.files) {
        FileStatus fs;
        fs.dest = f.dest;
        fs.state = stateOf(root, f, hasher);
        status.files.push_back(fs);
        if (fs.state == FileState::Identical) ++identical;
        else if (fs.state == FileState::Missing) ++missing;
        else ++different;
    }

    if (record.present) {
        status.installedVersion = record.version;
        if (identical == entry.files.size()) { status.installation = Installation::Ready; return status; }
        // not the pinned version: is every file still what the record says (or gone because the pinned set differs)?
        bool untouched = true;
        for (const auto &rf : record.files) {
            const long long size = sizeOf(join(root, rf.first));
            if (size < 0 || hasher.of(join(root, rf.first)) != rf.second) { untouched = false; break; }
        }
        // a file the pinned version adds and that is not there yet is expected; one that differs from both is not
        for (const FileStatus &fs : status.files)
            if (fs.state == FileState::Different && !record.hashOf(fs.dest)) untouched = false;
        status.installation = untouched ? Installation::UpdateAvailable : Installation::Damaged;
        return status;
    }

    if (missing == entry.files.size()) status.installation = Installation::NotInstalled;
    else if (identical == entry.files.size()) status.installation = Installation::Adoptable;
    else if (different == 0) status.installation = Installation::Partial;
    else status.installation = Installation::Different;
    return status;
}

Result install(const Entry &entry, const Options &options) {
    const std::string &root = options.root;
    auto cancelled = [&] { return options.cancel && options.cancel->load(); };
    size_t total = entry.files.size();
    uint64_t fileSize = 0;
    auto report = [&](Phase p, size_t i, uint64_t b) { if (options.progress) options.progress(p, i, total, b, fileSize); };
    if (!options.fetch) return finish(Outcome::Failed, "no downloader");

    struct stat rootStat {};
    if (stat(root.c_str(), &rootStat) != 0 || !S_ISDIR(rootStat.st_mode)) return finish(Outcome::Failed, "the card is not there: " + root);

    report(Phase::Checking, 0, 0);
    const Record record = readRecord(recordPath(root, entry.id));
    Hasher hasher{options.cancel, {}};

    // what has to be written, and what is in the way
    std::vector<const File *> todo;
    std::vector<std::string> conflicts;
    for (const File &f : entry.files) {
        const FileState s = stateOf(root, f, hasher);
        if (cancelled()) return finish(Outcome::Cancelled, "cancelled before anything was changed");
        if (s == FileState::Identical) continue;
        todo.push_back(&f);
        if (s == FileState::Different) {
            const std::string path = join(root, f.dest);
            const std::string *recorded = record.hashOf(f.dest);
            const bool ours = recorded && sizeOf(path) >= 0 && hasher.of(path) == *recorded;
            if (!ours) conflicts.push_back(f.dest);
        }
    }
    if (!conflicts.empty() && !options.replaceDifferent) {
        Result r = finish(Outcome::Refused, "files are already there that this GUI did not install");
        r.conflicts = conflicts;
        return r;
    }

    total = todo.size();
    if (!todo.empty()) {
        uint64_t need = 1024 * 1024;
        for (const File *f : todo) need += f->size * 2;
        uint64_t freeBytes = options.minFreeBytes;
        if (!freeBytes) {
            struct statvfs vfs {};
            if (statvfs(root.c_str(), &vfs) == 0) freeBytes = static_cast<uint64_t>(vfs.f_bavail) * vfs.f_frsize;
        }
        if (freeBytes < need) return finish(Outcome::Refused, "the card does not have enough free space");

        // ---- download and verify into the staging folder
        const std::string stage = stagePath(root, entry.id);
        removeTree(stage);
        if (!makeDirs(stage)) return finish(Outcome::Failed, "cannot create the staging folder");
        const std::atomic<bool> never{false};
        for (size_t i = 0; i < todo.size(); ++i) {
            const File &f = *todo[i];
            fileSize = f.size;
            const std::string part = join(stage, std::to_string(i) + ".part");
            report(Phase::Downloading, i, 0);
            std::string error;
            const std::atomic<bool> &flag = options.cancel ? *options.cancel : never;
            const bool ok = options.fetch(f, part, flag, [&](uint64_t bytes) { report(Phase::Downloading, i, bytes); }, error);
            if (cancelled()) { removeTree(stage); return finish(Outcome::Cancelled, "cancelled before anything was changed"); }
            if (!ok) { removeTree(stage); return finish(Outcome::Failed, "download failed: " + (error.empty() ? f.dest : error)); }
            report(Phase::Verifying, i, 0);
            if (sizeOf(part) != static_cast<long long>(f.size)) { removeTree(stage); return finish(Outcome::Failed, "wrong size: " + f.dest); }
            std::string hash, hashError;
            if (!UpdateFiles::sha256(part, hash, hashError, options.cancel)) {
                removeTree(stage);
                return cancelled() ? finish(Outcome::Cancelled, "cancelled before anything was changed") : finish(Outcome::Failed, hashError);
            }
            if (hash != f.sha256) { removeTree(stage); return finish(Outcome::Failed, "checksum differs: " + f.dest); }
        }
        if (cancelled()) { removeTree(stage); return finish(Outcome::Cancelled, "cancelled before anything was changed"); }

        // ---- the card is touched from here on: no cancel. Old file out first, then the new one in.
        const std::string previous = previousPath(root, entry.id);
        for (size_t i = 0; i < todo.size(); ++i) {
            const File &f = *todo[i];
            report(Phase::Installing, i, 0);
            const std::string path = join(root, f.dest);
            if (!makeDirs(parentOf(path))) { removeTree(stage); return finish(Outcome::Failed, "cannot create the folder of " + f.dest); }
            if (sizeOf(path) >= 0) {
                std::string copyError;
                const std::string keep = join(previous, f.dest);
                if (!makeDirs(parentOf(keep))) { removeTree(stage); return finish(Outcome::Failed, "cannot keep the old " + f.dest); }
                unlink(keep.c_str());
                if (!UpdateFiles::copyFile(path, keep, 0644, copyError)) { removeTree(stage); return finish(Outcome::Failed, "cannot keep the old " + f.dest); }
            }
            if (unlink(path.c_str()) != 0 && errno != ENOENT) { removeTree(stage); return finish(Outcome::Failed, "cannot replace " + f.dest); }
            if (rename(join(stage, std::to_string(i) + ".part").c_str(), path.c_str()) != 0) {
                removeTree(stage);
                return finish(Outcome::Failed, "cannot write " + f.dest);
            }
        }
        removeTree(stage);
    }

    // files of the version before that this one does not have (only if still as recorded, and no other entry uses them)
    const std::set<std::string> others = ownedByOthers(root, entry.id);
    for (const auto &rf : record.files) {
        if (others.count(rf.first)) continue;
        bool stillListed = false;
        for (const File &f : entry.files) if (f.dest == rf.first) stillListed = true;
        if (stillListed) continue;
        const std::string path = join(root, rf.first);
        if (sizeOf(path) >= 0 && hasher.of(path) == rf.second) {
            const std::string keep = join(previousPath(root, entry.id), rf.first);
            std::string copyError;
            if (makeDirs(parentOf(keep))) UpdateFiles::copyFile(path, keep, 0644, copyError);
            unlink(path.c_str());
        }
    }

    // the record last: it only ever describes what is really there
    if (!writeRecord(recordPath(root, entry.id), entry)) return finish(Outcome::Failed, "the files are in place, but the record could not be written");
    sync();
    return finish(Outcome::Ok, todo.empty() ? "the files that were already there are now managed by this GUI" : "installed");
}

Result uninstall(const Entry &entry, const std::string &root) {
    const Record record = readRecord(recordPath(root, entry.id));
    if (!record.present) return finish(Outcome::Refused, "this core was not installed by this GUI");
    Result result = finish(Outcome::Ok, "removed");
    Hasher hasher{nullptr, {}};
    const std::set<std::string> others = ownedByOthers(root, entry.id);
    for (const auto &rf : record.files) {
        const std::string path = join(root, rf.first);
        const long long size = sizeOf(path);
        if (size == -1) continue;
        if (others.count(rf.first)) { result.shared.push_back(rf.first); continue; }
        // as installed: the recorded file, or the pinned one (a sibling entry may have updated a shared file since)
        std::string pinned;
        for (const File &f : entry.files) if (f.dest == rf.first) pinned = f.sha256;
        const std::string now = size >= 0 ? hasher.of(path) : std::string();
        if (size >= 0 && (now == rf.second || (!pinned.empty() && now == pinned))) unlink(path.c_str());
        else result.kept.push_back(rf.first);
    }
    // the record folder (record, previous generation) is the GUI's own
    removeTree(join(extrasDir(root), entry.id));
    removeTree(stagePath(root, entry.id));
    sync();
    return result;
}

// ---- Worker

ExtraCoreInstaller::ExtraCoreInstaller(std::string root, Fetch fetch, const std::vector<Entry> *catalog)
    : root_(std::move(root)), fetch_(std::move(fetch)), catalog_(catalog ? catalog : &builtInCatalog()) {}

ExtraCoreInstaller::~ExtraCoreInstaller() {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
}

bool ExtraCoreInstaller::requestInspection(const std::string &id) { return begin(Task::Inspect, id, false); }
bool ExtraCoreInstaller::startInstall(const std::string &id, bool replace) { return begin(Task::Install, id, replace); }
bool ExtraCoreInstaller::startUninstall(const std::string &id) { return begin(Task::Uninstall, id, false); }
void ExtraCoreInstaller::cancel() { cancel_ = true; }

ExtraCoreInstaller::Snapshot ExtraCoreInstaller::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

bool ExtraCoreInstaller::statusOf(const std::string &id, Status &out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = statuses_.find(id);
    if (it == statuses_.end()) return false;
    out = it->second;
    return true;
}

bool ExtraCoreInstaller::begin(Task task, const std::string &id, bool replace) {
    const Entry *found = nullptr;
    for (const Entry &e : *catalog_) if (e.id == id) found = &e;
    if (!found) return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (snapshot_.state == State::Working) return false;
        snapshot_ = Snapshot();
        snapshot_.task = task;
        snapshot_.state = State::Working;
        snapshot_.entryId = id;
        snapshot_.fileCount = found->files.size();
    }
    if (worker_.joinable()) worker_.join();   // the previous task has ended (state is not Working)
    cancel_ = false;
    worker_ = std::thread([this, task, entry = *found, replace] { run(task, entry, replace); });
    return true;
}

void ExtraCoreInstaller::run(Task task, Entry entry, bool replace) {
    Result result;
    if (task == Task::Install) {
        Options options;
        options.root = root_;
        options.replaceDifferent = replace;
        options.fetch = fetch_;
        options.cancel = &cancel_;
        options.progress = [this](Phase phase, size_t index, size_t count, uint64_t bytes, uint64_t fileSize) {
            std::lock_guard<std::mutex> lock(mutex_);
            snapshot_.phase = phase;
            snapshot_.fileIndex = index;
            snapshot_.fileCount = count;
            snapshot_.bytes = bytes;
            snapshot_.fileBytes = fileSize;
        };
        result = install(entry, options);
    } else if (task == Task::Uninstall) {
        result = uninstall(entry, root_);
    } else {
        result = finish(Outcome::Ok, "checked");
    }
    // the status after the task (an inspection is also what a finished install needs to show)
    const Status status = inspect(entry, root_, nullptr);
    std::lock_guard<std::mutex> lock(mutex_);
    statuses_[entry.id] = status;
    snapshot_.result = result;
    snapshot_.state = result.outcome == Outcome::Ok ? State::Done
                      : result.outcome == Outcome::Cancelled ? State::Cancelled
                      : result.outcome == Outcome::Refused ? State::Refused : State::Failed;
}

}  // namespace extracores
