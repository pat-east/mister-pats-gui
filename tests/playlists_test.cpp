// Host-side checks for the user's game playlists (src/device/Playlists.*, docs: _vnext/vnext.md "Game playlists"):
// name rules, ordering, the two-file storage, append on add, rewrite on remove, rename touching only the title file,
// orphans, damaged files, a failed write, and the 1000+ games budget. Build and run:  make -C tests

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "Playlists.h"

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-92s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string slurp(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}
void spit(const std::string &path, const std::string &text) { std::ofstream(path, std::ios::binary) << text; }
bool exists(const std::string &path) { struct stat st; return ::stat(path.c_str(), &st) == 0; }
long long fileSize(const std::string &path) { struct stat st; return ::stat(path.c_str(), &st) == 0 ? (long long)st.st_size : -1; }

double ms(std::chrono::steady_clock::time_point a) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
}

using R = Playlists::Result;

}  // namespace

int main() {
    char tmpl[] = "/tmp/playlists_test_XXXXXX";
    const std::string root = ::mkdtemp(tmpl);
    const std::string dir = root + "/playlists";

    {
        Playlists p(dir);
        p.load();
        check(p.lists().empty(), "a missing directory is no playlists");

        std::string clean;
        check(p.checkName("  Road trip  ", clean) == R::Ok && clean == "Road trip", "name is trimmed");
        check(p.checkName("", clean) == R::Empty && p.checkName("   ", clean) == R::Empty, "empty name rejected");
        check(p.checkName("a\tb", clean) == R::Empty, "control character rejected");
        check(p.checkName(std::string(33, 'x'), clean) == R::TooLong && p.checkName(std::string(32, 'x'), clean) == R::Ok, "32 characters at most");
        std::string umlauts;
        for (int i = 0; i < 32; ++i) umlauts += "\xC3\xA4";
        check(p.checkName(umlauts, clean) == R::Ok, "the limit counts characters, not bytes");
        check(p.checkName("favorites", clean) == R::Reserved && p.checkName("Recently Played", clean) == R::Reserved, "built-in names are reserved, any case");

        std::string idB, idA, idC;
        check(p.create("Beta", "controller", idB) == R::Ok && idB.size() == 8, "create: an 8-character id");
        check(p.create("alpha", "", idA) == R::Ok && p.find(idA)->icon == "images", "create: default icon images");
        check(p.create("ALPHA", "images", idC) == R::Exists, "create: name unique ignoring case");
        check(p.create("Gamma", "Bad Icon", idC) == R::BadIcon, "create: bad icon rejected");
        check(p.lists().size() == 2 && p.lists()[0].name == "alpha" && p.lists()[1].name == "Beta", "lists are sorted by name, case-insensitive");
        check(exists(dir + "/" + idB + ".title.txt") && exists(dir + "/" + idB + ".games.txt"), "two files per playlist");
        check(slurp(dir + "/" + idB + ".title.txt") == "Beta\ncontroller\n", "title file: name, icon");

        // add: append one line
        check(p.add(idB, "SNES", "/g/snes/Zelda.sfc", "Zelda") == R::Ok, "add");
        const long long size1 = fileSize(dir + "/" + idB + ".games.txt");
        check(p.add(idB, "NES", "/g/nes/Mario.nes", "Mario") == R::Ok, "add a second game");
        check(fileSize(dir + "/" + idB + ".games.txt") > size1 && slurp(dir + "/" + idB + ".games.txt").rfind("SNES\t/g/snes/Zelda.sfc\tZelda\n", 0) == 0, "add appends, the first line is untouched");
        check(p.add(idB, "NES", "/g/nes/Mario.nes", "Mario") == R::Duplicate, "no duplicate");
        check(p.contains(idB, "/g/nes/Mario.nes") && !p.contains(idA, "/g/nes/Mario.nes"), "contains");
        p.add(idA, "NES", "/g/nes/Mario.nes", "Mario");
        check(p.listsContaining("/g/nes/Mario.nes").size() == 2 && p.listsContaining("/nope").empty(), "listsContaining");
        check(p.add("deadbeef", "x", "/y", "y") == R::NotFound, "add to an unknown list");

        // rename touches only the title file
        const std::string gamesBefore = slurp(dir + "/" + idB + ".games.txt");
        check(p.rename(idB, "Zeta") == R::Ok && p.lists()[1].name == "Zeta", "rename re-sorts");
        check(slurp(dir + "/" + idB + ".games.txt") == gamesBefore, "rename leaves the games file bytes unchanged");
        check(p.rename(idB, "alpha") == R::Exists && p.rename(idB, "Zeta") == R::Ok, "rename: taken name rejected, own name fine");
        check(p.setIcon(idB, "trophy") == R::Ok && slurp(dir + "/" + idB + ".title.txt") == "Zeta\ntrophy\n", "icon change rewrites the title");

        // remove paths rewrites the one file
        check(p.removePaths(idB, {"/g/snes/Zelda.sfc", "/not/there"}) == R::Ok && p.find(idB)->entries.size() == 1 && !p.contains(idB, "/g/snes/Zelda.sfc"), "removePaths");
        check(slurp(dir + "/" + idB + ".games.txt") == "NES\t/g/nes/Mario.nes\tMario\n", "removePaths rewrote the file");
        check(!exists(dir + "/" + idB + ".games.txt.tmp"), "no temp file left");

        // reload round trip
        Playlists q(dir);
        q.load();
        check(q.lists().size() == 2 && q.find(idB)->name == "Zeta" && q.find(idB)->icon == "trophy" && q.find(idB)->entries.size() == 1, "load: the round trip");
        check(q.contains(idA, "/g/nes/Mario.nes"), "load: the path set is rebuilt");

        // orphan, damaged files
        spit(dir + "/12345678.games.txt", "NES\t/x\tX\n");
        spit(dir + "/aaaaaaaa.title.txt", "Damaged\nnot an icon!\n");
        spit(dir + "/aaaaaaaa.games.txt", "garbage line\n\t\nNES\t/ok/one.nes\tOne\nNES\t/ok/one.nes\tOne again\nSNES\t/ok/two.sfc\n");
        spit(dir + "/bbbbbbbb.title.txt", "\n\n");
        spit(dir + "/notanid.title.txt", "Nope\nimages\n");
        Playlists d(dir);
        d.load();
        check(d.find("12345678") == nullptr, "a games file without a title is ignored");
        check(d.find("bbbbbbbb") == nullptr && d.lists().size() == 3, "a title without a name is ignored, a non-id file too");
        const Playlists::List *dam = d.find("aaaaaaaa");
        check(dam && dam->icon == "images" && dam->entries.size() == 2, "damaged lines and duplicates skipped, a bad icon reads as images");
        check(dam && dam->entries[1].name == "two.sfc", "an entry without a name gets the file name");
        check(d.add("aaaaaaaa", "NES", "/p/with\ttab", "N\nL") == R::Ok && d.find("aaaaaaaa")->entries.back().path == "/p/with tab", "tabs and newlines in a name or path are flattened");

        // delete
        check(p.remove(idA) == R::Ok && !exists(dir + "/" + idA + ".title.txt") && !exists(dir + "/" + idA + ".games.txt"), "remove deletes both files");
        check(p.find(idA) == nullptr && p.remove(idA) == R::NotFound, "remove: gone, then not found");

        // generation
        const unsigned g = p.generation();
        p.add(idB, "NES", "/g/nes/New.nes", "New");
        check(p.generation() != g, "generation rises with a change");
        const unsigned g2 = p.generation();
        p.add(idB, "NES", "/g/nes/New.nes", "New");
        p.setIcon(idB, "trophy");
        check(p.generation() == g2, "generation does not rise without a change");

        // failed write: the list is rolled back
        ::chmod(dir.c_str(), 0555);
        if (::access(dir.c_str(), W_OK) != 0) {   // not root: the directory really is read-only
            const std::string before = p.find(idB)->name;
            check(p.rename(idB, "Other") == R::WriteFailed && p.find(idB)->name == before, "a failed write leaves the list as it was (rename)");
            check(p.removePaths(idB, {"/g/nes/Mario.nes"}) == R::WriteFailed && p.contains(idB, "/g/nes/Mario.nes"), "a failed write leaves the list as it was (remove)");
        }
        ::chmod(dir.c_str(), 0755);
    }

    // 1000+ games per playlist: the budget (5000 entries, 20 lists)
    {
        const std::string bigDir = root + "/big";
        Playlists p(bigDir);
        std::vector<std::string> ids;
        for (int i = 0; i < 20; ++i) {
            std::string id;
            p.create("List " + std::to_string(i), "images", id);
            ids.push_back(id);
        }
        auto t = std::chrono::steady_clock::now();
        for (int i = 0; i < 5000; ++i) p.add(ids[0], "SNES", "/media/usb0/games/SNES/Some Game Number " + std::to_string(i) + " (Europe).sfc", "Some Game Number " + std::to_string(i));
        const double addMs = ms(t);
        for (size_t l = 1; l < ids.size(); ++l)
            for (int i = 0; i < 1000; ++i) p.add(ids[l], "NES", "/media/fat/games/NES/Game " + std::to_string(i) + ".nes", "Game " + std::to_string(i));
        std::printf("  5000 adds in one list (append each): %.1f ms\n", addMs);

        Playlists q(bigDir);
        t = std::chrono::steady_clock::now();
        q.load();
        const double loadMs = ms(t);
        size_t total = 0;
        for (const auto &l : q.lists()) total += l.entries.size();
        std::printf("  load 20 lists, %zu entries: %.1f ms\n", total, loadMs);
        check(total == 24000, "load: every entry is there");

        t = std::chrono::steady_clock::now();
        size_t hits = 0;
        for (int i = 0; i < 100000; ++i) hits += q.listsContaining("/media/fat/games/NES/Game " + std::to_string(i % 1000) + ".nes").size();
        const double lookMs = ms(t);
        std::printf("  100000 'which lists hold this game' lookups: %.1f ms\n", lookMs);
        check(hits == 100000 * 19, "lookups find the right lists");

        std::vector<std::string> drop;
        for (int i = 0; i < 500; ++i) drop.push_back("/media/usb0/games/SNES/Some Game Number " + std::to_string(i) + " (Europe).sfc");
        t = std::chrono::steady_clock::now();
        q.removePaths(ids[0], drop);
        const double removeMs = ms(t);
        std::printf("  remove 500 of 5000 (one rewrite): %.1f ms\n", removeMs);

        // Generous budgets: the target is an A9 at 800 MHz, a development machine is far faster; the asserts only catch an O(n^2) slip.
        check(addMs < 3000 && loadMs < 1500 && lookMs < 1500 && removeMs < 500, "within the budget (5000 entries, 20 lists)");
    }

    int rc = std::system(("rm -rf '" + root + "'").c_str());
    (void)rc;
    std::printf("\n%s\n", failures ? "FAILURES" : "all ok");
    return failures ? 1 : 0;
}
