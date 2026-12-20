#include "api/Uploads.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <set>
#include <sstream>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include "api/ApiLibrary.h"
#include "api/GameFiles.h"
#include "api/Portable.h"

namespace api {
namespace {

constexpr double kPauseAfter = 15 * 60;
constexpr double kDiscardAfter = 24 * 3600;
constexpr double kKeepFinished = 3600;

Outcome fail(int status, const std::string &code, const std::string &title, const std::string &detail = std::string(), const std::string &extra = std::string()) {
    Outcome o;
    o.status = status;
    o.code = code;
    o.title = title;
    o.detail = detail;
    o.extra = extra;
    return o;
}

long long freeBytesOf(const std::string &path) {
    struct statvfs v;
    if (statvfs(path.c_str(), &v) != 0) return -1;
    return (long long)v.f_bavail * (long long)v.f_frsize;
}

bool makeFolder(const std::string &path) {
    if (isDirectory(path)) return true;
    return mkdir(path.c_str(), 0755) == 0;
}

// The extensions a disc game's folder may hold besides the system's own.
const std::set<std::string> &discExtras() {
    static const std::set<std::string> s = {".cue", ".bin", ".iso", ".img", ".chd", ".mds", ".mdf", ".ccd", ".sub", ".gdi", ".m3u", ".toc", ".wav"};
    return s;
}

std::string fileText(const std::string &path) {
    std::ifstream in(path);
    std::ostringstream all;
    all << in.rdbuf();
    return all.str();
}

}  // namespace

UploadManager::UploadManager(std::shared_ptr<InstallSource> install, std::shared_ptr<BiosService> bios, std::string stateDir, std::function<double()> wallClock)
    : install_(std::move(install)), bios_(std::move(bios)), dir_(std::move(stateDir)), clock_(std::move(wallClock)) {
    if (!clock_) clock_ = [] { return double(std::time(nullptr)); };
    load();
}

double UploadManager::now() const { return clock_(); }

std::string UploadManager::phaseOf(const Record &r) const {
    if (r.info.phase == "done" || r.info.phase == "failed") return r.info.phase;
    return now() - r.touched > kPauseAfter && !r.receiving ? "paused" : "receiving";
}

UploadInfo UploadManager::infoOf(const Record &r) const {
    UploadInfo i = r.info;
    i.phase = phaseOf(r);
    return i;
}

void UploadManager::save(const Record &r) const {
    if (dir_.empty()) return;
    mkdir(dir_.c_str(), 0755);
    std::ostringstream o;
    o << "id=" << r.info.id << "\nkind=" << r.info.kind << "\nsystem=" << r.info.systemName << "\nstorage=" << r.info.storageId << "\nfolder=" << r.info.folder
      << "\nname=" << r.info.name << "\nbios=" << r.info.biosId << "\nsize=" << r.info.sizeBytes << "\nsha256=" << r.sha256 << "\nreplace=" << r.replace
      << "\nunknown=" << r.acceptUnknown << "\nroot=" << r.root << "\npart=" << r.partPath << "\nfinal=" << r.finalPath << "\ntouched=" << long(r.touched)
      << "\ngame=" << r.info.gamePath << "\n";
    const std::string path = dir_ + "/" + r.info.id + ".upload", tmp = path + ".new";
    std::ofstream out(tmp, std::ios::trunc);
    out << o.str();
    out.close();
    if (!out || std::rename(tmp.c_str(), path.c_str()) != 0) unlink(tmp.c_str());
}

void UploadManager::erase(const std::string &id) {
    if (!dir_.empty()) unlink((dir_ + "/" + id + ".upload").c_str());
}

void UploadManager::load() {
    if (dir_.empty()) return;
    DIR *d = opendir(dir_.c_str());
    if (!d) return;
    std::vector<std::string> files;
    while (const dirent *e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.size() > 7 && n.compare(n.size() - 7, 7, ".upload") == 0) files.push_back(dir_ + "/" + n);
    }
    closedir(d);
    for (const std::string &file : files) {
        std::map<std::string, std::string> kv;
        std::istringstream in(fileText(file));
        std::string line;
        while (std::getline(in, line)) { const size_t eq = line.find('='); if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 1); }
        std::unique_ptr<Record> r(new Record);
        r->info.id = kv["id"]; r->info.kind = kv["kind"]; r->info.systemName = kv["system"]; r->info.storageId = kv["storage"]; r->info.folder = kv["folder"];
        r->info.name = kv["name"]; r->info.biosId = kv["bios"]; r->info.sizeBytes = std::atoll(kv["size"].c_str()); r->sha256 = kv["sha256"];
        r->replace = kv["replace"] == "1"; r->acceptUnknown = kv["unknown"] == "1"; r->root = kv["root"]; r->partPath = kv["part"]; r->finalPath = kv["final"];
        r->touched = double(std::atol(kv["touched"].c_str())); r->info.gamePath = kv["game"];
        struct stat st;
        if (r->info.id.empty() || r->partPath.empty() || stat(r->partPath.c_str(), &st) != 0) { unlink(file.c_str()); continue; }
        r->info.offset = (long long)st.st_size;
        const std::string id = r->info.id;
        records_[id] = std::move(r);
    }
}

