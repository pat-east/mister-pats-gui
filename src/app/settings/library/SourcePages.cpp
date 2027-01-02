#include "app/settings/library/SourcePages.h"

#include <algorithm>

#include "app/settings/StandardPages.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/List.h"

namespace patsgui {
namespace library {
namespace {

using Choice = LibraryService::SourceChoice;
using Order = std::vector<Choice>;

const char *const kKinds[] = {"title", "boxart", "screenshot", "video", "description", "facts", "rating"};
const char *const kGeneral = "general";

std::string tr(const std::string &key) { return ui::Catalog::get().tr(key.c_str()); }
std::string kindName(const std::string &kind) { return tr("settings.sources.kind." + kind); }
std::string sourceName(const std::string &id) { return tr("settings.sources.name." + id); }

// The overview has five columns; on a compact display (CRT) the long names do not fit them.
std::string columnName(const std::string &id, bool compact) {
    if (compact && (id == "screenscraper" || id == "thegamesdb")) return tr("settings.sources.short." + id);
    return sourceName(id);
}

bool same(const Order &a, const Order &b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const Choice &x, const Choice &y) { return x.id == y.id && x.on == y.on; });
}

// `kind`'s sources in the order and state of `general`; "File name" is no part of General and keeps its place.
Order following(const Order &kind, const Order &general) {
    Order sorted;
    for (const Choice &g : general)
        for (const Choice &c : kind)
            if (c.id == g.id) sorted.push_back(g);
    Order out = kind;
    size_t next = 0;
    for (Choice &slot : out) {
        const bool inGeneral = std::any_of(general.begin(), general.end(), [&](const Choice &g) { return g.id == slot.id; });
        if (inGeneral && next < sorted.size()) slot = sorted[next++];
    }
    return out;
}

// The facts are delivered by every source but the file name, so their order is General's.
Order generalOrder(const LibraryService &s) { return s.sourceOrder("facts"); }

bool mixed(const LibraryService &s) {
    const Order general = generalOrder(s);
    for (const char *kind : kKinds) {
        const Order order = s.sourceOrder(kind);
        if (!same(order, following(order, general))) return true;
    }
    return false;
}

ui::TableColumn column(const char *key, int weight) {
    ui::TableColumn c;
    c.header = ui::Text::key(key);
    c.weight = weight;
    return c;
}

// A table with its cursor kept on screen, under the page's title. `note`: a line below it (empty: none).
void drawSources(ui::Painter &p, const ui::Theme &t, const ui::Rect &content, const std::string &title, const std::vector<ui::TableColumn> &columns,
                 const std::vector<ui::TableRow> &rows, int cursor, int &first, const std::string &note = std::string()) {
    const ui::Rect body = drawSettingsPageFrame(p, t, content, ui::Text::data(title));
    const int lineH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small)) + t.px(8);
    const ui::Rect area{body.x, body.y, body.w, std::max(0, body.h - lineH)};
    const int textH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Body));   // on 240 lines more than a table row
    const int rowH = std::max({1, ui::tableRowHeight(t), textH});
    const int fit = std::max(1, (area.h - std::max(ui::tableHeaderHeight(t), textH) - t.px(6)) / rowH);
    first = std::max(0, std::min(first, int(rows.size()) - fit));
    if (cursor < first) first = cursor;
    if (cursor >= first + fit) first = cursor - fit + 1;
    ui::drawTable(p, t, area, columns, rows, rows.empty() ? -1 : cursor, first, -1, textH);
    if (!note.empty())
        ui::drawLabel(p, t, {body.x + t.px(10), body.bottom() - lineH, body.w - t.px(20), lineH}, note, ui::TextRole::Small, ui::TextTier::Muted, ui::Align::Left);
}

class OrderPage : public SettingsPage {
public:
    OrderPage(LibraryService &service, std::string kind) : service_(service), kind_(std::move(kind)) {
        reload();
    }

