#pragma once

// What the curation endpoints need from the device, behind an interface for the tests (docs/API.md, "Curation"). The real one is
// DeviceCuration (the database of src/device/). It answers only while the database is in use.

#include <memory>
#include <string>
#include <vector>

namespace api {

struct CurationCandidate { std::string path, reason; };
struct CurationItem {
    std::string entryId;   // the database's id of the game; not the gameId of the library calls, which follows the file's path
    long long fileId = 0;
    std::string system, title, path, state;   // state: missing, offline, ambiguous, proposal
    bool userData = false;
    std::vector<CurationCandidate> candidates;
};
struct CurationState {
    long fingerprints = 0, files = 0;   // how many of the present files have a fingerprint
    std::vector<CurationItem> items;
};
struct CurationTarget { std::string path, title; bool userData = false; };

enum class LocateResult { Done, NoSuchFile, NotLost, NoSuchTarget, OtherSystem, TargetInUse, Unavailable };

class CurationStore {
public:
    virtual ~CurationStore() = default;
    // False while the database is not in use.
    virtual bool state(CurationState &out) = 0;
    // The files a lost entry could be: the listed files of its system, the newest first. False: no database, or no such entry.
    virtual bool targets(const std::string &entryId, const std::string &query, long limit, std::vector<CurationTarget> &out) = 0;
    virtual LocateResult locate(const std::string &entryId, long long fileId, const std::string &path, bool dryRun) = 0;
};

std::shared_ptr<CurationStore> makeCurationStore();

}  // namespace api
