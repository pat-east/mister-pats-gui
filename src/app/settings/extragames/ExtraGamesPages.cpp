#include "app/settings/extragames/ExtraGamesPages.h"

#include <algorithm>
#include <cstdio>
#include <memory>

#include "app/settings/StandardPages.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/EmptyPage.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/Primitives.h"

namespace patsgui {
namespace extragames {
namespace {

using ui::Text;

Text key(const char *k) { return Text::key(k); }
Text data(const std::string &s) { return Text::data(s); }

std::string bytesText(uint64_t bytes) {
    char buf[32];
    if (bytes >= 1024ull * 1024) std::snprintf(buf, sizeof buf, "%.1f MB", double(bytes) / (1024.0 * 1024.0));
    else std::snprintf(buf, sizeof buf, "%llu KB", (unsigned long long)std::max<uint64_t>(1, (bytes + 1023) / 1024));
    return buf;
}

const ExtraGame *find(const std::vector<ExtraGame> &games, const std::string &id) {
    for (const ExtraGame &g : games)
        if (g.id == id) return &g;
    return nullptr;
}

bool installed(const ExtraGame &g) {
    return g.install == ExtraGame::Install::Installed || g.install == ExtraGame::Install::UpdateAvailable ||
           g.install == ExtraGame::Install::Damaged;
}

// What A does on a row, as the words of its hint.
const char *actionKey(const ExtraGame &g) {
    switch (g.install) {
        case ExtraGame::Install::NotInstalled: return "settings.extragames.hint.install";
        case ExtraGame::Install::Found: return "settings.extragames.hint.takeover";
        case ExtraGame::Install::Different: return "settings.extragames.hint.replace";
        case ExtraGame::Install::UpdateAvailable: return "settings.extragames.hint.update";
        case ExtraGame::Install::Damaged: return "settings.extragames.hint.repair";
        case ExtraGame::Install::Installed: return g.ready ? "settings.extragames.hint.play" : "settings.extragames.hint.details";
    }
    return "settings.extragames.hint.details";
}

// The Status column: what is missing first (the service words it), or the install state when the play files are fine.
std::string statusText(const ExtraGame &g) {
    switch (g.install) {
        case ExtraGame::Install::NotInstalled: return Text::key("settings.extragames.status.notInstalled").str();
        case ExtraGame::Install::Found: return Text::key("settings.extragames.status.found").str();
        case ExtraGame::Install::Different: return Text::key("settings.extragames.status.different").str();
        case ExtraGame::Install::UpdateAvailable: return Text::key("settings.extragames.status.update").str();
        case ExtraGame::Install::Damaged: return Text::key("settings.extragames.status.damaged").str();
        case ExtraGame::Install::Installed: return g.status;
    }
    return g.status;
}

std::string signature(const std::vector<ExtraGame> &games, bool checking) {
    std::string s = checking ? "c" : "-";
    for (const ExtraGame &g : games) {
        s += '|' + g.id + ':' + std::to_string(int(g.install)) + (g.ready ? 'r' : 'n') + (g.romFound ? 'f' : 'm') + (g.crcOk ? 'k' : 'x') +
             (g.diskFound ? 'd' : 'e') + (g.chdFound ? 'h' : 'g') + g.status;
    }
    return s;
}

// ------------------------------------------------------------------------------------------------ install and remove flows

void openDetails(ExtraGamesService &svc, PageStack &pages, const std::string &id);
void runWork(ExtraGamesService &svc, PageStack &stack, const std::string &id, bool removing, bool replace);

Text titleOf(ExtraGamesService &svc, const std::string &id) {
    const auto games = svc.games();
    const ExtraGame *g = find(games, id);
    return data(g ? g->title : id);
}

void showError(PageStack &stack, const Text &headline, const std::string &details, PageCallback retry) {
    ResultSpec r;
    r.kind = ResultSpec::Error;
    r.title = headline;
    r.body = key("settings.extragames.error.body");
    r.whatToDo = key("settings.extragames.error.next");
    r.details = data(details);
    r.onRetry = std::move(retry);
    stack.push(std::unique_ptr<SettingsPage>(new ResultPage(r)));
}

// "Some files are in the way": offered with Replace; the old files are kept by the installer.
void confirmReplace(ExtraGamesService &svc, PageStack &stack, const std::string &id, const std::vector<std::string> &conflicts) {
    std::string list;
    for (const std::string &c : conflicts) list += (list.empty() ? "" : ", ") + c;
    ConfirmSpec c;
    c.title = key("settings.extragames.inway.title");
    c.body = data(ui::format("settings.extragames.inway.body", {list}));
    c.confirmHint = key("settings.extragames.hint.replace");
    c.onConfirm = [&svc, id](PageStack &s) { runWork(svc, s, id, false, true); };
    stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(c)));
}

void showResult(ExtraGamesService &svc, PageStack &stack, const std::string &id, bool removing, bool replace) {
    const ExtraGamesWork w = svc.work();
    const auto games = svc.games();
    const ExtraGame *g = find(games, id);
    const Text title = data(g ? g->title : id);
    if (w.state == ExtraGamesWork::State::Cancelled) return;   // B closed the progress page already
    if (w.state == ExtraGamesWork::State::Refused && !w.conflicts.empty() && !removing) {
        confirmReplace(svc, stack, id, w.conflicts);
        return;
    }
    if (w.state != ExtraGamesWork::State::Done) {
        showError(stack, data(ui::format(removing ? "settings.extragames.remove.failed" : "settings.extragames.install.failed", {title.str()})),
                  w.message, removing ? PageCallback() : PageCallback([&svc, id, replace](PageStack &s) { runWork(svc, s, id, false, replace); }));
        return;
    }
    ResultSpec r;
    r.kind = ResultSpec::Done;
    if (removing) {
        r.title = data(ui::format("settings.extragames.remove.done", {title.str()}));
        r.status = key("settings.extragames.removed");
        std::string body = Text::key("settings.extragames.remove.stays").str();
        if (!w.shared.empty()) body += " " + Text::key("settings.extragames.remove.coreStays").str();
        if (!w.kept.empty()) body += " " + ui::format("settings.extragames.remove.kept", {std::to_string(w.kept.size())});
        r.body = data(body);
    } else if (g && g->ready) {
        r.title = data(ui::format("settings.extragames.install.ready", {title.str()}));
        r.status = key("settings.extragames.ready");
        r.body = data(Text::key("settings.extragames.install.readyBody").str() +
                      (g->diskNeeded ? " " + Text::key("settings.extragames.firstStart").str() : std::string()));
    } else {
        r.title = data(ui::format("settings.extragames.install.done", {title.str()}));
        r.status = key("settings.extragames.installed");
        r.body = data(Text::key("settings.extragames.install.needsFiles").str() + (g && !g->status.empty() ? " " + g->status + "." : std::string()));
    }
    r.closeHint = key("hint.close");
    stack.push(std::unique_ptr<SettingsPage>(new ResultPage(r)));
}

// Starts the install (or the removal) and shows its progress; the result page follows by itself.
void runWork(ExtraGamesService &svc, PageStack &stack, const std::string &id, bool removing, bool replace) {
    const bool started = removing ? svc.startRemove(id) : svc.startInstall(id, replace);
    if (!started) {
        showError(stack, key("settings.extragames.busy.title"), std::string(), PageCallback());
        return;
    }
    ProgressSpec spec;
    spec.header = key("settings.extragames.title");
    spec.title = removing ? key("settings.extragames.removing") : data(ui::format("settings.extragames.installing", {titleOf(svc, id).str()}));
    spec.status = key("settings.extragames.phase.checking");
    spec.cancellable = !removing;
    spec.onCancel = [&svc](PageStack &) { svc.cancel(); };
    std::unique_ptr<ProgressPage> page(new ProgressPage(spec));
    page->onUpdate = [&svc, id, removing, replace](ProgressPage &self, PageStack &s) {
        const ExtraGamesWork w = svc.work();
        if (w.gameId != id) return;
        if (w.busy()) {
            const char *phase = w.phase == ExtraGamesWork::Phase::Downloading ? "settings.extragames.phase.downloading"
                              : w.phase == ExtraGamesWork::Phase::Verifying ? "settings.extragames.phase.verifying"
                              : w.phase == ExtraGamesWork::Phase::Installing ? "settings.extragames.phase.installing"
                                                                              : "settings.extragames.phase.checking";
            std::string status = Text::key(phase).str();
            if (w.phase == ExtraGamesWork::Phase::Downloading && w.fileCount > 0)
                status = ui::format("settings.extragames.phase.file", {std::to_string(w.fileIndex + 1), std::to_string(w.fileCount)});
            self.setStatus(data(status));
            self.setDetail(w.totalBytes ? data(ui::format("settings.extragames.phase.bytes", {bytesText(w.bytes), bytesText(w.totalBytes)})) : Text());
            self.setFraction(w.totalBytes ? std::min(1.0f, float(double(w.bytes) / double(w.totalBytes))) : 0.0f);
            self.setCancellable(!removing && w.phase != ExtraGamesWork::Phase::Installing);   // the card is touched from Installing on
            return;
        }
        if (w.state == ExtraGamesWork::State::Idle) return;
        s.pop();   // the progress page; the result takes its place
        showResult(svc, s, id, removing, replace);
    };
    stack.push(std::move(page));
}

void confirmInstall(ExtraGamesService &svc, PageStack &stack, const ExtraGame &g) {
    std::string files;
    uint64_t total = 0;
    bool coreThere = false;
    for (const ExtraGameFile &f : g.files) {
        if (f.core && f.present) coreThere = true;
        if (f.present) continue;
        total += f.bytes;
        files += (files.empty() ? "" : ", ") + f.name + " (" + bytesText(f.bytes) + ")";
    }
    ConfirmSpec c;
    const bool update = g.install == ExtraGame::Install::UpdateAvailable || g.install == ExtraGame::Install::Damaged;
    c.title = data(ui::format(update ? (g.install == ExtraGame::Install::Damaged ? "settings.extragames.repair.title" : "settings.extragames.update.title")
                                     : "settings.extragames.install.title", {g.title}));
    std::string body;
    if (g.install == ExtraGame::Install::Found) {
        body = Text::key("settings.extragames.takeover.body").str();
        c.title = data(ui::format("settings.extragames.takeover.title", {g.title}));
    } else {
        body = ui::format(update ? "settings.extragames.update.body" : "settings.extragames.install.body", {files, bytesText(total)});
        if (coreThere && !g.coreSharedWith.empty())
            body += " " + ui::format("settings.extragames.install.coreShared", {g.coreSharedWith});
        else if (!update && !coreThere)
            body += " " + Text::key("settings.extragames.install.coreIncluded").str();
        body += " " + Text::key("settings.extragames.install.safe").str();
    }
    c.body = data(body);
    c.confirmHint = key(actionKey(g));
    const std::string id = g.id;
    c.onConfirm = [&svc, id](PageStack &s) { runWork(svc, s, id, false, false); };
    stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(c)));
}

