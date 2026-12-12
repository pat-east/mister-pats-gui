#include "app/GameFilterView.h"

#include <algorithm>
#include <cctype>

#include "ui-framework/kit/Components.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

const FilterField GameFilterView::kOrder[kFields] = {FilterField::Genre, FilterField::Players, FilterField::Decade,
                                                     FilterField::Rating, FilterField::Developer, FilterField::Publisher};

namespace {
const char *titleKey(FilterField f) {
    switch (f) {
        case FilterField::Genre: return "filter.genre";
        case FilterField::Players: return "filter.players";
        case FilterField::Decade: return "filter.decade";
        case FilterField::Developer: return "filter.developer";
        case FilterField::Publisher: return "filter.publisher";
        case FilterField::Rating: return "filter.rating";
    }
    return "filter.genre";
}

char firstLetter(const std::string &name) {
    for (char c : name) if (std::isalpha(static_cast<unsigned char>(c))) return char(std::toupper(static_cast<unsigned char>(c)));
    return '#';   // digits and symbols count as one group, like the game lists
}
}  // namespace

void GameFilterView::registerStrings(ui::Catalog &c) {
    c.set("filter.title", "Filter games");
    c.set("filter.genre", "Genre");
    c.set("filter.players", "Players");
    c.set("filter.decade", "Decade");
    c.set("filter.developer", "Developer");
    c.set("filter.publisher", "Publisher");
    c.set("filter.rating", "Rating");
    c.set("filter.any", "Any");
    c.set("filter.rating.3+", "3 stars and up");
    c.set("filter.rating.4+", "4 stars and up");
    c.set("filter.players.1", "One player");
    c.set("filter.players.2+", "Two or more players");
    c.set("filter.players.3+", "Three or more players");
    c.set("filter.players.4+", "Four or more players");
    c.set("filter.games.one", "{1} game");
    c.set("filter.games.other", "{1} games");
    c.set("filter.result.one", "{1} game match");
    c.set("filter.result.other", "{1} games match");
    c.set("filter.hint.choose", "Choose");
    c.set("filter.hint.clear", "Clear all");
    c.set("filter.hint.done", "Done");
    c.set("filter.hint.values", "Values");
    c.set("filter.hint.filters", "Filters");
    c.set("filter.nodata", "No values yet");
}

std::string GameFilterView::valueLabel(FilterField field, const std::string &value) {
    if (value.empty()) return ui::Text::key("filter.any").str();
    if (field == FilterField::Players) return ui::Text::key(("filter.players." + value).c_str()).str();
    if (field == FilterField::Rating) return ui::Text::key(("filter.rating." + value).c_str()).str();
    return value;
}

std::string GameFilterView::summary(const GameFilter &filter) {
    std::string out;
    for (FilterField f : kOrder) {
        const std::string &v = filter.field(f);
        if (v.empty()) continue;
        out += (out.empty() ? "" : ", ") + valueLabel(f, v);
    }
    return out;
}

const std::vector<FilterChoice> &GameFilterView::choices(int field) {
    if (!have_[field]) {
        cache_[field] = library_.filterChoices(kOrder[field], system_);
        have_[field] = true;
    }
    return cache_[field];
}

int GameFilterView::currentValueRow(int field) {
    const std::string &now = library_.gameFilter().field(kOrder[field]);
    if (now.empty()) return 0;
    const std::vector<FilterChoice> &list = choices(field);
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].value == now) return int(i) + 1;
    return 0;
}

void GameFilterView::open(const SystemId &system) {
    system_ = system;
    open_ = true;
    column_ = 0;
    field_ = 0;
    for (bool &h : have_) h = false;
    fieldList_ = ui::ListLayout();
    valueList_ = ui::ListLayout();
    valueRow_ = currentValueRow(0);
}

void GameFilterView::forgetCounts() {   // the counts of every value depend on the other filters
    const int keep = valueRow_;
    for (bool &h : have_) h = false;
    valueRow_ = keep;
}

void GameFilterView::focusField(int field) {
    field_ = std::min(std::max(field, 0), kFields - 1);
    valueRow_ = currentValueRow(field_);
    valueList_ = ui::ListLayout();
}