    PagePresentation presentation() const override { return PagePresentation::Content; }   // the table needs the room of the panes

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        std::vector<ui::TableRow> rows;
        for (size_t i = 0; i < order_.size(); ++i) {
            ui::TableCell place, name, used;
            place.text = std::to_string(i + 1) + ".";
            name.text = sourceName(order_[i].id);
            name.bold = grabbed_ && int(i) == cursor_;
            name.dim = !order_[i].on;
            used.text = tr(order_[i].on ? "settings.sources.yes" : "settings.sources.no");   // words: a flag glyph is unreadable on a CRT
            used.dim = !order_[i].on;
            rows.push_back({place, name, used});
        }
        const std::string note = grabbed_ && !order_.empty() ? ui::format("settings.sources.moving", {sourceName(order_[size_t(cursor_)].id)}) : std::string();
        drawSources(p, t, content, kindName(kind_),
                    {column("settings.sources.col.place", 14), column("settings.sources.col.source", 62),
                     column("settings.sources.col.used", 24)},
                    rows, cursor_, first_, note);
    }

    bool handle(Event event, PageStack &stack) override {
        const int last = int(order_.size()) - 1;
        if (event == Event::Back) {
            if (!grabbed_) { stack.pop(); return true; }
            order_ = before_;   // put it back where it was taken
            cursor_ = from_;
            grabbed_ = false;
        } else if (order_.empty()) {
            return true;
        } else if (event == Event::Up || event == Event::Down) {
            const int to = cursor_ + (event == Event::Up ? -1 : 1);
            if (to < 0 || to > last) return true;
            if (grabbed_) std::swap(order_[size_t(cursor_)], order_[size_t(to)]);
            cursor_ = to;
        } else if (event == Event::Confirm) {
            if (!grabbed_) { before_ = order_; from_ = cursor_; }
            else if (!same(order_, before_)) save();
            grabbed_ = !grabbed_;
        } else if (event == Event::X && !grabbed_) {
            if (order_[size_t(cursor_)].id == "file") return true;   // the file name is the title of last resort
            order_[size_t(cursor_)].on = !order_[size_t(cursor_)].on;
            save();
        } else if (event == Event::Y && !grabbed_) {
            if (kind_ == kGeneral)
                for (const char *kind : kKinds) service_.setSourceOrder(kind, {});
            else
                service_.setSourceOrder(kind_, {});
            reload();
        } else {
            return true;
        }
        return true;
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> out;
        const auto add = [&out](ui::HintKey key, const char *text, bool essential) { out.push_back(ui::hint(key, text, essential)); };
        add(ui::HintKey::UpDown, "hint.move", false);
        if (grabbed_) {
            add(ui::HintKey::A, "settings.sources.hint.drop", true);
            add(ui::HintKey::B, "hint.cancel", true);
            return out;
        }
        add(ui::HintKey::A, "settings.sources.hint.grab", true);
        add(ui::HintKey::X, "settings.sources.hint.toggle", true);
        add(ui::HintKey::Y, "settings.sources.hint.default", false);
        add(ui::HintKey::B, "hint.close", true);
        return out;
    }

private:
    void reload() {
        order_ = kind_ == kGeneral ? generalOrder(service_) : service_.sourceOrder(kind_);
        cursor_ = std::min(cursor_, std::max(0, int(order_.size()) - 1));
    }

    void save() {
        if (kind_ != kGeneral) { service_.setSourceOrder(kind_, order_); return; }
        for (const char *kind : kKinds) {
            const Order now = service_.sourceOrder(kind);
            const Order next = following(now, order_);
            if (!same(now, next)) service_.setSourceOrder(kind, next);
        }
    }

    LibraryService &service_;
    const std::string kind_;
    Order order_, before_;
    int cursor_ = 0, first_ = 0, from_ = 0;
    bool grabbed_ = false;
};

// Every kind of data with its sources in the order they are asked, one column per place.
class SourcesPage : public SettingsPage {
public:
    explicit SourcesPage(LibraryService &service) : service_(service) { read(); }

    // The table is read again when an order changed it (the page above has closed).
    bool update(float, PageStack &) override { return read(); }

    PagePresentation presentation() const override { return PagePresentation::Content; }   // the table needs the room of the panes

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        // A column per place, as far as the names fit whole; on 240 lines two of them and how many follow.
        int widest = 0;
        for (const std::vector<std::string> &value : values_)
            for (const std::string &id : value) widest = std::max(widest, ui::labelWidth(p, t, columnName(id, t.compact()), ui::TextRole::Body));
        const bool all = widest <= (content.w - t.px(120)) * 19 / 100 - t.px(26);
        const size_t places = all ? kPlaces : 2;