void confirmDifferent(ExtraGamesService &svc, PageStack &stack, const ExtraGame &g) {
    ConfirmSpec c;
    c.title = key("settings.extragames.different.title");
    c.body = data(ui::format("settings.extragames.different.body", {g.title, g.coreVersion}));
    c.confirmHint = key("settings.extragames.hint.replace");
    const std::string id = g.id;
    c.onConfirm = [&svc, id](PageStack &s) { runWork(svc, s, id, false, true); };
    stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(c)));
}

void confirmRemove(ExtraGamesService &svc, PageStack &stack, const ExtraGame &g) {
    ConfirmSpec c;
    c.title = data(ui::format("settings.extragames.remove.title", {g.title}));
    std::string body = Text::key("settings.extragames.remove.body").str();
    if (!g.coreSharedWith.empty()) body += " " + ui::format("settings.extragames.remove.shared", {g.coreSharedWith});
    c.body = data(body);
    c.confirmHint = key("settings.extragames.hint.remove");
    const std::string id = g.id;
    c.onConfirm = [&svc, id](PageStack &s) { runWork(svc, s, id, true, false); };
    stack.push(std::unique_ptr<SettingsPage>(new ConfirmPage(c)));
}

// ------------------------------------------------------------------------------------------------ Details

class DetailsPage : public SettingsPage {
public:
    DetailsPage(ExtraGamesService &svc, std::string id) : svc_(svc), id_(std::move(id)) { rebuild(); }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &) override {
        const std::string sig = signature(svc_.games(), svc_.checking());
        if (sig == sig_) return false;
        rebuild();
        return true;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        const ui::Rect inner = drawSettingsPageFrame(p, t, content, data(ui::format("settings.extragames.details.title", {game_.title})));
        const int small = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small));
        std::vector<std::string> lines;
        for (const std::string &paragraph : footer_) {
            const auto wrapped = ui::wrapText(p, t, paragraph, ui::TextRole::Small, false, std::min(inner.w, ui::readingWidth(t) * 2));
            lines.insert(lines.end(), wrapped.begin(), wrapped.end());
            lines.push_back(std::string());
        }
        if (!lines.empty()) lines.pop_back();
        const int footerH = int(lines.size()) * small;
        const int gap = footerH > 0 ? t.px(16) : 0;
        view_.minLabelPercent = 24;
        const int used = ui::drawKeyValueList(p, t, {inner.x, inner.y, inner.w, std::max(0, inner.h - footerH - gap)}, entries_, view_);
        int y = std::min(inner.y + used + gap, inner.bottom() - footerH);
        for (const std::string &line : lines) {
            if (!line.empty()) ui::drawLabel(p, t, {inner.x, y, inner.w, small}, line, ui::TextRole::Small, ui::TextTier::Muted);
            y += small;
        }
    }

    bool handle(Event event, PageStack &stack) override {
        if (event == Event::Confirm) { svc_.refresh(); return true; }
        if (event == Event::Up) { view_.first = std::max(0, view_.first - 1); return true; }
        if (event == Event::Down) { view_.first += 1; return true; }
        if (event == Event::Back) { stack.pop(); return true; }
        return true;   // locked: nothing else acts
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        h.push_back(ui::hint(ui::HintKey::A, "settings.extragames.hint.checkAgain", true));
        if (view_.scrolls) h.push_back(ui::hint(ui::HintKey::UpDown, "hint.scroll"));
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    static ui::KeyValueEntry row(const Text &label, const std::string &value) {
        ui::KeyValueEntry e;
        e.label = label;
        e.value = data(value);
        return e;
    }
    static ui::KeyValueEntry statusRow(const Text &label, const std::string &value, bool ok) {
        ui::KeyValueEntry e;
        e.label = label;
        e.value = data(value);
        e.hasStatus = true;
        e.tone = ok ? ui::Tone::Done : ui::Tone::Warning;
        return e;
    }
    static ui::KeyValueEntry heading(const char *k) {
        ui::KeyValueEntry e;
        e.kind = ui::KeyValueKind::Heading;
        e.label = key(k);
        return e;
    }

    void rebuild() {
        const auto games = svc_.games();
        sig_ = signature(games, svc_.checking());
        const ExtraGame *found = find(games, id_);
        if (found) game_ = *found;
        const ExtraGame &g = game_;
        entries_.clear();
        footer_.clear();
        entries_.push_back(heading("settings.extragames.details.needs"));
        entries_.push_back(statusRow(key("settings.extragames.details.status"), statusText(g), g.ready));
        if (!g.romTarget.empty()) {
            const std::string word = !g.romFound ? Text::key("settings.extragames.missing").str()
                                   : g.crcOk ? Text::key("settings.extragames.foundCrc").str()
                                             : Text::key("settings.extragames.noMatch").str();
            entries_.push_back(statusRow(key("settings.extragames.details.rom"), word + "   " + g.romTarget, g.romFound && g.crcOk));
        }
        if (g.diskNeeded) {
            const std::string word = g.diskFound ? Text::key("settings.extragames.found").str()
                                   : g.chdFound ? Text::key("settings.extragames.chdOnly").str()
                                                : Text::key("settings.extragames.missing").str();
            entries_.push_back(statusRow(key("settings.extragames.details.disk"), word + "   " + g.diskTarget, g.diskFound));
            if (!g.diskHint.empty()) footer_.push_back(g.diskHint);
            footer_.push_back(Text::key("settings.extragames.firstStart").str());
        }
        for (const std::string &c : g.conflicts) entries_.push_back(statusRow(key("settings.extragames.details.inway"), c, false));
        entries_.push_back(heading("settings.extragames.details.about"));
        if (!g.maker.empty()) entries_.push_back(row(key("settings.extragames.details.maker"), g.maker + (g.year.empty() ? "" : ", " + g.year)));
        entries_.push_back(row(key("settings.extragames.details.core"),
                               g.coreVersion + (g.installedVersion.empty() || g.installedVersion == g.coreVersion ? "" : "  (installed: " + g.installedVersion + ")")));
        entries_.push_back(row(key("settings.extragames.details.license"),
                               g.license.empty() ? Text::key("settings.extragames.noLicense").str() : g.license));
        if (!g.source.empty()) entries_.push_back(row(key("settings.extragames.details.source"), g.source));
        if (!g.requirement.empty()) entries_.push_back(row(key("settings.extragames.details.requirement"), g.requirement));
        for (const std::string &n : g.notes) footer_.push_back(n);
    }

    ExtraGamesService &svc_;
    std::string id_;
    ExtraGame game_;
    std::string sig_;
    std::vector<ui::KeyValueEntry> entries_;
    std::vector<std::string> footer_;
    ui::KeyValueView view_;
};

