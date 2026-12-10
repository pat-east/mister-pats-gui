#include "DiscBackup.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#if defined(__linux__)
#include <fcntl.h>
#include <scsi/sg.h>
#include <sys/ioctl.h>
#endif

namespace discbackup {
namespace {

constexpr uint32_t kChunk = 16;               // sectors per read command (the drive takes 32 at most)
constexpr int kAttempts = 3;                  // reads of one chunk or sector before giving up
constexpr uint64_t kSpaceMargin = 64ull << 20;
constexpr uint32_t kTransitionBefore = 2;     // unreadable sectors this close before a pregap are the data/audio transition

// ---- EDC (ECMA-130 annex A): CRC-32 with the polynomial (x^16+x^15+x^2+1)(x^16+x^2+x+1), reflected, no final xor

const uint32_t *edcTable() {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ ((c & 1) ? 0xD8018001u : 0);
            table[i] = c;
        }
        ready = true;
    }
    return table;
}

uint32_t edc(const uint8_t *p, size_t n) {
    const uint32_t *table = edcTable();
    uint32_t crc = 0;
    for (size_t i = 0; i < n; ++i) crc = (crc >> 8) ^ table[(crc ^ p[i]) & 0xFF];
    return crc;
}

uint32_t le32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

// ---- layout helpers

// The first sector of the pregap (or of the track when it has none) of track number `i` (index into layout.tracks), for the transition.
int64_t gapBegin(const TrackInfo &t) { return t.pregap >= 0 && t.pregap < int64_t(t.start) ? t.pregap : int64_t(t.start); }

// An unreadable sector here is the data/audio transition, not a damaged disc: in an audio track's pregap, or the couple of sectors before it.
bool inTransition(const Layout &layout, uint32_t lba) {
    for (size_t i = 1; i < layout.tracks.size(); ++i) {
        const TrackInfo &t = layout.tracks[i];
        const int64_t begin = gapBegin(t) - int64_t(kTransitionBefore);
        if (int64_t(lba) >= begin && lba < t.start) return true;
    }
    return false;
}

// Whether the EDC of the sector at `lba` is to be checked: in a data track and not in a transition.
bool isDataSector(const Layout &layout, uint32_t lba) {
    if (inTransition(layout, lba)) return false;
    const TrackInfo *track = nullptr;
    for (const TrackInfo &t : layout.tracks)
        if (t.start <= lba) track = &t;
    if (!track && !layout.tracks.empty()) track = &layout.tracks.front();
    return track && track->data;
}

