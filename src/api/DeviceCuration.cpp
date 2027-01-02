#include "api/CurationStore.h"

#include <algorithm>
#include <cstdlib>
#include <map>

#include "HiddenSystems.h"
#include "Preferences.h"
#include "ScreenScraperNames.h"
#include "SkippedFolders.h"
#include "Storage.h"

namespace api {
namespace {

class DeviceCuration : public CurationStore {
public:
    bool state(CurationState &out) override {
        db::Database *d = database();
        if (!d) return false;
        out.recovered = db::recoverFiles(*d);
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

    // Every folder below the system's, with the files under it. An archive counts as a folder only when it holds several games.
    static CurationFolders foldersOf(db::Database &d, const db::System &s, const std::vector<std::string> &rules) {
        CurationFolders out;
        out.system = s.name;
        out.hidden = rules;
        std::map<std::string, long> found;
        for (const std::string &rule : rules) found[rule] = 0;
        std::vector<std::string> needles;
        for (const std::string &rule : rules) needles.push_back(skipped::needle(s.dir, rule));
        for (const db::FileRow &row : db::files(d, s.key)) {
            ++out.files;
            for (const std::string &needle : needles)
                if (skipped::matches(row.path, needle)) { ++out.hiddenFiles; break; }
            const std::string rest = skipped::below(row.path, s.dir);
            for (size_t at = rest.find('/'); at != std::string::npos; at = rest.find('/', at + 1)) ++found[rest.substr(0, at)];
        }
        for (const auto &entry : found) {
            const std::string path = skipped::lower(entry.first) + "/";
            CurationFolder folder;
            folder.path = entry.first;
            folder.files = entry.second;
            for (const std::string &rule : rules)
                if (path.compare(0, rule.size() + 1, skipped::lower(rule) + "/") == 0) { folder.hiddenBy = rule; break; }
            if (entry.second < 2 && folder.hiddenBy.empty() && path.find(".zip/") != std::string::npos) continue;
            out.folders.push_back(folder);
        }
        return out;
    }

    CurationResult folders(std::vector<CurationFolders> &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        auto rules = db::skippedFolders(*d);
        for (const db::System &s : db::systems(*d)) out.push_back(foldersOf(*d, s, rules[s.key]));
        return CurationResult::Done;
    }

    CurationResult setFolders(const std::string &system, const std::vector<std::string> &hide, const std::vector<std::string> &show, bool dryRun,
                              CurationFolders &out, std::string &unknown) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        for (const db::System &s : db::systems(*d)) {
            if (s.name != system) continue;
            std::vector<std::string> rules = db::skippedFolders(*d)[s.key];
            const CurationFolders now = foldersOf(*d, s, rules);
            // The folder as the card spells it; a rule whose folder is gone can still be taken away.
            auto known = [&](const std::string &wanted) {
                for (const CurationFolder &f : now.folders)
                    if (skipped::lower(f.path) == skipped::lower(wanted)) return f.path;
                return std::string();
            };
            auto drop = [&](const std::string &folder) {
                rules.erase(std::remove_if(rules.begin(), rules.end(), [&](const std::string &r) { return skipped::lower(r) == skipped::lower(folder); }),
                            rules.end());
            };
            for (const std::vector<std::string> *list : {&show, &hide})
                for (const std::string &wanted : *list) {
                    const std::string folder = known(wanted);
                    if (folder.empty()) { unknown = wanted; return CurationResult::NoSuchFile; }
                    drop(folder);
                    if (list == &hide) rules.push_back(folder);
                }
            std::sort(rules.begin(), rules.end());
            if (!dryRun && !db::setSkippedFolders(*d, s.key, rules)) return CurationResult::Failed;
            out = foldersOf(*d, s, rules);
            return CurationResult::Done;
        }
        return CurationResult::NoSuchEntry;
    }

    bool targets(const std::string &entryId, const std::string &query, long limit, std::vector<CurationTarget> &out) override {
        db::Database *d = database();
        std::vector<db::Target> found;
        if (!d || !db::locateTargets(*d, entryId, query, size_t(limit), found)) return false;
        for (const db::Target &t : found) out.push_back({t.path, t.title, t.userData});
        return true;
    }

