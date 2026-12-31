#include "RomId.h"

#include "db/Cache.h"

#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "Archive.h"
#include "DebugLog.h"
#include "Fingerprint.h"

namespace romid {
namespace {

std::string idOf(long long size, unsigned long crc) {
    char text[32];
    std::snprintf(text, sizeof text, "%lld-%08lx", size, crc);
    return text;
}

bool ends(const std::string &path, const char *suffix) {
    const size_t length = std::char_traits<char>::length(suffix);
    return path.size() > length && strcasecmp(path.c_str() + path.size() - length, suffix) == 0;
}

std::string lowerEnd(const std::string &name) {
    const size_t dot = name.find_last_of('.');
    std::string ext = dot == std::string::npos ? std::string() : name.substr(dot + 1);
    for (char &c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    return ext;
}

// The file the cue sheet's first track is in; empty when it names none that is there.
std::string firstTrack(const std::string &folder, const std::string &cue) {
    std::ifstream in(folder + "/" + cue);
    for (std::string line; std::getline(in, line);) {
        const size_t file = line.find("FILE");
        const size_t open = file == std::string::npos ? file : line.find('"', file);
        const size_t close = open == std::string::npos ? open : line.find('"', open + 1);
        if (close == std::string::npos) continue;
        const std::string track = folder + "/" + line.substr(open + 1, close - open - 1);
        struct stat st;
        return stat(track.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? track : std::string();
    }
    return {};
}

// What a disc game's folder is recognized by: the first track of its first cue sheet, else its first CHD, else its first image; a
// folder of disc folders by the first of them. Empty: no disc there.
std::string discImage(const std::string &folder, int depth = 1) {
    std::vector<std::string> files, folders;
    DIR *d = opendir(folder.c_str());
    if (!d) return {};
    while (dirent *entry = readdir(d)) {
        const std::string name = entry->d_name;
        if (name[0] == '.') continue;
        struct stat st;
        if (stat((folder + "/" + name).c_str(), &st) != 0) continue;
        (S_ISDIR(st.st_mode) ? folders : files).push_back(name);
    }
    closedir(d);
    std::sort(files.begin(), files.end());
    std::sort(folders.begin(), folders.end());
    for (const std::string &name : files)
        if (lowerEnd(name) == "cue") {
            const std::string track = firstTrack(folder, name);
            if (!track.empty()) return track;
        }
    for (const char *wanted : {"chd", "iso", "gdi", "img", "bin"})
        for (const std::string &name : files)
            if (lowerEnd(name) == wanted) return folder + "/" + name;
    for (const std::string &name : folders) {
        const std::string found = depth > 0 ? discImage(folder + "/" + name, depth - 1) : std::string();
        if (!found.empty()) return found;
    }
    return {};
}

// What the id is read from: the path itself, the archive it is in, or the disc in a folder. False: nothing with an id is there.
bool source(const std::string &path, std::string &file, std::string &member, struct stat &st) {
    if (!Archive::splitMember(path, file, member)) { file = path; member.clear(); }
    if (stat(file.c_str(), &st) != 0) return false;
    if (S_ISDIR(st.st_mode)) {
        file = discImage(file);
        if (file.empty() || stat(file.c_str(), &st) != 0) return false;
    }
    return S_ISREG(st.st_mode) && !ends(file, ".mgl");
}

std::string ofArchive(const std::string &archive, const std::string &member, const std::vector<std::string> &extensions) {
    std::vector<ArchiveEntry> found;
    if (!member.empty()) {
        for (const ArchiveEntry &entry : Archive::list(archive))
            if (entry.name == member) found.push_back(entry);
    } else {
        found = Archive::roms(archive, extensions);
        if (found.empty()) {   // a system without a list of extensions: the one file there is
            std::vector<ArchiveEntry> all = Archive::list(archive);
            if (all.size() == 1) found = all;
        }
    }
    std::string best;
    for (const ArchiveEntry &entry : found) {
        const std::string id = idOf(entry.size, entry.crc32);
        if (best.empty() || id < best) best = id;
    }
    return best;
}

long long sampleAt(long long size, int i) { return (size - kSampleBlock) * i / (kSamples - 1); }

// CRC32 over the sample blocks only: the file is not read through.
std::string sampled(FILE *file, long long size) {
    std::vector<unsigned char> block(static_cast<size_t>(kSampleBlock));
    uLong crc = crc32(0, nullptr, 0);
    for (int i = 0; i < kSamples; ++i) {
        if (fseeko(file, off_t(sampleAt(size, i)), SEEK_SET) != 0 || std::fread(block.data(), 1, block.size(), file) != block.size()) return {};
        crc = crc32(crc, block.data(), uInt(block.size()));
    }
    return "p" + idOf(size, static_cast<unsigned long>(crc));
}

// The disc a CHD holds, as its header says (version 5: the raw data's size at 32, its SHA1 at 64), so two compressions of one disc match.
std::string ofChd(FILE *file) {
    unsigned char header[124];
    if (std::fread(header, 1, sizeof header, file) != sizeof header || std::memcmp(header, "MComprHD", 8) != 0) return {};
    if (header[12] || header[13] || header[14] || header[15] != 5) return {};
    unsigned long long bytes = 0;
    for (int i = 32; i < 40; ++i) bytes = bytes << 8 | header[i];
    char text[64];
    int at = std::snprintf(text, sizeof text, "h%llu-", bytes);
    bool any = false;
    for (int i = 64; i < 72; ++i) { any = any || header[i]; at += std::snprintf(text + at, sizeof text - size_t(at), "%02x", header[i]); }
    return any ? std::string(text) : std::string();
}

// The whole content, and beside it what sampling would have given (`sample`), from the same reading.
std::string whole(FILE *file, long long size, std::string &sample) {
    std::vector<unsigned char> block(static_cast<size_t>(kSampleBlock));
    uLong crc = crc32(0, nullptr, 0), part = crc32(0, nullptr, 0);
    const bool sampling = size > kSamples * kSampleBlock;   // a smaller file is all sample
    long long at = 0;
    int next = 0;
    for (size_t got; (got = std::fread(block.data(), 1, block.size(), file)) > 0; at += (long long)got) {
        crc = crc32(crc, block.data(), uInt(got));
        while (sampling && next < kSamples) {
            const long long from = std::max(sampleAt(size, next), at), to = std::min(sampleAt(size, next) + kSampleBlock, at + (long long)got);
            if (from >= at + (long long)got) break;
            if (to > from) part = crc32(part, block.data() + (from - at), uInt(to - from));
            if (sampleAt(size, next) + kSampleBlock > at + (long long)got) break;
            ++next;
        }
    }
    if (std::ferror(file) || at != size) return {};
    if (sampling) sample = idOf(size, static_cast<unsigned long>(part));
    return idOf(size, static_cast<unsigned long>(crc));
}

std::string ofFile(const std::string &path, long long size, std::string &sample) {
    if (ends(path, ".mra")) {
        const std::string named = fingerprint::of("arc1", path);
        return named.empty() ? named
                             : "a" + idOf((long long)named.size(), crc32(crc32(0, nullptr, 0), reinterpret_cast<const Bytef *>(named.data()), uInt(named.size())));
    }
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return {};
    std::string id = ends(path, ".chd") ? ofChd(file) : std::string();
    if (id.empty()) {
        std::rewind(file);
        id = size > kLargestFile ? sampled(file, size) : whole(file, size, sample);
    }
    std::fclose(file);
    return id;
}

std::string take(const std::string &file, const std::string &member, const struct stat &st, const std::vector<std::string> &extensions,
                 std::string &sample) {
    return !member.empty() || ends(file, ".zip") ? ofArchive(file, member, extensions) : ofFile(file, (long long)st.st_size, sample);
}

}  // namespace

std::string of(const std::string &path, const std::vector<std::string> &extensions) {
    std::string file, member;
    struct stat st;
    std::string sample;
    return source(path, file, member, st) ? take(file, member, st, extensions, sample) : std::string();
}

namespace {
constexpr const char *kCacheName = "rom-id";
}

Cache::Cache() {
    for (const db::cache::Item &item : db::cache::all(kCacheName)) {
        const size_t tab = item.value.find('\t');
        entries_[item.key] = {item.stamp, item.value.substr(0, tab), tab == std::string::npos ? std::string() : item.value.substr(tab + 1)};
    }
}

std::string Cache::of(const std::string &path, const std::vector<std::string> &extensions) {
    std::string file, member;
    struct stat st;
    if (!source(path, file, member, st)) return {};
    asked_.insert(path);
    // The prefix goes with the way ids are taken: with another one every file is read again.
    const std::string stamp = "s4:" + std::to_string((long long)st.st_size) + "." + std::to_string((long long)st.st_mtime);
    const auto found = entries_.find(path);
    if (found != entries_.end() && found->second.stamp == stamp) return found->second.id;
    std::string sample;
    const std::string id = take(file, member, st, extensions, sample);
    entries_[path] = {stamp, id, sample};
    changed_.insert(path);
    return id;
}

bool Cache::save() {
    std::vector<db::cache::Item> items;
    for (const std::string &path : changed_) {
        const Entry &entry = entries_[path];
        items.push_back({path, entry.stamp, entry.id + "\t" + entry.sample});
    }
    if (!db::cache::putAll(kCacheName, items)) return false;
    changed_.clear();
    return true;
}

void Cache::report() const {
    // Files read through: does the sample tell apart what the whole content tells apart?
    std::map<std::string, std::map<std::string, std::string>> bySample;   // sample -> whole id -> one of the files
    std::map<std::string, std::vector<std::string>> bySampled;            // sampled id -> files
    size_t tried = 0, sampledFiles = 0;
    for (const auto &entry : entries_) {
        if (!asked_.count(entry.first)) continue;
        if (!entry.second.sample.empty()) { bySample[entry.second.sample][entry.second.id] = entry.first; ++tried; }
        if (!entry.second.id.empty() && !exact(entry.second.id)) { bySampled[entry.second.id].push_back(entry.first); ++sampledFiles; }
    }
    int missed = 0, shared = 0, listed = 0;
    for (const auto &group : bySample) {
        if (group.second.size() < 2) continue;
        ++missed;
        for (const auto &file : group.second)
            if (listed++ < 40) DebugLog::info("rom id check: sample " + group.first + " but content " + file.first + ": " + file.second);
    }
    listed = 0;
    for (const auto &group : bySampled) {
        if (group.second.size() < 2) continue;
        ++shared;
        for (const std::string &file : group.second)
            if (listed++ < 40) DebugLog::info("rom id check: shared " + group.first + ": " + file);
    }
    DebugLog::info("rom id check: sampling tried on " + std::to_string(tried) + " files read through, " + std::to_string(missed) +
                   " ids for differing content; " + std::to_string(sampledFiles) + " files sampled or arcade sets, " + std::to_string(shared) + " ids shared");
}

}  // namespace romid
