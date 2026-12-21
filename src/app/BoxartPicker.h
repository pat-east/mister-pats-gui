#pragma once

// The box art picker (Game options -> Set different box art): the covers the sources found for one game, side by side, each with the source it came
// from. A chooses one; it is then downloaded, scaled and saved as the game's box art, and the picker closes (the library's revision changes, so the
// game shows the new cover at once). Drawn inside the Game options panel in place of the detail view, like the achievements list.
//
//   Searching   the sources are asked; a spinner and the names of the sources, the covers found so far appear as they arrive
//   Ready       the grid of covers; Left / Right / Up / Down move, A chooses, B goes back
//   Saving      the chosen cover is on its way: spinner, no input but B (it only leaves; the save finishes on its own)
//   nothing     "No other box art found" (or why the search failed)

#include <string>
#include <vector>

#include "app/Library.h"
#include "app/Tab.h"
#include "ui-framework/kit/Components.h"

namespace patsgui {

class BoxartPicker {
public:
    explicit BoxartPicker(Library &library) : library_(library) {}

    void open(const GameRef &game);
    void close();
    bool isOpen() const { return open_; }

    // Every frame while open. True when something changed that needs a redraw (the spinner turning, a cover arriving, the state changing).
    bool update(float deltaSeconds);
    // True when the event was used (everything is, while open).
    bool handle(Event event);
    std::vector<ui::Hint> hints() const;
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area);

    static void registerStrings(ui::Catalog &catalog);

private:
    enum class Stage { Searching, Choosing, Saving };
    Library &library_;
    bool open_ = false;
    GameRef game_;
    std::string title_;   // the game's title, shown under the heading
    Stage stage_ = Stage::Searching;
    BoxartSearch search_;
    float clock_ = 0, redrawIn_ = 0;
    int cursor_ = 0, scroll_ = 0;
    int columns_ = 3, visibleRows_ = 1;   // from the last draw (the movement keys use them)
    size_t seenCount_ = 0;
    bool pendingImages_ = false;
};

}  // namespace patsgui
