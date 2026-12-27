#pragma once

// Developer category: the development tool of the Classic GUI that stays in the new one, "Wireframes" (the framework
// demo). Table, behavior and pages of this category only; see src/app/settings/PORTING.md. Classic source:
// src/legacy/SettingsScreen.cpp buildRows() (Developer rows), App::openWireframes(). The row that opens the new GUI is not
// ported (it is redundant inside the new GUI).

#include "app/settings/SettingsCategory.h"

namespace patsgui {

class DeveloperSettings : public SettingsCategory {
public:
    const char *id() const override { return "developer"; }
    std::vector<VisibleRow> rows(const MenuState &state) const override;
    // Hidden until developer mode is on (the Konami code on the controller input test).
    bool shown(const MenuState &state) const override;
    bool activate(const std::string &rowId, PageStack &pages) override;
    int current(const std::string &id) const override;
    void changed(const std::string &id, int value) override;

private:
    DeveloperService *service() const;
};

}  // namespace patsgui