void openDetails(ExtraGamesService &svc, PageStack &pages, const std::string &id) {
    pages.push(std::unique_ptr<SettingsPage>(new DetailsPage(svc, id)));
}

// ------------------------------------------------------------------------------------------------ the list

class ListPage : public SettingsPage {
public:
    explicit ListPage(ExtraGamesService &svc) : svc_(svc) {
        svc_.refresh();
        games_ = svc_.games();
        checking_ = svc_.checking();
        sig_ = signature(games_, checking_);
    }

    PagePresentation presentation() const override { return PagePresentation::Content; }

    bool update(float, PageStack &) override {
        std::vector<ExtraGame> g = svc_.games();
        const bool chk = svc_.checking();
        const std::string sig = signature(g, chk);
        if (sig == sig_) return false;
        games_ = std::move(g);
        checking_ = chk;
        sig_ = sig;
        cursor_ = std::max(0, std::min(cursor_, int(games_.size()) - 1));
        return true;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        int ready = 0;
        for (const ExtraGame &g : games_) ready += g.ready ? 1 : 0;
        const Text info = checking_ ? key("settings.extragames.checking")
                                    : data(ui::format("settings.extragames.summary", {std::to_string(ready), std::to_string(games_.size())}));
        ui::PageHeaderSpec header;
        header.title = key("settings.extragames.title");
        header.info = info;
        const ui::Rect body = ui::drawPageHeader(p, t, content, header);
        if (games_.empty()) {
            ui::EmptyPageSpec spec;
            spec.title = key("settings.extragames.empty.title");
            spec.why = key("settings.extragames.empty.why");
            spec.next = key("settings.extragames.empty.next");
            ui::drawEmptyPage(p, t, body, spec);
            return;
        }
        const int scrollW = t.px(24);
        const ui::Rect table{body.x, body.y, body.w - scrollW, body.h};
        const int headerH = t.px(36), top = t.px(6), rowH = ui::tableRowHeight(t);
        const int visible = std::max(1, (table.h - headerH - top) / std::max(1, rowH));
        visible_ = visible;
        cursor_ = std::max(0, std::min(cursor_, int(games_.size()) - 1));
        if (cursor_ < first_) first_ = cursor_;
        if (cursor_ >= first_ + visible) first_ = cursor_ - visible + 1;
        first_ = std::max(0, std::min(first_, std::max(0, int(games_.size()) - visible)));

        const bool narrow = t.textScale() > 115;
        std::vector<ui::TableColumn> cols = {{key("settings.extragames.col.ready"), 9, ui::CellKind::Flag},
                                             {key("settings.extragames.col.name"), narrow ? 22 : 15, ui::CellKind::Text},
                                             {key("settings.extragames.col.year"), 7, ui::CellKind::Text},
                                             {key("settings.extragames.col.rom"), 7, ui::CellKind::Flag},
                                             {key("settings.extragames.col.crc"), 7, ui::CellKind::Flag},
                                             {key("settings.extragames.col.disk"), 11, ui::CellKind::Flag}};
        if (!narrow) cols.push_back({key("settings.extragames.col.diskFile"), 16, ui::CellKind::Text});
        cols.push_back({key("settings.extragames.col.status"), narrow ? 35 : 28, ui::CellKind::Text});
        std::vector<ui::TableRow> rows;
        for (const ExtraGame &g : games_) {
            ui::TableRow row;
            row.push_back({std::string(), g.ready});
            row.push_back({g.title, false});
            row.push_back({g.year, false});
            row.push_back({std::string(), g.romFound});
            row.push_back({std::string(), g.crcOk});
            row.push_back({std::string(), g.diskNeeded ? g.diskFound : true});
            if (!narrow) row.push_back({g.diskNeeded ? g.diskTarget : Text::key("settings.extragames.diskNotNeeded").str(), false});
            row.push_back({statusText(g), false});
            rows.push_back(row);
        }
        ui::drawTable(p, t, {table.x, table.y, table.w, table.h}, cols, rows, cursor_, first_);
        ui::drawScrollbar(p, t, {table.x, table.y + headerH + top, table.w + scrollW, std::max(0, table.h - headerH - top)},
                          int(games_.size()), visible, first_);
    }

