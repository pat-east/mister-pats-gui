#pragma once

// The state the MiSTer pages share: what MiSTer.ini holds now, what the user has changed and not saved yet (staged), and the words for
// a setting's value. One object per Settings session (MisterSettings owns it); the wizard, All settings and the review all read and
// write it, so a change made in one place shows in the others.

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "app/settings/MisterService.h"
#include "app/settings/mister/IniCatalog.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace mister {

// The catalog keys of an option's words ("settings.mister.opt.<key>.name", ".help", ".advice", ".warning", ".c<index>").
std::string textKey(const Option &option, const char *part);
std::string choiceKey(const Option &option, int index);
// Registers the words of every option (name, help, advice, warning, choice labels) and the group names.
void registerOptionStrings(ui::Catalog &c);

class State {
public:
    explicit State(MisterService &service) : service_(service) {}

    MisterService &service() { return service_; }

    // Reads MiSTer.ini (values and the keys the Main knows) and every core section that was opened before. False with `error` when it cannot be read.
    bool reload(std::string &error);
    bool loaded() const { return loaded_; }

    // Which section the pages work on: "" is [MiSTer] (global), a name is that core's section ("SNES"). Everything below that says "the
    // section" means this one. A core section is read when it is first chosen (False with `error` when MiSTer.ini cannot be read).
    bool setSection(const std::string &name, std::string *error = nullptr);
    const std::string &section() const { return section_; }
    bool inCore() const { return !section_.empty(); }

    // False for a setting this Main does not know (hidden everywhere).
    bool offered(const Option &option) const;
    std::vector<const Option *> optionsOf(Group group) const;   // the offered options of a group, in catalog order
    int offeredCount() const;
    int offeredCount(Group group) const;

    // What the setting will be in the section: the staged value, else the section's own line. `set` false: the section does not set it (in a
    // core: the global value applies; globally: MiSTer's default applies).
    bool effective(const std::string &key, std::string &value) const;
    bool inFile(const std::string &key, std::string &value) const;
    bool inFileOf(const std::string &section, const std::string &key, std::string &value) const;
    bool isStaged(const std::string &key) const;
    bool changed(const std::string &key) const;   // staged and different from the file
    int ownCount() const;                         // how many settings the section sets itself (file, with the staged changes)

    void stage(const std::string &key, const std::string &value);
    void stageUnset(const std::string &key);
    void unstage(const std::string &key) { unstage(section_, key); }
    void unstage(const std::string &section, const std::string &key);
    void clear();   // every section

    // The staged changes that really differ from the file: [MiSTer] first, then the cores by name; in catalog order then key order.
    std::vector<SettingChange> changes() const;
    size_t changeCount() const { return changes().size(); }

    // The words of a value: "Whole numbers only", "On", "30 seconds", "Default (fit the screen height)", "Custom: 640,16,...". In a core a setting
    // the core does not set reads "Global (<the global value>)". `from` the file instead of the effective value.
    std::string valueText(const Option &option, bool fromFile = false) const;
    // The value a core falls back on, as words: the global value, or MiSTer's default when the global section does not set it. In [MiSTer]: the default.
    std::string globalText(const Option &option) const;
    std::string valueTextFor(const Option &option, bool set, const std::string &value) const;

private:
    struct Staged { bool unset = false; std::string value; };
    struct Sec {
        std::map<std::string, std::string> file;
        std::map<std::string, Staged> staged;
        bool loaded = false;
    };
    const Sec *find(const std::string &section) const;
    bool changedIn(const Sec &sec, const std::string &key) const;
    bool effectiveIn(const Sec &sec, const std::string &key, std::string &value) const;
    std::vector<SettingChange> changesOf(const std::string &section, const Sec &sec) const;

    MisterService &service_;
    std::map<std::string, Sec> secs_;   // "" = [MiSTer]
    std::set<std::string> known_;
    std::string section_;
    bool loaded_ = false;
};

}  // namespace mister
}  // namespace patsgui
