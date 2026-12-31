// All settings: every option of MiSTer.ini this Main knows, in three steps of ordinary choice pages. Groups -> the settings of a group
// (name, key and value) -> the values of one setting. A choice is staged, not written: the check and the save are the Review pages.

#include <algorithm>
#include <functional>

#include "app/settings/StandardPages.h"
#include "app/settings/mister/MisterPages.h"

namespace patsgui {
namespace mister {
namespace {

ui::Text key(const char *k) { return ui::Text::key(k); }
ui::Text keyS(const std::string &k) { return ui::Text::key(k.c_str()); }
std::string tr(const std::string &k) { return ui::Catalog::get().tr(k.c_str()); }

std::unique_ptr<SettingsPage> makeOptionsPage(const StatePtr &state, Group group, const std::string &section, int cursor);

// The lists of All settings know the open changes: Start opens "Review and save" from any of them (no way out of the settings first), the
// hint says so while something waits, and the list is built again when the number of changes moves (a page below is not rebuilt otherwise).
class ReviewableList : public SettingsPage {
public:
    using Make = std::function<std::unique_ptr<ChoicePage>(int cursor)>;
    ReviewableList(const StatePtr &state, Make make) : state_(state), make_(std::move(make)), inner_(make_(-1)), shown_(state->changeCount()) {}
    bool update(float, PageStack &) override {
        if (state_->changeCount() == shown_) return false;
        shown_ = state_->changeCount();
        inner_ = make_(inner_->cursor());
        return true;
    }
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override { inner_->draw(p, t, content); }
    bool handle(Event event, PageStack &stack) override {
        if (event == Event::Start) {
            if (state_->changeCount() > 0) openReviewFlow(state_, stack);
            return true;
        }
        return inner_->handle(event, stack);
    }
    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h = inner_->hints();
        if (state_->changeCount() > 0) h.push_back(ui::hint(ui::HintKey::Start, "settings.mister.hint.review", true));
        return h;
    }
    PagePresentation presentation() const override { return inner_->presentation(); }
    bool locked() const override { return inner_->locked(); }

private:
    StatePtr state_;
    Make make_;
    std::unique_ptr<ChoicePage> inner_;
    size_t shown_;
};


// The line under a value list: what it does, what is recommended, the warning, the picture risk.
ui::Text helpLine(const Option &o) {
    std::string s = tr(textKey(o, "help"));
    if (o.advice[0]) s += " " + tr(textKey(o, "advice"));
    if (o.warning) s += " " + tr(textKey(o, "warning"));
    if (o.risky) s += " " + tr("settings.mister.risky");
    return ui::Text::data(s);
}

// Whether the in-memory value counts as "set to this choice".
int currentChoice(const State &state, const Option &o) {
    std::string v;
    if (!state.effective(o.key, v)) return -1;
    for (int i = 0; i < o.choiceCount; ++i)
        if (v == o.choices[i].value) return i;
    return -1;
}

// After a value was staged: the options page behind is rebuilt so its texts are current. The value page has closed itself.
void refreshOptions(PageStack &stack, const StatePtr &state, const Option &o, int cursor) {
    (void)state; (void)o; (void)cursor;
    stack.pop();   // the value page; the table behind reads the state every frame
}

std::unique_ptr<SettingsPage> makeValuePage(const StatePtr &state, const Option &o, int cursor) {
    const std::string unsetLabel = state->inCore() ? tr("settings.mister.value.backtoglobal") : ui::format("settings.mister.value.backtodefault", {o.def});
    if (o.kind == Kind::Number) {
        std::string v;
        const bool set = state->effective(o.key, v);
        auto entry = [state, &o, cursor, v]() {
            TextInputSpec spec;
            spec.entry.title = keyS(textKey(o, "name"));
            spec.entry.value = v;
            spec.entry.numeric = true;
            spec.entry.maxLength = 6;
            spec.message = ui::Text::data(ui::format("settings.mister.number.range", {std::to_string(o.min), std::to_string(o.max)}));
            const int lo = o.min, hi = o.max;
            spec.validate = [lo, hi](const std::string &text) {
                if (text.empty() || text.size() > 6) return ui::Text::key("settings.mister.number.invalid");
                const long n = std::atol(text.c_str());
                return n < lo || n > hi ? ui::Text::key("settings.mister.number.invalid") : ui::Text();
            };
            spec.invalidTitle = ui::Text::key("settings.mister.number.invalidtitle");
            spec.closeOnSubmit = false;
            const Option *opt = &o;
            spec.onSubmit = [state, opt, cursor](const std::string &text, PageStack &stack) {
                state->stage(opt->key, std::to_string(std::atol(text.c_str())));
                refreshOptions(stack, state, *opt, cursor);
            };
            return std::unique_ptr<SettingsPage>(new TextInputPage(spec));
        };
        if (!set) return entry();
        // A number that is set: change it, or go back to MiSTer's default.
        ChoiceSpec spec;
        spec.title = keyS(textKey(o, "name"));
        spec.items = {{key("settings.mister.number.change"), ui::Text()}, {ui::Text::data(unsetLabel), ui::Text()}};
        spec.current = -1;
        spec.closeOnChoose = false;
        spec.message = helpLine(o);
        const Option *opt = &o;
        spec.onChosen = [state, opt, cursor, entry](int index, PageStack &stack) {
            if (index == 1) { state->stageUnset(opt->key); refreshOptions(stack, state, *opt, cursor); }
            else stack.replace(entry());
        };
        return std::unique_ptr<SettingsPage>(new ChoicePage(spec));
    }

    // Choice and Switch: the values, then "Back to default".
    ChoiceSpec spec;
    spec.title = keyS(textKey(o, "name"));
    int current = -1;
    if (o.kind == Kind::Switch) {
        spec.items = {{key("settings.mister.value.off"), ui::Text()}, {key("settings.mister.value.on"), ui::Text()}};
        std::string v;
        if (state->effective(o.key, v)) current = v == "1" ? 1 : v == "0" ? 0 : -1;
    } else {
        for (int i = 0; i < o.choiceCount; ++i) spec.items.push_back({keyS(choiceKey(o, i)), ui::Text()});
        current = currentChoice(*state, o);
    }
    const int valueCount = int(spec.items.size());
    spec.items.push_back({ui::Text::data(unsetLabel), ui::Text()});
    std::string v;
    const bool set = state->effective(o.key, v);
    spec.current = set ? current : valueCount;   // not set: "Back to default" is the one in use
    spec.closeOnChoose = false;
    spec.message = helpLine(o);
    const Option *opt = &o;
    spec.onChosen = [state, opt, cursor, valueCount](int index, PageStack &stack) {
        if (index >= valueCount) state->stageUnset(opt->key);
        else if (opt->kind == Kind::Switch) state->stage(opt->key, index == 1 ? "1" : "0");
        else state->stage(opt->key, opt->choices[index].value);
        refreshOptions(stack, state, *opt, cursor);
    };
    return std::unique_ptr<SettingsPage>(new ChoicePage(spec));
}

// The settings of one group as a table: name, value, what applies otherwise, and where the value comes from (a chip: the word "default", a
// check mark = set by you in MiSTer.ini, a clock = changed and not saved yet). The rows are read from the state every frame, so a staged
// change shows at once and nothing has to be rebuilt. Start opens the review from here.
std::string capital(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 32);
    return s;
}

class OptionsTablePage : public SettingsPage {
public:
    OptionsTablePage(const StatePtr &state, Group group, const std::string &section, int cursor)
        : state_(state), group_(group), section_(section), cursor_(std::max(0, cursor)) {}