        std::vector<ui::TableRow> rows;
        for (size_t i = 0; i < kinds_.size(); ++i) {
            const std::vector<std::string> &value = values_[i];
            ui::TableRow row(all ? 1 + kPlaces : 2 + places);
            row[0].text = t.compact() && kinds_[i] == kGeneral ? tr("settings.sources.short.general") : kindName(kinds_[i]);
            row[0].bold = kinds_[i] == kGeneral;
            if (mixedGeneral_ && kinds_[i] == kGeneral) row[1].text = tr("settings.sources.mixed");
            else if (value.empty()) row[1].text = tr("settings.sources.off");
            else
                for (size_t c = 0; c < value.size() && c < places; ++c) row[1 + c].text = columnName(value[c], t.compact());
            if (!all && value.size() > places && !(mixedGeneral_ && kinds_[i] == kGeneral)) row[1 + places].text = "+" + std::to_string(value.size() - places);
            rows.push_back(row);
        }
        std::vector<ui::TableColumn> columns;
        if (all)
            columns = {column("settings.sources.col.data", 24), column("settings.sources.col.1", 19), column("settings.sources.col.2", 19),
                       column("settings.sources.col.3", 19), column("settings.sources.col.4", 19)};
        else
            columns = {column("settings.sources.col.data", 28), column("settings.sources.col.1", 30), column("settings.sources.col.2", 30),
                       column("settings.sources.col.more", 12)};
        drawSources(p, t, content, tr("settings.sources.title"), columns, rows, cursor_, first_);
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(kinds_.size());
        if (event == Event::Back) stack.pop();
        else if (event == Event::Up) cursor_ = ui::ListLayout::move(cursor_, count, -1);
        else if (event == Event::Down) cursor_ = ui::ListLayout::move(cursor_, count, 1);
        else if (event == Event::Confirm && count) stack.push(std::unique_ptr<SettingsPage>(new OrderPage(service_, kinds_[size_t(cursor_)])));
        return true;
    }

    std::vector<ui::Hint> hints() const override {
        return {ui::hint(ui::HintKey::UpDown, "hint.move", false), ui::hint(ui::HintKey::A, "hint.select", true), ui::hint(ui::HintKey::B, "hint.close", true)};
    }

private:
    static constexpr size_t kPlaces = 4;

    // The sources that are asked, in order; those switched off leave their places. True when something changed.
    static std::vector<std::string> asked(const Order &order) {
        std::vector<std::string> out;
        for (const Choice &c : order)
            if (c.on) out.push_back(c.id);
        return out;
    }

    bool read() {
        std::vector<std::string> kinds{kGeneral};
        std::vector<std::vector<std::string>> values{asked(generalOrder(service_))};
        const bool differs = mixed(service_);
        for (const char *kind : kKinds) {
            const Order order = service_.sourceOrder(kind);
            if (order.empty()) continue;   // nothing that delivers it is set up
            kinds.push_back(kind);
            values.push_back(asked(order));
        }
        if (kinds == kinds_ && values == values_ && differs == mixedGeneral_) return false;
        mixedGeneral_ = differs;
        kinds_ = kinds;
        values_ = values;
        cursor_ = std::min(cursor_, int(kinds_.size()) - 1);
        return true;
    }

    LibraryService &service_;
    std::vector<std::string> kinds_;
    std::vector<std::vector<std::string>> values_;
    int cursor_ = 0, first_ = 0;
    bool mixedGeneral_ = false;   // the kinds do not all follow General
};

}  // namespace

void openDataSources(LibraryService &service, PageStack &pages) { pages.push(std::unique_ptr<SettingsPage>(new SourcesPage(service))); }

void registerSourceStrings(ui::Catalog &c) {
    c.set("settings.sources.title", "Data sources");
    c.set("settings.sources.kind.general", "General (sets all)");
    c.set("settings.sources.kind.title", "Title");
    c.set("settings.sources.kind.boxart", "Box art");
    c.set("settings.sources.kind.screenshot", "Screenshots");
    c.set("settings.sources.kind.video", "Video");
    c.set("settings.sources.kind.description", "Description");
    c.set("settings.sources.kind.facts", "Facts");
    c.set("settings.sources.kind.rating", "Rating");
    c.set("settings.sources.name.file", "File name");
    c.set("settings.sources.short.general", "General");
    c.set("settings.sources.short.screenscraper", "ScreenScr.");
    c.set("settings.sources.short.thegamesdb", "TGDB");
    c.set("settings.sources.name.libretro", "libretro");
    c.set("settings.sources.name.launchbox", "LaunchBox");
    c.set("settings.sources.name.screenscraper", "ScreenScraper");
    c.set("settings.sources.name.thegamesdb", "TheGamesDB");
    c.set("settings.sources.mixed", "Mixed");
    c.set("settings.sources.col.data", "Data");
    c.set("settings.sources.col.1", "1.");
    c.set("settings.sources.col.2", "2.");
    c.set("settings.sources.col.3", "3.");
    c.set("settings.sources.col.4", "4.");
    c.set("settings.sources.col.more", "More");
    c.set("settings.sources.col.place", "No.");
    c.set("settings.sources.col.source", "Source");
    c.set("settings.sources.col.used", "Used");
    c.set("settings.sources.off", "Off");
    c.set("settings.sources.yes", "Yes");
    c.set("settings.sources.no", "No");
    c.set("settings.sources.moving", "Up and down move {1}, A drops it.");
    c.set("settings.sources.hint.grab", "Grab");
    c.set("settings.sources.hint.drop", "Drop");
    c.set("settings.sources.hint.toggle", "On / Off");
    c.set("settings.sources.hint.default", "Default");
}

}  // namespace library
}  // namespace patsgui