void UploadManager::expire() {
    std::vector<std::string> gone;
    for (auto &p : records_) {
        Record &r = *p.second;
        if (r.receiving) continue;
        const bool finished = r.info.phase == "done" || r.info.phase == "failed";
        if (finished ? now() - r.finished > kKeepFinished : now() - r.touched > kDiscardAfter) gone.push_back(p.first);
    }
    for (const std::string &id : gone) {
        Record &r = *records_[id];
        if (r.info.phase != "done" && r.info.phase != "failed") unlink(r.partPath.c_str());
        erase(id);
        records_.erase(id);
    }
}

bool UploadManager::running() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto &p : records_) if (p.second->info.phase != "done" && p.second->info.phase != "failed" && (p.second->receiving || now() - p.second->touched <= kPauseAfter)) return true;
    return false;
}

Outcome UploadManager::create(const UploadRequest &q, const DeviceBusy &busy, UploadInfo &out) {
    std::lock_guard<std::mutex> lock(mutex_);
    expire();
    if (q.sizeBytes < 1) return fail(400, "invalid_request", "The request is not valid", "sizeBytes must be at least 1.");
    if (!q.sha256.empty() && (q.sha256.size() != 64 || q.sha256.find_first_not_of("0123456789abcdef") != std::string::npos))
        return fail(400, "invalid_request", "The request is not valid", "sha256 must be 64 lowercase hex digits.");
    if (busy.discBackup || busy.scan) return fail(409, "busy", "The device is busy", busy.discBackup ? "A disc backup is running." : "A library scan is running.");
    for (auto &p : records_) {
        const Record &r = *p.second;
        if (r.info.phase != "done" && r.info.phase != "failed" && (r.receiving || now() - r.touched <= kPauseAfter))
            return fail(409, "busy", "Another upload is running", "Finish or cancel upload " + r.info.id + " first.");
    }

    std::unique_ptr<Record> rec(new Record);
    rec->info.kind = q.kind;
    rec->info.sizeBytes = q.sizeBytes;
    rec->sha256 = q.sha256;
    rec->replace = q.replace;
    rec->acceptUnknown = q.acceptUnknown;

    StorageInfo storage;
    std::string folderPath, fileName;
    if (q.kind == "bios") {
        BiosCatalogEntry entry;
        if (!bios_ || !bios_->find(q.biosId, entry)) return fail(404, "not_found", "There is no such BIOS entry");
        bool found = false;
        if (q.storageId.empty()) found = bios_->preferredStorage(entry, storage);
        else for (const StorageInfo &s : install_->storages()) if (s.id == q.storageId) { storage = s; found = true; }
        if (!found) return fail(404, "not_found", q.storageId.empty() ? "There is no device to put the file on" : "There is no such storage device");
        if (!storage.writable) return fail(400, "invalid_request", "The request is not valid", "The device is not writable.");
        // The slot's folders are made one level at a time below the device's root; nothing else is created.
        folderPath = storage.root;
        size_t start = 0;
        while (start <= entry.folder.size()) {
            const size_t slash = entry.folder.find('/', start);
            const std::string part = entry.folder.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            folderPath += "/" + part;
            if (!makeFolder(folderPath)) return fail(500, "internal", "The folder could not be made");
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        fileName = entry.name;
        rec->info.biosId = entry.id;
        rec->info.systemName = entry.systemName;
        rec->info.name = entry.name;
        rec->info.storageId = storage.id;
        rec->finalPath = folderPath + "/" + fileName;
        if (exists(rec->finalPath) && !q.replace) return fail(409, "exists", "The BIOS file is already there", "Send replace: true to replace it; the old file is kept in a backup folder first.");
    } else {
        std::string system;
        for (const std::string &name : install_->systemNames()) if (systemIdOf(name) == q.systemName) system = name;
        if (system.empty()) return fail(404, "not_found", "There is no such system");
        bool found = false;
        for (const StorageInfo &s : install_->storages()) if (s.id == q.storageId) { storage = s; found = true; }
        if (!found) return fail(404, "not_found", "There is no such storage device");
        if (!storage.writable) return fail(400, "invalid_request", "The request is not valid", "The device is not writable.");
        const std::string base = install_->gameFolder(system, storage);
        if (base.empty()) return fail(404, "no_game_folder", "The system has no game folder on this device", "Pick another device, or make the folder on the card first.");
        if (!plainName(q.name)) return fail(400, "invalid_request", "The request is not valid", "name is not a plain file name.");
        if (!q.folder.empty() && !plainName(q.folder, 120)) return fail(400, "invalid_request", "The request is not valid", "folder is not a plain folder name.");
        const std::string ext = extensionOf(q.name);
        bool allowed = false;
        for (const std::string &e : install_->extensions(system)) if (e == ext) allowed = true;
        if (install_->discBased(system) && discExtras().count(ext)) allowed = true;
        if (!allowed) return fail(400, "invalid_request", "The request is not valid", "The system does not use files with the extension " + (ext.empty() ? std::string("(none)") : ext) + ".");
        if (install_->discBased(system) && busy.coreRunning && !busy.runningPath.empty() && busy.runningPath.compare(0, storage.root.size() + 1, storage.root + "/") == 0)
            return fail(409, "in_use", "A disc game runs from this device", "Loading it from the same device would stutter and the upload could fail. Wait until the game is closed.");
        folderPath = base;
        if (!q.folder.empty()) {
            folderPath += "/" + q.folder;
            if (!makeFolder(folderPath)) return fail(500, "internal", "The folder could not be made");
        }
        fileName = q.name;
        rec->info.systemName = system;
        rec->info.folder = q.folder;
        rec->info.name = q.name;
        rec->info.storageId = storage.id;
        rec->finalPath = folderPath + "/" + fileName;
        if (exists(rec->finalPath)) return fail(409, "exists", "The file is already there", "Nothing is overwritten. Rename or delete the existing game first.");
    }
    rec->root = storage.root;
    rec->partPath = rec->finalPath + ".part";
    const long long free = freeBytesOf(folderPath);
    if (free >= 0 && free < q.sizeBytes + kSpaceReserve)
        return fail(507, "no_space", "The device is too full", "The file needs " + std::to_string(q.sizeBytes) + " bytes and the device has " + std::to_string(free) + " free (a reserve is kept).",
                    "\"neededBytes\":" + std::to_string(q.sizeBytes + kSpaceReserve) + ",\"freeBytes\":" + std::to_string(free));

    const int fd = open(rec->partPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return fail(500, "internal", "The temporary file could not be made");
    close(fd);

    char id[40];
    std::snprintf(id, sizeof id, "u%08lx%04x", (unsigned long)std::time(nullptr), (counter_++ * 2654435761u) & 0xffff);
    rec->info.id = id;
    rec->info.phase = "receiving";
    rec->touched = now();
    save(*rec);
    out = infoOf(*rec);
    records_[rec->info.id] = std::move(rec);
    return Outcome();
}

bool UploadManager::get(const std::string &id, UploadInfo &out) {
    std::lock_guard<std::mutex> lock(mutex_);
    expire();
    const auto it = records_.find(id);
    if (it == records_.end()) return false;
    Record &r = *it->second;
    if (!r.receiving && r.info.phase != "done" && r.info.phase != "failed") {
        struct stat st;
        if (stat(r.partPath.c_str(), &st) == 0) r.info.offset = (long long)st.st_size;
    }
    out = infoOf(r);
    return true;
}

std::vector<UploadInfo> UploadManager::list() {
    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        expire();
        for (auto &p : records_) ids.push_back(p.first);
    }
    std::vector<UploadInfo> out;
    for (const std::string &id : ids) { UploadInfo i; if (get(id, i)) out.push_back(i); }
    return out;
}

int UploadManager::cancel(const std::string &id) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = records_.find(id);
    if (it == records_.end()) return 1;
    if (it->second->receiving) return 2;
    Record &r = *it->second;
    if (r.info.phase != "done" && r.info.phase != "failed") unlink(r.partPath.c_str());
    erase(id);
    records_.erase(it);
    return 0;
}