    PagePresentation presentation() const override { return PagePresentation::Content; }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &content) override {
        state_->setSection(section_);   // a page opened later may have left another section
        const std::vector<const Option *> list = state_->optionsOf(group_);
        cursor_ = std::max(0, std::min(cursor_, int(list.size()) - 1));
        const bool core = !section_.empty();
        int own = 0, pending = 0;
        std::vector<ui::TableRow> rows;
        for (const Option *o : list) {
            std::string v;
            const bool set = state_->effective(o->key, v), changed = state_->changed(o->key);
            own += set ? 1 : 0;
            pending += changed ? 1 : 0;
            ui::TableCell name, value, other, chip;
            name.text = tr(textKey(*o, "name"));
            name.bold = set || changed;
            value.text = capital(set ? state_->valueText(*o) : state_->globalText(*o));
            value.bold = set || changed;
            value.dim = !(set || changed);
            other.text = capital(state_->globalText(*o));
            other.dim = true;
            chip.state = changed ? ui::CellState::Pending : (set ? ui::CellState::Set : ui::CellState::Default);
            chip.text = tr(core ? "settings.mister.table.chip.global" : "settings.mister.table.chip.default");
            rows.push_back(t.compact() ? ui::TableRow{name, value, chip} : ui::TableRow{name, value, other, chip});
        }
        const std::string title = core ? ui::format("settings.mister.core.titled", {tr("settings.mister.group." + std::to_string(int(group_))), sectionLabel(section_)})
                                       : tr("settings.mister.group." + std::to_string(int(group_)));
        FrameAction review;   // [check] Review (3) (Start): there is something to save; Up from the first row reaches it, A presses it
        review.icon = "check2-square";
        review.label = ui::Text::data(ui::format("settings.mister.review.button", {std::to_string(state_->changeCount())}));
        if (state_->changeCount() == 0) onButton_ = false;
        review.focused = onButton_;
        const ui::Rect body = drawSettingsPageFrame(p, t, content, ui::Text::data(title),
                                                    ui::Text::data(ui::format(list.size() == 1 ? "settings.mister.table.counts.one" : "settings.mister.table.counts", {std::to_string(list.size()), std::to_string(own), std::to_string(pending)})),
                                                    state_->changeCount() > 0 ? &review : nullptr);
        const int lineH = p.lineHeight(ui::FontRole::Regular, t.size(ui::TextRole::Small)) + t.px(8);
        const ui::Rect table{body.x, body.y, body.w, std::max(0, body.h - lineH)};
        std::vector<ui::TableColumn> cols;
        auto col = [](const char *k, int w, ui::CellKind kind = ui::CellKind::Text) { ui::TableColumn c; c.header = ui::Text::key(k); c.weight = w; c.kind = kind; return c; };
        if (t.compact()) cols = {col("settings.mister.table.setting", 52), col("settings.mister.table.value", 30), col("settings.mister.table.state", 18, ui::CellKind::State)};
        else cols = {col("settings.mister.table.setting", 38), col("settings.mister.table.value", 28),
                     col(core ? "settings.mister.table.global" : "settings.mister.table.default", 20), col("settings.mister.table.state", 14, ui::CellKind::State)};
        // The first row follows the cursor (the page size is the one of the last frame; the first frame guesses).
        if (cursor_ < first_) first_ = cursor_;
        if (cursor_ >= first_ + fit_) first_ = cursor_ - fit_ + 1;
        fit_ = std::max(1, ui::drawTable(p, t, table, cols, rows, list.empty() || onButton_ ? -1 : cursor_, first_));
        if (cursor_ >= first_ + fit_) { first_ = cursor_ - fit_ + 1; }
        // Under the table: where the focused value comes from (the key, then the state in words).
        if (!list.empty()) {
            const Option &o = *list[size_t(cursor_)];
            std::string v;
            const bool set = state_->effective(o.key, v);
            const std::string file = core ? "[" + section_ + "]" : "MiSTer.ini";
            const char *words = state_->changed(o.key) ? "settings.mister.row.pending" : set ? "settings.mister.row.set"
                                                                               : core ? "settings.mister.row.global" : "settings.mister.row.default";
            const std::string line = std::string(o.key) + "  ·  " + ui::format(words, {file});
            ui::drawLabel(p, t, {body.x + t.px(10), body.bottom() - lineH, body.w - t.px(20), lineH}, line, ui::TextRole::Small, ui::TextTier::Muted, ui::Align::Left);
        }
    }