    ForgetResult forget(const std::string &entryId, long long fileId, bool dryRun, CurationForgotten &out) override {
        db::Database *d = database();
        if (!d) return ForgetResult::Unavailable;
        db::Forgotten done;
        switch (db::forget(*d, entryId, fileId, dryRun, done)) {
            case db::Forget::Done: break;
            case db::Forget::NoSuchFile: return ForgetResult::NoSuchFile;
            case db::Forget::NotLost: return ForgetResult::NotLost;
            case db::Forget::Failed: return ForgetResult::Failed;
        }
        out.gameRemoved = done.gameRemoved;
        out.userData = done.userData;
        out.listEntries = done.listEntries;
        return ForgetResult::Done;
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

    CurationResult entry(const std::string &entryId, CurationEntry &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        db::CuratedGame game;
        if (!db::curatedGame(*d, entryId, game)) return CurationResult::NoSuchEntry;
        out = entryOf(game);
        return CurationResult::Done;
    }

    CurationResult rename(const std::string &entryId, const std::string &name, const CurationChange &change, CurationOutcome &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        db::Outcome done;
        return answer(db::setGameName(*d, entryId, name, changeOf(change), done), done, false, out);
    }

    CurationResult reference(const std::string &entryId, const std::string &source, long platformId, long gameId, const CurationChange &change,
                             CurationOutcome &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        // "75:120704" (ScreenScraper), "1234" (TheGamesDB), "none" (the source does not have the game) or nothing.
        const std::string ref = gameId < 0 ? std::string("none") : gameId == 0 ? std::string()
                              : source == "screenscraper" ? std::to_string(platformId) + ":" + std::to_string(gameId) : std::to_string(gameId);
        db::Outcome done;
        const CurationResult result = answer(db::setGameRef(*d, entryId, source, ref, changeOf(change), done), done, false, out);
        if (result == CurationResult::Done && gameId > 0 && source == "screenscraper") {
            const int own = ScreenScraperNames::systemId(done.game.systemKey), art = ScreenScraperNames::boxartSystemId(done.game.systemKey);
            if ((own > 0 || art > 0) && platformId != own && platformId != art) out.warnings.push_back("platform_mismatch");
        }
        return result;
    }

    CurationResult prefer(const std::string &entryId, long long fileId, const CurationChange &change, CurationOutcome &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        db::Outcome done;
        return answer(db::setPreferredFile(*d, entryId, fileId, changeOf(change), done), done, false, out);
    }

    CurationResult merge(const std::string &baseId, const std::string &addId, const CurationChange &change, CurationOutcome &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        Preferences preferences;
        preferences.load();
        db::Outcome done;
        return answer(db::mergeGames(*d, baseId, addId, preferences.regionOrder(), changeOf(change), done, change.addRev), done, false, out);
    }

    CurationResult split(const std::string &entryId, const std::vector<long long> &fileIds, const std::string &name, const CurationChange &change,
                         CurationOutcome &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        db::Outcome done;
        return answer(db::splitGame(*d, entryId, fileIds, name, changeOf(change), done), done, true, out);
    }

    CurationResult edits(const std::string &entryId, long offset, long limit, std::vector<CurationEdit> &out, long &total) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        for (const db::EditBatch &e : db::edits(*d, entryId, offset, limit, total))
            out.push_back({e.batch, e.kind, e.actor, e.game, e.other, e.before, e.after, e.at, e.undone});
        return CurationResult::Done;
    }

    CurationResult undo(const std::string &batch, const CurationChange &change, CurationOutcome &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        db::Outcome done;
        const db::Curate result = db::undoEdit(*d, batch, changeOf(change), done);
        return answer(result, done, !done.other.id.empty(), out);
    }

