#pragma once

// The achievements of one game (Game options -> Achievements): a scrolling list with the ones achieved on top and the ones not achieved below,
// each with its points and, for the achieved, the date. Drawn inside the Game options panel in place of the detail view. Read-only: Up/Down move,
// LT/RT page, B goes back. The data comes from RetroAchievementsService::gameProgress through Library::gameAchievements.

#include <functional>
#include <string>
#include <vector>

#include "app/Tab.h"
#include "app/settings/RetroAchievementsService.h"
#include "ui-framework/kit/Components.h"

namespace patsgui {

class AchievementsList {
public:
    // `feed`: a plain list of achievements (the Profile tab's "Latest achievements"): no "not achieved" part, no summary line (progress.total is 0).
    void open(const RaGameProgress &progress, bool feed = false);
    void close() { open_ = false; }
    // Where the badge pictures come from (Library::achievementImage): path -> picture, null while it is on its way.
    void setImages(std::function<ui::ImagePtr(const std::string &)> source) { images_ = std::move(source); }
    bool isOpen() const { return open_; }
    // True when the last draw had a row whose badge picture had not arrived yet (the owner redraws until it has).
    bool imagesPending() const { return pending_; }
    // Embedded beside another list (the Profile tab): the cursor row is drawn only while this list has the focus.
    void setFocused(bool focused) { focused_ = focused; }

    // True when the event was used (everything is, while open).
    bool handle(Event event);
    std::vector<ui::Hint> hints() const;
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area);

    static void registerStrings(ui::Catalog &catalog);

private:
    struct Row {
        enum class Kind { Heading, Note, Item } kind = Kind::Item;
        ui::Text text;                        // Heading / Note
        const RaGameAchievement *item = nullptr;
        bool achieved = false;
    };
    void rebuild();
    int moveCursor(int direction);

    std::function<ui::ImagePtr(const std::string &)> images_;
    bool open_ = false;
    bool feed_ = false;
    bool pending_ = false;
    bool focused_ = true;
    RaGameProgress progress_;
    std::vector<Row> rows_;
    int cursor_ = 0;        // index into rows_ (always an Item row when there is one)
    int scroll_ = 0;        // first row drawn
    int visible_ = 6;       // rows that fit, from the last draw (for paging)
};

}  // namespace patsgui
