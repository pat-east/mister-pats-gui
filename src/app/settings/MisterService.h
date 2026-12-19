#pragma once

// What the MiSTer category (Settings -> MiSTer) needs from the host: read and write the [MiSTer] section of MiSTer.ini, restart, and the
// keep-or-undo step after a restart. The text editing, the backup and the guard live in src/device (IniEdit, MisterIni, IniGuard);
// this interface is what the pages see. Nothing here blocks for long: reading and writing one small file.

#include <map>
#include <set>
#include <string>
#include <vector>

namespace patsgui {

// One change to one setting: a new value, or unset (back to MiSTer's own default).
struct SettingChange {
    std::string section;   // "" = [MiSTer] (global); a core's name ("SNES") = that core's section
    std::string key;
    bool unset = false;
    std::string value;
};

class MisterService {
public:
    virtual ~MisterService() = default;
    virtual bool available() const = 0;

    // The active values of the [MiSTer] section, and the keys the installed Main knows (from its MiSTer_example.ini). An empty `known`
    // means "unknown": the pages then offer every setting. False with `error` when MiSTer.ini cannot be read.
    virtual bool readSettings(std::map<std::string, std::string> &values, std::set<std::string> &known, std::string &error) = 0;

    // The active values of one core's section (empty when the file has no such section). False with `error` when MiSTer.ini cannot be read.
    virtual bool readSection(const std::string &section, std::map<std::string, std::string> &values, std::string &error) {
        (void)section; (void)values; (void)error;
        return false;
    }
    // The cores a user can give their own settings: the installed cores (rbf name without the date, sorted) and the other sections the file
    // already has, each once. Empty: the service does not know (the page "Settings for one core" is then not offered).
    struct CoreSection {
        std::string name;        // the section name, "SNES"
        bool arcade = false;     // an arcade core (its own list in All settings); false: a console, computer or handheld core
        bool installed = true;   // false: only the file has it (a core that is not installed, or a name the GUI cannot match)
        bool inFile = false;     // the file already has this section
    };
    virtual std::vector<CoreSection> coreSections() { return {}; }

    // Writes the changes (backup first, checked afterwards) and arms the 30-second check for the next start. False with a sentence in
    // `error`; then MiSTer.ini is as it was.
    virtual bool save(const std::vector<SettingChange> &changes, std::string &error) = 0;
    virtual bool restart(std::string &error) = 0;

    // ---- Keep or undo (after a restart with unconfirmed changes)
    struct Check {
        bool confirming = false;             // the 30 seconds are running
        int secondsLeft = 0;                 // when it reaches 0 the page undoes
        std::vector<std::string> changedKeys;   // what the unconfirmed save changed (for the page)
    };
    virtual Check check() = 0;               // cheap, called every frame
    virtual void keep() = 0;                 // the user kept them
    virtual bool undo(std::string &error) = 0;   // put the old MiSTer.ini back and restart
    // True once after an undo (the GUI tells the user their changes were undone).
    virtual bool takeUndoneNotice() = 0;
};

}  // namespace patsgui