bool isDirectory(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool makeDirectory(const std::string &path) { return mkdir(path.c_str(), 0755) == 0 || (errno == EEXIST && isDirectory(path)); }

std::string lower(std::string s) {
    for (char &c : s)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return s;
}

// ---- the real drive

#if defined(__linux__)
class SgDrive : public Drive {
public:
    explicit SgDrive(int fd) : fd_(fd) {}
    ~SgDrive() override { if (fd_ >= 0) close(fd_); }

    bool readToc(Layout &out, std::string &error) override {
        uint8_t cdb[10] = {0x43, 0x00, 0, 0, 0, 0, 0, 0x03, 0x24, 0};   // READ TOC, format 0, LBA addressing
        uint8_t buf[804] = {0};
        if (!command(cdb, 10, buf, sizeof buf)) { error = "The drive did not give the table of contents."; return false; }
        const int length = (buf[0] << 8) | buf[1];
        out = Layout();
        for (int i = 4; i + 8 <= length + 2 && i + 8 <= int(sizeof buf); i += 8) {
            const uint32_t lba = (uint32_t(buf[i + 4]) << 24) | (uint32_t(buf[i + 5]) << 16) | (uint32_t(buf[i + 6]) << 8) | buf[i + 7];
            if (buf[i + 2] == 0xAA) { out.sectors = lba; continue; }
            TrackInfo t;
            t.number = buf[i + 2];
            t.data = (buf[i + 1] & 0x04) != 0;
            t.start = lba;
            out.tracks.push_back(t);
        }
        if (out.tracks.empty() || out.sectors == 0) { error = "The disc has no readable table of contents."; return false; }
        return true;
    }

    bool readQ(uint32_t lba, QPosition &q) override {
        uint8_t cdb[12] = {0xBE, 0, uint8_t(lba >> 24), uint8_t(lba >> 16), uint8_t(lba >> 8), uint8_t(lba), 0, 0, 1, 0xF8, 0x02, 0};
        uint8_t buf[kSectorSize + 16];
        if (!command(cdb, 12, buf, sizeof buf)) return false;
        q.track = buf[kSectorSize + 1];
        q.index = buf[kSectorSize + 2];
        return true;
    }

    bool read(uint32_t lba, uint32_t count, uint8_t *out) override {
        if (count == 0 || count > 32) return false;
        uint8_t cdb[12] = {0xBE, 0, uint8_t(lba >> 24), uint8_t(lba >> 16), uint8_t(lba >> 8), uint8_t(lba), 0, 0, uint8_t(count), 0xF8, 0, 0};
        return command(cdb, 12, out, count * kSectorSize);
    }

private:
    bool command(uint8_t *cdb, int cdbLength, uint8_t *buffer, uint32_t length) {
        uint8_t sense[32];
        sg_io_hdr_t h;
        memset(&h, 0, sizeof h);
        h.interface_id = 'S';
        h.cmd_len = uint8_t(cdbLength);
        h.cmdp = cdb;
        h.dxfer_direction = SG_DXFER_FROM_DEV;
        h.dxfer_len = length;
        h.dxferp = buffer;
        h.mx_sb_len = sizeof sense;
        h.sbp = sense;
        h.timeout = 30000;
        if (ioctl(fd_, SG_IO, &h) < 0) return false;
        return h.status == 0 && h.host_status == 0 && h.driver_status == 0;
    }

    int fd_;
};
#endif

}  // namespace

std::unique_ptr<Drive> openDrive(const std::string &device) {
#if defined(__linux__)
    const int fd = open(device.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return nullptr;
    return std::unique_ptr<Drive>(new SgDrive(fd));
#else
    (void)device;
    return nullptr;
#endif
}

// ---- pure helpers

void findPregaps(Drive &drive, Layout &layout) {
    constexpr uint32_t kSearch = 300;    // a pregap is two seconds (150 sectors); look a little further
    constexpr int kFailuresInARow = 3;   // the transition sector itself may be unreadable
    for (size_t i = 1; i < layout.tracks.size(); ++i) {
        TrackInfo &t = layout.tracks[i];
        t.pregap = -1;
        if (t.data) continue;
        const uint32_t floor = t.start > kSearch ? t.start - kSearch : 0;
        int failures = 0;
        for (uint32_t lba = t.start; lba > floor;) {
            --lba;
            QPosition q;
            if (!drive.readQ(lba, q)) {
                if (++failures >= kFailuresInARow) break;
                continue;
            }
            failures = 0;
            if (q.track == t.number && q.index == 0) t.pregap = lba;
            else break;
        }
    }
}

std::string msf(uint32_t lba) {
    char text[32];
    std::snprintf(text, sizeof text, "%02u:%02u:%02u", lba / (75 * 60), (lba / 75) % 60, lba % 75);
    return text;
}

std::string makeCue(const std::string &binName, const Layout &layout) {
    std::string cue = "FILE \"" + binName + "\" BINARY\r\n";
    for (const TrackInfo &t : layout.tracks) {
        char line[64];
        std::snprintf(line, sizeof line, "  TRACK %02d ", t.number);
        cue += line;
        cue += t.data ? (layout.mode2 ? "MODE2/2352" : "MODE1/2352") : "AUDIO";
        cue += "\r\n";
        if (t.pregap >= 0 && t.pregap < int64_t(t.start)) cue += "    INDEX 00 " + msf(uint32_t(t.pregap)) + "\r\n";
        cue += "    INDEX 01 " + msf(t.start) + "\r\n";
    }
    return cue;
}

bool sectorEdcOk(const uint8_t *s) {
    static const uint8_t sync[12] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};
    if (memcmp(s, sync, sizeof sync) != 0) return false;
    switch (s[15]) {
        case 0: return true;
        case 1: return edc(s, 2064) == le32(s + 2064);
        case 2:
            if (s[18] & 0x20) return true;    // Form 2: the EDC is optional
            return edc(s + 16, 2056) == le32(s + 2072);
        default: return false;
    }
}

