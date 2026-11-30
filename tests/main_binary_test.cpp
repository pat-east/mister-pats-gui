// Host-side checks for src/legacy/MainBinary.*: what may replace MiSTer_gui (the file that boots the MiSTer) and how it is put in place.
// Build and run:  make -C tests

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "../src/device/MainBinary.h"
#include "../src/device/UpdateFiles.h"

namespace {

int failures = 0;
void check(bool condition, const char *what) {
    std::printf("%-70s %s\n", what, condition ? "ok" : "FAILED");
    if (!condition) ++failures;
}

std::string slurp(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream b;
    b << in.rdbuf();
    return b.str();
}

// A file that looks like the real thing: ELF32 LE, ARM, hard-float, 2 MB, with the loader string inside. `tweak` changes one header byte.
std::string fakeMain(const std::string &path, int tweakOffset = -1, unsigned char tweakValue = 0, bool withString = true, size_t size = 2 * 1024 * 1024, char fill = 'x') {
    std::string data(size, fill);
    const unsigned char header[52] = {0x7f, 'E', 'L', 'F', 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 40, 0, 1, 0, 0, 0, 0, 0, 0, 0, 52, 0, 0, 0,
                                      0, 0, 0, 0, 0x00, 0x04, 0x00, 0x05, 52, 0, 32, 0, 1, 0, 40, 0, 0, 0, 0, 0};
    for (size_t i = 0; i < sizeof(header); ++i) data[i] = char(header[i]);
    if (withString) {
        const std::string s = "/media/fat/mister-pat/logs/loader.log";
        data.replace(1000, s.size(), s);
    }
    if (tweakOffset >= 0) data[size_t(tweakOffset)] = char(tweakValue);
    std::ofstream(path, std::ios::binary) << data;
    return path;
}

std::string hashOf(const std::string &path) {
    std::string h, e;
    UpdateFiles::sha256(path, h, e);
    return h;
}

}  // namespace

int main() {
    char tmpl[] = "/tmp/main_binary_test_XXXXXX";
    const std::string root = mkdtemp(tmpl);
#ifdef __APPLE__
    // macOS has no GNU-format `sha256sum`; UpdateFiles::sha256 runs it by name, so put a shim first on PATH for the host test.
    mkdir((root + "/bin").c_str(), 0755);
    std::ofstream(root + "/bin/sha256sum") << "#!/bin/sh\nexec shasum -a 256\n";
    chmod((root + "/bin/sha256sum").c_str(), 0755);
    setenv("PATH", (root + "/bin:" + getenv("PATH")).c_str(), 1);
#endif
    MainBinary::Paths paths;
    paths.root = root;
    std::string err;

    // ---- validate
    check(MainBinary::validate(fakeMain(root + "/ok"), err), "a well-formed ARM hard-float Main passes");
    check(!MainBinary::validate(fakeMain(root + "/a", 0, 0x00), err), "no ELF magic is refused");
    check(!MainBinary::validate(fakeMain(root + "/b", 4, 2), err), "a 64-bit ELF is refused");
    check(!MainBinary::validate(fakeMain(root + "/c", 18, 62), err), "an x86-64 machine type is refused");
    check(!MainBinary::validate(fakeMain(root + "/d", 37, 0x00), err), "a soft-float ARM program is refused");
    check(!MainBinary::validate(fakeMain(root + "/e", -1, 0, false), err), "a program without the loader error string is refused");
    check(!MainBinary::validate(fakeMain(root + "/f", -1, 0, true, 4096), err), "a tiny file is refused");
    check(!MainBinary::validate(fakeMain(root + "/g", -1, 0, true, 17 * 1024 * 1024), err), "a huge file is refused");
    check(!MainBinary::validate(root + "/missing", err), "a missing file is refused");

    // ---- compare
    const std::string oldMain = fakeMain(paths.installed(), -1, 0, true, 2 * 1024 * 1024, 'a');
    const std::string oldHash = hashOf(oldMain);
    check(MainBinary::compare(paths, oldHash, err) == MainBinary::Compare::Same, "compare: same hash");
    check(MainBinary::compare(paths, std::string(64, '0'), err) == MainBinary::Compare::Different, "compare: different hash");
    MainBinary::Paths empty;
    empty.root = root + "/nowhere";
    check(MainBinary::compare(empty, oldHash, err) == MainBinary::Compare::Missing, "compare: no installed file");

    // ---- commit: the new one goes in, the old one stays as .previous
    const std::string staged = fakeMain(paths.incoming(), -1, 0, true, 2 * 1024 * 1024, 'b');
    const std::string newHash = hashOf(staged);
    check(!MainBinary::commit(paths, staged, std::string(64, '1'), err), "commit refuses a file that does not match the release hash");
    check(hashOf(paths.installed()) == oldHash, "...and leaves the installed file untouched");
    check(!MainBinary::commit(paths, fakeMain(paths.incoming(), -1, 0, false, 2 * 1024 * 1024, 'c'), hashOf(paths.incoming()), err), "commit refuses a file that fails validate");
    check(hashOf(paths.installed()) == oldHash, "...and leaves the installed file untouched (validate)");
    fakeMain(paths.incoming(), -1, 0, true, 2 * 1024 * 1024, 'b');
    check(MainBinary::commit(paths, paths.incoming(), newHash, err), "commit installs a verified file");
    check(hashOf(paths.installed()) == newHash, "the new file is the installed one");
    check(hashOf(paths.previous()) == oldHash, "the old file is kept as MiSTer_gui.previous");
    struct stat st {};
    check(stat(paths.installed().c_str(), &st) == 0 && (st.st_mode & 0111) == 0111, "the installed file is executable");
    check(stat(paths.incoming().c_str(), &st) != 0, "no MiSTer_gui.new is left behind");
    check(MainBinary::compare(paths, newHash, err) == MainBinary::Compare::Same, "compare now says: same");

    // ---- a second update replaces .previous with the one before it (one generation only)
    fakeMain(paths.incoming(), -1, 0, true, 2 * 1024 * 1024, 'd');
    const std::string thirdHash = hashOf(paths.incoming());
    check(MainBinary::commit(paths, paths.incoming(), thirdHash, err) && hashOf(paths.previous()) == newHash, "a second update keeps exactly one previous generation");

    for (const char *n : {"ok", "a", "b", "c", "d", "e", "f", "g", "MiSTer_gui", "MiSTer_gui.previous", "bin/sha256sum"}) unlink((root + "/" + n).c_str());
    rmdir((root + "/bin").c_str());
    rmdir(root.c_str());
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
