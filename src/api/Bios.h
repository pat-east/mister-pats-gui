#pragma once

// BIOS files (docs/API.md, "BIOS files: list, check, upload"): the catalog of what the cores want, and the state of each file on the devices.
// The catalog is data, a tab-separated text built into the binary (assets/bios-catalog.tsv, BiosCatalogData.h): names, folders, sizes and MD5 hashes, and no
// link and no download place. An empty text gives an empty catalog and every BIOS call answers with an empty list.
//
//   system <TAB> file <TAB> folder <TAB> required (1 or 0) <TAB> description <TAB> versions
//   versions: label|size|md5 separated by ";"
//
// Hashing happens only for a file that is new or changed (size and modification time are the cache key); a full re-check ignores the cache.

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "api/InstallSource.h"

namespace api {

struct BiosVersion {
    std::string label;
    long long size = 0;
    std::string md5;
};

struct BiosCatalogEntry {
    std::string id;            // "b" and twelve hex digits of the slot (system, folder, name)
    std::string systemName;
    std::string name;
    std::string folder;        // relative to a device's root, for example games/PSX
    std::string description;
    bool required = true;
    std::vector<BiosVersion> versions;
};

bool parseBiosCatalog(const std::string &text, std::vector<BiosCatalogEntry> &out, std::string &error);

struct BiosStatus {
    std::string state = "missing";   // ok, missing, unknownVersion, wrongSize, unreadable
    std::string matched;
    long long size = 0;
    std::string storageId;
    std::string path;                // never leaves the service
};

struct BiosCheckState {
    std::string phase = "idle";      // idle, running, done
    long checked = 0, total = 0;
};

class BiosService {
public:
    BiosService(std::shared_ptr<InstallSource> install, std::string catalogText, std::string backupDir);
    ~BiosService();

    bool available();
    std::vector<BiosCatalogEntry> entries();
    bool find(const std::string &id, BiosCatalogEntry &out);
    BiosStatus statusOf(const BiosCatalogEntry &entry, bool useCache = true);
    // The version whose hash this is, empty label when none.
    static bool versionFor(const BiosCatalogEntry &entry, const std::string &md5, std::string &label);

    // The cached hash of a file is no longer good (it was replaced or deleted).
    void forget(const std::string &path);

    bool startCheck();                 // false while one runs
    BiosCheckState checkState();

    // Where the file belongs on a device (the slot), and the device to use when the client names none: the one that holds the system's games, else the SD card.
    std::string pathOn(const BiosCatalogEntry &entry, const StorageInfo &storage) const;
    bool preferredStorage(const BiosCatalogEntry &entry, StorageInfo &out);
    // The slots: the ids of the devices that can take the file.
    std::vector<std::string> slots(const BiosCatalogEntry &entry);

    // Copies the file at `path` to the backup folder. `kept` is the file's new place (for a message only).
    bool backup(const BiosCatalogEntry &entry, const std::string &path, std::string &kept);
    bool removeFile(const BiosCatalogEntry &entry, std::string &error);   // backup first, then delete

    // The text for the `hint` field: where the file belongs and how it can get there, never where to get it.
    static std::string hintFor(const BiosCatalogEntry &entry, const std::string &state);

private:
    void load();
    BiosStatus compute(const BiosCatalogEntry &entry, bool useCache);
    std::shared_ptr<InstallSource> install_;
    std::string catalogText_, backupDir_;
    std::mutex mutex_;
    bool loaded_ = false;
    std::vector<BiosCatalogEntry> entries_;
    struct Cached { long long size = 0; long long mtime = 0; std::string md5; };
    std::map<std::string, Cached> cache_;
    std::mutex checkMutex_;
    std::thread checker_;
    std::atomic<int> checking_{0};     // 0 idle, 1 running, 2 done
    std::atomic<long> checked_{0}, total_{0};
};

}  // namespace api
