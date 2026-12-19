#include "DiscCorePackage.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unistd.h>

#include "MiniJson.h"
#include "SafeFileWrite.h"
#include "VerifiedDownloader.h"

namespace DiscCorePackage {
namespace {

const char *kApi = "https://api.github.com/repos/theshaneobrien/mister-disc-drive-support/releases/latest";
const char *kRecordPath = "/media/fat/mister-pat/disc-package.txt";

bool plainName(const std::string &s) {
    for (char c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '-' || c == '_'))
            return false;
    return !s.empty();
}

bool hexHash(const std::string &s) {
    if (s.size() != 64) return false;
    for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

}  // namespace

const char *projectUrl() { return "https://github.com/theshaneobrien/mister-disc-drive-support"; }

bool fetchLatest(Latest &out, std::string &error, const std::atomic<bool> &cancel) {
    out = Latest();
    char pattern[] = "/tmp/pats-disc-latest-XXXXXX";
    if (!mkdtemp(pattern)) { error = "cannot create a temporary directory"; return false; }
    const std::string dir = pattern, file = dir + "/release.json";   // the downloader creates the file itself
    VerifiedDownloader downloader;
    const DownloadResult result = downloader.fetch(kApi, file, 1024u * 1024u, 20, cancel, nullptr);
    std::string body;
    if (result.ok()) {
        std::ifstream in(file, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        body = ss.str();
    }
    unlink(file.c_str());
    rmdir(dir.c_str());
    if (!result.ok()) { error = result.error; return false; }
    JsonValue json;
    if (!parseJson(body, json, error)) return false;
    std::string tag = json["tag_name"].asString();
    if (!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) tag.erase(0, 1);
    if (!plainName(tag)) { error = "the release has no usable version"; return false; }
    Latest latest;
    latest.version = tag;
    for (const JsonValue &asset : json["assets"].items) {
        const std::string name = asset["name"].asString();
        std::string digest = asset["digest"].asString();
        if (digest.compare(0, 7, "sha256:") == 0) digest.erase(0, 7);
        const std::string url = asset["browser_download_url"].asString();
        if (url.compare(0, 8, "https://") != 0 || !hexHash(digest)) continue;
        if (name == "MiSTer-disc") { latest.mainUrl = url; latest.mainHash = digest; }
        else if (name == "Disc-Cores-MGLs.zip") { latest.zipUrl = url; latest.zipHash = digest; }
    }
    if (!latest.valid()) { error = "the release does not list the package files with checksums"; return false; }
    out = latest;
    return true;
}

Record loadRecord() {
    Record record;
    std::ifstream in(kRecordPath);
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "version" && plainName(value)) record.version = value;
        else if (key == "main" && hexHash(value)) record.mainHash = value;
        else if (key == "psx" && hexHash(value)) record.psxHash = value;
        else if (key == "saturn" && hexHash(value)) record.saturnHash = value;
    }
    if (record.valid() && (record.mainHash.empty() || record.psxHash.empty() || record.saturnHash.empty()))
        record = Record();
    if (!record.valid()) {
        // Installed by a GUI from before the record existed: that was v0.7.0.
        record.version = "0.7.0";
        record.mainHash = "67ba9761b08c362463805f41f18bb8d8cae34a7137893e3fd35b298988d9a909";
        record.psxHash = "35af562e82ae04ac2c7d9d897f8cfc3ccfb61af4a04fbad6ca53f1952eb94b1a";
        record.saturnHash = "2d034dee1ae4743dd55219548ca2893aeab0a1458c6cad9e31ad15e80a0a04e2";
    }
    return record;
}

bool saveRecord(const Record &record, std::string &error) {
    const std::string text = "version=" + record.version + "\nmain=" + record.mainHash +
                             "\npsx=" + record.psxHash + "\nsaturn=" + record.saturnHash + "\n";
    if (!SafeFileWrite::atomicWrite(kRecordPath, text)) { error = "cannot write the package record"; return false; }
    return true;
}

} // namespace DiscCorePackage
