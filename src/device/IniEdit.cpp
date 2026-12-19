#include "IniEdit.h"

#include <cctype>
#include <sstream>

namespace IniEdit {
namespace {

bool isBlank(char c) { return c == ' ' || c == '\t'; }

std::string lower(std::string s) {
    for (char &c : s) c = char(std::tolower((unsigned char)c));
    return s;
}

std::string trimmed(const std::string &s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

// One line of the file split into the parts a rewrite needs. Offsets are into `line`.
struct Parsed {
    bool keyLine = false;     // "key=value", active or commented out
    bool commented = false;
    std::string key;
    size_t keyStart = 0;      // first character of the key (after the comment mark)
    size_t valueStart = 0;    // first character of the value
    size_t valueEnd = 0;      // one past the last character of the value (blanks and inline comment excluded)
    size_t tailStart = 0;     // where the rest begins: the blanks before an inline comment, or the line end (a "\r" stays in the tail)
    std::string value;
};

Parsed parseLine(const std::string &line) {
    Parsed p;
    size_t i = 0;
    while (i < line.size() && isBlank(line[i])) ++i;
    if (i < line.size() && (line[i] == ';' || line[i] == '#')) {
        p.commented = true;
        while (i < line.size() && (line[i] == ';' || line[i] == '#')) ++i;
        while (i < line.size() && isBlank(line[i])) ++i;
    }
    p.keyStart = i;
    while (i < line.size() && (std::islower((unsigned char)line[i]) || std::isdigit((unsigned char)line[i]) || line[i] == '_')) ++i;
    if (i == p.keyStart) return p;
    p.key = line.substr(p.keyStart, i - p.keyStart);
    while (i < line.size() && isBlank(line[i])) ++i;
    if (i >= line.size() || line[i] != '=') return p;
    ++i;
    while (i < line.size() && isBlank(line[i])) ++i;
    p.valueStart = i;
    // The value ends at an inline comment (";") or the line end; trailing blanks and "\r" are not part of it.
    size_t end = i;
    while (end < line.size() && line[end] != ';' && line[end] != '\r' && line[end] != '\n') ++end;
    size_t valueEnd = end;
    while (valueEnd > p.valueStart && isBlank(line[valueEnd - 1])) --valueEnd;
    p.valueEnd = valueEnd;
    p.tailStart = valueEnd;
    p.value = line.substr(p.valueStart, p.valueEnd - p.valueStart);
    p.keyLine = true;
    return p;
}

std::vector<std::string> splitLines(const std::string &content, bool &trailingNewline) {
    std::vector<std::string> lines;
    std::istringstream stream(content);
    std::string line;
    while (std::getline(stream, line)) lines.push_back(line);
    trailingNewline = !content.empty() && content.back() == '\n';
    return lines;
}

std::string joinLines(const std::vector<std::string> &lines, bool trailingNewline) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        out += lines[i];
        if (i + 1 < lines.size() || trailingNewline) out += '\n';
    }
    return out;
}

bool isSectionHeader(const std::string &line, std::string &name) {
    const std::string t = trimmed(line);
    if (t.size() < 2 || t.front() != '[' || t.back() != ']') return false;
    name = t.substr(1, t.size() - 2);
    return true;
}

// [begin, end) of the lines that belong to the section (the header line itself is begin - 1), or false when there is none.
// A file can name the section twice; the first one is used for adding lines, but reading covers every part.
struct Range { size_t begin, end; };
std::vector<Range> sectionRanges(const std::vector<std::string> &lines, const std::string &section) {
    std::vector<Range> ranges;
    const std::string want = lower(section);
    bool inside = false;
    size_t begin = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string name;
        if (isSectionHeader(lines[i], name)) {
            if (inside) ranges.push_back({begin, i});
            inside = lower(name) == want;
            begin = i + 1;
        }
    }
    if (inside) ranges.push_back({begin, lines.size()});
    return ranges;
}

bool endsWithCr(const std::string &line) { return !line.empty() && line.back() == '\r'; }

}  // namespace

bool isProtectedKey(const std::string &key) { return key == "main" || key == "gui"; }

bool validKey(const std::string &key) {
    if (key.empty()) return false;
    for (char c : key)
        if (!(std::islower((unsigned char)c) || std::isdigit((unsigned char)c) || c == '_')) return false;
    return true;
}

bool validValue(const std::string &value) {
    if (value.empty() || isBlank(value.front()) || isBlank(value.back())) return false;
    for (char c : value)
        if (c == '\n' || c == '\r' || c == ';' || c == '#') return false;
    return true;
}

