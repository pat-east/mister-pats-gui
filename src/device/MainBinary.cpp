#include "MainBinary.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

#include "UpdateFiles.h"

namespace MainBinary {
namespace {

constexpr uint64_t kMinBytes = 1024ull * 1024;
constexpr uint64_t kMaxBytes = 16ull * 1024 * 1024;
constexpr const char *kLoaderString = "/media/fat/mister-pat/logs/loader.log";
constexpr const char *kApi = "https://api.github.com/repos/pat-east/mister-pats-gui/releases/latest";

bool containsString(const std::string &path, const std::string &needle) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::vector<char> buffer(64 * 1024 + needle.size());
    size_t keep = 0;
    while (in) {
        in.read(buffer.data() + keep, std::streamsize(64 * 1024));
        const size_t got = size_t(in.gcount());
        if (got == 0) break;
        const size_t total = keep + got;
        if (total >= needle.size() &&
            std::search(buffer.begin(), buffer.begin() + total, needle.begin(), needle.end()) != buffer.begin() + total) return true;
        keep = std::min(needle.size() - 1, total);
        std::memmove(buffer.data(), buffer.data() + total - keep, keep);
    }
    return false;
}

}  // namespace

std::string stampOf(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::string();
    const std::string needle = "$VER:";
    std::string carry, data;
    std::vector<char> buffer(256 * 1024);
    while (in) {
        in.read(buffer.data(), std::streamsize(buffer.size()));
        const size_t got = size_t(in.gcount());
        if (got == 0) break;
        data = carry + std::string(buffer.data(), got);
        const size_t at = data.find(needle);
        if (at != std::string::npos) {
            std::string stamp;
            for (size_t i = at + needle.size(); i < data.size() && stamp.size() < 16; ++i) {
                const char c = data[i];
                if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '-' || c == '_')) break;
                stamp += c;
            }
            return stamp;
        }
        carry = data.size() >= needle.size() + 15 ? data.substr(data.size() - needle.size() - 15) : data;
    }
    return std::string();
}

Compare compare(const Paths &paths, const std::string &expectedHash, std::string &error, const std::atomic<bool> *cancel) {
    error.clear();   // UpdateFiles treats a non-empty error as "failed"
    struct stat st {};
    if (lstat(paths.installed().c_str(), &st) != 0) return errno == ENOENT ? Compare::Missing : Compare::Unreadable;
    if (!S_ISREG(st.st_mode)) { error = "MiSTer_gui is not a regular file"; return Compare::Unreadable; }
    std::string hash;
    if (!UpdateFiles::sha256(paths.installed(), hash, error, cancel)) return Compare::Unreadable;
    return hash == expectedHash ? Compare::Same : Compare::Different;
}

bool validate(const std::string &path, std::string &error) {
    error.clear();
    struct stat st {};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) { error = "not a regular file"; return false; }
    if (uint64_t(st.st_size) < kMinBytes || uint64_t(st.st_size) > kMaxBytes) { error = "unexpected size"; return false; }
    unsigned char h[52] = {};
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char *>(h), sizeof(h))) { error = "cannot read the ELF header"; return false; }
    if (h[0] != 0x7f || h[1] != 'E' || h[2] != 'L' || h[3] != 'F') { error = "not an ELF file"; return false; }
    if (h[4] != 1 || h[5] != 1) { error = "not a 32-bit little-endian ELF"; return false; }
    if (h[18] != 40 || h[19] != 0) { error = "not an ARM program"; return false; }                   // e_machine EM_ARM
    const uint32_t flags = uint32_t(h[36]) | uint32_t(h[37]) << 8 | uint32_t(h[38]) << 16 | uint32_t(h[39]) << 24;
    if ((flags & 0x400) == 0) { error = "not a hard-float ARM program"; return false; }               // EF_ARM_ABI_FLOAT_HARD
    if (!containsString(path, kLoaderString)) { error = "lacks the loader error handling of the GUI patch"; return false; }
    return true;
}

bool commit(const Paths &paths, const std::string &staged, const std::string &expectedHash, std::string &error) {
    error.clear();
    if (!UpdateFiles::sameHash(staged, expectedHash, error)) { if (error.empty()) error = "the download does not match its checksum"; return false; }
    if (!validate(staged, error)) return false;
    error.clear();
    if (chmod(staged.c_str(), 0755) != 0) { error = "cannot make the program executable"; return false; }

    // Keep the one before this as .previous (a copy next to it, then a rename: never half a file).
    struct stat st {};
    if (lstat(paths.installed().c_str(), &st) == 0 && S_ISREG(st.st_mode)) {
        const std::string temporary = paths.previous() + ".new-" + std::to_string(getpid());
        unlink(temporary.c_str());
        if (!UpdateFiles::copyFile(paths.installed(), temporary, 0755, error) || rename(temporary.c_str(), paths.previous().c_str()) != 0) {
            unlink(temporary.c_str());
            if (error.empty()) error = "cannot keep the previous program";
            return false;
        }
    }
    if (staged != paths.installed() && rename(staged.c_str(), paths.installed().c_str()) != 0) {
        error = "cannot put the new program in place: " + std::string(std::strerror(errno));
        return false;
    }
    sync();
    return true;
}

