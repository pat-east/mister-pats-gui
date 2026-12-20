// Settings -> System -> BIOS files (docs/API.md, "BIOS files: list, check, upload"). It only checks: it shows which BIOS and boot files the cores
// need, whether each is there and a version the catalog knows, and in words where a missing file belongs. It has no download, no link and no copy
// function (owner decision 2026-12-19); the user puts the files there themselves.
//
// One table like Core update and the MiSTer settings: a row per file (system, file, present, version or state), the systems that need attention
// first, and under it one hint in words for the focused system. The compact displays drop the last column (a 240 line screen is the 480 line
// layout squeezed), with fewer rows at once.

#include <algorithm>

#include "app/EmptyPages.h"
#include "app/settings/StandardPages.h"
#include "app/settings/SystemService.h"
#include "app/settings/system/SystemFlows.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

using Status = BiosFileInfo::Status;

ui::Text key(const char *k) { return ui::Text::key(k); }

struct Counts { int files = 0, ok = 0, missingRequired = 0, missingOptional = 0, other = 0; };

Counts countOf(const BiosSystemInfo &s) {
    Counts c;
    for (const BiosFileInfo &f : s.files) {
        ++c.files;
        if (f.status == Status::Ok) ++c.ok;
        else if (f.status == Status::Missing) { if (f.required) ++c.missingRequired; else ++c.missingOptional; }
        else ++c.other;
    }
    return c;
}

const char *statusKey(Status s) {
    switch (s) {
        case Status::Ok: return "settings.system.bios.state.ok";
        case Status::Missing: return "settings.system.bios.state.missing";
        case Status::UnknownVersion: return "settings.system.bios.state.unknown";
        case Status::WrongSize: return "settings.system.bios.state.wrongSize";
        case Status::Unreadable: return "settings.system.bios.state.unreadable";
    }
    return "settings.system.bios.state.missing";
}

// What to do, in words: where the file goes and how it can get there. Never a place to get the file from, never a link.
std::string hintOf(const BiosSystemInfo &s) {
    std::string missing, folder;
    bool unknown = false, wrongSize = false, unreadable = false;
    for (const BiosFileInfo &f : s.files) {
        if (f.status == Status::Missing && f.required) {
            if (!missing.empty()) missing += ", ";
            missing += f.name;
            if (folder.empty()) folder = f.folder;
        }
        else if (f.status == Status::UnknownVersion) unknown = true;
        else if (f.status == Status::WrongSize) wrongSize = true;
        else if (f.status == Status::Unreadable) unreadable = true;
    }
    std::string out;
    auto add = [&](const std::string &line) { if (!out.empty()) out += "\n\n"; out += line; };
    if (!missing.empty()) add(ui::format("settings.system.bios.hint.missing", {missing, folder}));
    if (wrongSize) add(ui::Catalog::get().tr("settings.system.bios.hint.wrongSize"));
    if (unreadable) add(ui::Catalog::get().tr("settings.system.bios.hint.unreadable"));
    if (unknown) add(ui::Catalog::get().tr("settings.system.bios.hint.unknown"));
    return out;
}

std::string shortHintOf(const BiosSystemInfo &s) {
    std::string missing, folder;
    bool other = false;
    for (const BiosFileInfo &f : s.files) {
        if (f.status == Status::Missing && f.required) { if (!missing.empty()) missing += ", "; missing += f.name; if (folder.empty()) folder = f.folder; }
        else if (f.status != Status::Ok && f.status != Status::Missing) other = true;
    }
    if (!missing.empty()) return ui::format("settings.system.bios.hint.short", {missing, folder});
    return ui::Catalog::get().tr(other ? "settings.system.bios.hint.shortOther" : "settings.system.bios.hint.ok");
}

