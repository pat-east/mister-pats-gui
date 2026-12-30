#include "BoxartMisses.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "db/Cache.h"

namespace {

constexpr const char *kCacheName = "boxart-miss";

// Tabs and line breaks would break the format; a title never needs them.
std::string clean(std::string text) {
    for (char &c : text)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return text;
}

std::vector<std::string> split(const std::string &text, char separator) {
    std::vector<std::string> parts;
    std::string part;
    std::istringstream in(text);
    while (std::getline(in, part, separator)) parts.push_back(part);
    if (!text.empty() && text.back() == separator) parts.push_back(std::string());
    return parts;
}

}  // namespace

bool BoxartMisses::parseLine(const std::string &line, Entry &out) {
    if (line.empty()) return false;
    const std::vector<std::string> f = split(line, '\t');
    if (f.size() < 3 || f[0].empty() || f[2].empty()) return false;
    out = Entry();
    out.system = f[0];
    out.title = f[1];
    out.path = f[2];
    if (f.size() > 3) {
        for (const std::string &item : split(f[3], ';')) {
            const size_t eq = item.find('=');
            if (eq == std::string::npos || eq == 0) continue;
            out.tried[item.substr(0, eq)] = std::strtoll(item.c_str() + eq + 1, nullptr, 10);
        }
    }
    return true;
}

std::string BoxartMisses::serialize(const Entry &e) {
    std::string out = clean(e.system) + "\t" + clean(e.title) + "\t" + clean(e.path) + "\t";
    bool first = true;
    for (const auto &t : e.tried) {
        if (!first) out += ";";
        first = false;
        out += clean(t.first) + "=" + std::to_string(t.second);
    }
    return out;
}

void BoxartMisses::load() {
    entries_.clear();
    changes_ = 0;
    for (const db::cache::Item &item : db::cache::all(kCacheName)) {
        Entry e;
        if (parseLine(item.value, e)) entries_.push_back(std::move(e));
    }
}

bool BoxartMisses::saveIfChanged() {
    if (changes_ == 0) return true;
    std::vector<db::cache::Item> items;
    for (const Entry &e : entries_) items.push_back({e.path, std::string(), serialize(e)});
    if (!db::cache::replace(kCacheName, items)) return false;
    changes_ = 0;
    return true;
}

const BoxartMisses::Entry *BoxartMisses::find(const std::string &path) const {
    for (const Entry &e : entries_)
        if (e.path == path) return &e;
    return nullptr;
}

bool BoxartMisses::askedRecently(const std::string &path, const std::string &source, long long now, long long maxAgeSeconds) const {
    const Entry *e = find(path);
    if (!e) return false;
    const auto it = e->tried.find(source);
    if (it == e->tried.end()) return false;
    const long long age = now - it->second;
    const long long limit = maxAgeSeconds > 0 ? std::min<long long>(maxAgeSeconds, kRememberDays * 24 * 3600) : kRememberDays * 24 * 3600;
    return age >= 0 && age < limit;
}

void BoxartMisses::noteMiss(const std::string &system, const std::string &title, const std::string &path, const std::string &source, long long now) {
    for (Entry &e : entries_) {
        if (e.path != path) continue;
        e.system = system;
        e.title = title;
        e.tried[source] = now;
        ++changes_;
        return;
    }
    Entry e;
    e.system = system;
    e.title = title;
    e.path = path;
    e.tried[source] = now;
    entries_.push_back(std::move(e));
    ++changes_;
}

void BoxartMisses::remove(const std::string &path) {
    const size_t before = entries_.size();
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry &e) { return e.path == path; }), entries_.end());
    if (entries_.size() != before) ++changes_;
}
