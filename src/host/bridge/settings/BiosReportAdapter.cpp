#include "bridge/settings/BiosReportAdapter.h"

#include <algorithm>
#include <set>
#include <strings.h>

#include "Paths.h"
#include "api/Bios.h"
#include "api/BiosCatalogData.h"
#include "api/InstallSource.h"

BiosReportAdapter::BiosReportAdapter() {
    install_ = api::makeInstallSource();
    service_ = std::make_shared<api::BiosService>(install_, api::embeddedBiosCatalog(), MISTER_PAT_ROOT "/bios-backup");
}

BiosReportAdapter::~BiosReportAdapter() = default;

void BiosReportAdapter::rebuild() {
    // The state of every catalog entry from the hashes the check just made (cached by size and time, so this reads no file content).
    const std::vector<api::BiosCatalogEntry> entries = service_->entries();
    const std::vector<std::string> names = install_->systemNames();
    const std::set<std::string> have(names.begin(), names.end());
    std::vector<std::string> order;
    for (const api::BiosCatalogEntry &e : entries) if (std::find(order.begin(), order.end(), e.systemName) == order.end()) order.push_back(e.systemName);
    std::sort(order.begin(), order.end(), [](const std::string &a, const std::string &b) {
        const int c = strcasecmp(a.c_str(), b.c_str());
        return c != 0 ? c < 0 : a < b;
    });
    patsgui::BiosReport out;
    for (const std::string &system : order) {
        patsgui::BiosSystemInfo info;
        info.system = system;
        info.relevant = have.count(system) > 0;
        for (const api::BiosCatalogEntry &e : entries) {
            if (e.systemName != system) continue;
            const api::BiosStatus s = service_->statusOf(e, true);
            patsgui::BiosFileInfo f;
            f.name = e.name;
            f.folder = e.folder;
            f.required = e.required;
            f.matched = s.matched;
            using Status = patsgui::BiosFileInfo::Status;
            f.status = s.state == "ok" ? Status::Ok : s.state == "unknownVersion" ? Status::UnknownVersion : s.state == "wrongSize" ? Status::WrongSize
                     : s.state == "unreadable" ? Status::Unreadable : Status::Missing;
            info.files.push_back(f);
        }
        out.systems.push_back(std::move(info));
    }
    out.available = true;
    report_ = std::move(out);
    hasResult_ = true;
    consumed_ = true;
    checkedAt_ = std::chrono::steady_clock::now();
}

void BiosReportAdapter::checkNow() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!service_->available()) return;
    started_ = true;
    if (service_->startCheck()) consumed_ = false;
}

BiosReportAdapter &BiosReportAdapter::shared() {
    static BiosReportAdapter instance;
    return instance;
}

// Starts the first check, picks up a finished one. Returns whether a check is running. The caller holds the mutex.
bool BiosReportAdapter::refresh() {
    if (!started_) { started_ = true; if (service_->startCheck()) consumed_ = false; }
    const api::BiosCheckState state = service_->checkState();
    if (state.phase == "running") return true;
    if (state.phase == "done" && !consumed_) rebuild();
    return false;
}

patsgui::BiosReport BiosReportAdapter::report() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!service_->available()) return patsgui::BiosReport();
    const bool running = refresh();
    patsgui::BiosReport out = report_;
    out.available = true;
    out.checking = running;
    if (hasResult_ && !running) {
        const long seconds = long(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - checkedAt_).count());
        out.checkedAgo = seconds < 60 ? "just now" : seconds < 3600 ? std::to_string(seconds / 60) + (seconds < 120 ? " minute ago" : " minutes ago")
                       : std::to_string(seconds / 3600) + (seconds < 7200 ? " hour ago" : " hours ago");
    }
    return out;
}

std::vector<std::string> BiosReportAdapter::systemsMissingBios() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    if (!service_->available()) return out;
    refresh();
    if (!hasResult_) return out;
    using Status = patsgui::BiosFileInfo::Status;
    for (const patsgui::BiosSystemInfo &system : report_.systems) {
        if (!system.relevant) continue;
        for (const patsgui::BiosFileInfo &f : system.files)
            if (f.required && (f.status == Status::Missing || f.status == Status::WrongSize || f.status == Status::Unreadable)) { out.push_back(system.system); break; }
    }
    return out;
}
