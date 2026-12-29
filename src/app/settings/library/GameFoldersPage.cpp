// Settings -> Library -> Game folders: where the games are read from. A window with the choice for systems found in several folders on top,
// the drives and added folders under it (each can be switched off) and "Add folder" at the end. The page edits a copy: Start saves it and
// offers to build the game list, B leaves and asks first when something was changed.

#include <algorithm>

#include "app/settings/StandardPages.h"
#include "app/settings/library/LibraryPages.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace library {
namespace {

bool same(const GameFolderSettings &a, const GameFolderSettings &b) {
    if (a.merge != b.merge || a.entries.size() != b.entries.size()) return false;
    for (size_t i = 0; i < a.entries.size(); ++i)
        if (a.entries[i].path != b.entries[i].path || a.entries[i].on != b.entries[i].on) return false;
    return true;
}

class GameFoldersPage : public SettingsPage {
public:
    explicit GameFoldersPage(LibraryService &svc) : svc_(&svc), saved_(svc.gameFolders()), edited_(saved_) {}

    bool update(float, PageStack &stack) override {
        if (leave_) { leave_ = false; stack.pop(); return true; }   // "discard the changes" was confirmed
        return false;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) override {
        p.fillRect(canvas, ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});
        const int margin = t.px(ui::Space::margin), pad = t.px(ui::Space::pad);
        const int w = std::min(t.px(1500), canvas.w - 2 * margin), h = std::min(t.px(860), canvas.h - 2 * margin);
        const ui::Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + (canvas.h - h) / 2, w, h};
        p.fillRoundedRect(panel, t.px(ui::Radius::panel), t.palette.surfaceHi);

        ui::PageHeaderSpec header;
        header.title = ui::Text::key("settings.library.folders.title");
        header.hasAction = true;
        header.actionIcon = "floppy";
        header.actionLabel = ui::Text::key("settings.library.folders.save");
        header.actionKey = ui::HintKey::Start;
        header.actionFocused = onButton_;
        header.actionReady = changed();
        const ui::Rect body = ui::drawPageHeader(p, t, panel.inset(pad), header);

        const int frame = ui::listItemFrameHeight(t, true), pitch = ui::listItemPitch(t, true);
        // The choice stays on top: the list under it grows and scrolls.
        ui::ListItemSpec merge = row(ui::Text::key("settings.library.folders.merge"),
                                     ui::Text::key(edited_.merge ? "settings.library.folders.merge.on" : "settings.library.folders.merge.off"), "layers");
        ui::ListItemState state;
        state.cursor = !onButton_ && cursor_ == 0;
        ui::drawListItem(p, t, {body.x, body.y, body.w - ui::scrollbarGutter(t), frame}, merge, state);

