// Settings -> Library -> Game playlists (docs: _vnext/vnext.md, "Game playlists", section 1): the built-in lists (Favorites, Recently played) and the
// user's playlists, with "New playlist..." on top. A on a playlist opens Rename, Change icon, Delete; the built-in lists say why they cannot change.
// A Content page over Library::playlists() and the playlist calls; nothing here knows how the lists are stored.

#include <algorithm>

#include "app/PlaylistEditor.h"
#include "app/SystemNames.h"
#include "app/PlaylistIcons.h"
#include "app/settings/StandardPages.h"
#include "app/settings/library/LibraryPages.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace library {
namespace {

constexpr int kListWidth = 760;      // the list; the rest of the page is the detail panel of the focused row
constexpr int kPreviewTitles = 8;    // how many games the detail panel names

// The dialog that makes or changes a playlist, as a page on the stack (a Modal page draws its own scrim).
class PlaylistEditorPage : public SettingsPage {
public:
    using Apply = std::function<PlaylistResult(const std::string &name, const std::string &icon)>;
    PlaylistEditorPage(Library &library, const PlaylistEditor::Spec &spec, Apply apply, std::function<void(const std::string &)> onDone)
        : editor_(library), apply_(std::move(apply)), onDone_(std::move(onDone)) {
        editor_.open(spec);
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &) override { editor_.draw(p, t, p.bounds()); }

    bool handle(Event event, PageStack &stack) override {
        const PlaylistEditor::Out out = editor_.handle(event);
        if (out == PlaylistEditor::Out::Cancelled) {
            stack.pop();
        } else if (out == PlaylistEditor::Out::Done) {
            const PlaylistResult r = apply_(editor_.name(), editor_.icon());
            stack.pop();
            if (r == PlaylistResult::Ok) {
                if (onDone_) onDone_(editor_.name());
            } else {   // the editor already checked the name, so this is the store: nothing was changed
                ResultSpec spec;
                spec.kind = ResultSpec::Error;
                spec.title = ui::Text::key("settings.library.playlists.failed");
                spec.body = ui::Text::key("settings.library.playlists.failed.body");
                spec.whatToDo = ui::Text::key("settings.library.playlists.failed.next");
                stack.push(std::unique_ptr<SettingsPage>(new ResultPage(spec)));
            }
        }
        return true;   // a dialog takes every event
    }

