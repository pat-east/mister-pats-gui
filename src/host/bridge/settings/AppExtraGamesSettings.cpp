#include "bridge/settings/AppExtraGamesSettings.h"

#include <algorithm>

#include "ExtraCoreChecks.h"
#include "ExtraLibrary.h"
#include "MraFile.h"

using namespace patsgui;

namespace {

std::string baseName(const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
std::string dirName(const std::string &path) {
    const size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

ExtraGame::Install mapInstall(extracores::Installation i) {
    switch (i) {
        case extracores::Installation::Ready: return ExtraGame::Install::Installed;
        case extracores::Installation::Adoptable: return ExtraGame::Install::Found;
        case extracores::Installation::Different: return ExtraGame::Install::Different;
        case extracores::Installation::UpdateAvailable: return ExtraGame::Install::UpdateAvailable;
        case extracores::Installation::Damaged: return ExtraGame::Install::Damaged;
        case extracores::Installation::NotInstalled:
        case extracores::Installation::Partial: return ExtraGame::Install::NotInstalled;
    }
    return ExtraGame::Install::NotInstalled;
}

bool isInstalled(ExtraGame::Install i) {
    return i == ExtraGame::Install::Installed || i == ExtraGame::Install::UpdateAvailable || i == ExtraGame::Install::Damaged;
}

}  // namespace

AppExtraGamesSettings::AppExtraGamesSettings(const AdapterEnv &env) : env_(env), root_(extracores::kDefaultRoot), installer_(root_) {
    env.context.busyProbes.push_back([this] { return installer_.snapshot().busy(); });
}

AppExtraGamesSettings::~AppExtraGamesSettings() {
    stop_ = true;
    if (checker_.joinable()) checker_.join();
}

void AppExtraGamesSettings::update(float) {
    // when an install or a removal has just ended, look at the card again (the list then shows what is there now)
    const bool busy = installer_.snapshot().busy();
    if (wasBusy_ && !busy) refresh();
    wasBusy_ = busy;
    // the saved game list follows the games (see syncLibrary): reload it here, on the thread that owns the library, as "Reload saved game list" does
    if (libraryChanged_.exchange(false)) {
        env_.context.library.setScanningAllowed(true);
        if (env_.context.settingsHost.reloadLibrary) env_.context.settingsHost.reloadLibrary();
        env_.context.library.setScanningAllowed(false);
        if (env_.invalidate) env_.invalidate();
    }
}

std::vector<ExtraGame> AppExtraGamesSettings::games() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return games_;
}

void AppExtraGamesSettings::refresh() {
    if (checking_.exchange(true)) return;   // one inspection at a time
    if (checker_.joinable()) checker_.join();
    skipVerification_ = env_.context.preferences.skipArcadeVerification();   // read here, on the thread that owns the preferences
    checker_ = std::thread([this] {
        inspectAll();
        checking_ = false;
        if (env_.invalidate) env_.invalidate();
    });
}

void AppExtraGamesSettings::inspectAll() {
    const std::vector<extracores::Entry> &catalog = extracores::builtInCatalog();
    const std::vector<std::string> searchRoots = MraFile::misterGameSearchOrder(MraFile::mountedRoots());
    std::vector<ExtraGame> games;
    std::vector<extracores::Status> statuses;
    for (const extracores::Entry &entry : catalog) {
        if (stop_) return;
        const extracores::Status status = extracores::inspect(entry, root_, &stop_);
        statuses.push_back(status);
        ExtraGame g;
        g.id = entry.id;
        g.title = entry.title;
        g.year = entry.year;
        g.maker = entry.maker;
        g.summary = entry.summary;
        g.install = mapInstall(status.installation);
        g.coreVersion = entry.version;
        g.installedVersion = status.installedVersion;
        g.license = entry.license;
        g.source = entry.source;
        g.requirement = entry.requirement;
        g.tested = entry.tested;
        g.notes = entry.notes;
        for (size_t i = 0; i < entry.files.size(); ++i) {
            const extracores::File &f = entry.files[i];
            ExtraGameFile gf;
            gf.name = baseName(f.dest);
            gf.folder = dirName(f.dest);
            gf.bytes = f.size;
            gf.core = f.dest.compare(0, 12, "_Extra/cores") == 0;
            gf.present = i < status.files.size() && status.files[i].state == extracores::FileState::Identical;
            g.files.push_back(gf);
            if (i < status.files.size() && status.files[i].state == extracores::FileState::Different && status.installation == extracores::Installation::Different)
                g.conflicts.push_back(f.dest);
        }
        if (!entry.games.empty()) {
            const extracores::GameCheck check = extracores::checkGame(entry.games[0], root_, searchRoots);
            g.romFound = check.romFound;
            g.crcOk = check.romFound && check.romCrcOk;
            g.diskNeeded = check.diskNeeded;
            g.diskFound = check.diskFound;
            g.chdFound = check.chdFound;
            g.romTarget = check.romTarget();
            g.diskTarget = check.diskTarget();
            g.diskHint = entry.games[0].diskHint;
            g.status = check.status();
            g.ready = check.ready() && g.install != ExtraGame::Install::NotInstalled && g.install != ExtraGame::Install::Different;
        }
        games.push_back(std::move(g));
    }
    // a core that another installed game uses too
    for (size_t i = 0; i < games.size(); ++i)
        for (size_t j = 0; j < games.size(); ++j) {
            if (i == j || !isInstalled(games[j].install)) continue;
            for (const ExtraGameFile &a : games[i].files)
                for (const ExtraGameFile &b : games[j].files)
                    if (a.core && b.core && a.name == b.name && a.folder == b.folder && games[i].coreSharedWith.empty())
                        games[i].coreSharedWith = games[j].title;
        }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        games_ = std::move(games);
    }
    // A game that can start is in the library, one that cannot is not: no scan, only these games' own lists are amended.
    std::vector<std::string> mras;
    for (const extracores::Entry &entry : catalog)
        for (const extracores::Game &game : entry.games) mras.push_back(root_ + "/" + game.mra);
    if (!stop_ && extracores::syncLibrary(mras, skipVerification_).changed) libraryChanged_ = true;
}

