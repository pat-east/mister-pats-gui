#include "History.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

#include "Storage.h"

namespace {

std::string basenameOf(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    return (dot == std::string::npos) ? name : name.substr(0, dot);
}

} // namespace

bool History::load(const std::string &file) {
    file_ = file;
    entries_.clear();

    if (storage::inDatabase(file_, kDefaultFile)) {
        db::Database *d = storage::database();
        if (!d) return false;
        for (const db::Entry &e : db::entries(*d, "recent")) entries_.push_back({e.system, e.path, e.name});
        return true;
    }

    std::ifstream in(file_);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;

        const size_t first = line.find('\t');
        if (first == std::string::npos) continue;
        const size_t second = line.find('\t', first + 1);

        HistoryEntry entry;
        entry.system = line.substr(0, first);
        if (second == std::string::npos) {
            entry.path = line.substr(first + 1);
        } else {
            entry.path = line.substr(first + 1, second - first - 1);
            entry.name = line.substr(second + 1);
        }
        if (entry.name.empty()) entry.name = basenameOf(entry.path);

        entries_.push_back(std::move(entry));
    }

    return true;
}

bool History::storeIn(db::Database &database) const {
    db::List list{"recent", "recent", "", "", {}};
    for (const HistoryEntry &e : entries_) list.entries.push_back({e.system, e.path, e.name});
    return db::writeList(database, list);
}

bool History::save() const {
    if (storage::inDatabase(file_, kDefaultFile)) {
        db::Database *d = storage::database();
        return d && storeIn(*d);
    }
    std::ofstream out(file_, std::ios::trunc);
    if (!out) {
        std::printf("history: cannot write %s\n", file_.c_str());
        return false;
    }

    for (const HistoryEntry &entry : entries_)
        out << entry.system << '\t' << entry.path << '\t' << entry.name << '\n';

    return true;
}

void History::remember(const std::string &system, const std::string &path,
                       const std::string &name) {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const HistoryEntry &e) { return e.path == path; }),
                   entries_.end());

    entries_.insert(entries_.begin(), HistoryEntry{system, path, name});
    if (entries_.size() > kMaxEntries) entries_.resize(kMaxEntries);

    save();
}

bool History::forget(const std::vector<std::string> &paths) {
    const size_t before = entries_.size();
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const HistoryEntry &e) {
                                      return std::find(paths.begin(), paths.end(), e.path) != paths.end();
                                  }),
                   entries_.end());
    if (entries_.size() == before) return false;
    save();
    return true;
}

std::string History::mostRecentVersion(const std::string &system, const std::string &name,
                                       const std::vector<std::string> &candidates) const {
    for (const HistoryEntry &entry : entries_) {
        if (entry.system != system || entry.name != name) continue;
        if (std::find(candidates.begin(), candidates.end(), entry.path) != candidates.end())
            return entry.path;
    }
    return {};
}