    std::vector<ui::Hint> hints() const override { return editor_.hints(); }
    bool wantsText() const override { return editor_.wantsText(); }

private:
    PlaylistEditor editor_;
    Apply apply_;
    std::function<void(const std::string &)> onDone_;
};

class PlaylistsPage : public SettingsPage {
public:
    explicit PlaylistsPage(Library &library) : library_(library) { reload(); }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &) override {
        if (library_.revision() == revision_) return false;
        reload();
        return true;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        const int mine = int(lists_.size()) - builtIns_;
        const ui::Rect body = drawSettingsPageFrame(p, t, content, ui::Text::key("settings.library.playlists.title"),
                                                    ui::Text::data(ui::format(mine == 1 ? "settings.library.playlists.count.one" : "settings.library.playlists.count.other",
                                                                              {std::to_string(mine)})));
        const int rows = int(lists_.size()) + 1;   // "New playlist..." and the lists
        // CRT: the list takes the whole page and A opens the details of the focused row in a window over it (as the Profile does).
        const bool compact = t.compact();
        compactDisplay_ = compact;
        const ui::Rect area{body.x, body.y, compact ? body.w : std::min(body.w * 55 / 100, t.px(kListWidth)), body.h};
        if (!compact) drawDetail(p, t, {area.right() + t.px(28), body.y, body.right() - area.right() - t.px(28), body.h});
        layout_.configure({area.x, area.y, area.w - ui::scrollbarGutter(t), area.h}, ui::listItemFrameHeight(t, true), ui::listItemPitch(t, true));
        layout_.ensureVisible(cursor_);
        p.pushClip(area.inset(-t.px(4)));
        const int first = layout_.scroll();
        const int last = std::min(rows, first + layout_.visibleRows());
        for (int i = first; i < last; ++i) {
            ui::ListItemSpec spec;
            spec.kind = ui::ListItemKind::Choice;
            spec.detail = ui::Text::data("");   // an unset Text would draw its missing-key mark
            spec.status = ui::Text::data("");
            if (i == 0) {
                spec.title = ui::Text::key("settings.library.playlists.new");
                spec.icon = "plus-lg";
            } else {
                const PlaylistInfo &l = lists_[size_t(i - 1)];
                spec.title = ui::Text::data(l.name);
                spec.icon = l.icon;
                spec.status = l.builtIn ? ui::Text::key("settings.library.playlists.builtin")
                                        : ui::Text::data(ui::format(l.count == 1 ? "playlists.games.one" : "playlists.games.other", {std::to_string(l.count)}));
            }
            ui::ListItemState state;
            state.cursor = i == cursor_;
            ui::drawListItem(p, t, layout_.row(i), spec, state);
        }
        ui::drawScrollbar(p, t, area, rows, layout_.visibleRows(), layout_.scroll());
        p.popClip();
        if (mine == 0 && !compact)
            drawLabel(p, t, {body.x, body.bottom() - t.px(44), body.w, t.px(34)}, ui::Text::key("settings.library.playlists.empty").str(),
                      ui::TextRole::Body, ui::TextTier::Muted);
        if (compact && detailOpen_) {
            p.fillRect(p.bounds(), ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});
            const int margin = t.px(ui::Space::margin);
            drawDetail(p, t, {body.x + margin, body.y, body.w - 2 * margin, body.h});
        }
    }

    // The right half: what the focused row is. A playlist shows its icon, its name, the number of games and the first titles, so the
    // user sees what is in it without leaving Settings; "New playlist..." and the built-in lists say what they are.
    void drawDetail(ui::Painter &p, const ui::Theme &t, const ui::Rect &r) {
        p.fillRoundedRect(r, t.px(ui::Radius::panel), t.palette.surface);
        const int pad = t.px(ui::Space::pad);
        const int x = r.x + pad, w = r.w - 2 * pad;
        int y = r.y + pad;
        const bool isNew = cursor_ == 0;
        const PlaylistInfo *list = (!isNew && cursor_ - 1 < int(lists_.size())) ? &lists_[size_t(cursor_ - 1)] : nullptr;
        const int headH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
        const int lineH0 = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body));
        const int side = std::max(t.px(96), headH + lineH0 + t.px(22));   // the icon is as high as the title and the line under it need (large type on a CRT)
        ui::BootstrapIcon icon(isNew ? "plus-lg" : (list ? list->icon : "images"), side, side);
        icon.draw(p, x, y, t.palette.focus);
        const int titleX = x + side + t.px(24);
        const int titleH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
        // A playlist of the user's: [pencil] Edit (A) at the top right. The cursor is on the row, so the button is the one A presses (drawn focused).
        int editW = 0;
        if (list && !list->builtIn) {
            const int bh = std::max(t.px(50), p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Body)) + t.px(16));
            editW = std::min(r.w * 36 / 100, t.px(250));
            ui::ActionButtonExtra edit;
            edit.icon = "pencil";
            ui::drawActionButton(p, t, {r.right() - pad - editW, y, editW, bh}, ui::Text::key("settings.library.playlists.edit").str(), ui::ButtonState::Ready, true, edit);
            editW += t.px(16);
        }
        const std::string name = isNew ? ui::Text::key("settings.library.playlists.new").str() : (list ? list->name : std::string());
        drawLabel(p, t, {titleX, y + t.px(6), r.right() - pad - titleX - editW, titleH}, name, ui::TextRole::Heading, ui::TextTier::Primary, ui::Align::Left, true);
        std::string sub;
        if (isNew) sub = ui::Text::key("settings.library.playlists.detail.new").str();
        else if (list)
            sub = list->id == kFavoritesList ? ui::Text::key("settings.library.playlists.builtin.favorites").str()
                : list->id == kRecentList ? ui::Text::key("settings.library.playlists.builtin.recent").str()
                : ui::format(list->count == 1 ? "playlists.games.one" : "playlists.games.other", {std::to_string(list->count)});
        drawTextBlock(p, t, {titleX, y + t.px(6) + titleH + t.px(8), r.right() - pad - titleX - editW, side}, sub, ui::TextRole::Body, ui::TextTier::Muted);
        y += side + t.px(28);
        if (!list) return;
        p.fillRect({x, y, w, 1}, t.palette.textMuted.withAlpha(80));
        y += t.px(18);
        if (previewList_ != list->id || previewRevision_ != library_.revision()) {   // built once per row and change, never per frame
            previewList_ = list->id;
            previewRevision_ = library_.revision();
            preview_ = library_.playlistGames(list->id);
        }
        const int lineH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body)) + t.px(10);
        if (preview_.empty()) {
            drawTextBlock(p, t, {x, y, w, r.bottom() - y}, ui::Text::key("settings.library.playlists.detail.empty").str(), ui::TextRole::Body, ui::TextTier::Muted);
            return;
        }
        const int shown = std::min<int>(kPreviewTitles, int(preview_.size()));
        for (int i = 0; i < shown && y + lineH <= r.bottom() - pad; ++i, y += lineH) {
            drawLabel(p, t, {x, y, w * 68 / 100, lineH}, preview_[size_t(i)].title, ui::TextRole::Body, ui::TextTier::Primary);
            drawLabel(p, t, {x + w * 70 / 100, y, w * 30 / 100, lineH}, getSystemName(preview_[size_t(i)].systemName, true), ui::TextRole::Small, ui::TextTier::Muted, ui::Align::Right);
        }
        if (int(preview_.size()) > shown)
            drawLabel(p, t, {x, y, w, lineH}, ui::format("settings.library.playlists.detail.more", {std::to_string(int(preview_.size()) - shown)}),
                      ui::TextRole::Body, ui::TextTier::Muted);
    }

    bool handle(Event event, PageStack &stack) override {
        const int rows = int(lists_.size()) + 1;
        if (detailOpen_) {   // the window: B closes it, A goes on to what can be done with a playlist of the user's
            if (event == Event::Back) detailOpen_ = false;
            else if (event == Event::Confirm) { detailOpen_ = false; activate(stack); }
            return true;
        }
        switch (event) {
            case Event::Up: cursor_ = ui::ListLayout::move(cursor_, rows, -1); return true;
            case Event::Down: cursor_ = ui::ListLayout::move(cursor_, rows, 1); return true;
            case Event::Left: cursor_ = ui::ListLayout::move(cursor_, rows, -layout_.pageStep()); return true;
            case Event::Right: cursor_ = ui::ListLayout::move(cursor_, rows, layout_.pageStep()); return true;
            case Event::Confirm:
                if (compactDisplay_ && cursor_ >= 1 && cursor_ - 1 < int(lists_.size())) detailOpen_ = true;   // CRT: the details first
                else activate(stack);
                return true;
            case Event::Back: stack.pop(); return true;
            default: return true;   // locked
        }
    }

    std::vector<ui::Hint> hints() const override {
        if (detailOpen_) {
            const bool mine = cursor_ >= 1 && cursor_ - 1 < int(lists_.size()) && !lists_[size_t(cursor_ - 1)].builtIn;
            std::vector<ui::Hint> h;
            if (mine) h.push_back(ui::hint(ui::HintKey::A, "hint.select", true));
            h.push_back(ui::hint(ui::HintKey::B, "hint.close", true));
            return h;
        }
        return {ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::A, "hint.select", true), ui::hint(ui::HintKey::B, "hint.back", true)};
    }

