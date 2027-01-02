#pragma once

// The two dialogs behind the folder row of the Games tab. Up/Down move, LT/RT jump by letter, B closes.
//   A on the row: the folders in it with their number of games, for a system with more folders than fit in the row. A chooses.
//   X on the row: every folder of the system with a switch, as "Show or hide systems" in the Systems tab. A shows or hides at once.

#include <string>
#include <vector>

#include "app/Library.h"
#include "app/Tab.h"
#include "ui-framework/kit/List.h"

namespace patsgui {

class FolderList {
public:
    enum class Out { None, Chosen, Toggled };

    void open(const std::vector<GameFolder> &folders, int total, int active);   // 0 = all games, then the folders
    void openManage(const std::vector<GameFolder> &folders, const std::string &key);   // the cursor on folder `key`
    bool isOpen() const { return open_; }
    void close() { open_ = false; }
    // Takes every event while open. Chosen: chosen() is the row. Toggled: toggled() is the folder with its new state.
    Out handle(Event event);
    int chosen() const { return row_; }
    const GameFolder &toggled() const { return folders_[size_t(row_)]; }
    std::vector<ui::Hint> hints() const;
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas);

    static std::string label(const std::vector<GameFolder> &folders, int index);   // "All", "Main", "Action"
    static void registerStrings(ui::Catalog &c);

private:
    void jumpLetter(int direction);
    int rows() const { return int(folders_.size()) + (manage_ ? 0 : 1); }   // choosing has "All" first
    std::string rowLabel(int row) const { return label(folders_, manage_ ? row + 1 : row); }
    bool open_ = false, manage_ = false;
    std::vector<GameFolder> folders_;
    int total_ = 0, row_ = 0, active_ = 0;
    ui::ListLayout list_;
};

}  // namespace patsgui
