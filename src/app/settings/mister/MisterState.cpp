#include "app/settings/mister/MisterState.h"

#include <algorithm>

namespace patsgui {
namespace mister {

std::string textKey(const Option &option, const char *part) { return std::string("settings.mister.opt.") + option.key + "." + part; }
std::string choiceKey(const Option &option, int index) { return std::string("settings.mister.opt.") + option.key + ".c" + std::to_string(index); }

void registerOptionStrings(ui::Catalog &c) {
    int count = 0;
    const Option *all = options(count);
    for (int i = 0; i < count; ++i) {
        const Option &o = all[i];
        c.set(textKey(o, "name"), o.name);
        c.set(textKey(o, "help"), o.help);
        c.set(textKey(o, "advice"), o.advice);
        if (o.warning) c.set(textKey(o, "warning"), o.warning);
        for (int k = 0; k < o.choiceCount; ++k) c.set(choiceKey(o, k), o.choices[k].label);
    }
    for (int g = int(Group::Video); g <= int(Group::Advanced); ++g) {
        const std::string base = "settings.mister.group." + std::to_string(g);
        c.set(base, groupName(Group(g)));
        c.set(base + ".help", groupHelp(Group(g)));
    }
}

const State::Sec *State::find(const std::string &section) const {
    const auto it = secs_.find(section);
    return it == secs_.end() ? nullptr : &it->second;
}

bool State::reload(std::string &error) {
    std::map<std::string, std::string> values;
    std::set<std::string> known;
    loaded_ = service_.readSettings(values, known, error);
    if (!loaded_) return false;
    Sec &global = secs_[""];
    global.file = values;
    global.loaded = true;
    known_ = known;
    for (auto &kv : secs_) {
        if (kv.first.empty()) continue;
        std::map<std::string, std::string> v;
        std::string ignore;
        if (service_.readSection(kv.first, v, ignore)) kv.second.file = v;
    }
    return true;
}

bool State::setSection(const std::string &name, std::string *error) {
    section_ = name;
    if (name.empty()) return true;
    Sec &sec = secs_[name];
    if (sec.loaded) return true;
    std::string err;
    std::map<std::string, std::string> values;
    if (!service_.readSection(name, values, err)) {
        if (error) *error = err;
        // Without a reading the section is taken as empty: the page works, a save adds what the user sets.
    } else {
        sec.file = values;
    }
    sec.loaded = true;
    return err.empty();
}

// Text settings (a name, a path, an ID, a list of numbers) cannot be set in the GUI, so they are not offered at all.
bool State::offered(const Option &option) const {
    if (option.kind == Kind::Text) return false;
    return known_.empty() || known_.count(option.key) != 0;
}

std::vector<const Option *> State::optionsOf(Group group) const {
    int count = 0;
    const Option *all = options(count);
    std::vector<const Option *> out;
    for (int i = 0; i < count; ++i)
        if (all[i].group == group && offered(all[i])) out.push_back(&all[i]);
    return out;
}

int State::offeredCount() const {
    int count = 0, n = 0;
    const Option *all = options(count);
    for (int i = 0; i < count; ++i) n += offered(all[i]) ? 1 : 0;
    return n;
}

int State::offeredCount(Group group) const { return int(optionsOf(group).size()); }

bool State::inFileOf(const std::string &section, const std::string &key, std::string &value) const {
    const Sec *sec = find(section);
    if (!sec) return false;
    const auto it = sec->file.find(key);
    if (it == sec->file.end()) return false;
    value = it->second;
    return true;
}

bool State::inFile(const std::string &key, std::string &value) const { return inFileOf(section_, key, value); }

bool State::effectiveIn(const Sec &sec, const std::string &key, std::string &value) const {
    const auto st = sec.staged.find(key);
    if (st != sec.staged.end()) {
        if (st->second.unset) return false;
        value = st->second.value;
        return true;
    }
    const auto it = sec.file.find(key);
    if (it == sec.file.end()) return false;
    value = it->second;
    return true;
}

bool State::effective(const std::string &key, std::string &value) const {
    const Sec *sec = find(section_);
    return sec && effectiveIn(*sec, key, value);
}

bool State::isStaged(const std::string &key) const {
    const Sec *sec = find(section_);
    return sec && sec->staged.count(key) != 0;
}

bool State::changedIn(const Sec &sec, const std::string &key) const {
    const auto st = sec.staged.find(key);
    if (st == sec.staged.end()) return false;
    const auto it = sec.file.find(key);
    const bool has = it != sec.file.end();
    if (st->second.unset) return has;
    return !has || it->second != st->second.value;
}

bool State::changed(const std::string &key) const {
    const Sec *sec = find(section_);
    return sec && changedIn(*sec, key);
}

int State::ownCount() const {
    const Sec *sec = find(section_);
    if (!sec) return 0;
    std::set<std::string> keys;
    for (const auto &kv : sec->file) keys.insert(kv.first);
    int n = 0;
    for (const std::string &k : keys) {
        std::string v;
        if (effectiveIn(*sec, k, v)) ++n;
    }
    for (const auto &kv : sec->staged)
        if (!kv.second.unset && !keys.count(kv.first)) ++n;
    return n;
}

void State::stage(const std::string &key, const std::string &value) {
    Staged s;
    s.value = value;
    secs_[section_].staged[key] = s;
}

void State::stageUnset(const std::string &key) {
    Staged s;
    s.unset = true;
    secs_[section_].staged[key] = s;
}

void State::unstage(const std::string &section, const std::string &key) {
    const auto it = secs_.find(section);
    if (it != secs_.end()) it->second.staged.erase(key);
}

void State::clear() {
    for (auto &kv : secs_) kv.second.staged.clear();
}

std::vector<SettingChange> State::changesOf(const std::string &section, const Sec &sec) const {
    std::vector<SettingChange> out;
    int count = 0;
    const Option *all = options(count);
    std::set<std::string> done;
    for (int i = 0; i < count; ++i) {
        const std::string key = all[i].key;
        if (!changedIn(sec, key)) continue;
        const Staged &s = sec.staged.at(key);
        SettingChange c;
        c.section = section;
        c.key = key;
        c.unset = s.unset;
        c.value = s.value;
        out.push_back(c);
        done.insert(key);
    }
    for (const auto &kv : sec.staged) {   // staged keys that are not in the catalog (none today): kept in key order
        if (done.count(kv.first) || !changedIn(sec, kv.first)) continue;
        SettingChange c;
        c.section = section;
        c.key = kv.first;
        c.unset = kv.second.unset;
        c.value = kv.second.value;
        out.push_back(c);
    }
    return out;
}

std::vector<SettingChange> State::changes() const {
    std::vector<SettingChange> out;
    for (const auto &kv : secs_) {   // "" sorts first, then the cores by name
        const std::vector<SettingChange> part = changesOf(kv.first, kv.second);
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

std::string State::valueTextFor(const Option &o, bool set, const std::string &value) const {
    ui::Catalog &c = ui::Catalog::get();
    if (!set) {
        return ui::format("settings.mister.value.default", {o.def});
    }
    switch (o.kind) {
        case Kind::Choice:
            for (int i = 0; i < o.choiceCount; ++i)
                if (value == o.choices[i].value) return c.tr(choiceKey(o, i).c_str());
            return ui::format("settings.mister.value.custom", {value});
        case Kind::Switch:
            if (value == "1") return c.tr("settings.mister.value.on");
            if (value == "0") return c.tr("settings.mister.value.off");
            return ui::format("settings.mister.value.custom", {value});
        case Kind::Number:
            return o.unit[0] ? value + " " + o.unit : value;
        case Kind::Text:
            return value;
    }
    return value;
}

std::string State::globalText(const Option &o) const {
    const Sec *global = inCore() ? find("") : nullptr;
    std::string gv;
    if (global && effectiveIn(*global, o.key, gv)) return valueTextFor(o, true, gv);
    return o.def;
}

std::string State::valueText(const Option &o, bool fromFile) const {
    std::string v;
    const bool set = fromFile ? inFile(o.key, v) : effective(o.key, v);
    if (set || !inCore()) return valueTextFor(o, set, v);
    // A core that does not set it: the global value applies.
    const Sec *global = find("");
    std::string gv;
    const bool gset = global && effectiveIn(*global, o.key, gv);
    return ui::format("settings.mister.value.global", {gset ? valueTextFor(o, true, gv) : std::string(o.def)});
}

}  // namespace mister
}  // namespace patsgui