bool GameFilterView::setValue(int field, int row) {
    GameFilter next = library_.gameFilter();
    std::string &slot = next.field(kOrder[field]);
    const std::vector<FilterChoice> &list = choices(field);
    const std::string picked = row <= 0 || size_t(row) > list.size() ? std::string() : list[size_t(row) - 1].value;
    slot = (picked == slot) ? std::string() : picked;   // the value that is set, chosen again, clears it
    if (next == library_.gameFilter()) return false;
    library_.setGameFilter(next);
    forgetCounts();
    return true;
}

bool GameFilterView::clearAll() {
    if (!library_.gameFilter().active()) return false;
    library_.setGameFilter(GameFilter());
    forgetCounts();
    valueRow_ = 0;
    return true;
}

void GameFilterView::jumpLetter(int direction) {
    const std::vector<FilterChoice> &list = choices(field_);
    if (list.empty()) return;
    const int last = int(list.size());   // rows 1..last are values
    int row = valueRow_;
    const char here = row >= 1 ? firstLetter(list[size_t(row) - 1].value) : '\0';
    if (direction > 0) {
        while (row < last && (row < 1 || firstLetter(list[size_t(row) - 1].value) == here)) ++row;
    } else {
        while (row > 1 && firstLetter(list[size_t(row) - 1].value) == here) --row;
        // the first row of the previous letter's group
        if (row > 1) {
            const char there = firstLetter(list[size_t(row) - 1].value);
            while (row > 1 && firstLetter(list[size_t(row) - 2].value) == there) --row;
        }
    }
    valueRow_ = std::min(std::max(row, 0), last);
}

bool GameFilterView::handle(Event event) {
    switch (event) {
        case Event::Back:
        case Event::Start:
            close();
            return false;
        case Event::Y:
            return clearAll();
        case Event::Up:
        case Event::Down: {
            const int d = event == Event::Down ? 1 : -1;
            if (column_ == 0) focusField(field_ + d);
            else valueRow_ = ui::ListLayout::move(valueRow_, valueCount(field_), d);
            return false;
        }
        case Event::Right:
            if (column_ == 0) column_ = 1;
            return false;
        case Event::Left:
            if (column_ == 1) column_ = 0;
            return false;
        case Event::LetterPrev:
        case Event::LetterNext:
            if (column_ == 1) jumpLetter(event == Event::LetterNext ? 1 : -1);
            return false;
        case Event::Confirm:
            if (column_ == 0) { column_ = 1; return false; }
            return setValue(field_, valueRow_);
        default:
            return false;   // everything else is swallowed: the dialog holds the screen
    }
}

std::vector<ui::Hint> GameFilterView::hints() const {
    using ui::HintKey;
    std::vector<ui::Hint> h;
    h.push_back(ui::hint(HintKey::UpDown, "hint.move"));
    h.push_back(ui::hint(HintKey::LeftRight, column_ == 0 ? "filter.hint.values" : "filter.hint.filters"));
    h.push_back(ui::hint(HintKey::A, column_ == 0 ? "filter.hint.values" : "filter.hint.choose", true));
    if (column_ == 1 && field_ >= 3) h.push_back(ui::hint(HintKey::Triggers, "hint.jump"));
    h.push_back(ui::hint(HintKey::Y, "filter.hint.clear", true));
    h.push_back(ui::hint(HintKey::B, "filter.hint.done", true));
    return h;
}