std::string safeName(const std::string &name) {
    std::string out;
    for (unsigned char c : name) {
        const bool bad = c < 0x20 || c == 0x7F || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*';
        out.push_back(bad ? '_' : char(c));
    }
    if (out.size() > 120) {
        size_t cut = 120;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;   // not in the middle of a UTF-8 character
        out.resize(cut);
    }
    size_t a = out.find_first_not_of(' ');
    if (a == std::string::npos) return "Disc";
    out.erase(0, a);
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    return out.empty() ? "Disc" : out;
}

std::string backupName(const std::string &title, const std::string &region, int disc, int discCount) {
    std::string name = title;
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.empty()) name = "Disc";
    if (!region.empty() && name.find('(') == std::string::npos) name += " (" + region + ")";
    const std::string l = lower(name);
    const bool numbered = l.find("(disc") != std::string::npos || l.find("(disk") != std::string::npos;
    if (!numbered && discCount > 1 && disc > 0 && disc <= discCount)
        name += " (Disc " + std::to_string(disc) + " of " + std::to_string(discCount) + ")";
    return safeName(name);
}

bool parseSaturnDiscNumber(const uint8_t *u, int &disc, int &count) {
    // IP.BIN: 0x38 device information, "CD-1/1" (the rest spaces).
    const char *p = reinterpret_cast<const char *>(u) + 0x38;
    if (strncmp(p, "CD-", 3) != 0) return false;
    p += 3;
    int a = 0, b = 0, digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 2) { a = a * 10 + (*p++ - '0'); ++digits; }
    if (digits == 0 || *p != '/') return false;
    ++p;
    digits = 0;
    while (*p >= '0' && *p <= '9' && digits < 2) { b = b * 10 + (*p++ - '0'); ++digits; }
    if (digits == 0 || a == 0 || b == 0 || a > b) return false;
    disc = a;
    count = b;
    return true;
}

// ---- volumes

std::vector<Volume> usbVolumes(const std::string &mediaRoot, const std::string &mountsFile) {
    std::vector<Volume> volumes;
    std::ifstream in(mountsFile);
    std::string line;
    const std::string prefix = mediaRoot + "/usb";
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string device, mount, type, options;
        if (!(fields >> device >> mount >> type >> options)) continue;
        if (mount.compare(0, prefix.size(), prefix) != 0 || mount.size() == prefix.size()) continue;
        const std::string number = mount.substr(prefix.size());
        if (number.find_first_not_of("0123456789") != std::string::npos) continue;
        bool readOnly = false;
        std::istringstream tokens(options);
        std::string token;
        while (std::getline(tokens, token, ','))
            if (token == "ro") readOnly = true;
        if (readOnly || access(mount.c_str(), W_OK) != 0) continue;
        struct statvfs fs;
        if (statvfs(mount.c_str(), &fs) != 0) continue;
        Volume v;
        v.path = mount;
        v.name = mount.substr(mount.find_last_of('/') + 1);
        v.totalBytes = uint64_t(fs.f_blocks) * fs.f_frsize;
        v.freeBytes = uint64_t(fs.f_bavail) * fs.f_frsize;
        volumes.push_back(v);
    }
    std::sort(volumes.begin(), volumes.end(), [](const Volume &a, const Volume &b) { return a.path < b.path; });
    return volumes;
}

std::string systemFolder(const Volume &volume, const std::string &system) { return volume.path + "/games/" + system; }

