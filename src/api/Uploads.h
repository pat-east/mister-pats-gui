#pragma once

// Resumable uploads of game and BIOS files (docs/API.md, "Installing, renaming and deleting games"). The bytes go to `<name>.part` in the target folder in
// small blocks (never held in memory), then one fdatasync and one rename give the file its name. The state is a small file per upload, so a transfer can be
// resumed after the service or the MiSTer restarted. One upload at a time.

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "api/Bios.h"
#include "api/Hash.h"
#include "api/InstallSource.h"

namespace api {

constexpr long long kMaxChunk = 64LL << 20;
constexpr long long kSpaceReserve = 32LL << 20;

struct UploadRequest {
    std::string kind = "game";   // game or bios
    std::string systemName;      // game: the system's name
    std::string storageId;
    std::string folder;
    std::string name;
    long long sizeBytes = 0;
    std::string sha256;
    std::string biosId;
    bool replace = false, acceptUnknown = false;
};

struct UploadInfo {
    std::string id, phase, kind, systemName, storageId, folder, name, biosId, detail, gamePath;
    long long sizeBytes = 0, offset = 0;
};

// An answer that is not a success: HTTP status, code and words; `extra` is a piece of JSON members to add (for example "offset":123).
struct Outcome {
    int status = 0;   // 0: fine
    std::string code, title, detail, extra;
    bool ok() const { return status == 0; }
};

// What else the device is doing, as far as it matters for a write.
struct DeviceBusy {
    bool discBackup = false, scan = false;
    bool coreRunning = false;
    std::string runningSystem, runningPath;   // the game that runs (a core other than the menu)
};

using BodyReceiver = std::function<bool(const char *data, size_t size)>;
using BodyStream = std::function<bool(const BodyReceiver &)>;

class UploadManager {
public:
    UploadManager(std::shared_ptr<InstallSource> install, std::shared_ptr<BiosService> bios, std::string stateDir, std::function<double()> wallClock = nullptr);

    Outcome create(const UploadRequest &request, const DeviceBusy &busy, UploadInfo &out);
    bool get(const std::string &id, UploadInfo &out);
    std::vector<UploadInfo> list();
    Outcome receive(const std::string &id, long long offset, long long contentLength, bool slow, const BodyStream &stream, UploadInfo &out);
    // 0: gone, 1: no such upload, 2: a part is being received right now.
    int cancel(const std::string &id);
    // An upload that is open (data arrived in the last 15 minutes): other jobs on the device wait for it.
    bool running();
    // Called after a game file came in or went away, so the library and clients can notice.
    std::function<void()> onChanged;

private:
    struct Record {
        UploadInfo info;
        std::string root, partPath, finalPath, sha256;
        bool replace = false, acceptUnknown = false, receiving = false;
        double touched = 0;
        std::unique_ptr<Sha256> sha;
        std::unique_ptr<Md5> md5;
        long long hashedTo = 0;
        double finished = 0;
    };
    double now() const;
    std::string phaseOf(const Record &r) const;
    UploadInfo infoOf(const Record &r) const;
    void expire();
    void load();
    void save(const Record &r) const;
    void erase(const std::string &id);
    Outcome finish(Record &r, int fd);

    std::shared_ptr<InstallSource> install_;
    std::shared_ptr<BiosService> bios_;
    std::string dir_;
    std::function<double()> clock_;
    std::mutex mutex_;
    std::map<std::string, std::unique_ptr<Record>> records_;
    unsigned counter_ = 0;
};

}  // namespace api
