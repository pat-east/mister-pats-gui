#pragma once

// The BIOS report of Settings > System > BIOS files (docs/API.md, "BIOS files"): the API's catalog and check (src/api/Bios.h) turned into the page's
// BiosReport. The check runs in a thread of its own; the first one starts when the report is first asked for (a few seconds, hashing only files that
// are new or changed), later ones when the user asks. report() is cheap and is called every frame.

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "app/settings/SystemService.h"

namespace api {
class BiosService;
class InstallSource;
}

class BiosReportAdapter {
public:
    BiosReportAdapter();
    ~BiosReportAdapter();
    patsgui::BiosReport report();
    void checkNow();
    // The systems with games or a core (relevant) that lack a required BIOS file; empty until a check has finished. Cheap, starts the first check.
    std::vector<std::string> systemsMissingBios();
    // One adapter for the whole program: the BIOS page and the system tiles show the same check.
    static BiosReportAdapter &shared();

private:
    void rebuild();
    bool refresh();
    std::shared_ptr<api::InstallSource> install_;
    std::shared_ptr<api::BiosService> service_;
    std::mutex mutex_;
    patsgui::BiosReport report_;
    bool started_ = false, hasResult_ = false, consumed_ = true;
    std::chrono::steady_clock::time_point checkedAt_;
};