std::string findExisting(const std::vector<Volume> &volumes, const std::string &system, const std::string &name) {
    const std::string wanted = lower(name);
    for (const Volume &v : volumes) {
        const std::string folder = systemFolder(v, system);
        DIR *dir = opendir(folder.c_str());
        if (!dir) continue;
        std::string found;
        while (dirent *e = readdir(dir)) {
            const std::string entry = lower(e->d_name);
            if (entry == wanted || entry == wanted + ".cue") { found = folder + "/" + e->d_name; break; }
        }
        closedir(dir);
        if (!found.empty()) return found;
    }
    return std::string();
}

// ---- the copy

namespace {

void removeOwn(const std::string &partDir, const std::string &name) {
    unlink((partDir + "/" + name + ".bin").c_str());
    unlink((partDir + "/" + name + ".cue").c_str());
    rmdir(partDir.c_str());
}

struct Reader {
    Drive &drive;
    const Layout &layout;
    const std::atomic<bool> &cancel;
    uint32_t retried = 0, dataChecked = 0, gapZeroed = 0;
    int64_t badLba = -1;

    // The sectors [lba, lba+n) into `buf`, each checked where it can be. false: cancelled (badLba < 0) or a sector failed (badLba set).
    bool readRange(uint32_t lba, uint32_t n, uint8_t *buf) {
        for (int attempt = 0; attempt < kAttempts; ++attempt) {
            if (cancel.load()) return false;
            if (drive.read(lba, n, buf) && verify(lba, n, buf)) return true;
            if (attempt == 0) retried += n;
        }
        // One sector at a time: the bad one is found, and what is merely next to it still counts.
        for (uint32_t i = 0; i < n; ++i) {
            uint8_t *sector = buf + size_t(i) * kSectorSize;
            bool ok = false;
            for (int attempt = 0; attempt < kAttempts && !ok; ++attempt) {
                if (cancel.load()) return false;
                ok = drive.read(lba + i, 1, sector) && verify(lba + i, 1, sector);
            }
            if (ok) continue;
            if (inTransition(layout, lba + i)) {
                memset(sector, 0, kSectorSize);
                ++gapZeroed;
                continue;
            }
            badLba = int64_t(lba) + i;
            return false;
        }
        return true;
    }

    bool verify(uint32_t lba, uint32_t n, const uint8_t *buf) {
        for (uint32_t i = 0; i < n; ++i)
            if (isDataSector(layout, lba + i) && !sectorEdcOk(buf + size_t(i) * kSectorSize)) return false;
        return true;
    }

    void countChecked(uint32_t lba, uint32_t n) {
        for (uint32_t i = 0; i < n; ++i)
            if (isDataSector(layout, lba + i)) ++dataChecked;
    }
};

}  // namespace