Result install(const Paths &paths, const std::string &tag, const std::string &expectedHash, const VerifiedDownloader &downloader,
               const std::atomic<bool> &cancel, const std::function<void(uint64_t)> &progress) {
    Result r;
    std::string error;
    const Compare state = compare(paths, expectedHash, error, &cancel);
    if (state == Compare::Same) { r.code = Result::Code::AlreadyCurrent; r.message = "MiSTer Main is up to date"; return r; }
    if (state == Compare::Unreadable) { r.message = "The installed MiSTer Main could not be read"; r.detail = error; return r; }
    if (cancel.load()) { r.code = Result::Code::Cancelled; return r; }

    struct statvfs space {};
    if (statvfs(paths.root.c_str(), &space) != 0 || uint64_t(space.f_bavail) * uint64_t(space.f_frsize) < 2 * kMaxBytes) {
        r.message = "There is not enough free space for the new MiSTer Main";
        r.detail = "less than 32 MB free";
        return r;
    }
    const std::string incoming = paths.incoming();
    unlink(incoming.c_str());
    const DownloadResult got = downloader.fetch(releaseAssetUrl(tag, "MiSTer_gui"), incoming, kMaxBytes, 180, cancel, progress);
    if (cancel.load()) { unlink(incoming.c_str()); r.code = Result::Code::Cancelled; return r; }
    if (!got.ok()) { unlink(incoming.c_str()); r.message = "The new MiSTer Main could not be downloaded"; r.detail = got.error; return r; }
    if (!commit(paths, incoming, expectedHash, error)) {
        unlink(incoming.c_str());
        r.message = "The downloaded MiSTer Main did not pass the checks";
        r.detail = error;
        return r;
    }
    r.code = Result::Code::Installed;
    r.message = "MiSTer Main updated";
    return r;
}

bool lookupLatest(const Paths &paths, const VerifiedDownloader &downloader, const std::atomic<bool> &cancel, Latest &out, std::string &error) {
    const std::string parent = paths.root + "/.update-staging";
    if (mkdir(parent.c_str(), 0700) != 0 && errno != EEXIST) { error = "cannot create " + parent; return false; }
    std::string pattern = parent + "/main-XXXXXX";
    std::vector<char> buffer(pattern.begin(), pattern.end());
    buffer.push_back('\0');
    if (!mkdtemp(buffer.data())) { error = "cannot create a staging folder"; return false; }
    const std::string dir = buffer.data();
    struct Cleanup {
        std::string dir;
        ~Cleanup() {
            for (const char *name : {"release.json", "release-info.txt", "SHA256SUMS"}) unlink((dir + "/" + name).c_str());
            rmdir(dir.c_str());
        }
    } cleanup{dir};

    auto fetch = [&](const std::string &url, const char *name, uint64_t max, int timeout) {
        const DownloadResult d = downloader.fetch(url, dir + "/" + name, max, timeout, cancel, {});
        if (!d.ok()) { error = d.error.empty() ? std::string("cannot download ") + name : d.error; return false; }
        return true;
    };
    if (!fetch(kApi, "release.json", 1024u * 1024u, 20)) return false;
    std::string json;
    if (!UpdateFiles::readLimited(dir + "/release.json", 1024u * 1024u, json)) { error = "cannot read the GitHub reply"; return false; }
    LatestRelease latest;
    if (!parseLatestReleaseJson(json, latest, error)) return false;
    Version version;
    if (latest.tag.size() < 2 || !parseVersion(latest.tag.substr(1), version)) { error = "invalid release version"; return false; }
    if (!fetch(releaseAssetUrl(latest.tag, "release-info.txt"), "release-info.txt", 1024, 20) ||
        !fetch(releaseAssetUrl(latest.tag, "SHA256SUMS"), "SHA256SUMS", 4096, 20)) return false;
    std::string infoText, sumsText;
    if (!UpdateFiles::readLimited(dir + "/release-info.txt", 1024, infoText) || !UpdateFiles::readLimited(dir + "/SHA256SUMS", 4096, sumsText)) {
        error = "cannot read the release metadata";
        return false;
    }
    ReleaseInfo info;
    std::map<std::string, std::string> hashes;
    if (!parseReleaseInfo(infoText, info, error) || compareVersions(info.version, version) != 0 || !parseSha256Sums(sumsText, info.version, hashes, error)) {
        if (error.empty()) error = "release versions do not match";
        return false;
    }
    if (!UpdateFiles::sameHash(dir + "/release-info.txt", hashes.at("release-info.txt"), error, &cancel)) return false;
    const auto main = hashes.find("MiSTer_gui");
    if (main == hashes.end()) { error = "the release lists no MiSTer Main"; return false; }
    out.tag = latest.tag;
    out.mainHash = main->second;
    out.notes = latest.notes;
    return true;
}

}  // namespace MainBinary
