#include "api/KeyInput.h"

#include <map>

// The key names of the API and their Linux key codes (linux/input-event-codes.h, written out so the host build needs no Linux header).

namespace api {
namespace {

const std::map<std::string, int> &table() {
    static const std::map<std::string, int> keys = [] {
        std::map<std::string, int> t;
        const std::string row1 = "qwertyuiop", row2 = "asdfghjkl", row3 = "zxcvbnm";
        for (size_t i = 0; i < row1.size(); ++i) t[std::string(1, row1[i])] = 16 + int(i);
        for (size_t i = 0; i < row2.size(); ++i) t[std::string(1, row2[i])] = 30 + int(i);
        for (size_t i = 0; i < row3.size(); ++i) t[std::string(1, row3[i])] = 44 + int(i);
        for (int d = 1; d <= 9; ++d) t[std::to_string(d)] = 1 + d;
        t["0"] = 11;
        for (int f = 1; f <= 10; ++f) t["f" + std::to_string(f)] = 58 + f;
        t["f11"] = 87;
        t["f12"] = 88;
        t["esc"] = 1; t["minus"] = 12; t["equal"] = 13; t["backspace"] = 14; t["tab"] = 15; t["enter"] = 28;
        t["ctrl"] = 29; t["shift"] = 42; t["alt"] = 56; t["space"] = 57; t["meta"] = 125;
        t["semicolon"] = 39; t["apostrophe"] = 40; t["comma"] = 51; t["dot"] = 52; t["slash"] = 53;
        t["home"] = 102; t["up"] = 103; t["pageup"] = 104; t["left"] = 105; t["right"] = 106; t["end"] = 107;
        t["down"] = 108; t["pagedown"] = 109; t["insert"] = 110; t["delete"] = 111;
        return t;
    }();
    return keys;
}

}  // namespace

const std::vector<KeyAlias> &keyAliases() {
    static const std::vector<KeyAlias> aliases = {
        {"ok", "enter", "Confirm in a menu"},
        {"back", "esc", "Go back or close in a menu"},
        {"menu", "f12", "Open the MiSTer menu"},
        {"skip", "space", "Skip a button in the controller mapping of a core"},
    };
    return aliases;
}

bool keyCodeOf(const std::string &name, int &code) {
    for (const KeyAlias &a : keyAliases())
        if (name == a.name) return keyCodeOf(a.key, code);
    const auto it = table().find(name);
    if (it == table().end()) return false;
    code = it->second;
    return true;
}

std::vector<std::string> keyNames() {
    std::vector<std::string> names;
    for (const auto &kv : table()) names.push_back(kv.first);
    return names;
}

const std::vector<PadButton> &padButtons() {
    static const std::vector<PadButton> buttons = {
        {"a", 0x130}, {"b", 0x131}, {"x", 0x133}, {"y", 0x134}, {"l1", 0x136}, {"r1", 0x137}, {"l2", 0x138}, {"r2", 0x139},
        {"select", 0x13a}, {"start", 0x13b}, {"guide", 0x13c}, {"l3", 0x13d}, {"r3", 0x13e},
        {"up", kPadUp}, {"down", kPadDown}, {"left", kPadLeft}, {"right", kPadRight},
    };
    return buttons;
}

bool padButtonCodeOf(const std::string &name, int &code) {
    for (const PadButton &b : padButtons())
        if (name == b.name) { code = b.code; return true; }
    // A raw code, for a pad whose buttons do not sit where the names expect: 0x120 to 0x2ff.
    if (name.size() > 2 && name.size() <= 5 && name.compare(0, 2, "0x") == 0) {
        long v = 0;
        for (size_t i = 2; i < name.size(); ++i) {
            const char c = name[i];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) return false;
            v = v * 16 + d;
        }
        if (v < 0x100 || v > 0x2ff) return false;
        code = int(v);
        return true;
    }
    return false;
}

}  // namespace api
