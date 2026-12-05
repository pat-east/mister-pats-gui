// Host-side checks for src/device/ExtraCoreCatalog.* and ExtraCoreInstaller.*: the catalog's validation and the installer's rules
// (verified staging, owned files only, adoption, conflicts, update, removal). Everything runs in a temporary directory.
// Build and run:  make -C tests

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include "../src/device/ExtraCoreCatalog.h"
#include "../src/device/ExtraCoreInstaller.h"
#include "../src/device/UpdateFiles.h"

using namespace extracores;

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
bool exists(const std::string &path) { struct stat st {}; return lstat(path.c_str(), &st) == 0; }
void put(const std::string &path, const std::string &data) {
    std::string cur;
    for (size_t i = 1; i < path.size(); ++i)
        if (path[i] == '/') { cur = path.substr(0, i); mkdir(cur.c_str(), 0755); }
    std::ofstream(path, std::ios::binary) << data;
}
std::string sha(const std::string &data, const std::string &scratch) {
    put(scratch, data);
    std::string h, e;
    UpdateFiles::sha256(scratch, h, e);
    return h;
}

// A tiny remote: URL -> content. The fake fetch writes it, or a wrong one.
struct Remote {
    std::vector<std::pair<std::string, std::string>> files;
    int fetches = 0;
    std::string corrupt;   // URL to serve wrong bytes of the right size
    std::string shortUrl;  // URL to serve too few bytes
    Fetch fetch() {
        return [this](const File &f, const std::string &dest, const std::atomic<bool> &, const std::function<void(uint64_t)> &progress, std::string &error) {
            ++fetches;
            for (const auto &p : files) {
                if (p.first != f.url) continue;
                std::string data = p.second;
                if (f.url == corrupt) data[0] = data[0] == 'x' ? 'y' : 'x';
                if (f.url == shortUrl) data.pop_back();
                put(dest, data);
                progress(data.size());
                return true;
            }
            error = "no such URL";
            return false;
        };
    }
};

struct World {
    std::string dir;
    Remote remote;
    Entry entry;
    explicit World(const std::string &name, const std::string &version = "1") {
        dir = "../build/tests/extra_" + name + "_" + std::to_string(getpid());
        std::string cmd = "rm -rf '" + dir + "'";
        (void)!system(cmd.c_str());
        mkdir("../build", 0755); mkdir("../build/tests", 0755);
        mkdir(dir.c_str(), 0755);
        entry.id = "demo-core";
        entry.title = "Demo";
        entry.summary = "demo";
        entry.version = version;
        addFile("_Extra/cores/Arcade-Demo_" + version + ".rbf", "core-bytes-" + version);
        addFile("_Extra/Demo.mra", "mra-bytes");
    }
    ~World() { std::string cmd = "rm -rf '" + dir + "'"; (void)!system(cmd.c_str()); }
    void addFile(const std::string &dest, const std::string &data) {
        File f;
        f.url = "https://example.invalid/" + std::to_string(entry.files.size()) + "/" + dest;
        f.sha256 = sha(data, dir + "/.scratch");
        f.size = data.size();
        f.dest = dest;
        entry.files.push_back(f);
        remote.files.emplace_back(f.url, data);
    }
    Options options() {
        Options o;
        o.root = dir;
        o.fetch = remote.fetch();
        return o;
    }
    std::string path(const std::string &rel) const { return dir + "/" + rel; }
};

const char *kGoodFile = R"({"url":"https://example.invalid/a.rbf","sha256":"13196e8d5cce87649b2c0af97d2983933758ca02c67c1e0ec5948da5d391c41c","size":10,"dest":"_Extra/cores/a.rbf"})";

std::string catalogWith(const std::string &files, const std::string &games = "[]") {
    return R"({"entries":[{"id":"x","title":"X","summary":"s","source":"https://example.invalid/x","version":"1","files":[)" + files + R"(],"games":)" + games + "}]}";
}

