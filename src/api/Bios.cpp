#include "api/Bios.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

#include <sys/stat.h>
#include <unistd.h>

#include "api/ApiLibrary.h"
#include "api/GameFiles.h"
#include "api/Hash.h"

namespace api {
namespace {

std::vector<std::string> split(const std::string &text, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    for (;;) {
        const size_t at = text.find(sep, start);
        out.push_back(text.substr(start, at == std::string::npos ? std::string::npos : at - start));
        if (at == std::string::npos) break;
        start = at + 1;
    }
    return out;
}

bool relativeFolder(const std::string &folder) {
    if (folder.empty() || folder[0] == '/') return false;
    for (const std::string &part : split(folder, '/')) if (part.empty() || !plainName(part, 60)) return false;
    return true;
}

bool hex32(const std::string &s) {
    return s.size() == 32 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

}  // namespace

bool parseBiosCatalog(const std::string &text, std::vector<BiosCatalogEntry> &out, std::string &error) {
    out.clear();
    std::istringstream in(text);
    std::string line;
    int number = 0;
    while (std::getline(in, line)) {
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> f = split(line, '\t');
        if (f.size() < 6) { error = "line " + std::to_string(number) + " has fewer than six columns"; return false; }
        BiosCatalogEntry e;
        e.systemName = f[0];
        e.name = f[1];
        e.folder = f[2];
        e.required = f[3] != "0";
        e.description = f[4];
        if (e.systemName.empty() || !plainName(e.name) || !relativeFolder(e.folder)) { error = "line " + std::to_string(number) + " has a bad system, file or folder"; return false; }
        if (!f[5].empty()) for (const std::string &v : split(f[5], ';')) {
            const std::vector<std::string> p = split(v, '|');
            if (p.size() != 3 || !hex32(p[2])) { error = "line " + std::to_string(number) + " has a bad version"; return false; }
            BiosVersion version;
            version.label = p[0];
            version.size = std::atoll(p[1].c_str());
            version.md5 = p[2];
            e.versions.push_back(version);
        }
        e.id = "b" + gameIdOf("bios|" + e.systemName + "|" + e.folder + "|" + e.name).substr(1);
        out.push_back(std::move(e));
    }
    return true;
}

BiosService::BiosService(std::shared_ptr<InstallSource> install, std::string catalogText, std::string backupDir)
    : install_(std::move(install)), catalogText_(std::move(catalogText)), backupDir_(std::move(backupDir)) {}

BiosService::~BiosService() {
    if (checker_.joinable()) checker_.join();
}

void BiosService::load() {
    if (loaded_) return;
    loaded_ = true;
    std::vector<BiosCatalogEntry> parsed;
    std::string error;
    if (!parseBiosCatalog(catalogText_, parsed, error)) return;
    for (BiosCatalogEntry &e : parsed) e.systemName = install_->systemNameFor(e.systemName);   // the id was made from the catalog's own key and stays
    entries_ = std::move(parsed);
}

bool BiosService::available() {
    std::lock_guard<std::mutex> lock(mutex_);
    load();
    return !entries_.empty();
}

std::vector<BiosCatalogEntry> BiosService::entries() {
    std::lock_guard<std::mutex> lock(mutex_);
    load();
    return entries_;
}

bool BiosService::find(const std::string &id, BiosCatalogEntry &out) {
    std::lock_guard<std::mutex> lock(mutex_);
    load();
    for (const BiosCatalogEntry &e : entries_) if (e.id == id) { out = e; return true; }
    return false;
}

bool BiosService::versionFor(const BiosCatalogEntry &entry, const std::string &md5, std::string &label) {
    for (const BiosVersion &v : entry.versions) if (v.md5 == md5) { label = v.label; return true; }
    return false;
}

std::string BiosService::pathOn(const BiosCatalogEntry &entry, const StorageInfo &storage) const {
    return storage.root + "/" + entry.folder + "/" + entry.name;
}

bool BiosService::preferredStorage(const BiosCatalogEntry &entry, StorageInfo &out) {
    const std::vector<StorageInfo> all = install_->storages();
    const StorageInfo *sd = nullptr;
    for (const StorageInfo &s : all) {
        if (!s.writable) continue;
        if (s.kind == "sd" && !sd) sd = &s;
        if (!install_->gameFolder(entry.systemName, s).empty()) { out = s; return true; }
    }
    if (!sd) return false;
    out = *sd;
    return true;
}

std::vector<std::string> BiosService::slots(const BiosCatalogEntry &entry) {
    std::vector<std::string> out;
    for (const StorageInfo &s : install_->storages()) if (s.writable) out.push_back(s.id);
    (void)entry;
    return out;
}

// A BIOS can sit on the SD card and on a USB drive. The MiSTer may read either one, so a copy that is wrong anywhere is what is reported (the first bad
// copy wins); otherwise the first good copy.
BiosStatus BiosService::compute(const BiosCatalogEntry &entry, bool useCache) {
    BiosStatus best;
    bool haveGood = false;
    for (const StorageInfo &s : install_->storages()) {
        const std::string path = pathOn(entry, s);
        struct stat st;
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
        BiosStatus status;
        status.size = (long long)st.st_size;
        status.storageId = s.id;
        status.path = path;
        bool sizeKnown = entry.versions.empty();
        for (const BiosVersion &v : entry.versions) if (v.size == status.size) sizeKnown = true;
        if (!sizeKnown) { status.state = "wrongSize"; return status; }
        std::string md5;
        bool cached = false;
        if (useCache) {
            std::lock_guard<std::mutex> lock(mutex_);
            const auto it = cache_.find(path);
            if (it != cache_.end() && it->second.size == status.size && it->second.mtime == (long long)st.st_mtime) { md5 = it->second.md5; cached = true; }
        }
        if (!cached) {
            if (!md5OfFile(path, md5)) { status.state = "unreadable"; return status; }
            std::lock_guard<std::mutex> lock(mutex_);
            cache_[path] = {status.size, (long long)st.st_mtime, md5};
        }
        if (entry.versions.empty()) status.state = "ok";   // a catalog line with no hashes: there is nothing to compare
        else {
            std::string label;
            if (versionFor(entry, md5, label)) { status.state = "ok"; status.matched = label; }
            else status.state = "unknownVersion";
        }
        if (status.state != "ok") return status;
        if (!haveGood) { best = status; haveGood = true; }
    }
    return best;
}

BiosStatus BiosService::statusOf(const BiosCatalogEntry &entry, bool useCache) { return compute(entry, useCache); }

void BiosService::forget(const std::string &path) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.erase(path);
}

bool BiosService::startCheck() {
    std::lock_guard<std::mutex> lock(checkMutex_);
    if (checking_ == 1) return false;
    if (checker_.joinable()) checker_.join();
    const std::vector<BiosCatalogEntry> list = entries();
    total_ = long(list.size());
    checked_ = 0;
    checking_ = 1;
    checker_ = std::thread([this, list] {
        for (const BiosCatalogEntry &e : list) {
            compute(e, false);
            ++checked_;
        }
        checking_ = 2;
    });
    return true;
}

BiosCheckState BiosService::checkState() {
    BiosCheckState s;
    s.phase = checking_ == 1 ? "running" : checking_ == 2 ? "done" : "idle";
    s.checked = checked_;
    s.total = total_;
    return s;
}

bool BiosService::backup(const BiosCatalogEntry &entry, const std::string &path, std::string &kept) {
    mkdir(backupDir_.c_str(), 0755);
    char stamp[32];
    const time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &t);
    kept = backupDir_ + "/" + entry.id + "-" + stamp + "-" + entry.name;
    for (int n = 2; exists(kept) && n < 100; ++n) kept = backupDir_ + "/" + entry.id + "-" + stamp + "-" + std::to_string(n) + "-" + entry.name;
    return copyFile(path, kept);
}

