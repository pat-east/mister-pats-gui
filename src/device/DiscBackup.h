#pragma once

// Backup disc: copies the user's own Sega Saturn or PlayStation disc from the optical drive to a USB device as cue/bin,
// /media/usbN/games/<Saturn|PSX>/<Name>/<Name>.cue + <Name>.bin (one .bin with all tracks, the shape the existing backups have).
//
// What the drive showed (see _vnext/vnext.md): raw 2352-byte sectors come through READ CD (SG_IO), at most 32 sectors per command; the
// drive has no C2 error pointers, so the data track is checked by its own EDC; the first sector after the data track can be unreadable
// (a transition sector), and the Q subchannel tells where an audio track's pregap (INDEX 00) starts.
//
// The service is blocking: call it from a worker. It never deletes anything of the user's: an existing backup is reported and left alone,
// and the only files it removes are its own unfinished `<Name>.part` folder.

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace discbackup {

constexpr int kSectorSize = 2352;

struct TrackInfo {
    int number = 0;
    bool data = false;
    uint32_t start = 0;       // INDEX 01 (the TOC's start of the track)
    int64_t pregap = -1;      // INDEX 00 (from the Q subchannel); -1 = none or not looked for
};

struct Layout {
    std::vector<TrackInfo> tracks;
    uint32_t sectors = 0;     // the lead-out's LBA = the number of sectors to copy
    bool mode2 = false;       // the first data sector is Mode 2 (PlayStation); set by backup() from the first sector
};

struct QPosition {
    int track = 0, index = 0;
};

// The drive, as the copy needs it. The real one talks SG_IO; the tests use a fake.
class Drive {
public:
    virtual ~Drive() = default;
    virtual bool readToc(Layout &out, std::string &error) = 0;
    virtual bool readQ(uint32_t lba, QPosition &q) = 0;                          // false: the sector cannot be read
    virtual bool read(uint32_t lba, uint32_t count, uint8_t *out) = 0;           // count * 2352 raw bytes; false on any error; count <= 32
};

// The drive at /dev/sr0 etc. nullptr when it cannot be opened (and on systems without SG_IO).
std::unique_ptr<Drive> openDrive(const std::string &device);

// ---- pure helpers (host-tested)

// Looks for each audio track's pregap in the Q subchannel just before the track's start; sets TrackInfo::pregap.
void findPregaps(Drive &drive, Layout &layout);

// The cue sheet for `<binName>`; `layout.mode2` picks MODE2/2352 for the data track.
std::string makeCue(const std::string &binName, const Layout &layout);

// "00:02:30" style from a sector count (75 sectors a second, no 150 offset: it is the position in the .bin).
std::string msf(uint32_t lba);

// A Mode 1 or Mode 2 Form 1 sector whose stored EDC matches. Mode 0, Mode 2 Form 2 and audio return true (nothing to check).
bool sectorEdcOk(const uint8_t *sector);

// A name that FAT/exFAT take.
std::string safeName(const std::string &name);

// The folder (and file) name of a backup: the index title, the region when the title has none, "(Disc N of M)" when the set has several
// discs and the title does not say it already. `disc`/`discCount` 0 = unknown.
std::string backupName(const std::string &title, const std::string &region, int disc, int discCount);

// The Saturn IP.BIN device info ("CD-1/1" at 0x38 of the first sector's user data) -> disc number and count.
bool parseSaturnDiscNumber(const uint8_t *userData, int &disc, int &count);

// ---- where to put it

struct Volume {
    std::string path;         // "/media/usb0"
    std::string name;         // "usb0"
    uint64_t totalBytes = 0, freeBytes = 0;
};

// The mounted, writable USB volumes under `mediaRoot` (usb0, usb1, ...). `mountsFile` is /proc/mounts.
std::vector<Volume> usbVolumes(const std::string &mediaRoot = "/media", const std::string &mountsFile = "/proc/mounts");

// `<volume>/games/<system>` ("Saturn" or "PSX").
std::string systemFolder(const Volume &volume, const std::string &system);

// The path of a folder named `name` (compared without regard to case) in `<volume>/games/<system>` of any of `volumes`; empty = none.
std::string findExisting(const std::vector<Volume> &volumes, const std::string &system, const std::string &name);

// ---- the copy

struct Request {
    Volume volume;
    std::string system;       // "Saturn" or "PSX"
    std::string name;         // the folder and file name, already safe (backupName)
};

struct Progress {
    uint32_t done = 0, total = 0;   // sectors
    uint32_t retried = 0;           // sectors that needed another read
};

enum class Result { Done, Cancelled, Exists, NoSpace, WriteError, ReadError, DriveError };

struct Outcome {
    Result result = Result::DriveError;
    std::string path;                // the finished folder (Done, Exists)
    std::string detail;              // a plain technical sentence for the Details line
    uint32_t sectors = 0;
    uint32_t dataChecked = 0;        // data sectors whose EDC was checked and matched
    uint32_t gapZeroed = 0;          // unreadable sectors in the transition before an audio track, written as zeros
    uint32_t retried = 0;
    int64_t badLba = -1;             // ReadError: the first sector that could not be read or failed its EDC
    uint64_t bytesNeeded = 0, bytesFree = 0;   // NoSpace
    int tracks = 0;
};

// Copies the disc in `drive` into `<volume>/games/<system>/<name>/`. Writes to `<name>.part` first and renames it when everything is
// written. `progress` is called at most every 16 sectors, from this thread. `cancel` is read between reads.
Outcome backup(Drive &drive, const Request &request, const std::function<void(const Progress &)> &progress, const std::atomic<bool> &cancel);

}  // namespace discbackup
