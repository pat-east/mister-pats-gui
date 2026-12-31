#pragma once

// The one dialog that makes or changes a playlist: a name (typed on the on-screen keyboard or a physical one), an icon from the curated
// set, and one button. It serves "Create new playlist..." from the Add-to dialog ("Create and add this game"), "New playlist..." in
// Settings ("Create"), and Rename / Change icon there ("Save"; only the part that changes is shown).
//
//   PlaylistEditor editor_{library};                       // member
//   editor_.open(spec);                                    // shows it
//   // handle():  if (editor_.isOpen()) { if (editor_.handle(event) == Out::Done) use(editor_.name(), editor_.icon()); return true; }
//   // hints():   if (editor_.isOpen()) return editor_.hints();       wantsText(): editor_.wantsText()
//   // draw():    editor_.draw(p, t, p.bounds());           over everything; the shell draws the hints
//
// Focus stops, top to bottom: the name, the icon grid, the button. The button is inactive (and the line under the name says why) until the
// name is valid; the rules are the Library's (checkPlaylistName), so the editor and the store never disagree.

#include <string>
#include <vector>

#include "app/Library.h"
#include "app/Tab.h"
#include "ui-framework/kit/TextEntryDialog.h"

namespace patsgui {

// Registers the editor's words (called by registerStrings()).
void registerPlaylistEditorStrings(ui::Catalog &c);

class PlaylistEditor {
public:
    struct Spec {
        bool askName = true, askIcon = true;
        std::string name, icon;        // the starting values (an empty icon starts on the default)
        std::string ignoreList;        // renaming: this list's own name is not a duplicate
        ui::Text title, button;
        std::string buttonIcon = "check-lg";   // on the bottom button: "plus-lg" for Create, "check-lg" for Save
    };
    enum class Out { None, Done, Cancelled };

    explicit PlaylistEditor(Library &library) : library_(library) {}

    void open(const Spec &spec);
    void close();
    bool isOpen() const { return open_; }
    bool wantsText() const { return open_ && typing_; }

    Out handle(Event event);
    std::vector<ui::Hint> hints() const;
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) const;

    // The result: the trimmed name and the chosen icon (valid after Done).
    const std::string &name() const { return clean_; }
    const std::string &icon() const { return icon_; }

private:
    enum class Zone { Name, Icon, Button };
    bool nameOk() const { return !spec_.askName || problem_ == PlaylistResult::Ok; }
    void recheck();
    void openKeyboard();
    void move(Event event);
    std::vector<Zone> zones() const;

    Library &library_;
    Spec spec_;
    bool open_ = false, typing_ = false;
    Zone zone_ = Zone::Name;
    std::string name_, clean_, icon_;
    int iconCursor_ = 0, iconScroll_ = 0;   // the cursor's index; the first visible row of the icon grid
    void showIconCursor();
    PlaylistResult problem_ = PlaylistResult::Empty;
    ui::TextEntryDialog entry_;
};

}  // namespace patsgui
