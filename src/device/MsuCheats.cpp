#include "MsuCheats.h"

#include <cctype>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <vector>
#include <sys/stat.h>

namespace MsuCheats {

namespace {

std::string lower(std::string s) {
    for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

std::string stemOf(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > 0) name.resize(dot);
    return name;
}

bool exists(const std::string &path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool copyFile(const std::string &from, const std::string &to) {
    std::ifstream in(from, std::ios::binary);
    if (!in) return false;
    const std::string tmp = to + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << in.rdbuf();
        if (!out) { out.close(); std::remove(tmp.c_str()); return false; }
    }
    if (std::rename(tmp.c_str(), to.c_str()) != 0) { std::remove(tmp.c_str()); return false; }
    return true;
}

// The cheat packs name their files "<game> [<CRC32>].zip"; Main only needs the name, so any CRC will do. Prefers an exact "<game>.zip".
std::string findOriginal(const std::string &dir, const std::string &original) {
    if (exists(dir + "/" + original + ".zip")) return original + ".zip";
    DIR *d = opendir(dir.c_str());
    if (!d) return std::string();
    const std::string prefix = original + " [";
    std::string found;
    while (const dirent *de = readdir(d)) {
        const std::string name = de->d_name;
        if (name.size() != prefix.size() + 8 + 5 || name.compare(0, prefix.size(), prefix) != 0) continue;
        if (name.compare(name.size() - 5, 5, "].zip") != 0) continue;
        bool hex = true;
        for (size_t i = prefix.size(); i < prefix.size() + 8; ++i) hex = hex && isxdigit((unsigned char)name[i]);
        if (hex && (found.empty() || name < found)) found = name;   // several regions' CRCs: the same pick every time
    }
    closedir(d);
    return found;
}

}  // namespace

std::string originalName(const std::string &stem) {
    // A group "(...)" or "[...]" whose text is MSU1 / MSU-1 / MSU 1 / MSU_1.
    for (size_t open = 0; open < stem.size(); ++open) {
        const char o = stem[open];
        if (o != '(' && o != '[') continue;
        const size_t close = stem.find(o == '(' ? ')' : ']', open + 1);
        if (close == std::string::npos) break;
        const std::string inner = lower(stem.substr(open + 1, close - open - 1));
        if (inner == "msu1" || inner == "msu-1" || inner == "msu 1" || inner == "msu_1") {
            std::string result = stem.substr(0, open) + stem.substr(close + 1);
            // Remove the gap the group leaves ("A (B) (MSU1)" -> "A (B)", "A (MSU1) (B)" -> "A (B)").
            const size_t gap = result.find("  ");
            if (gap != std::string::npos) result.erase(gap, 1);
            while (!result.empty() && result.back() == ' ') result.pop_back();
            while (!result.empty() && result.front() == ' ') result.erase(0, 1);
            return result;
        }
    }
    return std::string();
}

int link(const std::string &cheatDir, const std::string &romPath, const std::string &innerRom) {
    // Main looks for "<name of the file it loads>.zip": for an archived ROM that is the file inside ("bmr_msu1.sfc" -> "bmr_msu1.zip"), which often
    // carries no tag at all; the game's name is the one on the archive. So the original comes from whichever name has the tag, and each name gets a copy.
    std::string original = originalName(stemOf(romPath));
    if (original.empty() && !innerRom.empty()) original = originalName(stemOf(innerRom));
    if (original.empty()) return 0;
    const std::string file = findOriginal(cheatDir, original);
    if (file.empty()) return 0;
    int written = 0;
    std::vector<std::string> done;
    for (const std::string &source : {romPath, innerRom}) {
        if (source.empty()) continue;
        const std::string stem = stemOf(source);
        bool seen = false;
        for (const std::string &d : done) if (d == stem) seen = true;
        if (seen) continue;
        done.push_back(stem);
        const std::string to = cheatDir + "/" + stem + ".zip";
        if (exists(to)) continue;
        if (copyFile(cheatDir + "/" + file, to)) ++written;
    }
    return written;
}

}  // namespace MsuCheats