        const int top = body.y + pitch + t.px(14);
        const ui::Rect area{body.x, top, body.w, std::max(frame, body.bottom() - top)};
        const int rows = int(edited_.entries.size()) + 1;   // the folders and "Add folder"
        layout_.configure({area.x, area.y, area.w - ui::scrollbarGutter(t), area.h}, frame, pitch);
        layout_.ensureVisible(std::max(0, cursor_ - 1));
        p.pushClip(area.inset(-t.px(4)));
        const int last = std::min(rows, layout_.scroll() + layout_.visibleRows());
        for (int i = layout_.scroll(); i < last; ++i) {
            ui::ListItemSpec spec;
            if (i < rows - 1) {
                const GameFolderEntry &e = edited_.entries[size_t(i)];
                const std::string status = !e.reachable ? ui::Text::key("settings.library.folders.unreachable").str()
                                                        : ui::format(e.systems == 1 ? "settings.library.folders.systems.one" : "settings.library.folders.systems.other",
                                                                     {std::to_string(e.systems)});
                spec = row(ui::Text::data(e.path), ui::Text::data(status), "");   // no icon: the round on/off mark used everywhere
                spec.checked = e.on;
            } else {
                spec = row(ui::Text::key("settings.library.folders.add"), ui::Text::data(""), "folder-plus");
            }
            ui::ListItemState s;
            s.cursor = !onButton_ && cursor_ == i + 1;
            ui::drawListItem(p, t, layout_.row(i), spec, s);
        }
        ui::drawScrollbar(p, t, area, rows, layout_.visibleRows(), layout_.scroll());
        p.popClip();
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(edited_.entries.size()) + 2;   // the choice, the folders, "Add folder"
        switch (event) {
            case Event::Up:
                if (!onButton_ && cursor_ == 0 && changed()) onButton_ = true;
                else if (!onButton_) cursor_ = std::max(0, cursor_ - 1);
                return true;
            case Event::Down:
                if (onButton_) onButton_ = false;
                else cursor_ = std::min(count - 1, cursor_ + 1);
                return true;
            case Event::Left:
            case Event::Right:
                if (!onButton_ && cursor_ == 0) edited_.merge = !edited_.merge;
                return true;
            case Event::Confirm:
                if (onButton_) save(stack);
                else if (cursor_ == 0) edited_.merge = !edited_.merge;
                else if (cursor_ == count - 1) addFolder(stack);
                else edited_.entries[size_t(cursor_ - 1)].on = !edited_.entries[size_t(cursor_ - 1)].on;
                if (!changed()) onButton_ = false;
                return true;
            case Event::X:
                if (removable()) edited_.entries.erase(edited_.entries.begin() + (cursor_ - 1));
                return true;
            case Event::Start:
                save(stack);
                return true;
            case Event::Back:
                if (!changed()) { stack.pop(); return true; }
                {
                    ConfirmSpec spec;
                    spec.title = ui::Text::key("settings.library.folders.discard.title");
                    spec.body = ui::Text::key("settings.library.folders.discard.body");
                    spec.confirmHint = ui::Text::key("settings.library.folders.discard.hint");
                    spec.onConfirm = [this](PageStack &) { leave_ = true; };
                    stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(spec)));
                }
                return true;
            default: return true;   // a dialog takes every event
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        const int add = int(edited_.entries.size()) + 1;
        const char *a = onButton_ ? "settings.library.folders.save" : cursor_ == 0 ? "settings.library.folders.hint.change"
                        : cursor_ == add ? "settings.library.folders.add" : "settings.library.folders.hint.toggle";
        h.push_back(ui::hint(ui::HintKey::A, a, true));
        if (removable()) h.push_back(ui::hint(ui::HintKey::X, "settings.library.folders.hint.remove", false));
        if (changed() && !onButton_) h.push_back(ui::hint(ui::HintKey::Start, "settings.library.folders.save", false));
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    static ui::ListItemSpec row(const ui::Text &title, const ui::Text &status, const char *icon) {
        ui::ListItemSpec spec;
        spec.kind = ui::ListItemKind::Choice;
        spec.title = title;
        spec.detail = ui::Text::data("");
        spec.status = status;
        spec.icon = icon;
        return spec;
    }
    bool changed() const { return !same(saved_, edited_); }
    bool removable() const {
        return !onButton_ && cursor_ >= 1 && cursor_ <= int(edited_.entries.size()) && edited_.entries[size_t(cursor_ - 1)].added;
    }

    void addFolder(PageStack &stack) {
        TextInputSpec spec;
        spec.entry.title = ui::Text::key("settings.library.folders.add");
        spec.entry.placeholder = ui::Text::key("settings.library.folders.add.placeholder");
        spec.entry.value = "/media/";
        spec.entry.maxLength = 120;
        spec.entry.trim = true;
        spec.entry.live = false;
        spec.message = ui::Text::key("settings.library.folders.add.message");
        spec.invalidTitle = ui::Text::key("settings.library.folders.add.invalidTitle");
        spec.validate = [this](const std::string &value) {
            GameFolderEntry entry;
            switch (svc_->checkGameFolder(edited_, value, entry)) {
                case GameFolderAdd::Ok: return ui::Text();
                case GameFolderAdd::NotAbsolute: return ui::Text::key("settings.library.folders.add.notAbsolute");
                case GameFolderAdd::NotFound: return ui::Text::key("settings.library.folders.add.notFound");
                case GameFolderAdd::AlreadyThere: return ui::Text::key("settings.library.folders.add.already");
                case GameFolderAdd::Covered: return ui::Text::key("settings.library.folders.add.covered");
            }
            return ui::Text();
        };
        spec.onSubmit = [this](const std::string &value, PageStack &) {
            GameFolderEntry entry;
            if (svc_->checkGameFolder(edited_, value, entry) != GameFolderAdd::Ok) return;
            edited_.entries.push_back(entry);
            cursor_ = int(edited_.entries.size());
        };
        stack.push(std::unique_ptr<SettingsPage>(new TextInputPage(spec)));
    }

    void save(PageStack &stack) {
        if (!changed()) return;
        svc_->saveGameFolders(edited_);
        LibraryService *s = svc_;
        ConfirmSpec spec;
        spec.title = ui::Text::key("settings.library.folders.saved.title");
        spec.body = ui::Text::key("settings.library.folders.saved.body");
        spec.confirmHint = ui::Text::key("settings.library.folders.saved.hint");
        spec.closeOnConfirm = false;
        spec.onConfirm = [s](PageStack &pages) {
            pages.pop();
            openScanIntro(*s, pages);
        };
        stack.replace(std::unique_ptr<SettingsPage>(new ConfirmPage(spec)));
    }

    LibraryService *svc_;
    GameFolderSettings saved_, edited_;
    ui::ListLayout layout_;
    int cursor_ = 0;
    bool onButton_ = false, leave_ = false;
};

}  // namespace