bool AppExtraGamesSettings::startInstall(const std::string &id, bool replace) {
    return installer_.startInstall(id, replace);
}

bool AppExtraGamesSettings::startRemove(const std::string &id) { return installer_.startUninstall(id); }

ExtraGamesWork AppExtraGamesSettings::work() const {
    const extracores::ExtraCoreInstaller::Snapshot s = installer_.snapshot();
    ExtraGamesWork w;
    using Task = extracores::ExtraCoreInstaller::Task;
    using State = extracores::ExtraCoreInstaller::State;
    w.task = s.task == Task::Install ? ExtraGamesWork::Task::Install : s.task == Task::Uninstall ? ExtraGamesWork::Task::Remove : ExtraGamesWork::Task::None;
    w.state = s.state == State::Working ? ExtraGamesWork::State::Working : s.state == State::Done ? ExtraGamesWork::State::Done
            : s.state == State::Failed ? ExtraGamesWork::State::Failed : s.state == State::Cancelled ? ExtraGamesWork::State::Cancelled
            : s.state == State::Refused ? ExtraGamesWork::State::Refused : ExtraGamesWork::State::Idle;
    w.gameId = s.entryId;
    w.phase = s.phase == extracores::Phase::Downloading ? ExtraGamesWork::Phase::Downloading
            : s.phase == extracores::Phase::Verifying ? ExtraGamesWork::Phase::Verifying
            : s.phase == extracores::Phase::Installing ? ExtraGamesWork::Phase::Installing : ExtraGamesWork::Phase::Checking;
    w.fileIndex = s.fileIndex;
    w.fileCount = s.fileCount;
    w.bytes = s.bytes;
    w.totalBytes = s.fileBytes;
    w.message = s.result.message;
    w.conflicts = s.result.conflicts;
    w.kept = s.result.kept;
    w.shared = s.result.shared;
    return w;
}

bool AppExtraGamesSettings::play(const std::string &id, std::string &error) {
    for (const extracores::Entry &entry : extracores::builtInCatalog()) {
        if (entry.id != id || entry.games.empty()) continue;
        const std::string mra = root_ + "/" + entry.games[0].mra;
        env_.context.preview.stop();
        if (env_.context.launcher.launchArcade(mra, entry.title)) {
            env_.context.standDown = true;
            return true;
        }
        error = env_.context.launcher.lastError();
        return false;
    }
    error = "unknown game";
    return false;
}