Outcome UploadManager::finish(Record &r, int fd) {
    // Everything is on disk: flush, check, give the file its name.
    fdatasync(fd);
    close(fd);
    auto drop = [&](const Outcome &o) {
        unlink(r.partPath.c_str());
        r.info.phase = "failed";
        r.info.detail = o.title;
        r.finished = now();
        erase(r.info.id);
        return o;
    };
    std::string sha, md5;
    const bool wantSha = !r.sha256.empty(), wantMd5 = r.info.kind == "bios";
    const bool live = r.hashedTo == r.info.sizeBytes;
    if (wantSha) { if (live && r.sha) sha = r.sha->finish(); else if (!sha256OfFile(r.partPath, sha)) return drop(fail(500, "internal", "The file could not be read back")); }
    if (wantMd5) { if (live && r.md5) md5 = r.md5->finish(); else if (!md5OfFile(r.partPath, md5)) return drop(fail(500, "internal", "The file could not be read back")); }
    r.sha.reset();
    r.md5.reset();
    if (wantSha && sha != r.sha256) return drop(fail(422, "checksum_mismatch", "The file is not the one announced", "Its SHA-256 differs from the one given. The file was deleted."));

    if (wantMd5) {
        BiosCatalogEntry entry;
        if (!bios_ || !bios_->find(r.info.biosId, entry)) return drop(fail(404, "not_found", "There is no such BIOS entry"));
        std::string label;
        if (!BiosService::versionFor(entry, md5, label) && !entry.versions.empty() && !r.acceptUnknown)
            return drop(fail(422, "bios_unknown", "This is not a version of the BIOS the check knows", "The file was deleted. If it is an open-source or patched BIOS, send the upload again with acceptUnknown: true."));
        if (exists(r.finalPath)) {
            if (!r.replace) return drop(fail(409, "exists", "The BIOS file is already there"));
            std::string kept;
            if (!bios_->backup(entry, r.finalPath, kept)) return drop(fail(500, "internal", "The old file could not be kept, so it was not replaced"));
        }
    } else if (exists(r.finalPath)) {
        return drop(fail(409, "exists", "The file appeared in the meantime", "Nothing is overwritten."));
    }
    if (std::rename(r.partPath.c_str(), r.finalPath.c_str()) != 0) return drop(fail(500, "internal", "The file could not be given its name"));
    if (bios_ && r.info.kind == "bios") bios_->forget(r.finalPath);

    r.info.phase = "done";
    r.finished = now();
    if (r.info.kind == "game") {
        // The game is the folder for a disc game, else the file.
        const std::string folderPath = dirName(r.finalPath);
        r.info.gamePath = (install_->discBased(r.info.systemName) && !r.info.folder.empty()) ? folderPath : r.finalPath;
        install_->gameAdded(r.info.systemName, r.info.gamePath);
    }
    erase(r.info.id);
    if (onChanged) onChanged();
    return Outcome();
}