private:
    void reload() {
        const std::string keep = cursor_ >= 1 && cursor_ - 1 < int(lists_.size()) ? lists_[size_t(cursor_ - 1)].id : std::string();
        lists_ = library_.playlists();
        revision_ = library_.revision();
        builtIns_ = int(std::count_if(lists_.begin(), lists_.end(), [](const PlaylistInfo &l) { return l.builtIn; }));
        for (size_t i = 0; i < lists_.size(); ++i)
            if (lists_[i].id == keep) cursor_ = int(i) + 1;
        cursor_ = std::max(0, std::min(cursor_, int(lists_.size())));
    }

    void activate(PageStack &stack) {
        Library &lib = library_;
        if (cursor_ == 0) {   // New playlist...
            PlaylistEditor::Spec spec;
            spec.title = ui::Text::key("playlist.new.title");
            spec.button = ui::Text::key("playlist.new.create");
            spec.buttonIcon = "plus-lg";
            stack.push(std::unique_ptr<SettingsPage>(new PlaylistEditorPage(
                lib, spec, [&lib](const std::string &name, const std::string &icon) { std::string id; return lib.createPlaylist(name, icon, id); },
                [&stack](const std::string &name) { stack.toast(ui::Text::data(ui::format("note.playlist.created", {name}))); })));
            return;
        }
        if (cursor_ - 1 >= int(lists_.size())) return;
        const PlaylistInfo list = lists_[size_t(cursor_ - 1)];
        if (list.builtIn) {   // one line: why this one cannot change
            stack.toast(ui::Text::key(list.id == kFavoritesList ? "settings.library.playlists.builtin.favorites" : "settings.library.playlists.builtin.recent"), 4.0f);
            return;
        }
        ChoiceSpec choice;
        choice.title = ui::Text::data(list.name);
        choice.items = {{ui::Text::key("settings.library.playlists.rename"), {}}, {ui::Text::key("settings.library.playlists.icon"), {}},
                        {ui::Text::key("settings.library.playlists.delete"), {}}};
        choice.onChosen = [&lib, list](int index, PageStack &pages) {
            if (index == 2) {
                ConfirmSpec ask;
                ask.title = ui::Text::data(ui::format("settings.library.playlists.delete.title", {list.name}));
                ask.body = ui::Text::key("settings.library.playlists.delete.body");
                ask.confirmHint = ui::Text::key("settings.library.playlists.delete");
                ask.onConfirm = [&lib, list](PageStack &s) {
                    if (lib.deletePlaylist(list.id) == PlaylistResult::Ok) s.toast(ui::Text::key("settings.library.playlists.deleted"));
                };
                pages.push(std::unique_ptr<SettingsPage>(new ConfirmPage(ask)));
                return;
            }
            PlaylistEditor::Spec spec;
            spec.name = list.name;
            spec.icon = list.icon;
            spec.ignoreList = list.id;
            spec.button = ui::Text::key("settings.library.playlists.save");
            if (index == 0) { spec.askIcon = false; spec.title = ui::Text::key("settings.library.playlists.rename"); }
            else { spec.askName = false; spec.title = ui::Text::key("settings.library.playlists.icon"); }
            pages.push(std::unique_ptr<SettingsPage>(new PlaylistEditorPage(
                lib, spec,
                [&lib, list, index](const std::string &name, const std::string &icon) {
                    return index == 0 ? lib.renamePlaylist(list.id, name) : lib.setPlaylistIcon(list.id, icon);
                },
                nullptr)));
        };
        stack.push(std::unique_ptr<SettingsPage>(new ChoicePage(choice)));
    }

    Library &library_;
    std::vector<PlaylistInfo> lists_;
    int builtIns_ = 0;
    uint64_t revision_ = ~uint64_t(0);
    int cursor_ = 0;
    bool detailOpen_ = false;        // CRT: the window with the details of the focused playlist
    bool compactDisplay_ = false;    // read in draw(): the theme knows it, the event handler does not
    ui::ListLayout layout_;
    std::string previewList_;
    uint64_t previewRevision_ = ~uint64_t(0);
    std::vector<GameInfo> preview_;
};

}  // namespace