    bool handle(Event event, PageStack &stack) override {
        state_->setSection(section_);
        const std::vector<const Option *> list = state_->optionsOf(group_);
        const int count = int(list.size());
        switch (event) {
            case Event::Up:
                if (state_->changeCount() > 0 && cursor_ == 0 && !onButton_) onButton_ = true;   // from the first row to the button in the header
                else if (!onButton_) cursor_ = ui::ListLayout::move(cursor_, count, -1);
                return true;
            case Event::Down:
                if (onButton_) onButton_ = false;
                else cursor_ = ui::ListLayout::move(cursor_, count, 1);
                return true;
            case Event::Left: if (!onButton_) cursor_ = ui::ListLayout::move(cursor_, count, -std::max(1, fit_ - 1)); return true;   // a page: the visible rows
            case Event::Right: if (!onButton_) cursor_ = ui::ListLayout::move(cursor_, count, std::max(1, fit_ - 1)); return true;
            case Event::Confirm:
                if (onButton_) { if (state_->changeCount() > 0) openReviewFlow(state_, stack); return true; }
                if (cursor_ >= 0 && cursor_ < count) stack.push(makeValuePage(state_, *list[size_t(cursor_)], cursor_));
                return true;
            case Event::Start:
                if (state_->changeCount() > 0) openReviewFlow(state_, stack);
                return true;
            case Event::Back: stack.pop(); return true;
            default: return true;   // nothing else acts while it is open
        }
    }

