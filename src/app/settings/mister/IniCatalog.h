#pragma once

// The options of MiSTer.ini that Settings -> MiSTer offers, as data: plain name, help, kind, default, range, choices and whether
// a wrong value can leave the screen black. No behavior and no ui includes; the pages and the wizard read it. The inventory and the
// owner's decisions are in _vnext/mister-settings-inventory.md. `main` and `gui` are not in the table on purpose (they start this GUI).

#include <string>
#include <vector>

namespace patsgui {
namespace mister {

enum class Kind {
    Choice,   // a short list of values, each with a meaning
    Switch,   // 0 or 1 (shown On/Off)
    Number,   // a whole number inside [min, max]
    Text,     // free text (a path, an id): shown, not edited here (edit MiSTer.ini by hand)
};

enum class Group { Video, Hdmi, Color, Filters, Audio, Menu, Startup, Input, Bluetooth, Advanced };

struct Choice {
    const char *value;   // what is written after "="
    const char *label;   // English
};

struct Option {
    const char *key;       // the MiSTer.ini key
    Group group;
    const char *name;      // plain English name (the title; the key is the small line under it)
    const char *help;      // what it does
    const char *advice;    // what is recommended
    Kind kind;
    const char *def;       // MiSTer's own default as words ("off", "1920x1080 ..."), for "Default (x)"
    int min, max;          // Number: the accepted range
    const Choice *choices; // Choice: the values
    int choiceCount;
    bool risky;            // a wrong value can leave the screen black or unreadable
    const char *warning;   // an extra line for the help, or null
    const char *unit;      // Number: "seconds", "minutes", ... or ""
};

// All options, grouped in the order of Group, in the order of the catalog inside a group.
const Option *options(int &count);
const Option *find(const std::string &key);
// The English name of a group ("Video output and scaling").
const char *groupName(Group group);
const char *groupHelp(Group group);
// The choice that has `value`, or null.
const Choice *choiceFor(const Option &option, const std::string &value);

}  // namespace mister
}  // namespace patsgui
