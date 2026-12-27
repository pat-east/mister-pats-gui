#pragma once

// Help category: short references that belong beside the settings. Today one row, "Keyboard": the keys of a physical keyboard and the
// pad button each one stands for (src/host/KeyboardMap.h is the table the host uses; the rows here are the same list in words).

#include "app/settings/SettingsCategory.h"

namespace patsgui {

class HelpSettings : public SettingsCategory {
public:
    const char *id() const override { return "help"; }
    std::vector<VisibleRow> rows(const MenuState &state) const override;
    bool activate(const std::string &rowId, PageStack &pages) override;
    std::vector<std::string> pageIds() const override { return {"keyboard"}; }   // for the page renders and the generic tests
    bool openPage(const std::string &pageId, PageStack &pages) override;
};

}  // namespace patsgui