void openGameFolders(LibraryService &svc, PageStack &pages) { pages.push(std::unique_ptr<SettingsPage>(new GameFoldersPage(svc))); }

void registerGameFoldersStrings(ui::Catalog &c) {
    c.set("settings.library.folders.title", "Game folders");
    c.set("settings.library.folders.save", "Save");
    c.set("settings.library.folders.merge", "System in two folders");
    c.set("settings.library.folders.merge.on", "\xE2\x80\xB9 Merge \xE2\x80\xBA");
    c.set("settings.library.folders.merge.off", "\xE2\x80\xB9 Largest folder only \xE2\x80\xBA");
    c.set("settings.library.folders.systems.one", "{1} system");
    c.set("settings.library.folders.systems.other", "{1} systems");
    c.set("settings.library.folders.unreachable", "Not reachable");
    c.set("settings.library.folders.add", "Add folder");
    c.set("settings.library.folders.add.placeholder", "Enter a path\xE2\x80\xA6");
    c.set("settings.library.folders.add.message", "A folder that holds system folders, such as a mounted share");
    c.set("settings.library.folders.add.invalidTitle", "Check the folder");
    c.set("settings.library.folders.add.notAbsolute", "Enter the full path, starting with /media.");
    c.set("settings.library.folders.add.notFound", "There is no folder at this path. Check the spelling and that the share is mounted.");
    c.set("settings.library.folders.add.already", "This folder is already in the list.");
    c.set("settings.library.folders.add.covered", "This folder is already read with its drive or with another folder in the list.");
    c.set("settings.library.folders.hint.change", "Change");
    c.set("settings.library.folders.hint.toggle", "On/off");
    c.set("settings.library.folders.hint.remove", "Remove");
    c.set("settings.library.folders.discard.title", "Discard the changes?");
    c.set("settings.library.folders.discard.body", "The game folders stay as they were.");
    c.set("settings.library.folders.discard.hint", "Discard");
    c.set("settings.library.folders.saved.title", "Build the game list now?");
    c.set("settings.library.folders.saved.body", "The new folders apply once the game list is built again.");
    c.set("settings.library.folders.saved.hint", "Build");
}

}  // namespace library
}  // namespace patsgui