void openPlaylists(Library &library, PageStack &pages) { pages.push(std::unique_ptr<SettingsPage>(new PlaylistsPage(library))); }

void registerPlaylistsStrings(ui::Catalog &c) {
    c.set("settings.library.playlists.title", "Game playlists");
    c.set("settings.library.playlists.count.one", "{1} playlist of yours");
    c.set("settings.library.playlists.count.other", "{1} playlists of yours");
    c.set("settings.library.playlists.new", "New playlist\xE2\x80\xA6");
    c.set("settings.library.playlists.builtin", "Built in");
    c.set("settings.library.playlists.builtin.favorites", "Favorites is built in. It cannot be renamed or deleted.");
    c.set("settings.library.playlists.builtin.recent", "Recently played fills itself with the games you start.");
    c.set("settings.library.playlists.empty", "Playlists you make appear here and as a tab.");
    c.set("settings.library.playlists.detail.new", "Make a list of your own, with a name and an icon.");
    c.set("settings.library.playlists.detail.empty", "No games yet. Hold X on a game and choose this list.");
    c.set("settings.library.playlists.detail.more", "and {1} more");
    c.set("settings.library.playlists.edit", "Edit");
    c.set("settings.library.playlists.rename", "Rename");
    c.set("settings.library.playlists.icon", "Change icon");
    c.set("settings.library.playlists.delete", "Delete");
    c.set("settings.library.playlists.save", "Save");
    c.set("settings.library.playlists.delete.title", "Delete \xE2\x80\x9C{1}\xE2\x80\x9D?");
    c.set("settings.library.playlists.delete.body", "The games stay in your library and in other playlists. Only this list is removed.");
    c.set("settings.library.playlists.deleted", "Playlist deleted");
    c.set("settings.library.playlists.failed", "Could not save the playlist");
    c.set("settings.library.playlists.failed.body", "Nothing was changed.");
    c.set("settings.library.playlists.failed.next", "Check that the SD card is not full or write-protected, then try again.");
}

}  // namespace library
}  // namespace patsgui