class BiosPage : public SettingsPage {
public:
    explicit BiosPage(SystemService *svc) : svc_(svc) { reload(); }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &) override {
        const BiosReport now = svc_->biosReport();
        const bool changed = now.checking != report_.checking || now.checkedAgo != report_.checkedAgo || now.systems.size() != report_.systems.size();
        if (changed) reload();
        return changed;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        ui::PageHeaderSpec header;
        header.title = key("settings.system.bios.title");
        header.info = report_.checking ? key("settings.system.bios.checking")
                    : report_.checkedAgo.empty() ? key("settings.system.bios.never")
                    : ui::Text::data(ui::format("settings.system.bios.checked", {report_.checkedAgo}));
        const ui::Rect body = ui::drawPageHeader(p, t, content, header);
        if (lines_.empty()) {
            ui::drawEmptyPage(p, t, body, emptyPage("settings.system.bios.empty.title", "settings.system.bios.empty.why", "settings.system.bios.empty.next"));
            return;
        }
        const int gap = t.px(ui::Space::titleGap);
        const bool compact = t.compact();
        // One table of every file the cores need, a system after the other (its name on its first row only). Under it, in words, what is
        // wrong with the focused row's system and where the file belongs.
        std::vector<ui::TableRow> rows;
        for (const Line &l : lines_) {
            const BiosSystemInfo &s = report_.systems[size_t(l.system)];
            const BiosFileInfo &f = s.files[size_t(l.file)];
            ui::TableCell sys, file, ok, note;
            sys.text = l.file == 0 ? s.system : std::string();
            sys.bold = true;
            file.text = f.name;
            ok.flag = f.status == Status::Ok;
            if (f.status == Status::Ok) { note.text = f.matched; note.dim = true; }
            else {
                note.text = ui::Catalog::get().tr(statusKey(f.status));
                if (f.status == Status::Missing && !f.required) { note.text += "  " + ui::Catalog::get().tr("settings.system.bios.optional"); note.dim = true; }
                else note.bold = true;
            }
            rows.push_back(compact ? ui::TableRow{sys, file, ok} : ui::TableRow{sys, file, ok, note});
        }
        // A 240 line screen has no room for a text block: one line, the short form of the hint.
        const bool tiny = compact && body.h < 200;
        const int hintH = tiny ? 44 : compact ? 84 : t.px(120);
        const ui::Rect table{body.x, body.y, body.w, std::max(0, body.h - hintH - gap)};
        auto col = [](const char *k, int w, ui::CellKind kind = ui::CellKind::Text) { ui::TableColumn c; c.header = ui::Text::key(k); c.weight = w; c.kind = kind; return c; };
        std::vector<ui::TableColumn> cols;
        if (compact) cols = {col("settings.system.bios.col.system", 34), col("settings.system.bios.col.file", 48), col("settings.system.bios.col.present", 18, ui::CellKind::Flag)};
        else cols = {col("settings.system.bios.col.system", 22), col("settings.system.bios.col.file", 26), col("settings.system.bios.col.present", 12, ui::CellKind::Flag),
                     col("settings.system.bios.col.note", 40)};
        cursor_ = std::max(0, std::min(cursor_, int(lines_.size()) - 1));
        if (cursor_ < first_) first_ = cursor_;
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
        fit_ = std::max(1, ui::drawTable(p, t, table, cols, rows, cursor_, first_));
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;

        const BiosSystemInfo &s = report_.systems[size_t(lines_[size_t(cursor_)].system)];
        std::string hint = hintOf(s);
        if (hint.empty()) hint = ui::Catalog::get().tr("settings.system.bios.hint.ok");
        if (tiny) hint = shortHintOf(s);
        const ui::Rect bar{body.x, body.bottom() - hintH, body.w, hintH};
        ui::drawSurface(p, t, bar, ui::SurfaceRole::Faint, t.px(ui::Radius::panel));
        ui::drawTextBlock(p, t, {bar.x + 14, bar.y + 6, bar.w - 28, bar.h - 12}, hint, ui::TextRole::Body, ui::TextTier::Primary);
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(lines_.size());
        switch (event) {
            case Event::Up: cursor_ = ui::ListLayout::move(cursor_, count, -1); return true;
            case Event::Down: cursor_ = ui::ListLayout::move(cursor_, count, 1); return true;
            case Event::Left: cursor_ = ui::ListLayout::move(cursor_, count, -std::max(1, fit_ - 1)); return true;
            case Event::Right: cursor_ = ui::ListLayout::move(cursor_, count, std::max(1, fit_ - 1)); return true;
            case Event::LetterPrev: cursor_ = otherSystem(-1); return true;   // L2: the first file of the previous system
            case Event::LetterNext: cursor_ = otherSystem(1); return true;    // R2: the first file of the next system
            case Event::Confirm: if (!report_.checking) { svc_->biosCheckNow(); reload(); } return true;
            case Event::Y: showAll_ = !showAll_; cursor_ = 0; first_ = 0; reload(); return true;
            case Event::Back: stack.pop(); return true;
            default: return true;
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        h.push_back(ui::hint(ui::HintKey::UpDown, "settings.system.bios.hint.move", false));
        h.push_back(ui::hint(ui::HintKey::LeftRight, "hint.page", false));
        h.push_back(ui::hint(ui::HintKey::Triggers, "settings.system.bios.hint.system", false));
        h.push_back(ui::hint(ui::HintKey::A, "settings.system.bios.checkNow", true));
        h.push_back(ui::hint(ui::HintKey::Y, showAll_ ? "settings.system.bios.onlyMine" : "settings.system.bios.allSystems", false));
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    // The row that starts the previous (-1) or next (+1) system; at the first or last system the cursor stays on its row.
    int otherSystem(int direction) const {
        if (lines_.empty()) return 0;
        const int at = std::max(0, std::min(cursor_, int(lines_.size()) - 1));
        int start = at;
        while (start > 0 && lines_[size_t(start - 1)].system == lines_[size_t(at)].system) --start;   // the first row of this system
        if (direction < 0) {
            if (at > start) return start;      // inside a system: back to its start first
            if (start == 0) return 0;
            int prev = start - 1;
            while (prev > 0 && lines_[size_t(prev - 1)].system == lines_[size_t(start - 1)].system) --prev;
            return prev;
        }
        int next = at;
        while (next < int(lines_.size()) && lines_[size_t(next)].system == lines_[size_t(at)].system) ++next;
        return next < int(lines_.size()) ? next : at;
    }

    void reload() {
        report_ = svc_->biosReport();
        shown_.clear();
        for (size_t i = 0; i < report_.systems.size(); ++i)
            if (showAll_ || report_.systems[i].relevant) shown_.push_back(int(i));
        // The order is the report's: by system name, as every list in the GUI (the state column shows what needs attention).
        lines_.clear();
        for (int i : shown_)
            for (size_t f = 0; f < report_.systems[size_t(i)].files.size(); ++f) lines_.push_back({i, int(f)});
        cursor_ = lines_.empty() ? 0 : std::min(cursor_, int(lines_.size()) - 1);
    }

    SystemService *svc_;
    BiosReport report_;
    struct Line { int system, file; };   // one table row: a file of a system (indexes into report_.systems)
    std::vector<int> shown_;      // indexes into report_.systems
    std::vector<Line> lines_;
    int cursor_ = 0, first_ = 0, fit_ = 8;
    bool showAll_ = false;
};

}  // namespace