void GameFilterView::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &canvas) {
    using namespace ui;
    if (!open_) return;
    p.fillRect(canvas, Color{0, 0, 0, uint8_t(Alpha::scrimDialog)});
    const int margin = t.px(Space::margin), pad = t.px(Space::pad), gap = t.px(Space::gap);
    const int w = std::min(t.px(1500), canvas.w - 2 * margin), h = std::min(t.px(800), canvas.h - 2 * margin);
    const Rect panel{canvas.x + (canvas.w - w) / 2, canvas.y + (canvas.h - h) / 2, w, h};
    p.fillRoundedRect(panel, t.px(Radius::panel), t.palette.surfaceHi);

    const int titleH = p.lineHeight(FontRole::Bold, t.size(TextRole::Heading));
    drawLabel(p, t, {panel.x + pad, panel.y + pad, panel.w - 2 * pad, titleH}, Text::key("filter.title").str(), TextRole::Heading,
              TextTier::Primary, Align::Left, true);
    const int footH = p.lineHeight(FontRole::Bold, t.size(TextRole::Body)) + t.px(8);
    const int smallH = p.lineHeight(FontRole::Regular, t.size(TextRole::Small));
    const int top = panel.y + pad + titleH + t.px(Space::titleGap);
    const Rect inner{panel.x + pad, top, panel.w - 2 * pad, std::max(0, panel.bottom() - pad - footH - gap - top)};
    const int leftW = inner.w * 4 / 10;
    const Rect leftBox{inner.x, inner.y, leftW, inner.h}, rightBox{inner.x + leftW + gap * 2, inner.y, inner.w - leftW - gap * 2, inner.h};

    const Density density = Density::Dense;
    const int frame = listItemFrameHeight(t, false, density), pitch = listItemPitch(t, false, density);

    // ---- Left: the filters and what each is set to.
    drawLabel(p, t, {leftBox.x, leftBox.y, leftBox.w, smallH}, Text::key("filter.hint.filters").str(), TextRole::Small, TextTier::Muted, Align::Left, true);
    const Rect leftRows{leftBox.x, leftBox.y + smallH + t.px(8), leftBox.w, std::max(0, leftBox.h - smallH - t.px(8))};
    fieldList_.configure(leftRows, frame, pitch);
    fieldList_.ensureVisible(field_);
    const GameFilter now = library_.gameFilter();
    for (int i = 0; i < kFields; ++i) {
        if (!fieldList_.visible(i)) continue;
        ListItemSpec item;
        item.kind = ListItemKind::Value;
        item.title = Text::key(titleKey(kOrder[i]));
        const std::string &v = now.field(kOrder[i]);
        item.value = Text::data(valueLabel(kOrder[i], v));
        item.disabled = v.empty();   // "Any" is muted: only a set filter stands out
        ListItemState st;
        st.cursor = i == field_;
        st.paneActive = column_ == 0;
        drawListItem(p, t, fieldList_.row(i), item, st);
    }

    // ---- Right: the values of the filter that has the cursor.
    drawLabel(p, t, {rightBox.x, rightBox.y, rightBox.w, smallH}, Text::key(titleKey(kOrder[field_])).str(), TextRole::Small, TextTier::Muted, Align::Left, true);
    const Rect rightRows{rightBox.x, rightBox.y + smallH + t.px(8), rightBox.w - scrollbarGutter(t), std::max(0, rightBox.h - smallH - t.px(8))};
    valueList_.configure(rightRows, listItemFrameHeight(t, true), listItemPitch(t, true));   // the value rows have two lines
    const std::vector<FilterChoice> &list = choices(field_);
    const int rows = int(list.size()) + 1;
    valueRow_ = std::min(valueRow_, rows - 1);
    valueList_.ensureVisible(valueRow_);
    const std::string &current = now.field(kOrder[field_]);
    p.pushClip({rightBox.x, rightRows.y - t.px(4), rightBox.w, rightRows.h + t.px(8)});
    for (int i = valueList_.scroll(); i < std::min(rows, valueList_.scroll() + valueList_.visibleRows()); ++i) {
        ListItemSpec item;
        item.kind = ListItemKind::Choice;
        item.status = Text::data("");   // the row's right-hand word and second line: none (an unset Text would print a placeholder)
        item.detail = Text::data("");
        if (i == 0) {
            item.title = Text::key("filter.any");
            item.checked = current.empty();
        } else {
            const FilterChoice &c = list[size_t(i) - 1];
            item.title = Text::data(valueLabel(kOrder[field_], c.value));
            item.detail = Text::data(ui::plural("filter.games", c.games));
            item.checked = c.value == current;
        }
        ListItemState st;
        st.cursor = i == valueRow_;
        st.paneActive = column_ == 1;
        drawListItem(p, t, valueList_.row(i), item, st);
    }
    drawScrollbar(p, t, {rightRows.x, rightRows.y, rightBox.w, rightRows.h}, rows, valueList_.visibleRows(), valueList_.scroll());   // the whole column, rows end before the gutter
    p.popClip();
    if (list.empty())
        drawLabel(p, t, {rightRows.x, rightRows.y + listItemPitch(t, true) + t.px(8), rightRows.w, smallH}, Text::key("filter.nodata").str(), TextRole::Small, TextTier::Faint);

    // ---- Below: how many games the list has now.
    const int n = library_.gameCount(system_);
    drawLabel(p, t, {inner.x, panel.bottom() - pad - footH, inner.w, footH}, ui::plural("filter.result", n), TextRole::Body,
              now.active() ? TextTier::Primary : TextTier::Muted, Align::Left, true);
}

}  // namespace patsgui