Outcome UploadManager::receive(const std::string &id, long long offset, long long contentLength, bool slow, const BodyStream &stream, UploadInfo &out) {
    Record *rec = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = records_.find(id);
        if (it == records_.end()) return fail(404, "not_found", "There is no such upload");
        rec = it->second.get();
        if (rec->info.phase == "done" || rec->info.phase == "failed") return fail(409, "not_open", "The upload is not open any more");
        if (rec->receiving) return fail(409, "busy", "A part of this upload is being received");
        rec->receiving = true;
    }
    Record &r = *rec;
    struct Release { UploadManager *m; Record *r; ~Release() { std::lock_guard<std::mutex> lock(m->mutex_); r->receiving = false; r->touched = m->now(); } } release{this, rec};

    struct stat st;
    const long long have = stat(r.partPath.c_str(), &st) == 0 ? (long long)st.st_size : 0;
    r.info.offset = have;
    if (offset != have) return fail(409, "offset_mismatch", "The offset is not the server's", "Send the next part from offset " + std::to_string(have) + ".", "\"offset\":" + std::to_string(have));
    if (contentLength < 1) return fail(400, "invalid_request", "The request is not valid", "Content-Length is missing or zero.");
    if (contentLength > kMaxChunk) return fail(413, "too_large", "The part is larger than 64 MiB");
    if (have + contentLength > r.info.sizeBytes) return fail(413, "too_large", "The part goes past the announced size", "The file is " + std::to_string(r.info.sizeBytes) + " bytes; " + std::to_string(have) + " are stored.");

    const int fd = open(r.partPath.c_str(), O_WRONLY | O_CLOEXEC);
    if (fd < 0) return fail(500, "internal", "The temporary file is gone");
    lseek(fd, (off_t)have, SEEK_SET);

    // Hashing runs along; a context from an earlier part is only good when this part continues exactly where it stopped.
    const bool wantSha = !r.sha256.empty(), wantMd5 = r.info.kind == "bios";
    if (r.hashedTo != have) { r.sha.reset(); r.md5.reset(); r.hashedTo = have == 0 ? 0 : -1; }
    if (have == 0) {
        r.hashedTo = 0;
        r.sha.reset(wantSha ? new Sha256 : nullptr);
        r.md5.reset(wantMd5 ? new Md5 : nullptr);
    }

    long long written = 0;
    bool noSpace = false, tooMuch = false, writeFailed = false;
    long long sinceNap = 0;
    const bool streamed = stream([&](const char *data, size_t size) {
        if (written + (long long)size > contentLength) { tooMuch = true; return false; }
        for (size_t done = 0; done < size;) {
            const ssize_t w = write(fd, data + done, size - done);
            if (w < 0) { if (errno == EINTR) continue; if (errno == ENOSPC || errno == EFBIG) noSpace = true; else writeFailed = true; return false; }
            done += size_t(w);
        }
        if (r.hashedTo >= 0) { if (r.sha) r.sha->update(data, size); if (r.md5) r.md5->update(data, size); }
        written += (long long)size;
        sinceNap += (long long)size;
        if (slow && sinceNap >= 256 * 1024) { sinceNap = 0; usleep(3000); }   // a running core gets the card's time first
        return true;
    });
    if (r.hashedTo >= 0) r.hashedTo = have + written;

    if (noSpace || writeFailed) {
        close(fd);
        unlink(r.partPath.c_str());
        std::lock_guard<std::mutex> lock(mutex_);
        r.info.phase = "failed";
        r.info.detail = noSpace ? "The device ran out of space." : "The file could not be written.";
        r.finished = now();
        erase(r.info.id);
        return noSpace ? fail(507, "no_space", "The device ran out of space while writing", "The temporary file was deleted.") : fail(500, "internal", "The file could not be written", "The temporary file was deleted.");
    }
    if (tooMuch) { fdatasync(fd); close(fd); return fail(400, "invalid_request", "The body is longer than Content-Length"); }
    const long long total = have + written;
    r.info.offset = total;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        r.touched = now();
    }
    if (!streamed || written < contentLength) {   // the client went away: what arrived stays, and a new request resumes from there
        fdatasync(fd);
        close(fd);
        out = infoOf(r);
        return fail(400, "incomplete", "The part did not arrive in full", "Ask for the offset and send the rest from there.", "\"offset\":" + std::to_string(total));
    }
    if (total < r.info.sizeBytes) {
        fdatasync(fd);
        close(fd);
        std::lock_guard<std::mutex> lock(mutex_);
        save(r);
        out = infoOf(r);
        return Outcome();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    const Outcome result = finish(r, fd);
    out = infoOf(r);
    return result;
}

}  // namespace api