    bool handle(Event event, PageStack &stack) override {
        const int count = int(games_.size());
        switch (event) {
            case Event::Up: cursor_ = std::max(0, cursor_ - 1); return true;
            case Event::Down: cursor_ = std::min(std::max(0, count - 1), cursor_ + 1); return true;
            case Event::Left:
            case Event::LetterPrev: cursor_ = std::max(0, cursor_ - std::max(1, visible_ - 1)); return true;
            case Event::Right:
            case Event::LetterNext: cursor_ = std::min(std::max(0, count - 1), cursor_ + std::max(1, visible_ - 1)); return true;
            case Event::Confirm: act(stack); return true;
            case Event::Y: if (const ExtraGame *g = current()) openDetails(svc_, stack, g->id); return true;
            case Event::X:
                if (const ExtraGame *g = current())
                    if (installed(*g)) confirmRemove(svc_, stack, *g);
                return true;
            default: return event != Event::Back;   // Back closes the page
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h;
        h.push_back(ui::hint(ui::HintKey::UpDown, "hint.move"));
        if (const ExtraGame *g = current()) {
            h.push_back(ui::hint(ui::HintKey::A, actionKey(*g), true));
            if (g->install != ExtraGame::Install::Installed || g->ready) h.push_back(ui::hint(ui::HintKey::Y, "settings.extragames.hint.details"));   // A already says Details on a game that needs files
            if (installed(*g)) h.push_back(ui::hint(ui::HintKey::X, "settings.extragames.hint.remove"));
        }
        h.push_back(ui::hint(ui::HintKey::B, "hint.back", true));
        return h;
    }

private:
    const ExtraGame *current() const {
        return cursor_ >= 0 && cursor_ < int(games_.size()) ? &games_[size_t(cursor_)] : nullptr;
    }

    void act(PageStack &stack) {
        const ExtraGame *g = current();
        if (!g) return;
        switch (g->install) {
            case ExtraGame::Install::NotInstalled:
            case ExtraGame::Install::Found:
            case ExtraGame::Install::UpdateAvailable:
            case ExtraGame::Install::Damaged: confirmInstall(svc_, stack, *g); return;
            case ExtraGame::Install::Different: confirmDifferent(svc_, stack, *g); return;
            case ExtraGame::Install::Installed:
                if (!g->ready) { openDetails(svc_, stack, g->id); return; }
                std::string error;
                if (!svc_.play(g->id, error))
                    showError(stack, data(ui::format("settings.extragames.play.failed", {g->title})), error, PageCallback());
                return;
        }
    }

    ExtraGamesService &svc_;
    std::vector<ExtraGame> games_;
    bool checking_ = false;
    std::string sig_;
    int cursor_ = 0, first_ = 0, visible_ = 8;
};

}  // namespace