    std::vector<ui::Hint> hints() const override {
        std::vector<ui::Hint> h = {ui::hint(ui::HintKey::UpDown, "hint.move"),
                                   ui::hint(ui::HintKey::A, onButton_ ? "settings.mister.hint.review" : "settings.mister.hint.change", true),
                                   ui::hint(ui::HintKey::B, "hint.back", true)};
        if (state_->changeCount() > 0 && !onButton_) h.push_back(ui::hint(ui::HintKey::Start, "settings.mister.hint.review", true));
        return h;
    }

private:
    StatePtr state_;
    Group group_;
    std::string section_;
    int cursor_ = 0, first_ = 0, fit_ = 8;
    bool onButton_ = false;
};

std::unique_ptr<SettingsPage> makeOptionsPage(const StatePtr &state, Group group, const std::string &section, int cursor) {
    return std::unique_ptr<SettingsPage>(new OptionsTablePage(state, group, section, cursor));
}

}  // namespace

namespace {

// The groups that make sense for one core. Start-up, the menu, Bluetooth and the advanced settings only apply globally.
bool groupForCore(Group g) {
    return g == Group::Video || g == Group::Hdmi || g == Group::Color || g == Group::Filters || g == Group::Audio || g == Group::Input;
}

std::unique_ptr<ChoicePage> buildGroupsPage(const StatePtr &state, const std::string &section, int cursor) {
    state->setSection(section);
    std::vector<Group> groups;
    ChoiceSpec spec;
    spec.title = section.empty() ? key("settings.mister.all.title") : ui::Text::data(ui::format("settings.mister.core.title", {sectionLabel(section)}));
    for (int g = int(Group::Video); g <= int(Group::Advanced); ++g) {
        if (!section.empty() && !groupForCore(Group(g))) continue;
        const int n = state->offeredCount(Group(g));
        if (n == 0) continue;
        groups.push_back(Group(g));
        ChoiceItem item;
        item.title = keyS("settings.mister.group." + std::to_string(g));
        int changed = 0;
        for (const Option *o : state->optionsOf(Group(g))) changed += state->changed(o->key) ? 1 : 0;
        std::string detail = tr("settings.mister.group." + std::to_string(g) + ".help") + "  ·  " + ui::format(n == 1 ? "settings.mister.count.one" : "settings.mister.count.many", {std::to_string(n)});
        if (changed) detail += "  ·  " + ui::format("settings.mister.count.changed", {std::to_string(changed)});
        item.detail = ui::Text::data(detail);
        spec.items.push_back(item);
    }
    spec.current = -1;
    spec.closeOnChoose = false;
    spec.chooseHint = key("hint.open");
    spec.cancelHint = key("hint.back");
    spec.onChosen = [state, groups, section](int index, PageStack &stack) {
        if (index >= 0 && index < int(groups.size())) stack.push(makeOptionsPage(state, groups[size_t(index)], section, 0));
    };
    spec.cursor = std::max(0, cursor);
    return std::unique_ptr<ChoicePage>(new ChoicePage(spec));
}

std::unique_ptr<SettingsPage> makeGroupsFor(const StatePtr &state, const std::string &section) {
    return std::unique_ptr<SettingsPage>(new ReviewableList(state, [state, section](int c) { return buildGroupsPage(state, section, c); }));
}

// "Settings for one core": the installed cores and the sections the file already has, each with what it sets itself.
std::unique_ptr<ChoicePage> buildCoresPage(const StatePtr &state, bool arcade, int cursor) {
    std::vector<MisterService::CoreSection> cores;
    for (const MisterService::CoreSection &c : state->service().coreSections())
        if (c.arcade == arcade) cores.push_back(c);
    ChoiceSpec spec;
    spec.title = key(arcade ? "settings.mister.cores.arcade.title" : "settings.mister.cores.console.title");
    for (const MisterService::CoreSection &core : cores) {
        state->setSection(core.name);
        const int own = state->ownCount();
        ChoiceItem item;
        item.title = ui::Text::data(sectionLabel(core.name));
        std::string detail = own ? ui::format(own == 1 ? "settings.mister.cores.own.one" : "settings.mister.cores.own.many", {std::to_string(own)})
                                 : tr("settings.mister.cores.none");
        if (!core.installed) detail += "  ·  " + tr("settings.mister.cores.notinstalled");
        item.detail = ui::Text::data(detail);
        spec.items.push_back(item);
    }
    state->setSection("");
    spec.current = -1;
    spec.cursor = std::max(0, std::min(cursor, int(cores.size()) - 1));
    spec.closeOnChoose = false;
    spec.letterJump = true;   // the lists are long: Left/Right page, the triggers jump by letter
    spec.chooseHint = key("hint.open");
    spec.cancelHint = key("hint.back");
    std::vector<std::string> names;
    for (const MisterService::CoreSection &core : cores) names.push_back(core.name);
    spec.onChosen = [state, names](int index, PageStack &stack) {
        if (index >= 0 && index < int(names.size())) stack.push(makeGroupsFor(state, names[size_t(index)]));
    };
    return std::unique_ptr<ChoicePage>(new ChoicePage(spec));
}

// Which cores: the console ones (consoles, computers, handhelds) or the arcade ones. The list of a kind is the long one.
std::unique_ptr<ChoicePage> buildKindPage(const StatePtr &state, int cursor) {
    state->setSection("");
    int console = 0, arcade = 0;
    for (const MisterService::CoreSection &c : state->service().coreSections()) (c.arcade ? arcade : console)++;
    auto count = [](int n) { return ui::Text::data(n == 1 ? tr("settings.mister.cores.count.one") : ui::format("settings.mister.cores.count.many", {std::to_string(n)})); };
    ChoiceSpec spec;
    spec.title = key("settings.mister.cores.kind.title");
    ChoiceItem consoleItem, arcadeItem;
    consoleItem.title = key("settings.mister.cores.console");
    consoleItem.detail = ui::Text::data(tr("settings.mister.cores.console.detail") + "  ·  " + count(console).str());
    arcadeItem.title = key("settings.mister.cores.arcade");
    arcadeItem.detail = ui::Text::key("settings.mister.cores.arcade.detail");
    std::vector<bool> kinds;   // per item: arcade? A kind without cores is not offered (an empty list would be a dead end)
    if (console > 0 || arcade == 0) { spec.items.push_back(consoleItem); kinds.push_back(false); }
    if (arcade > 0) { spec.items.push_back(arcadeItem); kinds.push_back(true); }
    spec.current = -1;
    spec.cursor = std::max(0, std::min(cursor, int(spec.items.size()) - 1));
    spec.closeOnChoose = false;
    spec.chooseHint = key("hint.open");
    spec.cancelHint = key("hint.back");
    spec.onChosen = [state, kinds](int index, PageStack &stack) {
        if (index < 0 || index >= int(kinds.size())) return;
        const bool arcadeKind = kinds[size_t(index)];
        stack.push(std::unique_ptr<SettingsPage>(new ReviewableList(state, [state, arcadeKind](int c) { return buildCoresPage(state, arcadeKind, c); })));
    };
    return std::unique_ptr<ChoicePage>(new ChoicePage(spec));
}

// The first question of All settings: for every core, or for one.
std::unique_ptr<ChoicePage> buildScopePage(const StatePtr &state, int cursor) {
    state->setSection("");
    ChoiceSpec spec;
    spec.title = key("settings.mister.all.title");
    ChoiceItem global, core;
    global.title = key("settings.mister.scope.global");
    global.detail = key("settings.mister.scope.global.detail");
    core.title = key("settings.mister.scope.core");
    core.detail = key("settings.mister.scope.core.detail");
    spec.items = {global, core};
    spec.current = -1;
    spec.cursor = std::max(0, std::min(cursor, 1));
    spec.closeOnChoose = false;
    spec.chooseHint = key("hint.open");
    spec.cancelHint = key("hint.back");
    spec.onChosen = [state](int index, PageStack &stack) {
        if (index == 0) stack.push(makeGroupsFor(state, ""));
        else stack.push(std::unique_ptr<SettingsPage>(new ReviewableList(state, [state](int c) { return buildKindPage(state, c); })));
    };
    return std::unique_ptr<ChoicePage>(new ChoicePage(spec));
}

}  // namespace

std::unique_ptr<SettingsPage> makeGroupsPage(const StatePtr &state) { return makeGroupsFor(state, ""); }

std::unique_ptr<SettingsPage> makeAllSettingsStart(const StatePtr &state) {
    if (state->service().coreSections().empty()) return makeGroupsFor(state, "");   // the service does not know the cores: global only
    return std::unique_ptr<SettingsPage>(new ReviewableList(state, [state](int c) { return buildScopePage(state, c); }));
}

void openAllSettings(const StatePtr &state, PageStack &pages) {
    openWarningThen(pages, [state] { return makeAllSettingsStart(state); });
}

}  // namespace mister
}  // namespace patsgui
