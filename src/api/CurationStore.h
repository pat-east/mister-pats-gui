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
    long recovered = 0;                 // files that were back and are listed again since this call
    std::vector<CurationItem> items;
};
struct CurationTarget { std::string path, title; bool userData = false; };

enum class LocateResult { Done, NoSuchFile, NotLost, NoSuchTarget, OtherSystem, TargetInUse, Unavailable };
enum class ForgetResult { Done, NoSuchFile, NotLost, Unavailable, Failed };
struct CurationForgotten { bool gameRemoved = false, userData = false; long listEntries = 0; };

// One game as the database has it: what rename, merge and split work on.
struct CurationFile {
    long long fileId = 0;
    std::string path, region, release, state;
    long revision = 0;
    bool preferred = false;
};
struct CurationTitle { std::string title, source, region; };
struct CurationRef { std::string source; long platformId = 0, gameId = 0; bool none = false; };   // the user's: which game of a source this is
struct CurationEntry {
    std::string entryId, system, title, name;   // name: the user's, empty: none
    long rev = 0;
    std::vector<CurationTitle> titles;
    std::vector<CurationFile> files;
    std::vector<std::string> mergedIds;
    std::vector<CurationRef> refs;
};
struct CurationChange { bool dryRun = false; long rev = -1, addRev = -1; };   // rev -1: not said
struct CurationOutcome {
    std::string batch;   // empty: nothing was written
    CurationEntry entry, other;
    bool hasOther = false;
    std::string titleBefore, droppedName, droppedPreferred;
    long long preferredFile = 0;
    long listEntriesRemoved = 0;
    std::vector<std::string> warnings;
};
struct CurationEdit {
    std::string batch, kind, actor, entryId, otherId, before, after;
    long long at = 0;
    bool undone = false;
};
struct CurationFolder { std::string path, hiddenBy; long files = 0; };   // path: below the system's games folder
struct CurationFolders {
    std::string system;
    long files = 0, hiddenFiles = 0;
    std::vector<std::string> hidden;   // the user's rules
    std::vector<CurationFolder> folders;
};
enum class CurationResult { Done, NoSuchEntry, NoSuchFile, SameEntry, OtherSystem, Stale, NothingLeft, BadName, NoSuchEdit, AlreadyUndone, ChangedSince, Unavailable, Failed };

struct CurationSuggestionFile { long long fileId = 0; std::string fileName; };
struct CurationSuggestionGame { std::string entryId, title; long rev = 0; std::vector<CurationSuggestionFile> files; };
struct CurationSuggestionGroup { std::string label; std::vector<long long> fileIds; std::string name; };
struct CurationSuggestion {
    std::string id, kind, reason, system;
    bool dismissed = false, bothMsu = false, hidden = false;   // hidden: of a system the user hid
    std::vector<CurationSuggestionGame> games;
    std::vector<CurationSuggestionGroup> groups;
};

class CurationStore {
public:
    virtual ~CurationStore() = default;
    // False while the database is not in use.
    virtual bool state(CurationState &out) = 0;
    // A lost file leaves the database; no file on the card is touched.
    virtual ForgetResult forget(const std::string &entryId, long long fileId, bool dryRun, CurationForgotten &out) = 0;
    // The files a lost entry could be: the listed files of its system, the newest first. False: no database, or no such entry.
    virtual bool targets(const std::string &entryId, const std::string &query, long limit, std::vector<CurationTarget> &out) = 0;
    virtual LocateResult locate(const std::string &entryId, long long fileId, const std::string &path, bool dryRun) = 0;

    // An id that was merged into another answers with that one.
    virtual CurationResult entry(const std::string &entryId, CurationEntry &out) = 0;
    virtual CurationResult rename(const std::string &entryId, const std::string &name, const CurationChange &change, CurationOutcome &out) = 0;
    // gameId 0 takes the reference away. A platform that is not the system's is taken, with the warning "platform_mismatch".
    virtual CurationResult reference(const std::string &entryId, const std::string &source, long platformId, long gameId, const CurationChange &change,
                                     CurationOutcome &out) = 0;
    // The version a plain start takes; fileId 0 takes the choice away.
    virtual CurationResult prefer(const std::string &entryId, long long fileId, const CurationChange &change, CurationOutcome &out) = 0;
    virtual CurationResult merge(const std::string &baseId, const std::string &addId, const CurationChange &change, CurationOutcome &out) = 0;
    virtual CurationResult split(const std::string &entryId, const std::vector<long long> &fileIds, const std::string &name, const CurationChange &change,
                                 CurationOutcome &out) = 0;
    virtual CurationResult edits(const std::string &entryId, long offset, long limit, std::vector<CurationEdit> &out, long &total) = 0;
    virtual CurationResult undo(const std::string &batch, const CurationChange &change, CurationOutcome &out) = 0;
    // All suggestions, by system and title; the dismissed ones marked.
    virtual CurationResult suggestions(std::vector<CurationSuggestion> &out) = 0;
    virtual CurationResult dismiss(const std::string &suggestionId, bool dismissed) = 0;

    // Folders left out of the GUI (U22). setFolders: NoSuchEntry: no such system; NoSuchFile: `unknown` is not a folder of it.
    virtual CurationResult folders(std::vector<CurationFolders> &out) = 0;
    virtual CurationResult setFolders(const std::string &system, const std::vector<std::string> &hide, const std::vector<std::string> &show, bool dryRun,
                                      CurationFolders &out, std::string &unknown) = 0;
};

std::shared_ptr<CurationStore> makeCurationStore();

}  // namespace api