    CurationResult suggestions(std::vector<CurationSuggestion> &out) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        HiddenSystems hidden;
        hidden.load();
        for (const db::Suggestion &s : db::suggestions(*d)) {
            CurationSuggestion item;
            item.id = s.id;
            item.kind = s.kind;
            item.reason = s.reason;
            item.system = s.system;
            item.dismissed = s.dismissed;
            item.bothMsu = s.bothMsu;
            item.hidden = hidden.contains(s.system);
            for (const db::SuggestedGame &g : s.games) {
                CurationSuggestionGame game{g.id, g.title, long(g.rev), {}};
                for (const db::SuggestedFile &f : g.files) game.files.push_back({f.file, f.name});
                item.games.push_back(std::move(game));
            }
            for (const db::SuggestedGroup &g : s.groups) item.groups.push_back({g.label, g.files, g.name});
            out.push_back(std::move(item));
        }
        return CurationResult::Done;
    }

    CurationResult dismiss(const std::string &suggestionId, bool dismissed) override {
        db::Database *d = database();
        if (!d) return CurationResult::Unavailable;
        switch (db::dismissSuggestion(*d, suggestionId, dismissed)) {
            case db::Curate::Done: return CurationResult::Done;
            case db::Curate::NoSuchGame: return CurationResult::NoSuchEntry;
            default: return CurationResult::Failed;
        }
    }

private:
    static db::Change changeOf(const CurationChange &change) {
        db::Change out;
        out.dryRun = change.dryRun;
        out.rev = change.rev;
        out.actor = "api";
        return out;
    }

    static CurationEntry entryOf(const db::CuratedGame &game) {
        CurationEntry out;
        out.entryId = game.id;
        out.system = game.system;
        out.title = game.title;
        out.name = game.name;
        out.rev = long(game.rev);
        for (const db::GameTitle &t : game.titles) out.titles.push_back({t.title, t.source, t.region});
        for (const db::GameFile &f : game.files) out.files.push_back({f.file, f.path, f.region, f.release, f.state, f.revision, f.preferred});
        out.mergedIds = game.mergedIds;
        for (const db::GameRef &r : game.refs) {
            const size_t colon = r.ref.find(':');
            if (r.ref == "none") out.refs.push_back({r.source, 0, 0, true});
            else if (colon != std::string::npos)
                out.refs.push_back({r.source, std::atol(r.ref.c_str()), std::atol(r.ref.c_str() + colon + 1), false});
            else if (std::atol(r.ref.c_str()) > 0) out.refs.push_back({r.source, 0, std::atol(r.ref.c_str()), false});
        }
        return out;
    }

    static CurationResult answer(db::Curate result, const db::Outcome &done, bool hasOther, CurationOutcome &out) {
        switch (result) {
            case db::Curate::Done: break;
            case db::Curate::NoSuchGame: return CurationResult::NoSuchEntry;
            case db::Curate::NoSuchFile: return CurationResult::NoSuchFile;
            case db::Curate::SameGame: return CurationResult::SameEntry;
            case db::Curate::OtherSystem: return CurationResult::OtherSystem;
            case db::Curate::Stale: return CurationResult::Stale;
            case db::Curate::NothingLeft: return CurationResult::NothingLeft;
            case db::Curate::BadName: return CurationResult::BadName;
            case db::Curate::NoSuchEdit: return CurationResult::NoSuchEdit;
            case db::Curate::AlreadyUndone: return CurationResult::AlreadyUndone;
            case db::Curate::ChangedSince: return CurationResult::ChangedSince;
            case db::Curate::Failed: return CurationResult::Failed;
        }
        out.batch = done.batch;
        out.entry = entryOf(done.game);
        out.hasOther = hasOther;
        if (hasOther) out.other = entryOf(done.other);
        out.titleBefore = done.titleBefore;
        out.droppedName = done.droppedName;
        out.droppedPreferred = done.droppedPreferred;
        for (const db::GameFile &f : done.game.files)
            if (!done.preferred.empty() && f.path == done.preferred) out.preferredFile = f.file;
        out.listEntriesRemoved = done.listEntriesRemoved;
        out.warnings = done.warnings;
        return CurationResult::Done;
    }

    static db::Database *database() { return storage::useSqlite() ? storage::database() : nullptr; }
};

}  // namespace

std::shared_ptr<CurationStore> makeCurationStore() { return std::make_shared<DeviceCuration>(); }

}  // namespace api
