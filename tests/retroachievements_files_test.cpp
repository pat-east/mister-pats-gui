// Host-side checks for the RetroAchievements files (src/legacy/bridge/settings/RaFiles.*): the config file the RA Main reads is
// shared with the owner and with the fork's own options, so a sign-in or sign-out may change the two credential lines and nothing else.
//
// Build and run:  make -C tests

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/legacy/bridge/settings/RaFiles.h"
#include "../src/legacy/bridge/settings/RaHttp.h"
#include "../src/legacy/bridge/settings/RaProfile.h"
#include "../src/legacy/bridge/settings/RaGameHash.h"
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
        check(RaProfile::imagePath("/Images/../x.png").empty() && RaProfile::imagePath("http://evil/x.png").empty() && RaProfile::imagePath("/Images/1.png") == "Images/1.png", "imagePath: only plain RetroAchievements paths");
        check(RaProfile::badgeName("12345") == "12345" && RaProfile::badgeName("../x").empty(), "badgeName: letters and digits only");
        patsgui::RaProfile bad;
        check(!RaProfile::parseSummary("{\"Error\":\"Invalid API Key\"}", bad, perr) && perr == "Invalid API Key", "an API error is reported with its words");
        check(!RaProfile::parseSummary("not json", bad, perr), "an unreadable answer is refused");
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

    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