std::vector<std::string> sections(const std::string &content) {
    std::vector<std::string> names;
    bool trailing = true;
    for (const std::string &line : splitLines(content, trailing)) {
        std::string name;
        if (!isSectionHeader(line, name)) continue;
        bool seen = false;
        for (const std::string &n : names) seen = seen || lower(n) == lower(name);
        if (!seen) names.push_back(name);
    }
    return names;
}

bool validSection(const std::string &name) {
    if (name.empty() || isBlank(name.front()) || isBlank(name.back())) return false;
    for (char ch : name)
        if (ch == ']' || ch == '[' || ch == '\n' || ch == '\r') return false;
    return true;
}

std::map<std::string, std::string> read(const std::string &content, const std::string &section) {
    std::map<std::string, std::string> values;
    bool trailing = true;
    const std::vector<std::string> lines = splitLines(content, trailing);
    for (const Range &r : sectionRanges(lines, section)) {
        for (size_t i = r.begin; i < r.end; ++i) {
            const Parsed p = parseLine(lines[i]);
            if (p.keyLine && !p.commented) values[p.key] = p.value;
        }
    }
    return values;
}

bool apply(const std::string &content, const std::vector<Change> &changes, std::string &out, std::string &error,
           const std::string &section) {
    for (const Change &c : changes) {
        if (isProtectedKey(c.key)) { error = "The key '" + c.key + "' starts this GUI and cannot be changed."; return false; }
        if (!c.section.empty() && !validSection(c.section)) { error = "'" + c.section + "' is not a valid section name."; return false; }
        if (!validKey(c.key)) { error = "'" + c.key + "' is not a valid setting name."; return false; }
        if (!c.unset && !validValue(c.value)) { error = "The value for '" + c.key + "' is not valid."; return false; }
    }

    bool trailing = true;
    std::vector<std::string> lines = splitLines(content, trailing);
    for (const Change &c : changes)
        if (c.section.empty() && sectionRanges(lines, section).empty()) { error = "MiSTer.ini has no [" + section + "] section."; return false; }

    for (const Change &c : changes) {
        const std::string &sec = c.section.empty() ? section : c.section;
        // A core's section that the file does not have yet is added at the end (nothing to unset in it otherwise).
        if (sectionRanges(lines, sec).empty()) {
            if (c.unset) continue;
            const bool cr = !lines.empty() && endsWithCr(lines.back());
            if (!lines.empty() && !trimmed(lines.back()).empty()) lines.push_back(cr ? "\r" : "");
            lines.push_back("[" + sec + "]" + (cr ? "\r" : ""));
        }
        // Where this key stands in the section now (recomputed: an earlier change may have added a line).
        const std::vector<Range> ranges = sectionRanges(lines, sec);
        long lastActive = -1, lastCommented = -1;
        std::vector<size_t> active;
        for (const Range &r : ranges) {
            for (size_t i = r.begin; i < r.end; ++i) {
                const Parsed p = parseLine(lines[i]);
                if (!p.keyLine || p.key != c.key) continue;
                if (p.commented) lastCommented = long(i);
                else { lastActive = long(i); active.push_back(i); }
            }
        }

        if (c.unset) {
            for (size_t i : active) {
                size_t at = 0;
                while (at < lines[i].size() && isBlank(lines[i][at])) ++at;
                lines[i].insert(at, ";");
            }
            continue;
        }

        const long target = lastActive >= 0 ? lastActive : lastCommented;
        if (target >= 0) {
            const std::string &old = lines[size_t(target)];
            const Parsed p = parseLine(old);
            size_t lead = 0;
            while (lead < old.size() && isBlank(old[lead])) ++lead;
            // leading blanks + "key  =  " as written + the new value + what followed the old value (blanks, inline comment, "\r")
            lines[size_t(target)] = old.substr(0, lead) + old.substr(p.keyStart, p.valueStart - p.keyStart) + c.value +
                                    old.substr(p.tailStart);
            continue;
        }

        // A new line at the end of the section's first part, after its last line with content (blank lines before the next
        // section stay where they are).
        const Range r = ranges.front();
        size_t at = r.begin;
        for (size_t i = r.begin; i < r.end; ++i)
            if (!trimmed(lines[i]).empty()) at = i + 1;
        const bool cr = r.begin > 0 && endsWithCr(lines[r.begin - 1]);
        lines.insert(lines.begin() + long(at), c.key + "=" + c.value + (cr ? "\r" : ""));
    }

    out = joinLines(lines, trailing);
    return true;
}

}  // namespace IniEdit
