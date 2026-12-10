// Host-side checks for src/device/DiscBackup.*: naming, the cue sheet, the EDC check, the volumes, the duplicate check and the copy
// itself against a fake drive. Build and run:  make -C tests

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "../src/device/DiscBackup.h"

using namespace discbackup;

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string slurp(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

bool exists(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

std::string tempDir() {
    char tmpl[] = "/tmp/disc_backup_test_XXXXXX";
    return mkdtemp(tmpl);
}

void put(const std::string &path, const std::string &text) {
    std::ofstream(path, std::ios::binary) << text;
}

int count(const std::string &dir) {
    int n = 0;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d))
            if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) ++n;
        closedir(d);
    }
    return n;
}

// The EDC again, bit by bit (the code under test uses a table): ECMA-130 annex A.
uint32_t edcBitwise(const uint8_t *p, size_t n) {
    uint32_t crc = 0;
    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ ((crc & 1) ? 0xD8018001u : 0);
    }
    return crc;
}

uint8_t bcd(unsigned v) { return uint8_t(((v / 10) << 4) | (v % 10)); }

void dataSector(uint32_t lba, int mode, uint8_t *s) {
    memset(s, 0, kSectorSize);
    s[0] = 0;
    memset(s + 1, 0xFF, 10);
    s[11] = 0;
    const uint32_t abs = lba + 150;
    s[12] = bcd(abs / (75 * 60));
    s[13] = bcd((abs / 75) % 60);
    s[14] = bcd(abs % 75);
    s[15] = uint8_t(mode);
    for (int i = 16; i < 2064; ++i) s[i] = uint8_t((lba * 31 + i * 7) & 0xFF);
    if (mode == 1) {
        const uint32_t e = edcBitwise(s, 2064);
        for (int i = 0; i < 4; ++i) s[2064 + i] = uint8_t(e >> (8 * i));
    } else if (mode == 2) {
        s[18] = s[22] = 0x08;   // Form 1
        const uint32_t e = edcBitwise(s + 16, 2056);
        for (int i = 0; i < 4; ++i) s[2072 + i] = uint8_t(e >> (8 * i));
    }
}

void audioSector(uint32_t lba, uint8_t *s) {
    for (int i = 0; i < kSectorSize; ++i) s[i] = uint8_t((lba * 13 + i * 3) & 0xFF);
}

// A disc: track 1 data (mode 1 or 2) from 0, track 2 audio from `audioStart` with its pregap from `pregap`.
struct FakeDrive : Drive {
    Layout toc;
    uint32_t pregapFrom = 0;
    int mode = 1;
    std::set<uint32_t> unreadable;                 // always fails
    std::map<uint32_t, int> flaky;                 // fails this many times, then reads
    std::set<uint32_t> corrupt;                    // always reads with a wrong EDC
    std::map<uint32_t, int> corruptOnce;           // reads with a wrong EDC this many times
    std::set<uint32_t> noQ;
    std::function<void(uint32_t)> onRead;
    int reads = 0;

    FakeDrive(uint32_t audioStart, uint32_t pregap, uint32_t end, int m = 1) : pregapFrom(pregap), mode(m) {
        TrackInfo a; a.number = 1; a.data = true; a.start = 0;
        TrackInfo b; b.number = 2; b.data = false; b.start = audioStart;
        toc.tracks = {a, b};
        toc.sectors = end;
    }
    bool readToc(Layout &out, std::string &) override { out = toc; for (auto &t : out.tracks) t.pregap = -1; return true; }
    bool readQ(uint32_t lba, QPosition &q) override {
        if (noQ.count(lba) || unreadable.count(lba)) return false;
        if (lba < pregapFrom) { q.track = 1; q.index = 1; }
        else if (lba < toc.tracks[1].start) { q.track = 2; q.index = 0; }
        else { q.track = 2; q.index = 1; }
        return true;
    }
    bool read(uint32_t lba, uint32_t count, uint8_t *out) override {
        ++reads;
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t l = lba + i;
            if (onRead) onRead(l);
            if (unreadable.count(l)) return false;
            auto f = flaky.find(l);
            if (f != flaky.end() && f->second > 0) { --f->second; return false; }
            uint8_t *s = out + size_t(i) * kSectorSize;
            if (l < pregapFrom) {
                dataSector(l, mode, s);
                auto c = corruptOnce.find(l);
                if (corrupt.count(l) || (c != corruptOnce.end() && c->second > 0)) {
                    if (c != corruptOnce.end() && c->second > 0) --c->second;
                    s[100] ^= 0x55;
                }
            } else audioSector(l, s);
        }
        return true;
    }
};

