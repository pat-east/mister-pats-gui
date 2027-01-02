#include "app/FolderList.h"

#include <algorithm>
#include <cctype>

#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {
char initial(const std::string &name) {
    for (char c : name) if (std::isalpha(static_cast<unsigned char>(c))) return char(std::toupper(static_cast<unsigned char>(c)));
    return '#';
}
}  // namespace

void FolderList::registerStrings(ui::Catalog &c) {
    c.set("folders.title", "Folders");
    c.set("folders.all", "All");
    c.set("folders.main", "Main");   // the games directly in the system's folder
    c.set("folders.hint.change", "Change folder");
    c.set("folders.hint.list", "All folders");
    c.set("folders.hint.choose", "Choose");
    c.set("folders.hint.manage", "Show or hide");
    c.set("folders.manage.title", "Show or hide folders");
    c.set("folders.manage.explain", "{1} of {2} shown. The games of a hidden folder stay in your library, under All.");
    c.set("folders.games.one", "{1} game");
    c.set("folders.games.other", "{1} games");
}

std::string FolderList::label(const std::vector<GameFolder> &folders, int index) {
    if (index <= 0 || index > int(folders.size())) return ui::Text::key("folders.all").str();
    const GameFolder &f = folders[size_t(index) - 1];
    return f.label.empty() ? ui::Text::key("folders.main").str() : f.label;
}

void FolderList::open(const std::vector<GameFolder> &folders, int total, int active) {
    folders_ = folders;
    total_ = total;
    row_ = active_ = active;
    list_ = ui::ListLayout();
    manage_ = false;
    open_ = true;
}

void FolderList::openManage(const std::vector<GameFolder> &folders, const std::string &key) {
    if (folders.empty()) return;
    folders_ = folders;
    row_ = 0;
    for (size_t i = 0; i < folders_.size(); ++i) if (folders_[i].key == key) row_ = int(i);
    list_ = ui::ListLayout();
    manage_ = open_ = true;
}

void FolderList::jumpLetter(int direction) {
    const int last = rows() - 1;
    auto at = [&](int row) { return !manage_ && row < 1 ? '\0' : initial(rowLabel(row)); };
    int row = row_;
    const char here = at(row);
    if (direction > 0) {
        while (row < last && at(row) == here) ++row;
    } else {
        while (row > 0 && at(row) == here) --row;
        while (row > 0 && at(row - 1) == at(row)) --row;   // the first row of the previous letter
    }
    row_ = row;
}

FolderList::Out FolderList::handle(Event event) {
    switch (event) {
        case Event::Back:
        case Event::Start: close(); return Out::None;
        case Event::Up:
        case Event::Down: row_ = ui::ListLayout::move(row_, rows(), event == Event::Down ? 1 : -1); return Out::None;
        case Event::LetterPrev:
        case Event::LetterNext: jumpLetter(event == Event::LetterNext ? 1 : -1); return Out::None;
        case Event::Confirm:
            if (!manage_) { close(); return Out::Chosen; }
            folders_[size_t(row_)].hidden = !folders_[size_t(row_)].hidden;
            return Out::Toggled;
        default: return Out::None;
    }
}

std::vector<ui::Hint> FolderList::hints() const {
    using ui::HintKey;
    return {ui::hint(HintKey::UpDown, "hint.move"), ui::hint(HintKey::A, manage_ ? "folders.hint.manage" : "folders.hint.choose", true), ui::hint(HintKey::Triggers, "hint.jump"),
            ui::hint(HintKey::B, "hint.close", true)};
}

void FolderList::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) {
    using namespace ui;
    if (!open_) return;
    p.fillRect(canvas, Color{0, 0, 0, uint8_t(Alpha::scrimDialog)});
    const int margin = t.px(Space::margin), pad = t.px(Space::pad);
    const int rows = this->rows();
    const int w = std::min(t.px(820), canvas.w - 2 * margin);
    const int headingH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading)) + t.px(Space::titleGap);
    int on = 0;
    for (const GameFolder &f : folders_) on += f.hidden ? 0 : 1;
    const std::string explain = manage_ ? format("folders.manage.explain", {std::to_string(on), std::to_string(rows)}) : std::string();
    const int explainH = manage_ ? int(wrapText(p, t, explain, TextRole::Body, false, w - 2 * pad).size()) * (p.lineHeight(FontRole::Regular, t.size(TextRole::Body)) + t.px(Space::lineExtra)) + t.px(Space::titleGap) : 0;
    const int titleH = headingH + explainH;
    const int frame = listItemFrameHeight(t, true), pitch = listItemPitch(t, true);
    const int h = std::min(2 * pad + titleH + rows * pitch, std::min(t.px(800), canvas.h - 2 * margin));
    const Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + (canvas.h - h) / 2, w, h};
    p.fillRoundedRect(panel, t.px(Radius::panel), t.palette.surfaceHi);
    const Rect head{panel.x + pad, panel.y + pad, panel.w - 2 * pad, headingH};
    drawLabel(p, t, head, Text::key(manage_ ? "folders.manage.title" : "folders.title").str(), TextRole::Heading, TextTier::Primary, Align::Left, true);
    if (manage_) drawTextBlock(p, t, {head.x, head.y + headingH, head.w, explainH}, explain, TextRole::Body, TextTier::Muted);
    const Rect box{panel.x + pad, panel.y + pad + titleH, panel.w - 2 * pad, std::max(0, panel.h - 2 * pad - titleH)};
    const Rect area{box.x, box.y, box.w - scrollbarGutter(t), box.h};
    list_.configure(area, frame, pitch);
    list_.ensureVisible(row_);
    p.pushClip({box.x - t.px(4), box.y - t.px(4), box.w + t.px(8), box.h + t.px(8)});
    for (int i = list_.scroll(); i < std::min(rows, list_.scroll() + list_.visibleRows()); ++i) {
        ListItemSpec item;
        const GameFolder *folder = manage_ ? &folders_[size_t(i)] : i > 0 ? &folders_[size_t(i) - 1] : nullptr;   // null: all games
        item.kind = manage_ ? ListItemKind::Switch : ListItemKind::Choice;
        item.title = Text::data(rowLabel(i));
        if (!manage_) item.status = Text::data("");
        item.detail = Text::data(plural("folders.games", folder ? folder->games : total_));
        item.checked = manage_ ? !folder->hidden : i == active_;
        ListItemState st;
        st.cursor = i == row_;
        st.paneActive = true;
        drawListItem(p, t, list_.row(i), item, st);
    }
    drawScrollbar(p, t, {area.x, area.y, box.w, area.h}, rows, list_.visibleRows(), list_.scroll());
    p.popClip();
}

}  // namespace patsgui