void catalogTests() {
    std::vector<Entry> out;
    std::string error;
    check(parseCatalog(catalogWith(kGoodFile), out, error) && out.size() == 1, "catalog: a plain entry parses");
    const auto &built = builtInCatalog();
    check(built.size() == 2 && built[0].id == "killer-instinct" && built[1].id == "killer-instinct-2", "catalog: the built-in catalog has Killer Instinct and Killer Instinct 2");
    if (built.size() == 2) {
        check(built[0].files.size() == 2 && built[1].files.size() == 2 && built[0].games.size() == 1 && built[1].games.size() == 1, "catalog: each game is its own entry with 2 files and 1 game");
        check(built[0].files[0].dest == built[1].files[0].dest && built[0].files[0].sha256 == built[1].files[0].sha256, "catalog: both entries share the same core file");
        bool rbf = false;
        for (const File &f : built[0].files) if (f.dest == "_Extra/cores/Arcade-KillerInstinct_20261119.rbf") rbf = true;
        check(rbf, "catalog: the RBF name starts with Arcade-<rbf tag> as the arcade loader needs");
    }
    auto bad = [&](const std::string &file, const char *what) {
        std::vector<Entry> o;
        std::string e;
        check(!parseCatalog(catalogWith(file), o, e) && o.empty(), what);
    };
    const std::string base = kGoodFile;
    auto replace = [&](const std::string &a, const std::string &b) { std::string s = base; s.replace(s.find(a), a.size(), b); return s; };
    bad(replace("_Extra/cores/a.rbf", "../x"), "catalog: refuses a destination climbing out");
    bad(replace("_Extra/cores/a.rbf", "_Extra/../etc/x"), "catalog: refuses .. inside a destination");
    bad(replace("_Extra/cores/a.rbf", "/etc/passwd"), "catalog: refuses an absolute destination");
    bad(replace("_Extra/cores/a.rbf", "games/mame/x.zip"), "catalog: refuses a destination outside the allowed folders");
    bad(replace("_Extra/cores/a.rbf", "_Arcade/cores/a.rbf"), "catalog: refuses the official _Arcade folder");
    bad(replace("_Extra/cores/a.rbf", "_Extra/a;b"), "catalog: refuses odd characters in a destination");
    bad(replace("https://example.invalid/a.rbf", "http://example.invalid/a.rbf"), "catalog: refuses a plain http URL");
    bad(replace("https://example.invalid/a.rbf", "https://example.invalid/a b"), "catalog: refuses a URL with a space");
    bad(replace("13196e8d", "13196E8D"), "catalog: refuses an uppercase or malformed SHA-256");
    bad(replace("\"size\":10", "\"size\":0"), "catalog: refuses a zero size");
    bad(std::string(kGoodFile) + "," + kGoodFile, "catalog: refuses a duplicate destination");
    check(!parseCatalog(catalogWith(kGoodFile, R"([{"id":"g","title":"G","mra":"_Extra/none.mra"}])"), out, error), "catalog: a game's MRA must be one of the files");
    check(!parseCatalog("{\"entries\":", out, error), "catalog: refuses broken JSON");
    check(validDestination("_Extra/Killer Instinct (v1.5d).mra"), "catalog: spaces and parentheses are fine in a destination");
    {   // a shared file must be the same file in every entry
        const std::string a = std::string(kGoodFile);
        std::string b = a;
        b.replace(b.find("\"size\":10"), 10, "\"size\":11");
        const std::string two = R"({"entries":[)" + std::string(R"({"id":"a","title":"A","summary":"s","source":"https://x.invalid/","version":"1","files":[)") + a + "]}," +
                                std::string(R"({"id":"b","title":"B","summary":"s","source":"https://x.invalid/","version":"1","files":[)") + b + "]}]}";
        std::vector<Entry> o2;
        std::string e2;
        check(!parseCatalog(two, o2, e2) && o2.empty(), "catalog: refuses entries that disagree about a shared file");
    }
}

void installTests() {
    {   // clean install
        World w("clean");
        Result r = install(w.entry, w.options());
        check(r.outcome == Outcome::Ok, "install: a clean install succeeds");
        check(slurp(w.path("_Extra/Demo.mra")) == "mra-bytes", "install: the file is in place");
        check(exists(recordPath(w.dir, "demo-core")), "install: the record is written");
        check(!exists(stagePath(w.dir, "demo-core")), "install: the staging folder is gone");
        check(inspect(w.entry, w.dir).installation == Installation::Ready, "install: inspect says Ready");
        const int before = w.remote.fetches;
        r = install(w.entry, w.options());
        check(r.outcome == Outcome::Ok && w.remote.fetches == before, "install: again downloads nothing");
    }
    {   // adoption
        World w("adopt");
        put(w.path("_Extra/cores/Arcade-Demo_1.rbf"), "core-bytes-1");
        put(w.path("_Extra/Demo.mra"), "mra-bytes");
        check(inspect(w.entry, w.dir).installation == Installation::Adoptable, "adopt: identical files by hand are Adoptable");
        const Result r = install(w.entry, w.options());
        check(r.outcome == Outcome::Ok && w.remote.fetches == 0, "adopt: adopted without a download");
        check(inspect(w.entry, w.dir).installation == Installation::Ready, "adopt: then Ready");
    }
    {   // partial
        World w("partial");
        put(w.path("_Extra/Demo.mra"), "mra-bytes");
        check(inspect(w.entry, w.dir).installation == Installation::Partial, "partial: one file there, one missing");
        const Result r = install(w.entry, w.options());
        check(r.outcome == Outcome::Ok && w.remote.fetches == 1, "partial: only the missing file is downloaded");
    }
    {   // conflict
        World w("conflict");
        put(w.path("_Extra/Demo.mra"), "the user's own edit");
        check(inspect(w.entry, w.dir).installation == Installation::Different, "conflict: another file is Different");
        Result r = install(w.entry, w.options());
        check(r.outcome == Outcome::Refused && r.conflicts.size() == 1, "conflict: refused, with the file named");
        check(slurp(w.path("_Extra/Demo.mra")) == "the user's own edit", "conflict: the file is untouched");
        check(!exists(w.path("_Extra/cores/Arcade-Demo_1.rbf")) && !exists(recordPath(w.dir, "demo-core")), "conflict: nothing else was written");
        Options o = w.options();
        o.replaceDifferent = true;
        r = install(w.entry, o);
        check(r.outcome == Outcome::Ok && slurp(w.path("_Extra/Demo.mra")) == "mra-bytes", "conflict: replaced when allowed");
        check(slurp(previousPath(w.dir, "demo-core") + "/_Extra/Demo.mra") == "the user's own edit", "conflict: the old file is kept in previous/");
    }
    {   // bad downloads
        World w("corrupt");
        w.remote.corrupt = w.entry.files[1].url;
        Result r = install(w.entry, w.options());
        check(r.outcome == Outcome::Failed, "verify: a wrong checksum fails");
        check(!exists(w.path("_Extra/Demo.mra")) && !exists(w.path("_Extra/cores/Arcade-Demo_1.rbf")), "verify: nothing is placed (not even the good file)");
        check(!exists(stagePath(w.dir, "demo-core")) && !exists(recordPath(w.dir, "demo-core")), "verify: staging removed, no record");
        World s("short");
        s.remote.shortUrl = s.entry.files[0].url;
        r = install(s.entry, s.options());
        check(r.outcome == Outcome::Failed && !exists(s.path("_Extra/Demo.mra")), "verify: a wrong size fails");
        World n("nourl");
        n.entry.files[0].url = "https://example.invalid/gone";
        r = install(n.entry, n.options());
        check(r.outcome == Outcome::Failed, "verify: a failed download fails the install");
    }
    {   // cancel
        World w("cancel");
        std::atomic<bool> cancel{false};
        Options o = w.options();
        o.cancel = &cancel;
        Fetch inner = o.fetch;
        o.fetch = [&](const File &f, const std::string &d, const std::atomic<bool> &c, const std::function<void(uint64_t)> &p, std::string &e) {
            const bool ok = inner(f, d, c, p, e);
            cancel = true;
            return ok;
        };
        const Result r = install(w.entry, o);
        check(r.outcome == Outcome::Cancelled, "cancel: honoured before the card is touched");
        check(!exists(w.path("_Extra/Demo.mra")) && !exists(stagePath(w.dir, "demo-core")), "cancel: nothing placed, staging removed");
    }
    {   // space
        World w("space");
        Options o = w.options();
        o.minFreeBytes = 100;
        const Result r = install(w.entry, o);
        check(r.outcome == Outcome::Refused && w.remote.fetches == 0, "space: refused before downloading anything");
    }
    {   // damaged
        World w("damaged");
        install(w.entry, w.options());
        put(w.path("_Extra/Demo.mra"), "changed after install");
        check(inspect(w.entry, w.dir).installation == Installation::Damaged, "damaged: a changed owned file is Damaged");
        unlink(w.path("_Extra/Demo.mra").c_str());
        check(inspect(w.entry, w.dir).installation == Installation::Damaged, "damaged: a removed owned file is Damaged");
        const Result r = install(w.entry, w.options());
        check(r.outcome == Outcome::Refused || r.outcome == Outcome::Ok, "damaged: repair does not crash");
    }
}

void updateTests() {
    World v1("update", "1");
    install(v1.entry, v1.options());
    // version 2: the core changes, the MRA stays, and a new file is added
    Entry v2 = v1.entry;
    v2.version = "2";
    v2.files.clear();
    World helper("helper2", "2");
    v2.files = helper.entry.files;   // core 2 + the same MRA
    for (const auto &p : helper.remote.files) v1.remote.files.push_back(p);
    check(inspect(v2, v1.dir).installation == Installation::UpdateAvailable, "update: recorded and untouched is UpdateAvailable");
    const Result r = install(v2, v1.options());
    check(r.outcome == Outcome::Ok, "update: succeeds");
    check(slurp(v1.path("_Extra/cores/Arcade-Demo_2.rbf")) == "core-bytes-2", "update: the new core is in place");
    check(!exists(v1.path("_Extra/cores/Arcade-Demo_1.rbf")), "update: the old core is gone from the cores folder");
    check(slurp(previousPath(v1.dir, "demo-core") + "/_Extra/cores/Arcade-Demo_1.rbf") == "core-bytes-1", "update: the old core is kept in previous/");
    check(inspect(v2, v1.dir).installation == Installation::Ready && slurp(recordPath(v1.dir, "demo-core")).find("version 2") != std::string::npos, "update: the record names the new version");
}

void sharedTests() {
    // two entries share the core: Killer Instinct and Killer Instinct 2
    World w("shared");
    Entry a = w.entry;                       // core + Demo.mra
    a.id = "game-a";
    Entry b = w.entry;
    b.id = "game-b";
    b.files.pop_back();
    w.addFile("_Extra/DemoTwo.mra", "mra-two");
    b.files.push_back(w.entry.files.back());
    w.entry.files.pop_back();
    check(install(a, w.options()).outcome == Outcome::Ok, "shared: the first game installs");
    const int before = w.remote.fetches;
    check(install(b, w.options()).outcome == Outcome::Ok, "shared: the second game installs");
    check(w.remote.fetches == before + 1, "shared: only the second game's own file is downloaded (the core is there)");
    Result r = uninstall(a, w.dir);
    check(r.outcome == Outcome::Ok && r.shared.size() == 1, "shared: removing the first game reports the shared core");
    check(exists(w.path("_Extra/cores/Arcade-Demo_1.rbf")), "shared: the core stays while the second game uses it");
    check(!exists(w.path("_Extra/Demo.mra")), "shared: the first game's own file is gone");
    r = uninstall(b, w.dir);
    check(r.outcome == Outcome::Ok && !exists(w.path("_Extra/cores/Arcade-Demo_1.rbf")) && !exists(w.path("_Extra/DemoTwo.mra")), "shared: removing the last game removes the core too");
}

void uninstallTests() {
    World w("remove");
    install(w.entry, w.options());
    put(w.path("games/mame/demo.zip"), "the user's game data");
    put(w.path("games/demo/save.nvm"), "a save");
    put(w.path("_Extra/Demo.mra"), "changed after install");
    const Result r = uninstall(w.entry, w.dir);
    check(r.outcome == Outcome::Ok, "uninstall: succeeds");
    check(!exists(w.path("_Extra/cores/Arcade-Demo_1.rbf")), "uninstall: an unchanged owned file is removed");
    check(exists(w.path("_Extra/Demo.mra")) && r.kept.size() == 1, "uninstall: a changed file is kept and reported");
    check(slurp(w.path("games/mame/demo.zip")) == "the user's game data" && exists(w.path("games/demo/save.nvm")), "uninstall: game data and saves are untouched");
    check(!exists(recordPath(w.dir, "demo-core")), "uninstall: the record is gone");
    check(uninstall(w.entry, w.dir).outcome == Outcome::Refused, "uninstall: a core not installed by the GUI is refused");
}

void workerTests() {
    World w("worker");
    std::vector<Entry> catalog{w.entry};
    ExtraCoreInstaller installer(w.dir, w.remote.fetch(), &catalog);
    check(!installer.startInstall("nope", false), "worker: an unknown id is refused");
    check(installer.requestInspection("demo-core"), "worker: inspection starts");
    auto wait = [&] { for (int i = 0; i < 500 && installer.snapshot().busy(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10)); };
    wait();
    Status s;
    check(installer.statusOf("demo-core", s) && s.installation == Installation::NotInstalled, "worker: not installed at first");
    check(installer.startInstall("demo-core", false), "worker: install starts");
    wait();
    check(installer.snapshot().state == ExtraCoreInstaller::State::Done, "worker: install ends Done");
    check(installer.statusOf("demo-core", s) && s.installation == Installation::Ready, "worker: status is Ready afterwards");
    check(installer.startUninstall("demo-core"), "worker: uninstall starts");
    wait();
    check(installer.statusOf("demo-core", s) && s.installation == Installation::NotInstalled, "worker: removed afterwards");
}

}  // namespace

int main() {
    catalogTests();
    installTests();
    updateTests();
    sharedTests();
    uninstallTests();
    workerTests();
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
