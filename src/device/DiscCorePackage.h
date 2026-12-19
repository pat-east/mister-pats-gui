#pragma once

#include <atomic>
#include <string>

// The USB CDROM Loader package (theshaneobrien/mister-disc-drive-support). Nothing about a version is
// built into the GUI: the newest GitHub release is looked up when it is needed, and what an install
// wrote is remembered in a small record so the installed files can be recognised later.
namespace DiscCorePackage {

struct Latest {
    std::string version;      // "0.8.0" (the tag without the leading v)
    std::string mainUrl, mainHash;
    std::string zipUrl, zipHash;
    bool valid() const { return !version.empty() && !mainUrl.empty() && !mainHash.empty() &&
                                !zipUrl.empty() && !zipHash.empty(); }
};

// What the last install put on the SD card (SHA-256 of the three managed files).
struct Record {
    std::string version, mainHash, psxHash, saturnHash;
    bool valid() const { return !version.empty(); }
};

// Asks GitHub for the newest release. The checksums are the ones GitHub publishes with the assets.
bool fetchLatest(Latest &out, std::string &error, const std::atomic<bool> &cancel);

// The record of the last install; for an install from before the record existed (v0.7.0) the
// known files of that version.
Record loadRecord();
bool saveRecord(const Record &record, std::string &error);

const char *projectUrl();

} // namespace DiscCorePackage
