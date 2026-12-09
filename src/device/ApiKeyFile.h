#pragma once

// The one line of thegamesdb-settings.ini this GUI writes: `apikey="..."`. Pure text in, text out, so it is tested on the host
// (tests/api_key_file_test.cpp); TheGamesDBClient::saveKey() adds the file handling around it.

#include <sstream>
#include <string>
#include <vector>

namespace apikeyfile {

// What a key may contain: printable ASCII without a space, a quote or a backslash (it is written between quotes and read back from
// between them), at most 256 bytes. An empty key is allowed: it removes the key.
inline bool validKey(const std::string &key) {
    if (key.size() > 256) return false;
    for (char c : key)
        if (c <= ' ' || c >= 127 || c == '"' || c == '\\') return false;
    return true;
}

inline std::string trimmed(const std::string &s) {
    const char *ws = " \t\r\n";
    const size_t a = s.find_first_not_of(ws);
    if (a == std::string::npos) return std::string();
    return s.substr(a, s.find_last_not_of(ws) - a + 1);
}

// The file with its `apikey=` line set to `key`. Every other line (comments, blank lines, other settings) stays as it is, a second
// `apikey` line (never read) is dropped, and a file without one gets the line at its end.
inline std::string withKey(const std::string &contents, const std::string &key) {
    std::vector<std::string> lines;
    std::istringstream in(contents);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    const std::string replacement = "apikey=\"" + key + "\"";
    std::vector<std::string> out;
    bool replaced = false;
    for (const std::string &l : lines) {
        const std::string t = trimmed(l);
        const size_t equals = t.find('=');
        const bool isKey = !t.empty() && t[0] != '#' && t[0] != ';' && equals != std::string::npos && trimmed(t.substr(0, equals)) == "apikey";
        if (!isKey) { out.push_back(l); continue; }
        if (!replaced) { out.push_back(replacement); replaced = true; }
    }
    if (!replaced) out.push_back(replacement);
    std::string result;
    for (const std::string &l : out) result += l + "\n";
    return result;
}

}  // namespace apikeyfile
