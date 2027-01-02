#pragma once

// The settings files and their form as options in the database (docs/DATABASE.md, section 6). The stores keep their parsers: on the
// database side they are given the same lines. Pure text in, text out.
//
//   preferences.txt        showGamesTab=0        ui.show_games_tab = 0
//   hidden-systems.txt     SNES                  hidden_system.SNES = 1
//   folder-tabs.txt        chosen<TAB>SNES<TAB>Japan   folder_tab.chosen.SNES = Japan
//                          hidden<TAB>SNES<TAB>Hacks   folder_tab.hidden.SNES/Hacks = 1
//   core-associations.txt  snes<TAB><build id>   core.snes = <build id>
//   api.txt                token=…, port=8080    secret api.token, option api.port
//   api-port.txt           8080                  api_port.saved
//   kiosk.txt              pin=1234              secret kiosk.pin
//   systems.conf           PSX 1 s               system_slot.PSX = 1 s

#include <cctype>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace settingstext {

constexpr const char *kPreferences = "ui.";
constexpr const char *kHidden = "hidden_system.";
constexpr const char *kCores = "core.";

inline std::map<std::string, std::string> preferenceOptions(const std::vector<std::string> &lines) {
    std::map<std::string, std::string> out;
    bool updates = false;
    for (const std::string &line : lines) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos || equals == 0) continue;
        std::string name = kPreferences;
        for (char c : line.substr(0, equals)) {
            if (std::isupper(static_cast<unsigned char>(c))) { name += '_'; name += char(std::tolower(static_cast<unsigned char>(c))); }
            else name += c;
        }
        out[name] = line.substr(equals + 1);
        updates = updates || name == "ui.check_for_updates";
    }
    // A file from before this setting had no line for it, which meant off; no options at all means a new installation (on).
    if (!updates) out["ui.check_for_updates"] = "0";
    return out;
}

inline std::string preferenceText(const std::map<std::string, std::string> &options) {
    std::string out;
    for (const auto &option : options) {
        const std::string snake = option.first.substr(std::string(kPreferences).size());
        std::string key;
        for (size_t i = 0; i < snake.size(); ++i) {
            if (snake[i] == '_' && i + 1 < snake.size()) key += char(std::toupper(static_cast<unsigned char>(snake[++i])));
            else key += snake[i];
        }
        out += key + "=" + option.second + "\n";
    }
    return out;
}

inline std::map<std::string, std::string> hiddenOptions(const std::vector<std::string> &names) {
    std::map<std::string, std::string> out;
    for (const std::string &name : names) if (!name.empty()) out[kHidden + name] = "1";
    return out;
}

inline std::string hiddenText(const std::map<std::string, std::string> &options) {
    std::string out;
    for (const auto &option : options) out += option.first.substr(std::string(kHidden).size()) + "\n";
    return out;
}

constexpr const char *kFolderTabs = "folder_tab.";
constexpr const char *kFolderChosen = "folder_tab.chosen.";
constexpr const char *kFolderHidden = "folder_tab.hidden.";

inline std::map<std::string, std::string> folderTabOptions(const std::vector<std::string> &lines) {
    std::map<std::string, std::string> out;
    for (std::string line : lines) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t first = line.find('\t'), second = first == std::string::npos ? first : line.find('\t', first + 1);
        if (second == std::string::npos || second == first + 1 || second + 1 >= line.size()) continue;
        const std::string kind = line.substr(0, first), system = line.substr(first + 1, second - first - 1), folder = line.substr(second + 1);
        if (kind == "chosen") out[kFolderChosen + system] = folder;
        else if (kind == "hidden") out[kFolderHidden + system + "/" + folder] = "1";
    }
    return out;
}

inline std::string folderTabText(const std::map<std::string, std::string> &options) {
    const std::string chosen = kFolderChosen, hidden = kFolderHidden;
    std::string out;
    for (const auto &option : options) {
        if (option.first.compare(0, chosen.size(), chosen) == 0) {
            out += "chosen\t" + option.first.substr(chosen.size()) + "\t" + option.second + "\n";
        } else if (option.first.compare(0, hidden.size(), hidden) == 0) {
            const std::string rest = option.first.substr(hidden.size());
            const size_t slash = rest.find('/');   // a system's key has none, a folder's may ("/": the games in no folder)
            if (slash != std::string::npos) out += "hidden\t" + rest.substr(0, slash) + "\t" + rest.substr(slash + 1) + "\n";
        }
    }
    return out;
}

// The file's lines, its header first; the system keys in it are already normalised.
inline std::map<std::string, std::string> coreOptions(const std::vector<std::string> &lines) {
    std::map<std::string, std::string> out;
    if (lines.empty() || lines[0] != "mister-pat core-associations 1") return out;
    for (size_t i = 1; i < lines.size(); ++i) {
        const size_t tab = lines[i].find('\t');
        if (tab == std::string::npos || tab == 0 || tab + 1 >= lines[i].size()) continue;
        out[kCores + lines[i].substr(0, tab)] = lines[i].substr(tab + 1);
    }
    return out;
}

constexpr const char *kSlots = "system_slot.";

inline std::string trim(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// "key=value" lines as <prefix>key, without comments.
inline std::map<std::string, std::string> pairs(const std::string &text, const std::string &prefix) {
    std::map<std::string, std::string> out;
    for (size_t at = 0, end; at < text.size(); at = end + 1) {
        end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = trim(text.substr(at, end - at));
        const size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos) continue;
        out[prefix + trim(line.substr(0, equals))] = trim(line.substr(equals + 1));
    }
    return out;
}

// One line of systems.conf: "<system name> <slot> [f|s]". The name may contain spaces, so it is read from the right.
inline bool slotLine(const std::string &raw, std::string &name, int &index, char &type) {
    const std::string line = trim(raw);
    if (line.empty() || line[0] == '#' || line[0] == ';') return false;
    size_t space = line.find_last_of(" \t");
    if (space == std::string::npos) return false;
    std::string rest = trim(line.substr(space + 1)), head = trim(line.substr(0, space));
    type = 'f';
    if (rest == "f" || rest == "s") {
        type = rest[0];
        space = head.find_last_of(" \t");
        if (space == std::string::npos) return false;
        rest = trim(head.substr(space + 1));
        head = trim(head.substr(0, space));
    }
    name = head;
    index = std::atoi(rest.c_str());
    return true;
}

}  // namespace settingstext
