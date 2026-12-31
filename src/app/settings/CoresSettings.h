#pragma once

// Cores category: what concerns the cores themselves. General (Core and MRA updates), Disc (Disc drive status, Install/update Disc cores) and one
// group per core that has a setting of its own (Core - Arcade: the three extra sources of the updates, Skip verification, Clear MRA cache; Core - Commodore 64: start a disk automatically).
// The rows moved here from Library (Core and MRA updates) and System (the two Disc rows); their pages and flows stay where they were
// (library/CoreFlow.cpp, SystemSettings::openDiscPage, system/DiscInstallFlow.cpp), and the services are the same ones (library, system,
// interface). The Disc cores row's status text is kept up to date by SystemSettings::refresh in MenuState.

#include "app/settings/SettingsCategory.h"

namespace patsgui {

class CoresSettings : public SettingsCategory {
public:
    const char *id() const override { return "cores"; }
    std::vector<VisibleRow> rows(const MenuState &state) const override;
    int current(const std::string &rowId) const override;
    void changed(const std::string &rowId, int value) override;
    bool activate(const std::string &rowId, PageStack &pages) override;
    std::vector<std::string> pageIds() const override { return {"associations"}; }
    bool openPage(const std::string &pageId, PageStack &pages) override;
};

}  // namespace patsgui