bool BiosService::removeFile(const BiosCatalogEntry &entry, std::string &error) {
    const BiosStatus status = compute(entry, true);
    if (status.path.empty()) { error = "missing"; return false; }
    std::string kept;
    if (!backup(entry, status.path, kept)) { error = "The backup copy could not be made, so the file was not deleted."; return false; }
    if (unlink(status.path.c_str()) != 0) { error = "The file could not be deleted."; return false; }
    std::lock_guard<std::mutex> lock(mutex_);
    cache_.erase(status.path);
    return true;
}

std::string BiosService::hintFor(const BiosCatalogEntry &entry, const std::string &state) {
    if (state == "ok") return std::string();
    if (state == "unknownVersion") return "This file is not one of the versions the check knows. If the game starts, you can ignore this.";
    if (state == "wrongSize") return "The file " + entry.name + " in the folder " + entry.folder + " has a size that no known version has. It may be damaged or cut off.";
    if (state == "unreadable") return "The file " + entry.name + " in the folder " + entry.folder + " cannot be read.";
    return "Put the file " + entry.name + " into the folder " + entry.folder + " on your SD card or a USB drive. You can use a card reader, FTP, SSH, a network share, or the API's upload. More on the files: https://takiiiiiiii.github.io/MiSTer_FPGA_BIOS_Checker/";
}

}  // namespace api
