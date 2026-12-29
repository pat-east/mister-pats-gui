// Host-side checks for the RetroAchievements files (src/host/bridge/settings/RaFiles.*): the config file the RA Main reads is
// shared with the owner and with the fork's own options, so a sign-in or sign-out may change the two credential lines and nothing else.
//
// Build and run:  make -C tests

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include "Storage.h"
#include "../src/host/bridge/settings/RaFiles.h"
#include "../src/host/bridge/settings/RaHttp.h"
#include "../src/host/bridge/settings/RaProfile.h"
#include "../src/host/bridge/settings/RaGameHash.h"
#include "../src/host/bridge/RaLookupService.h"
#include <zlib.h>

namespace {

int failures = 0;

void check(bool condition, const char *what) {
    std::printf("%-66s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string slurp(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

}  // namespace

int main() {
    {
        check(RaFiles::raCoreFor("_Console/SNES_20260823") == "SNES", "a core named with its date is still the core");
        check(RaFiles::raCoreFor("_Console/SNES_20261024_eb276a7_DB9") == "SNES", "and with a commit and a variant");
        check(RaFiles::raCoreFor("_Console/Atari7800") == "Atari7800", "digits in a name are not a date");
        RaFiles::Paths p;
        p.directory = "/tmp/ra-ids-" + std::to_string(getpid());
        mkdir(p.directory.c_str(), 0755);
        RaFiles::rememberGame(p, "/g/SNES/A.zip/A.sfc", 12);
        RaFiles::rememberGame(p, "/g/SNES/B.sfc", 13);
        check(RaFiles::rememberedGame(p, "/g/SNES/A.zip") == 12, "an archived ROM is found by its zip");
        check(RaFiles::rememberedGame(p, "/g/SNES/B.sfc") == 13 && RaFiles::rememberedGame(p, "/g/SNES/B") == 0, "a file by its path only");
        check(RaFiles::rememberedGame(p, "") == 0, "no ROM (a disc game): no game, not the last one remembered");
        std::remove((p.directory + "/game-ids.tsv").c_str());
        rmdir(p.directory.c_str());
    }
    // ---- parseCredentials: the RA Main's rules
    {
        const RaFiles::Credentials c = RaFiles::parseCredentials("# a comment\nUserName=Pat\r\npassword= secret pass \nhardcore=1\n");
        check(c.user == "Pat", "key is case-insensitive, CRLF stripped");
        check(c.password == "secret pass ", "leading blanks of the value are trimmed, trailing kept");
        check(RaFiles::parseCredentials("# username=No\n").user.empty(), "a comment line is not read");
    }

    // ---- applyCredentials keeps every other line
    {
        std::string out, err;
        const std::string original = "# my options\nusername=Old\nhardcore=1\npassword=oldpw\nshow_progress_popups=0\n";
        check(RaFiles::applyCredentials(original, "New", "pw1", out, err), "applyCredentials accepts plain values");
        check(out == "# my options\nusername=New\nhardcore=1\npassword=pw1\nshow_progress_popups=0\n", "only the two credential lines changed");
        check(RaFiles::applyCredentials("hardcore=1\n", "A", "b", out, err) && out == "hardcore=1\nusername=A\npassword=b\n", "missing keys are appended");
        check(RaFiles::applyCredentials("", "A", "b", out, err) && out == "username=A\npassword=b\n", "an empty file gets both keys");
        check(RaFiles::applyCredentials("Username=Old\nPASSWORD=x\n", "N", "p", out, err) && out == "Username=N\nPASSWORD=p\n", "the key's own spelling is kept");
        check(RaFiles::applyCredentials("username=A\r\npassword=b\r\n", "N", "p", out, err) && out == "username=N\r\npassword=p\r\n", "CRLF files stay CRLF");
        check(!RaFiles::applyCredentials("", "A\nhardcore=1", "b", out, err), "a line break in the user name is refused");
        check(!RaFiles::applyCredentials("", "A", "b\nforce_hardcore=1", out, err), "a line break in the password is refused (no option injection)");
        check(!RaFiles::applyCredentials("", "A", " lead", out, err), "a password starting with a blank is refused");
        check(RaFiles::applyCredentials(original, "", "", out, err) && RaFiles::parseCredentials(out).user.empty() && RaFiles::parseCredentials(out).password.empty(),
              "sign-out: both values empty, other lines kept");
        const RaFiles::Credentials roundTrip = RaFiles::parseCredentials((RaFiles::applyCredentials("", "Pat", "p=w #1\"x\\y", out, err), out));
        check(roundTrip.user == "Pat" && roundTrip.password == "p=w #1\"x\\y", "special characters survive a round trip");
    }

    // ---- real files in a scratch directory
    {
        char dirTemplate[] = "/tmp/ra_files_test_XXXXXX";
        const std::string root = mkdtemp(dirTemplate);
        RaFiles::Paths paths;
        paths.config = root + "/retroachievements.cfg";
        paths.directory = root + "/ra";
        paths.account = root + "/ra/account.txt";
        paths.manifest = root + "/ra/cores.tsv";
        paths.coresDirectory = root + "/ra/cores";

        std::string err;
        std::ofstream(paths.config) << "hardcore=1\n";
        check(RaFiles::saveCredentials(paths, "Pat", "pw", err), "saveCredentials writes the file");
        check(slurp(paths.config) == "hardcore=1\nusername=Pat\npassword=pw\n", "...keeping the existing option");
        RaFiles::Credentials loaded;
        check(RaFiles::loadCredentials(paths, loaded) && loaded.user == "Pat" && loaded.password == "pw", "loadCredentials reads it back");

        RaFiles::AccountRecord record;
        record.user = "Pat";
        record.score = 1234;
        record.softcoreScore = 56;
        check(RaFiles::saveAccount(paths, record, err), "saveAccount creates the directory and the file");
        RaFiles::AccountRecord back;
        check(RaFiles::loadAccount(paths, back) && back.user == "Pat" && back.score == 1234 && back.softcoreScore == 56, "the account round-trips");
        RaFiles::forgetAccount(paths);
        check(!RaFiles::loadAccount(paths, back), "forgetAccount removes it");

        std::vector<RaFiles::InstalledCore> cores(2);
        cores[0].name = "NES"; cores[0].tag = "v1.6"; cores[0].sha256 = std::string(64, 'a'); cores[0].bytes = 3434956;
        cores[1].name = "SNES"; cores[1].tag = "v1.3.0"; cores[1].sha256 = std::string(64, 'b'); cores[1].bytes = 4452204;
        check(RaFiles::saveManifest(paths, cores, err), "saveManifest writes the list");
        const std::vector<RaFiles::InstalledCore> read = RaFiles::loadManifest(paths);
        check(read.size() == 2 && read[1].name == "SNES" && read[1].tag == "v1.3.0" && read[0].bytes == 3434956, "the list round-trips");
        check(RaFiles::parseManifest("# only a comment\nbroken line\n").empty(), "comments and broken lines are skipped");

        unlink(paths.config.c_str());
        unlink(paths.account.c_str());
        unlink(paths.manifest.c_str());
        rmdir(paths.directory.c_str());
        rmdir(root.c_str());
    }

    // ---- one option of the config file (hardcore)
    {
        std::string out, err;
        const std::string cfg = "# options\nusername=Pat\npassword=pw\nhardcore=0\nforce_hardcore=0\nshow_progress_popups=1\n";
        check(RaFiles::optionValue(cfg, "hardcore", "?") == "0" && RaFiles::optionValue(cfg, "Force_Hardcore", "?") == "0", "optionValue: case-insensitive, the exact key");
        check(RaFiles::optionValue("username=a\n", "hardcore", "fallback") == "fallback", "optionValue: a missing line gives the fallback");
        check(RaFiles::applyOption(cfg, "hardcore", "1", out, err) && out == "# options\nusername=Pat\npassword=pw\nhardcore=1\nforce_hardcore=0\nshow_progress_popups=1\n", "applyOption: only the hardcore line changes (force_hardcore stays)");
        check(RaFiles::applyOption("username=a\n", "hardcore", "1", out, err) && out == "username=a\nhardcore=1\n", "applyOption: a missing line is appended");
        check(RaFiles::applyOption("Hardcore=0\r\nx=1\r\n", "hardcore", "1", out, err) && out == "Hardcore=1\r\nx=1\r\n", "applyOption: the key spelling is kept and a CRLF file stays CRLF");
        check(!RaFiles::applyOption(cfg, "hardcore", "1\nforce_hardcore=1", out, err), "applyOption: a line break in the value is refused");
        check(!RaFiles::applyOption(cfg, "a=b", "1", out, err), "applyOption: a key with = is refused");
    }

    // ---- the ROM hash
    {
        check(RaGameHash::md5("") == "d41d8cd98f00b204e9800998ecf8427e", "md5: empty string");
        check(RaGameHash::md5("abc") == "900150983cd24fb0d6963f7d28e17f72", "md5: abc");
        check(RaGameHash::md5("The quick brown fox jumps over the lazy dog") == "9e107d9d372bb6826bd81d3542a419d6", "md5: the quick brown fox");
        check(RaGameHash::md5(std::string(1000, 'a')) == "cabe45dcc9ae5b66ba86600cca6b8ba8", "md5: a longer message (several blocks)");
        // MD5 across the block boundaries (the message is read in place, the tail is padded separately): bytes (i * 7 + 3) % 256
        {
            auto pattern = [](size_t n) { std::string s(n, '\0'); for (size_t i = 0; i < n; ++i) s[i] = char((i * 7 + 3) % 256); return s; };
            check(RaGameHash::md5(pattern(0)) == "d41d8cd98f00b204e9800998ecf8427e", "md5: 0 bytes");
            check(RaGameHash::md5(pattern(1)) == "8666683506aacd900bbd5a74ac4edf68", "md5: 1 bytes");
            check(RaGameHash::md5(pattern(55)) == "52c0e574e1198de5fe3f8f11440dcb1b", "md5: 55 bytes");
            check(RaGameHash::md5(pattern(56)) == "46c9907fc908ee68b1e7b8e71286a518", "md5: 56 bytes");
            check(RaGameHash::md5(pattern(57)) == "1c805dd236c35cab25fcb1bc73802c51", "md5: 57 bytes");
            check(RaGameHash::md5(pattern(63)) == "a62f6d59e837867693f042f5b8f5a236", "md5: 63 bytes");
            check(RaGameHash::md5(pattern(64)) == "7160b8fb5e9e4023d549c3971fbaeead", "md5: 64 bytes");
            check(RaGameHash::md5(pattern(65)) == "70bd662e7aefbda85a0f7244167b7897", "md5: 65 bytes");
            check(RaGameHash::md5(pattern(119)) == "e84905d4214f4d1ca56c2cdcc152b143", "md5: 119 bytes");
            check(RaGameHash::md5(pattern(120)) == "e3eb5a6c8669ea01a8c185b8abc8a5dc", "md5: 120 bytes");
            check(RaGameHash::md5(pattern(127)) == "acce2474d6cc8302120d09c818d17ef7", "md5: 127 bytes");
            check(RaGameHash::md5(pattern(128)) == "10b2da1a82f16d99a81a7203fe9f02cb", "md5: 128 bytes");
            check(RaGameHash::md5(pattern(129)) == "03fefbbcebe2959cf2270241aafe0250", "md5: 129 bytes");
            check(RaGameHash::md5(pattern(1000)) == "10046f077f2082ac19676b8079f1cb1a", "md5: 1000 bytes");
            const std::string big = pattern(1000);
            check(RaGameHash::md5(big.data() + 10, 500) == "24a962c9ea700a7f674c43f4e1f4cf35", "md5: a range inside a longer buffer");
        }
        std::string rom(2048, 'x'), covered, e;
        check(RaGameHash::hashedBytes(3, rom, covered, e) && covered.size() == 2048, "SNES: no copier header, the whole file");
        std::string headered = std::string(512, 'H') + rom;
        check(RaGameHash::hashedBytes(3, headered, covered, e) && covered == rom, "SNES: the 512-byte copier header is removed");
        std::string nes = std::string("NES\x1a") + std::string(12, '\0') + std::string(100, 'p');
        check(RaGameHash::hashedBytes(7, nes, covered, e) && covered == std::string(100, 'p'), "NES: the iNES header is removed");
        nes[6] = 4;
        check(RaGameHash::hashedBytes(7, nes + std::string(512, 't'), covered, e) && covered.size() == 100 + 512 - 512, "NES: a trainer is removed too");
        check(RaGameHash::hashedBytes(1, rom, covered, e) && covered == rom, "Mega Drive: the whole file");
        check(!RaGameHash::hashedBytes(12, rom, covered, e), "an unsupported console is refused");
        {
        // A PlayStation disc, made here: sector 16 names the root folder (sector 20), which holds SYSTEM.CNF (21) and the program (22, 23).
        std::vector<std::string> sectors(24, std::string(2048, '\0'));
        auto le = [](std::string &s, size_t at, uint32_t v) { for (int b = 0; b < 4; ++b) s[at + b] = char(v >> (8 * b) & 0xff); };
        size_t at = 0;
        auto record = [&](const std::string &name, uint32_t sector, uint32_t size) {
            std::string &dir = sectors[20];
            const size_t length = (33 + name.size() + 1) & ~size_t(1);
            dir[at] = char(length);
            le(dir, at + 2, sector);
            le(dir, at + 10, size);
            dir[at + 32] = char(name.size());
            dir.replace(at + 33, name.size(), name);
            at += length;
        };
        sectors[16].replace(1, 5, "CD001");
        le(sectors[16], 156 + 2, 20);
        le(sectors[16], 156 + 10, 2048);
        record("SYSTEM.CNF;1", 21, 40);
        record("SLUS_000.01;1", 22, 4096);
        sectors[21].replace(0, 33, "BOOT = cdrom:\\SLUS_000.01;1\r\nTCB");
        sectors[22].replace(0, 8, "PS-X EXE");
        le(sectors[22], 28, 100);   // 100 bytes of program after the header
        sectors[23] = std::string(2048, 'x');
        const std::string wanted = RaGameHash::md5("SLUS_000.01" + sectors[22] + sectors[23].substr(0, 100));
        const std::string folder = "/tmp/ra-disc-" + std::to_string(getpid());
        mkdir(folder.c_str(), 0700);
        {
            std::ofstream iso(folder + "/game.iso", std::ios::binary), bin(folder + "/Game (Disc 1).bin", std::ios::binary);
            const std::string sync = std::string(1, '\0') + std::string(10, '\xff') + std::string(1, '\0');
            for (const std::string &data : sectors) {
                iso << data;
                bin << sync << std::string(12, '\0') << data << std::string(280, '\0');   // 2352 bytes, user data from 24
            }
            std::ofstream(folder + "/game.cue") << "FILE \"Game (Disc 1).bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n    INDEX 01 00:00:00\r\n";
        }
        std::string hash;
        check(RaGameHash::consoleFor("PSX", "a.cue") == 12 && RaGameHash::consoleFor("PSX", "a.chd") == 0, "PlayStation: cue images, no chd");
        check(RaGameHash::hashRom(12, folder + "/game.cue", hash, e) && hash == wanted, "PlayStation: a raw image named by a cue sheet");
        check(RaGameHash::hashRom(12, folder + "/game.iso", hash, e) && hash == wanted, "PlayStation: a cooked image gives the same hash");
        for (const char *name : {"/game.iso", "/game.cue", "/Game (Disc 1).bin"}) unlink((folder + name).c_str());
        rmdir(folder.c_str());
        }
        check(RaGameHash::consoleFor("SNES", "x.sfc") == 3 && RaGameHash::consoleFor("Gameboy", "a.gbc") == 6 && RaGameHash::consoleFor("Gameboy", "a.gb") == 4, "consoleFor: SNES, GB, GBC");
        check(RaGameHash::consoleFor("SMS", "a.gg") == 15 && RaGameHash::consoleFor("MegaDrive", "a.smd") == 0 && RaGameHash::consoleFor("PSX", "a.cue") == 0, "consoleFor: GG, interleaved SMD and PSX");

        // a deflated entry inside a zip, found by "<zip>/<inner>"
        const std::string inner = "Game (USA).sfc", content = std::string(5000, 'g') + "end";
        uLongf bound = compressBound(uLong(content.size()));
        std::string comp(bound, '\0');
        z_stream z{};
        deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        z.next_in = (Bytef *)content.data(); z.avail_in = uInt(content.size()); z.next_out = (Bytef *)&comp[0]; z.avail_out = uInt(comp.size());
        deflate(&z, Z_FINISH);
        comp.resize(z.total_out);
        deflateEnd(&z);
        auto le = [](uint32_t v, int bytes) { std::string o; for (int i = 0; i < bytes; ++i) o += char((v >> (8 * i)) & 0xff); return o; };
        std::string local = le(0x04034b50, 4) + le(20, 2) + le(0, 2) + le(8, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(uint32_t(comp.size()), 4) +
                            le(uint32_t(content.size()), 4) + le(uint32_t(inner.size()), 2) + le(0, 2) + inner + comp;
        std::string central = le(0x02014b50, 4) + le(20, 2) + le(20, 2) + le(0, 2) + le(8, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(uint32_t(comp.size()), 4) +
                              le(uint32_t(content.size()), 4) + le(uint32_t(inner.size()), 2) + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 2) + le(0, 4) + le(0, 4) + inner;
        std::string eocd = le(0x06054b50, 4) + le(0, 2) + le(0, 2) + le(1, 2) + le(1, 2) + le(uint32_t(central.size()), 4) + le(uint32_t(local.size()), 4) + le(0, 2);
        const std::string zipPath = "/tmp/ra_hash_test.zip";
        std::ofstream(zipPath, std::ios::binary) << local << central << eocd;
        std::string got, err;
        check(RaGameHash::readRom(zipPath + "/" + inner, got, err) && got == content, "a deflated ROM inside a zip is read");
        check(!RaGameHash::readRom(zipPath + "/Other.sfc", got, err), "a ROM that is not in the zip is refused");
        std::string hash;
        check(RaGameHash::hashRom(1, zipPath + "/" + inner, hash, err) && hash == RaGameHash::md5(content), "hashRom: zip entry -> md5 of the ROM");
        unlink(zipPath.c_str());
    }

    // ---- the profile answer (API_GetUserSummary)
    {
        check(RaProfile::niceDate("2026-11-29 22:40:11") == "29 Nov 2026", "niceDate: ISO date and time");
        check(RaProfile::niceDate("garbage") == "garbage", "niceDate: unknown text stays");
        const std::string json = R"({"TotalPoints":1234,"TotalSoftcorePoints":56,
          "RecentlyPlayed":[{"GameID":"648","Title":"Street Fighter II Turbo: Hyper Fighting","ConsoleName":"SNES/Super Famicom","LastPlayed":"2026-11-29 22:15:00","ImageIcon":"/Images/000648.png"},
                            {"GameID":"228","Title":"Super Mario World","ConsoleName":"SNES/Super Famicom","LastPlayed":"2026-11-28 20:00:00"}],
          "Awarded":{"648":{"NumPossibleAchievements":32,"NumAchieved":1,"NumAchievedHardcore":0},"228":{"NumPossibleAchievements":89,"NumAchieved":12,"NumAchievedHardcore":3}},
          "RecentAchievements":{"228":{"1":{"Title":"To the Stars!","Description":"Reach the Star Road","GameTitle":"Super Mario World","Points":5,"DateAwarded":"2026-11-28 20:30:00","HardcoreAchieved":0}},
                                "648":{"2":{"Title":"Protagonist's Pride","Description":"Win with Ryu","GameTitle":"Street Fighter II Turbo: Hyper Fighting","BadgeName":"159557","Points":2,"DateAwarded":"2026-11-29 22:20:00","HardcoreAchieved":0}}}})";
        patsgui::RaProfile prof;
        std::string perr;
        check(RaProfile::parseSummary(json, prof, perr), "parseSummary accepts a summary");
        check(prof.points == 1234 && prof.softcore == 56, "...points and softcore points");
        check(prof.games.size() == 2 && prof.games[0].title.rfind("Street Fighter", 0) == 0 && prof.games[0].earned == 1 && prof.games[0].total == 32, "...games in order, with earned / total");
        check(prof.games.size() == 2 && prof.games[1].earned == 12, "...the larger of softcore and hardcore counts is the earned number");
        check(prof.achievements.size() == 2 && prof.achievements[0].title == "Protagonist's Pride" && prof.achievements[0].when == "29 Nov 2026", "...achievements newest first, dates nice");
        check(prof.achievements[0].badge == "159557" && prof.games[0].icon == "Images/000648.png", "...the badge name and the game icon path are kept");
        check(prof.games.size() == 2 && prof.games[0].gameId == 648 && prof.games[1].gameId == 228, "...the RetroAchievements game id is kept");
        check(RaProfile::imagePath("/Images/../x.png").empty() && RaProfile::imagePath("http://evil/x.png").empty() && RaProfile::imagePath("/Images/1.png") == "Images/1.png", "imagePath: only plain RetroAchievements paths");
        check(RaProfile::badgeName("12345") == "12345" && RaProfile::badgeName("../x").empty(), "badgeName: letters and digits only");
        patsgui::RaProfile ranked, unranked;
        check(RaProfile::parseSummary("{\"TotalPoints\":5,\"Rank\":1234}", ranked, perr) && ranked.rank == 1234, "the rank is read");
        check(RaProfile::parseSummary("{\"TotalPoints\":0,\"Rank\":null}", unranked, perr) && unranked.rank == -1, "no rank: not known");
        patsgui::RaProfile bad;
        check(!RaProfile::parseSummary("{\"Error\":\"Invalid API Key\"}", bad, perr) && perr == "Invalid API Key", "an API error is reported with its words");
        check(!RaProfile::parseSummary("not json", bad, perr), "an unreadable answer is refused");
    }

    // ---- a ROM inside a zip: only the directory and the entry are read (a 400 MB zip with an MSU-1 soundtrack once took the GUI's memory)
    {
        const char *py = "python3 -I -c \"import zipfile,os,random;random.seed(7);d='/tmp/ra-zip-test';os.makedirs(d,exist_ok=True);"
            "rom=bytes((i*13+5)%256 for i in range(3000));"
            "z=zipfile.ZipFile(d+'/deflated.zip','w',zipfile.ZIP_DEFLATED);z.writestr('sound-1.pcm',bytes(40*1024*1024));z.writestr('Game.sfc',rom);z.writestr('Other.sfc',b'x'*100);z.close();"
            "z=zipfile.ZipFile(d+'/stored.zip','w',zipfile.ZIP_STORED);z.writestr('a.bin',b'a'*70000);z.writestr('Game.sfc',rom);z.close();"
            "z=zipfile.ZipFile(d+'/big.zip','w',zipfile.ZIP_STORED);z.writestr('Game.sfc',bytes(60*1024*1024));z.close()\"";
        if (system("rm -rf /tmp/ra-zip-test") != 0) {}
        const bool made = system(py) == 0;
        check(made, "python3 could build the test zips");
        if (made) {
            std::string rom(3000, '\0');
            for (size_t i = 0; i < rom.size(); ++i) rom[i] = char((i * 13 + 5) % 256);
            std::string got, err;
            check(RaGameHash::readRom("/tmp/ra-zip-test/deflated.zip/Game.sfc", got, err) && got == rom, "zip: a deflated entry between larger ones is found and inflated");
            got.clear();
            check(RaGameHash::readRom("/tmp/ra-zip-test/stored.zip/Game.sfc", got, err) && got == rom, "zip: a stored entry is read");
            check(!RaGameHash::readRom("/tmp/ra-zip-test/stored.zip/Missing.sfc", got, err) && err == "the ROM is not in the zip", "zip: a name that is not in it is reported");
            check(!RaGameHash::readRom("/tmp/ra-zip-test/big.zip/Game.sfc", got, err) && err == "the ROM is too large", "zip: an entry over the limit is refused, from its directory entry");
            std::string hash;
            check(RaGameHash::hashRom(3, "/tmp/ra-zip-test/deflated.zip/Game.sfc", hash, err) && hash == RaGameHash::md5(rom), "hashRom: the hash of the entry, not of the archive");
        }
        if (system("rm -rf /tmp/ra-zip-test") != 0) {}
    }

    // ---- the saved achievement set of a game
    {
        RaFiles::Paths paths;
        paths.directory = "/tmp/ra-games-cache-test";
        system("rm -rf /tmp/ra-games-cache-test");
        check(RaFiles::gameCachePath(paths, "blue182", 648) == "/tmp/ra-games-cache-test/games/blue182-648.json", "gameCachePath: per account and game id");
        check(RaFiles::gameCachePath(paths, "a/b ../c", 1) == "/tmp/ra-games-cache-test/games/a_b____c-1.json", "gameCachePath: the user name cannot climb out of the folder");
        check(RaFiles::gameCachePath(paths, "", 7) == "/tmp/ra-games-cache-test/games/user-7.json", "gameCachePath: an empty name is replaced");
        std::string err;
        long long at = 0;
        std::string text;
        check(RaFiles::saveStamped(RaFiles::gameCachePath(paths, "blue182", 1), 1000, "{\"ID\":1}", err), "a game's set is saved (the folder is created)");
        check(RaFiles::loadStamped(RaFiles::gameCachePath(paths, "blue182", 1), at, text) && at == 1000 && text == "{\"ID\":1}", "...and read back with its time");
        for (int i = 2; i <= 6; ++i) {
            RaFiles::saveStamped(RaFiles::gameCachePath(paths, "blue182", i), 1000 + i, "{}", err);
            utimbuf times{time_t(1000 + i), time_t(1000 + i)};   // modification times in a row, game 1 the oldest
            utime(RaFiles::gameCachePath(paths, "blue182", i).c_str(), &times);
        }
        utimbuf oldest{time_t(1000), time_t(1000)};
        utime(RaFiles::gameCachePath(paths, "blue182", 1).c_str(), &oldest);
        RaFiles::pruneGameCache(paths, 4);
        long long dummy = 0;
        std::string dummyText;
        check(!RaFiles::loadStamped(RaFiles::gameCachePath(paths, "blue182", 1), dummy, dummyText) && !RaFiles::loadStamped(RaFiles::gameCachePath(paths, "blue182", 2), dummy, dummyText),
              "pruneGameCache: the oldest files go");
        check(RaFiles::loadStamped(RaFiles::gameCachePath(paths, "blue182", 6), dummy, dummyText) && RaFiles::loadStamped(RaFiles::gameCachePath(paths, "blue182", 3), dummy, dummyText),
              "...the newest stay");
        system("rm -rf /tmp/ra-games-cache-test");
    }

    // ---- the game list and a game's progress
    {
        std::unordered_map<std::string, long long> map;
        std::string e;
        check(RaProfile::parseGameList(R"([{"ID":648,"Title":"Street Fighter II Turbo","Hashes":["AC63BD5085B0F8F35E2CFF59E9C34456","00000000000000000000000000000000"]},{"ID":228,"Hashes":["11111111111111111111111111111111"]}])", map, e),
              "parseGameList accepts a list");
        check(map.size() == 3 && map["ac63bd5085b0f8f35e2cff59e9c34456"] == 648 && map["11111111111111111111111111111111"] == 228, "...hashes are lower-cased and mapped to the game id");
        check(!RaProfile::parseGameList(R"({"Error":"Invalid API Key"})", map, e) && e == "Invalid API Key", "parseGameList: an error object is reported");
        patsgui::RaGameProgress g;
        const std::string progress = R"({"ID":648,"Title":"Street Fighter II Turbo: Hyper Fighting","Achievements":{
          "1":{"Title":"Knock Out","Description":"Win by KO","Points":3},
          "2":{"Title":"Protagonist's Pride","Description":"Win with Ryu","Points":2,"BadgeName":"159557","DateEarned":"2026-11-29 22:20:00"},
          "3":{"Title":"Washizaki","Description":"Beat the game as Bison on level 8","Points":25},
          "4":{"Title":"Masked Fighter","Description":"Win as Balrog","Points":3},
          "5":{"Title":"Old one","Description":"x","Points":1,"DateEarned":"2026-11-01 10:00:00","DateEarnedHardcore":"2026-11-01 10:00:00"}}})";
        check(RaProfile::parseGameProgress(progress, g, e) && g.phase == patsgui::RaGameProgress::Phase::Ready, "parseGameProgress accepts a game");
        check(g.earned == 2 && g.total == 5 && g.pointsEarned == 3 && g.pointsTotal == 34, "...counts and points");
        check(g.achieved.size() == 2 && g.achieved[0].badge == "159557" && g.achieved[0].title == "Protagonist's Pride" && g.achieved[0].earned == "29 Nov 2026" && g.achieved[1].hardcore, "...achieved: newest first, hardcore marked");
        check(g.notAchieved.size() == 3 && g.notAchieved[0].title == "Knock Out" && g.notAchieved[1].title == "Masked Fighter" && g.notAchieved[2].title == "Washizaki", "...not achieved: fewest points first, then by title");
        check(RaProfile::parseGameProgress(R"({"ID":1,"Title":"No set","Achievements":{}})", g, e) && g.phase == patsgui::RaGameProgress::Phase::NoSet, "a game without achievements is NoSet");
    }

    // ---- raCoreFor: which RetroAchievements core replaces a system's core
    {
        check(RaFiles::raCoreFor("_Console/SNES") == "SNES", "raCoreFor: _Console/SNES -> SNES");
        check(RaFiles::raCoreFor("_Console/MegaDrive") == "MegaDrive", "raCoreFor: MegaDrive");
        check(RaFiles::raCoreFor("_Console/TGFX16") == "TurboGrafx16", "raCoreFor: TGFX16 -> TurboGrafx16");
        check(RaFiles::raCoreFor("_Console/TGFX16-CD") == "TurboGrafx16", "raCoreFor: TGFX16-CD -> TurboGrafx16");
        check(RaFiles::raCoreFor("_Console/gameboy") == "Gameboy", "raCoreFor: case-insensitive");
        check(RaFiles::raCoreFor("SNES").size() > 0, "raCoreFor: a bare name works");
        check(RaFiles::raCoreFor("_Console/Atari2600").empty(), "raCoreFor: Atari 2600 has no core of its own");
        check(RaFiles::raCoreFor("_Computer/Amiga").empty(), "raCoreFor: a system without an RA core gets none");
        check(RaFiles::raCoreFor("").empty(), "raCoreFor: empty stays empty");
    }

    // ---- fileContains: telling the RA Main from the plain one
    {
        const std::string path = "/tmp/ra_contains_test.bin";
        const std::string marker = "/media/fat/retroachievements.cfg";
        std::string data(64 * 1024 - 10, 'x');     // the marker straddles the 64 KB read boundary
        data += marker;
        data += std::string(1000, 'y');
        std::ofstream(path, std::ios::binary) << data;
        check(RaFiles::fileContains(path, marker), "a marker across the read boundary is found");
        std::ofstream(path, std::ios::binary) << std::string(200000, 'z');
        check(!RaFiles::fileContains(path, marker), "a file without the marker is not a match");
        check(!RaFiles::fileContains("/tmp/ra_contains_missing", marker), "a missing file is not a match");
        std::ofstream(path, std::ios::binary) << marker;
        check(RaFiles::fileContains(path, marker), "a file that is only the marker is a match");
        unlink(path.c_str());
    }

    // ---- RaHttp::escapeForConfig
    {
        std::string out;
        check(RaHttp::escapeForConfig("a\"b\\c", out) && out == "a\\\"b\\\\c", "quotes and backslashes are escaped for curl");
        check(!RaHttp::escapeForConfig("a\nb", out), "a line break is refused (it would end the curl option)");
    }

    // ---- with the database in use: the login is read from it, the config file is written for the RA Main
    {
        const std::string dir = "/tmp/ra_database_" + std::to_string(getpid());
        mkdir(dir.c_str(), 0755);
        storage::useDatabaseForTest(dir + "/pats.db");
        RaFiles::Paths paths;   // the default folder says "the device's", so the database counts
        paths.config = dir + "/retroachievements.cfg";
        paths.account = dir + "/account.txt";
        paths.apiKey = dir + "/api-key.txt";
        paths.profileCache = dir + "/profile.json";
        std::ofstream(paths.config) << "username=Old\npassword=pw\nhardcore=1\n";
        std::ofstream(paths.account) << "user=Old\nscore=12\n";
        std::ofstream(paths.apiKey) << "abcdefgh12345678\n";
        std::ofstream(paths.profileCache) << "fetched=5\n{}";
        RaFiles::Credentials c;
        RaFiles::AccountRecord record;
        long long fetched = 0;
        std::string json, error;
        check(RaFiles::inDatabase(paths) && RaFiles::loadCredentials(paths, c) && c.user == "Old" && c.password == "pw", "the login is taken over");
        check(RaFiles::loadAccount(paths, record) && record.score == 12 && RaFiles::loadApiKey(paths) == "abcdefgh12345678" &&
                  RaFiles::loadProfileCache(paths, fetched, json) && fetched == 5 && json == "{}",
              "and the account, the key and the saved profile");
        check(RaFiles::saveCredentials(paths, "New", "pw2", error) && slurp(paths.config).find("username=New\n") != std::string::npos &&
                  slurp(paths.config).find("hardcore=1") != std::string::npos,
              "a sign-in also writes the config file");
        unlink(paths.config.c_str());
        check(RaFiles::loadCredentials(paths, c) && c.user == "New" && slurp(paths.config).find("password=pw2") != std::string::npos,
              "a missing config file is written again");
        std::ofstream(paths.config) << "username=Hand\npassword=pw3\n";
        check(RaFiles::loadCredentials(paths, c) && c.user == "Hand" && c.password == "pw3", "an edit by hand is taken over");
        record.user = "Hand";
        record.score = 7;
        check(RaFiles::saveAccount(paths, record, error) && slurp(paths.account).find("Old") != std::string::npos, "the old files stay as they were");
        check(RaFiles::saveApiKey(paths, "", error) && RaFiles::loadApiKey(paths).empty() && !RaFiles::loadProfileCache(paths, fetched, json),
              "removing the key removes the saved profile, and the old file does not bring it back");
        RaFiles::forgetAccount(paths);
        check(!RaFiles::loadAccount(paths, record), "signed out");
        std::system(("rm -rf '" + dir + "'").c_str());
    }

    // ---- the API service's own lookup while a game runs (RaLookupService): hash -> game -> set, without a network
    {
        system("rm -rf /tmp/ra-lookup-test && mkdir -p /tmp/ra-lookup-test");
        RaFiles::Paths paths;
        paths.config = "/tmp/ra-lookup-test/retroachievements.cfg";
        paths.directory = "/tmp/ra-lookup-test";
        paths.account = "/tmp/ra-lookup-test/account.txt";
        paths.apiKey = "/tmp/ra-lookup-test/api-key.txt";
        const std::string rom = "/tmp/ra-lookup-test/Game.sfc", content(32768, 'x');
        std::ofstream(rom, std::ios::binary) << content;
        RaFiles::AccountRecord account;
        account.user = "blue182";
        std::string error;
        RaFiles::saveAccount(paths, account, error);
        RaFiles::saveApiKey(paths, "abcdefgh12345678", error);
        std::atomic<int> asked{0};
        std::atomic<bool> online{false}, on{true};
        const std::string list = "[{\"ID\":7,\"Hashes\":[\"" + RaGameHash::md5(content) + "\"]}]";
        apigui::RaLookupService lookup(paths, [&] { return on.load(); }, [&](const std::string &url, size_t, int, const std::atomic<bool> &) {
            ++asked;
            RaHttpResult r;
            if (!online) return r;
            r.status = 200;
            r.body = url.find("GetGameList") != std::string::npos ? list : R"({"ID":7,"Title":"Game","Achievements":{"1":{"Title":"First","Points":5}}})";
            return r;
        });
        auto settled = [&](const std::string &file) {
            std::string body;
            for (int i = 0; i < 200; ++i) {
                body = lookup.answer("_Console/SNES", file, false);
                if (body.find("searching") == std::string::npos && body.find("refreshing") == std::string::npos) break;
                usleep(10000);
            }
            return body;
        };
        on = false;
        check(lookup.answer("_Console/SNES", rom, false).find("unsupported") != std::string::npos && asked == 0, "lookup: switched off, nothing is asked");
        on = true;
        check(lookup.answer("", rom, false).find("unsupported") != std::string::npos, "lookup: a system without a core has none");
        check(lookup.answer("_Console/SNES", rom, false).find("searching") != std::string::npos, "lookup: nothing saved starts one");
        check(settled(rom).find("could not be reached") != std::string::npos && asked == 1, "lookup: a failure is told and not repeated at once");
        online = true;
        lookup.answer("_Console/SNES", rom, true);
        std::string body = settled(rom);
        check(body.find("\"saved\":true") != std::string::npos && body.find("First") != std::string::npos && RaFiles::rememberedGame(paths, rom) == 7, "lookup: the set is fetched and saved");
        const int after = asked;
        lookup.answer("_Console/SNES", rom, true);
        check(settled(rom).find("First") != std::string::npos && asked == after, "lookup: a set fetched just now is not asked again");
        const std::string other = "/tmp/ra-lookup-test/Other.sfc";
        std::ofstream(other, std::ios::binary) << std::string(32768, 'y');
        lookup.answer("_Console/SNES", other, false);
        check(settled(other).find("notFound") != std::string::npos, "lookup: an unknown ROM is notFound");
        system("rm -rf /tmp/ra-lookup-test");
    }

    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