Request request(const std::string &root, const std::string &name, const std::string &system = "Saturn") {
    Request r;
    r.volume.path = root;
    r.volume.name = "usb0";
    r.system = system;
    r.name = name;
    return r;
}

const std::atomic<bool> kNoCancel(false);

}  // namespace

int main() {
    // ---- msf and the cue sheet
    check(msf(0) == "00:00:00", "msf of 0");
    check(msf(215560) == "47:54:10", "msf of 215560 (47:54:10, no 150 offset)");
    {
        Layout l;
        TrackInfo a; a.number = 1; a.data = true; a.start = 0;
        TrackInfo b; b.number = 2; b.start = 281517; b.pregap = 281367;   // 62:31:42 -> 62:33:42, as in the Dragon Force backup
        l.tracks = {a, b};
        const std::string cue = makeCue("Game.bin", l);
        check(cue == "FILE \"Game.bin\" BINARY\r\n  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\n  TRACK 02 AUDIO\r\n    INDEX 00 62:31:42\r\n    INDEX 01 62:33:42\r\n",
              "cue: one file, mode 1 data track, audio track with INDEX 00 and 01, CRLF");
        l.mode2 = true;
        check(makeCue("G.bin", l).find("MODE2/2352") != std::string::npos, "cue: a PlayStation data track is MODE2/2352");
        l.tracks[1].pregap = -1;
        check(makeCue("G.bin", l).find("INDEX 00") == std::string::npos, "cue: no INDEX 00 without a pregap");
    }

    // ---- names
    check(safeName("A:B/C*D?") == "A_B_C_D_", "safeName replaces what FAT cannot take");
    check(safeName("  Name. ") == "Name", "safeName trims spaces and dots at the ends");
    check(safeName("") == "Disc" && safeName("...") == "Disc", "safeName never returns an empty name");
    check(safeName(std::string(200, 'a')).size() == 120, "safeName limits the length");
    check(backupName("Discworld (Europe)", "", 1, 1) == "Discworld (Europe)", "name: the index title as it is");
    check(backupName("DISCWORLD", "Europe", 1, 1) == "DISCWORLD (Europe)", "name: the region when the title has none");
    check(backupName("Panzer Dragoon Saga (USA)", "USA", 2, 4) == "Panzer Dragoon Saga (USA) (Disc 2 of 4)", "name: (Disc N of M) appended for a set");
    check(backupName("Panzer Dragoon Saga (USA) (Disc 2)", "USA", 2, 4) == "Panzer Dragoon Saga (USA) (Disc 2)", "name: not twice when the index title has the disc");
    check(backupName("Game (USA)", "", 0, 0) == "Game (USA)" && backupName("", "", 0, 0) == "Disc", "name: unknown disc number, empty title");
    {
        uint8_t ip[64];
        memset(ip, ' ', sizeof ip);
        memcpy(ip + 0x38, "CD-2/4", 6);
        int d = 0, c = 0;
        check(parseSaturnDiscNumber(ip, d, c) && d == 2 && c == 4, "IP.BIN device info CD-2/4");
        memcpy(ip + 0x38, "CD-1/1", 6);
        check(parseSaturnDiscNumber(ip, d, c) && d == 1 && c == 1, "IP.BIN device info CD-1/1");
        memcpy(ip + 0x38, "CD-3/2", 6);
        check(!parseSaturnDiscNumber(ip, d, c), "IP.BIN device info with disc > count is refused");
        memcpy(ip + 0x38, "GD-1/1", 6);
        check(!parseSaturnDiscNumber(ip, d, c), "IP.BIN device info that is not CD is refused");
    }

    // ---- the EDC check
    {
        uint8_t s[kSectorSize];
        dataSector(1234, 1, s);
        check(sectorEdcOk(s), "EDC: a Mode 1 sector matches");
        s[500] ^= 1;
        check(!sectorEdcOk(s), "EDC: one flipped bit is found");
        dataSector(1234, 2, s);
        check(sectorEdcOk(s), "EDC: a Mode 2 Form 1 sector matches");
        s[18] |= 0x20;
        s[22] |= 0x20;
        s[2000] ^= 1;
        check(sectorEdcOk(s), "EDC: a Mode 2 Form 2 sector has nothing to check");
        dataSector(5, 1, s);
        s[3] = 0;
        check(!sectorEdcOk(s), "EDC: a missing sync pattern fails");
        dataSector(5, 1, s);
        s[15] = 7;
        check(!sectorEdcOk(s), "EDC: an unknown mode fails");
        uint8_t zero[kSectorSize];
        dataSector(5, 0, zero);
        check(sectorEdcOk(zero), "EDC: a Mode 0 sector has nothing to check");
    }

    // ---- volumes and the duplicate check
    {
        const std::string root = tempDir();
        mkdir((root + "/usb0").c_str(), 0755);
        mkdir((root + "/usb1").c_str(), 0755);
        mkdir((root + "/usb2").c_str(), 0755);
        mkdir((root + "/usbstick").c_str(), 0755);
        put(root + "/mounts",
            "rootfs / rootfs rw 0 0\n"
            "/dev/sdb1 " + root + "/usb0 exfat rw,noatime 0 0\n"
            "/dev/sdc1 " + root + "/usb1 vfat ro,noatime 0 0\n"
            "/dev/sdd1 " + root + "/usb2 ext4 rw 0 0\n"
            "/dev/sde1 " + root + "/usbstick ext4 rw 0 0\n"
            "/dev/mmcblk0p1 /media/fat vfat rw 0 0\n");
        const std::vector<Volume> v = usbVolumes(root, root + "/mounts");
        check(v.size() == 2 && v[0].name == "usb0" && v[1].name == "usb2", "volumes: mounted writable usbN only (not read-only, not usbstick, not the SD card)");
        check(!v.empty() && v[0].totalBytes > 0 && v[0].freeBytes > 0, "volumes: total and free space");
        check(usbVolumes(root, root + "/missing").empty(), "volumes: no mounts file, no volumes");

        mkdir((root + "/usb0/games").c_str(), 0755);
        mkdir((root + "/usb0/games/Saturn").c_str(), 0755);
        mkdir((root + "/usb0/games/Saturn/Dragon Force (USA) (DW0568)").c_str(), 0755);
        mkdir((root + "/usb2/games").c_str(), 0755);
        mkdir((root + "/usb2/games/Saturn").c_str(), 0755);
        put(root + "/usb2/games/Saturn/Loose Game.cue", "x");
        check(findExisting(v, "Saturn", "dragon force (usa) (dw0568)") == root + "/usb0/games/Saturn/Dragon Force (USA) (DW0568)", "exists: a folder, without regard to case");
        check(findExisting(v, "Saturn", "Loose Game") == root + "/usb2/games/Saturn/Loose Game.cue", "exists: a loose .cue on another device");
        check(findExisting(v, "Saturn", "Discworld (Europe)").empty(), "exists: nothing for another name");
        check(findExisting(v, "PSX", "Dragon Force (USA) (DW0568)").empty(), "exists: the system folder matters");
        check(systemFolder(v[0], "PSX") == root + "/usb0/games/PSX", "systemFolder");
    }

    // ---- pregaps
    {
        FakeDrive d(300, 250, 400);
        Layout l;
        std::string e;
        d.readToc(l, e);
        findPregaps(d, l);
        check(l.tracks[1].pregap == 250 && l.tracks[0].pregap == -1, "pregap: found from the Q subchannel");
        d.noQ = {249, 248};
        l.tracks[1].pregap = -1;
        findPregaps(d, l);
        check(l.tracks[1].pregap == 250, "pregap: unreadable Q just before the pregap does not hide it");
        FakeDrive nogap(300, 300, 400);
        nogap.readToc(l, e);
        findPregaps(nogap, l);
        check(l.tracks[1].pregap == -1, "pregap: none when the Q subchannel has none");
    }

    // ---- the copy
    {
        const std::string root = tempDir();
        FakeDrive d(300, 250, 400);
        d.unreadable = {248};                 // the transition sector: zeros, not a failure
        d.flaky[100] = 1;                     // a read that works the second time
        d.corruptOnce[40] = 1;                // a wrong EDC once
        int calls = 0;
        uint32_t last = 0;
        Outcome o = backup(d, request(root, "Test Game (Europe)"), [&](const Progress &p) { ++calls; last = p.done; }, kNoCancel);
        check(o.result == Result::Done, "copy: done");
        check(o.path == root + "/games/Saturn/Test Game (Europe)", "copy: the finished folder");
        check(exists(o.path + "/Test Game (Europe).bin") && exists(o.path + "/Test Game (Europe).cue"), "copy: .bin and .cue in the folder");
        check(!exists(root + "/games/Saturn/Test Game (Europe).part"), "copy: no .part folder left");
        const std::string bin = slurp(o.path + "/Test Game (Europe).bin");
        check(bin.size() == 400u * kSectorSize, "copy: the .bin is every sector, 400 x 2352");
        check(o.sectors == 400 && o.tracks == 2 && o.gapZeroed == 1, "copy: sectors, tracks, one transition sector zeroed");
        check(o.dataChecked == 248, "copy: 248 data sectors checked against their EDC");
        check(o.retried > 0, "copy: re-reads are counted");
        bool zero = true;
        for (int i = 0; i < kSectorSize; ++i) zero = zero && bin[size_t(248) * kSectorSize + i] == 0;
        check(zero, "copy: the unreadable transition sector is zeros");
        uint8_t expect[kSectorSize];
        dataSector(77, 1, expect);
        check(memcmp(bin.data() + size_t(77) * kSectorSize, expect, kSectorSize) == 0, "copy: a data sector is stored as read");
        audioSector(350, expect);
        check(memcmp(bin.data() + size_t(350) * kSectorSize, expect, kSectorSize) == 0, "copy: an audio sector is stored as read");
        const std::string cue = slurp(o.path + "/Test Game (Europe).cue");
        check(cue.find("INDEX 00 00:03:25") != std::string::npos && cue.find("INDEX 01 00:04:00") != std::string::npos, "copy: the cue has the pregap and the track start");
        check(calls > 0 && last == 400, "copy: progress reaches the end");

        Outcome again = backup(d, request(root, "test game (europe)"), nullptr, kNoCancel);
        check(again.result == Result::Exists && again.path == o.path, "copy: an existing backup is reported and left alone");
        check(count(root + "/games/Saturn") == 1, "copy: nothing added by the second call");
    }
    {   // PlayStation: Mode 2
        const std::string root = tempDir();
        FakeDrive d(300, 250, 320, 2);
        Outcome o = backup(d, request(root, "PS Game", "PSX"), nullptr, kNoCancel);
        check(o.result == Result::Done && slurp(o.path + "/PS Game.cue").find("MODE2/2352") != std::string::npos, "copy: a PlayStation disc is MODE2/2352 under games/PSX");
    }
    {   // a damaged data sector
        const std::string root = tempDir();
        FakeDrive d(300, 250, 400);
        d.unreadable = {120};
        Outcome o = backup(d, request(root, "Damaged"), nullptr, kNoCancel);
        check(o.result == Result::ReadError && o.badLba == 120, "copy: an unreadable data sector fails, naming the sector");
        check(count(root + "/games/Saturn") == 0, "copy: nothing left after the failure");
        FakeDrive e(300, 250, 400);
        e.corrupt = {60};
        o = backup(e, request(root, "Wrong EDC"), nullptr, kNoCancel);
        check(o.result == Result::ReadError && o.badLba == 60, "copy: a data sector that never matches its EDC fails");
        FakeDrive f(300, 250, 400);
        f.unreadable = {310};
        o = backup(f, request(root, "Damaged audio"), nullptr, kNoCancel);
        check(o.result == Result::ReadError && o.badLba == 310, "copy: an unreadable audio sector fails");
        check(count(root + "/games/Saturn") == 0, "copy: nothing left after the failures");
    }
    {   // cancel
        const std::string root = tempDir();
        FakeDrive d(300, 250, 400);
        std::atomic<bool> cancel(false);
        d.onRead = [&](uint32_t l) { if (l >= 100) cancel = true; };
        Outcome o = backup(d, request(root, "Cancelled"), nullptr, cancel);
        check(o.result == Result::Cancelled, "copy: cancelled between reads");
        check(count(root + "/games/Saturn") == 0, "copy: the unfinished files are removed");
    }
    {   // not enough space: the volume is the temp dir; ask for more than any disc has
        const std::string root = tempDir();
        FakeDrive d(300, 250, 0xFFFFFF00u);
        Outcome o = backup(d, request(root, "Huge"), nullptr, kNoCancel);
        check(o.result == Result::NoSpace && o.bytesNeeded > o.bytesFree, "copy: not enough space is refused before the first sector");
        check(!exists(root + "/games"), "copy: and nothing is created");
    }

    std::printf("\n%s\n", failures ? "FAILURES" : "all ok");
    return failures ? 1 : 0;
}
