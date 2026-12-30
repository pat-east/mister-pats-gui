#include "api/CurationStore.h"

#include <algorithm>
#include <map>

#include "Storage.h"

namespace api {
namespace {

class DeviceCuration : public CurationStore {
public:
    bool state(CurationState &out) override {
        db::Database *d = database();
        if (!d) return false;
        db::hashProgress(*d, out.fingerprints, out.files);
        std::map<std::string, std::string> names;
        for (const db::System &s : db::systems(*d)) names[s.key] = s.name;
        for (const db::LostFile &lost : db::lostFiles(*d)) {
            CurationItem item;
            item.entryId = lost.game;
            item.fileId = lost.file;
            item.system = names.count(lost.system) ? names[lost.system] : lost.system;
            item.title = lost.title;
            item.path = lost.path;
            item.state = lost.state;
            item.userData = lost.userData;
            for (const db::Candidate &c : lost.candidates) item.candidates.push_back({c.path, c.reason});
            out.items.push_back(std::move(item));
        }
        return true;
    }

    bool targets(const std::string &entryId, const std::string &query, long limit, std::vector<CurationTarget> &out) override {
        db::Database *d = database();
        std::vector<db::Target> found;
        if (!d || !db::locateTargets(*d, entryId, query, size_t(limit), found)) return false;
        for (const db::Target &t : found) out.push_back({t.path, t.title, t.userData});
        return true;
    }

    LocateResult locate(const std::string &entryId, long long fileId, const std::string &path, bool dryRun) override {
        db::Database *d = database();
        if (!d) return LocateResult::Unavailable;
        switch (db::locate(*d, entryId, fileId, path, dryRun)) {
            case db::Locate::Done: return LocateResult::Done;
            case db::Locate::NoSuchFile: return LocateResult::NoSuchFile;
            case db::Locate::NotLost: return LocateResult::NotLost;
            case db::Locate::NoSuchTarget: return LocateResult::NoSuchTarget;
            case db::Locate::OtherSystem: return LocateResult::OtherSystem;
            case db::Locate::TargetHasUserData: return LocateResult::TargetInUse;
        }
        return LocateResult::Unavailable;
    }

private:
    static db::Database *database() { return storage::useSqlite() ? storage::database() : nullptr; }
};

}  // namespace

std::shared_ptr<CurationStore> makeCurationStore() { return std::make_shared<DeviceCuration>(); }

}  // namespace api