void openExtraGames(ExtraGamesService &svc, PageStack &pages) { pages.push(std::unique_ptr<SettingsPage>(new ListPage(svc))); }

std::vector<std::string> pageIds() { return {"extragames", "extragames.details"}; }

bool openPage(ExtraGamesService &svc, PageStack &pages, const std::string &id) {
    if (id == "extragames") { openExtraGames(svc, pages); return true; }
    if (id == "extragames.details") {
        const auto games = svc.games();
        if (games.empty()) return false;
        openDetails(svc, pages, games.front().id);
        return true;
    }
    return false;
}

void registerStrings(ui::Catalog &c) {
    c.set("settings.extragames.title", "Extra Cores");
    c.set("settings.extragames.summary", "{1} of {2} ready to play");
    c.set("settings.extragames.checking", "Checking\xE2\x80\xA6");
    c.set("settings.extragames.empty.title", "No extra cores in this version");
    c.set("settings.extragames.empty.why", "Cores that the official updates do not include are added to a version of this GUI after they were tested.");
    c.set("settings.extragames.empty.next", "Look for them again after the next update.");
    // columns
    c.set("settings.extragames.col.ready", "Ready?");
    c.set("settings.extragames.col.name", "Name");
    c.set("settings.extragames.col.year", "Year");
    c.set("settings.extragames.col.rom", "ROM?");
    c.set("settings.extragames.col.crc", "CRC?");
    c.set("settings.extragames.col.disk", "Disk image?");
    c.set("settings.extragames.col.diskFile", "Disk image file");
    c.set("settings.extragames.col.status", "Status");
    c.set("settings.extragames.diskNotNeeded", "Not needed");
    // statuses
    c.set("settings.extragames.status.notInstalled", "Not installed");
    c.set("settings.extragames.status.found", "Installed by hand: take it over");
    c.set("settings.extragames.status.different", "Another version is installed");
    c.set("settings.extragames.status.update", "Update available");
    c.set("settings.extragames.status.damaged", "Needs to be repaired");
    // hints
    c.set("settings.extragames.hint.install", "Install");
    c.set("settings.extragames.hint.takeover", "Use these files");
    c.set("settings.extragames.hint.replace", "Replace");
    c.set("settings.extragames.hint.update", "Update");
    c.set("settings.extragames.hint.repair", "Repair");
    c.set("settings.extragames.hint.play", "Play");
    c.set("settings.extragames.hint.details", "Details");
    c.set("settings.extragames.hint.remove", "Remove");
    c.set("settings.extragames.hint.checkAgain", "Check again");
    // details
    c.set("settings.extragames.details.title", "{1}: details");
    c.set("settings.extragames.details.needs", "What the game needs");
    c.set("settings.extragames.details.about", "About");
    c.set("settings.extragames.details.status", "Status");
    c.set("settings.extragames.details.rom", "ROM set");
    c.set("settings.extragames.details.disk", "Disk image");
    c.set("settings.extragames.details.inway", "In the way");
    c.set("settings.extragames.details.maker", "Made by");
    c.set("settings.extragames.details.core", "Core version");
    c.set("settings.extragames.details.license", "License");
    c.set("settings.extragames.details.source", "Source");
    c.set("settings.extragames.details.requirement", "Requirement");
    c.set("settings.extragames.found", "Found");
    c.set("settings.extragames.foundCrc", "Found, CRC matches");
    c.set("settings.extragames.noMatch", "Does not match");
    c.set("settings.extragames.missing", "Missing");
    c.set("settings.extragames.chdOnly", "CHD found, raw image missing");
    c.set("settings.extragames.noLicense", "No license stated");
    c.set("settings.extragames.firstStart", "On the first start, select the disk image in the core's menu (F12).");
    // install
    c.set("settings.extragames.install.title", "Install {1}?");
    c.set("settings.extragames.install.body", "This adds {1}.");
    c.set("settings.extragames.install.coreIncluded", "The core the game runs on is part of it.");
    c.set("settings.extragames.install.coreShared", "The core is already installed and shared with {1}.");
    c.set("settings.extragames.install.safe", "Every file is checked before it is installed. Your games, disk images and saves are not touched.");
    c.set("settings.extragames.update.title", "Update {1}?");
    c.set("settings.extragames.update.body", "This replaces {1}. The old files are kept, so you can go back.");
    c.set("settings.extragames.repair.title", "Repair {1}?");
    c.set("settings.extragames.takeover.title", "{1} is already here");
    c.set("settings.extragames.takeover.body", "The files are installed by hand and are the same as this GUI would install. The GUI can take care of them from now on, so you get updates and can remove them here. No file is changed or downloaded.");
    c.set("settings.extragames.different.title", "A different version is installed");
    c.set("settings.extragames.different.body", "The files of {1} that are there are not the tested ones (tested core: {2}). Replace them with the tested version? The old files are kept, so you can go back.");
    c.set("settings.extragames.inway.title", "Some files are in the way");
    c.set("settings.extragames.inway.body", "These files are already there and were not installed by this GUI: {1}. Nothing was changed. You can replace them: the old files are kept, so you can go back.");
    c.set("settings.extragames.installing", "Installing {1}");
    c.set("settings.extragames.removing", "Removing");
    c.set("settings.extragames.phase.checking", "Checking the card");
    c.set("settings.extragames.phase.downloading", "Downloading");
    c.set("settings.extragames.phase.file", "Downloading file {1} of {2}");
    c.set("settings.extragames.phase.verifying", "Checking the files");
    c.set("settings.extragames.phase.installing", "Installing");
    c.set("settings.extragames.phase.bytes", "{1} of {2}");
    c.set("settings.extragames.install.ready", "{1} is ready");
    c.set("settings.extragames.install.readyBody", "All files are in place. Play it from this list, or find it in your library and in the Arcade tab. For its box art, choose Prepare box art in Settings, Library.");
    c.set("settings.extragames.install.done", "{1} is installed");
    c.set("settings.extragames.install.needsFiles", "The game is installed. It still needs files that you provide:");
    c.set("settings.extragames.install.failed", "{1} could not be installed");
    c.set("settings.extragames.ready", "Ready");
    c.set("settings.extragames.installed", "Installed");
    // remove
    c.set("settings.extragames.remove.title", "Remove {1}?");
    c.set("settings.extragames.remove.body", "The game's files that this GUI installed are removed. Your ROMs, disk images, saves and settings stay where they are. Files you changed yourself are left in place.");
    c.set("settings.extragames.remove.shared", "The core stays, because {1} still uses it.");
    c.set("settings.extragames.remove.done", "{1} was removed");
    c.set("settings.extragames.removed", "Removed");
    c.set("settings.extragames.remove.stays", "Your ROMs, disk images, saves and settings stay where they are.");
    c.set("settings.extragames.remove.coreStays", "The core stays, because another game still uses it.");
    c.set("settings.extragames.remove.kept", "{1} changed file(s) were left in place.");
    c.set("settings.extragames.remove.failed", "{1} could not be removed");
    // errors
    c.set("settings.extragames.error.body", "Nothing on the card was changed, or the installer says what was.");
    c.set("settings.extragames.error.next", "Check the network connection and try again.");
    c.set("settings.extragames.busy.title", "Another job is running");
    c.set("settings.extragames.play.failed", "{1} could not be started");
}

}  // namespace extragames
}  // namespace patsgui