void openBiosPage(SystemService &service, PageStack &pages) { pages.push(std::unique_ptr<SettingsPage>(new BiosPage(&service))); }

std::string biosRowText(const BiosReport &report) {
    if (!report.available) return std::string();
    if (report.checking) return ui::Catalog::get().tr("settings.system.bios.checking");
    if (report.checkedAgo.empty()) return ui::Catalog::get().tr("settings.system.bios.never");
    int missing = 0, other = 0;
    for (const BiosSystemInfo &s : report.systems) {
        if (!s.relevant) continue;
        const Counts c = countOf(s);
        missing += c.missingRequired;
        other += c.other;
    }
    if (missing > 0) return ui::format("settings.system.bios.row.missing", {std::to_string(missing)});
    if (other > 0) return ui::Catalog::get().tr("settings.system.bios.row.other");
    return ui::Catalog::get().tr("settings.system.bios.row.ok");
}

void registerBiosStrings(ui::Catalog &c) {
    c.set("settings.system.bios.title", "BIOS files");
    c.set("settings.system.bios.checking", "Checking\xE2\x80\xA6");
    c.set("settings.system.bios.never", "Not checked yet");
    c.set("settings.system.bios.checked", "Checked {1}");
    c.set("settings.system.bios.row.ok", "All present");
    c.set("settings.system.bios.row.missing", "{1} missing");
    c.set("settings.system.bios.row.other", "Other version");
    c.set("settings.system.bios.sum.ok", "All present");
    c.set("settings.system.bios.sum.other", "Other version");
    c.set("settings.system.bios.sum.missing1", "1 missing");
    c.set("settings.system.bios.sum.missing", "{1} missing");
    c.set("settings.system.bios.state.ok", "Present");
    c.set("settings.system.bios.state.missing", "Missing");
    c.set("settings.system.bios.state.unknown", "Unknown version");
    c.set("settings.system.bios.state.wrongSize", "Wrong size");
    c.set("settings.system.bios.state.unreadable", "Cannot be read");
    c.set("settings.system.bios.optional", "(optional)");
    c.set("settings.system.bios.col.system", "System");
    c.set("settings.system.bios.col.file", "File");
    c.set("settings.system.bios.col.present", "Present");
    c.set("settings.system.bios.col.note", "Version / state");
    c.set("settings.system.bios.hint.missing",
          "Missing: {1}. Copy your own file, named exactly like this, into {2} on the SD card or a USB drive, with a card reader, FTP or SSH. More on the files: https://takiiiiiiii.github.io/MiSTer_FPGA_BIOS_Checker/");
    c.set("settings.system.bios.hint.unknown", "A file is not one of the versions this check knows. If the games start, you can ignore this.");
    c.set("settings.system.bios.hint.wrongSize", "A file has a size that no known version has. It may be cut off or the wrong file.");
    c.set("settings.system.bios.hint.unreadable", "A file is there but could not be read. Check the card or the drive.");
    c.set("settings.system.bios.hint.short", "Missing: {1}. Folder: {2}");
    c.set("settings.system.bios.hint.shortOther", "A file is not a known version.");
    c.set("settings.system.bios.hint.ok", "Everything this system needs is present.");
    c.set("settings.system.bios.hint.move", "Move");
    c.set("settings.system.bios.hint.system", "System");
    c.set("settings.system.bios.checkNow", "Check now");
    c.set("settings.system.bios.allSystems", "All systems");
    c.set("settings.system.bios.onlyMine", "My systems");
    c.set("settings.system.bios.empty.title", "No BIOS files needed");
    c.set("settings.system.bios.empty.why", "None of the systems you have games for needs a BIOS or boot file that this check knows.");
    c.set("settings.system.bios.empty.next", "Press Y to see every system the check knows.");
}

}  // namespace patsgui