Outcome backup(Drive &drive, const Request &request, const std::function<void(const Progress &)> &progress, const std::atomic<bool> &cancel) {
    Outcome out;
    const std::string games = request.volume.path + "/games";
    const std::string folder = systemFolder(request.volume, request.system);
    const std::string there = findExisting({request.volume}, request.system, request.name);
    if (!there.empty()) {
        out.result = Result::Exists;
        out.path = there;
        out.detail = "A backup with this name is already there.";
        return out;
    }

    Layout layout;
    if (!drive.readToc(layout, out.detail)) { out.result = Result::DriveError; return out; }
    findPregaps(drive, layout);
    out.sectors = layout.sectors;
    out.tracks = int(layout.tracks.size());

    // Space first: the disc's size from its table of contents, plus a margin for the cue and the file system.
    out.bytesNeeded = uint64_t(layout.sectors) * kSectorSize + kSpaceMargin;
    struct statvfs fs;
    if (statvfs(request.volume.path.c_str(), &fs) != 0) {
        out.result = Result::WriteError;
        out.detail = std::string("The USB device cannot be used: ") + strerror(errno);
        return out;
    }
    out.bytesFree = uint64_t(fs.f_bavail) * fs.f_frsize;
    if (out.bytesFree < out.bytesNeeded) { out.result = Result::NoSpace; out.detail = "Not enough free space on the USB device."; return out; }

    if (!makeDirectory(games) || !makeDirectory(folder)) {
        out.result = Result::WriteError;
        out.detail = std::string("The folder ") + folder + " cannot be created: " + strerror(errno);
        return out;
    }
    const std::string partDir = folder + "/" + request.name + ".part";
    if (!makeDirectory(partDir)) {
        out.result = Result::WriteError;
        out.detail = std::string("The folder cannot be created: ") + strerror(errno);
        return out;
    }
    const std::string binPath = partDir + "/" + request.name + ".bin";
    FILE *bin = fopen(binPath.c_str(), "wb");
    if (!bin) {
        out.result = Result::WriteError;
        out.detail = std::string("The file cannot be created: ") + strerror(errno);
        rmdir(partDir.c_str());
        return out;
    }
    std::vector<char> fileBuffer(1 << 20);
    setvbuf(bin, fileBuffer.data(), _IOFBF, fileBuffer.size());

    Reader reader{drive, layout, cancel};
    std::vector<uint8_t> buf(size_t(kChunk) * kSectorSize);
    Progress p;
    p.total = layout.sectors;
    bool failed = false;
    for (uint32_t lba = 0; lba < layout.sectors && !failed;) {
        const uint32_t n = std::min(kChunk, layout.sectors - lba);
        if (!reader.readRange(lba, n, buf.data())) {
            if (cancel.load()) out.result = Result::Cancelled;
            else {
                out.result = Result::ReadError;
                out.badLba = reader.badLba;
                out.detail = "Sector " + std::to_string(reader.badLba) + " could not be read correctly.";
            }
            failed = true;
            break;
        }
        reader.countChecked(lba, n);
        if (lba == 0) layout.mode2 = buf[15] == 2 && !layout.tracks.empty() && layout.tracks.front().data;
        if (fwrite(buf.data(), kSectorSize, n, bin) != n) {
            out.result = Result::WriteError;
            out.detail = std::string("Writing failed: ") + strerror(errno);
            failed = true;
            break;
        }
        lba += n;
        p.done = lba;
        p.retried = reader.retried;
        if (progress) progress(p);
    }
    out.retried = reader.retried;
    out.dataChecked = reader.dataChecked;
    out.gapZeroed = reader.gapZeroed;

    if (!failed) {
        if (fflush(bin) != 0 || fsync(fileno(bin)) != 0) {
            out.result = Result::WriteError;
            out.detail = std::string("Writing failed: ") + strerror(errno);
            failed = true;
        }
    }
    if (fclose(bin) != 0 && !failed) {
        out.result = Result::WriteError;
        out.detail = std::string("Writing failed: ") + strerror(errno);
        failed = true;
    }
    if (!failed) {
        const std::string cue = makeCue(request.name + ".bin", layout);
        FILE *f = fopen((partDir + "/" + request.name + ".cue").c_str(), "wb");
        const bool wrote = f && fwrite(cue.data(), 1, cue.size(), f) == cue.size() && fflush(f) == 0 && fsync(fileno(f)) == 0;
        if (f && fclose(f) != 0) failed = true;
        if (!wrote) failed = true;
        if (failed) {
            out.result = Result::WriteError;
            out.detail = std::string("The cue file could not be written: ") + strerror(errno);
        }
    }
    if (!failed) {
        const std::string finalDir = folder + "/" + request.name;
        if (rename(partDir.c_str(), finalDir.c_str()) != 0) {
            out.result = Result::WriteError;
            out.detail = std::string("The backup could not be finished: ") + strerror(errno);
            failed = true;
        } else {
            out.result = Result::Done;
            out.path = finalDir;
            return out;
        }
    }
    removeOwn(partDir, request.name);   // only our own unfinished files
    return out;
}

}  // namespace discbackup
