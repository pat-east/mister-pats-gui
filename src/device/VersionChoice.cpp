#include "VersionChoice.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

#include "Storage.h"

bool VersionChoice::load(const std::string &file) {
    file_ = file;
    rows_.clear();
    if (storage::inDatabase(file_, kDefaultFile)) {
        db::Database *d = storage::database();
        if (!d) return false;
        for (const db::VersionRow &row : db::versionChoices(*d)) rows_.push_back({row.system, row.title, row.path});
        return true;
    }
    std::ifstream in(file_);
    std::string line;
    while (std::getline(in, line)) {
        const size_t a = line.find('\t');
        const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
        if (b == std::string::npos) continue;
        rows_.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1), line.substr(b + 1)});
    }
    return true;
}

bool VersionChoice::remember(const std::string &system, const std::string &title, const std::string &path) {
    auto plain = [](const std::string &s) { return !s.empty() && s.find('\t') == std::string::npos && s.find('\n') == std::string::npos; };
    if (!plain(system) || !plain(title) || !plain(path)) return false;
    for (Row &row : rows_) {
        if (row.system != system || row.title != title) continue;
        if (row.path == path) return true;
        row.path = path;
        goto write;
    }
    rows_.push_back({system, title, path});
write:
    if (storage::inDatabase(file_, kDefaultFile)) {
        db::Database *d = storage::database();
        return d && db::setVersionChoice(*d, {system, title, path});
    }
    const std::string temp = file_ + ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out) return false;
        for (const Row &row : rows_) out << row.system << '\t' << row.title << '\t' << row.path << '\n';
        if (!out) return false;
    }
    return std::rename(temp.c_str(), file_.c_str()) == 0;
}

bool VersionChoice::storeIn(db::Database &database) const {
    for (const Row &row : rows_)
        if (!db::setVersionChoice(database, {row.system, row.title, row.path})) return false;
    return true;
}

std::string VersionChoice::lookup(const std::string &system, const std::string &title, const std::vector<std::string> &candidates) const {
    // The file decides: a game can be shown under another title than the one the choice was made under. Two choices (two entries
    // made one): the one made under this title.
    std::string found;
    for (const Row &row : rows_) {
        if (row.system != system || std::find(candidates.begin(), candidates.end(), row.path) == candidates.end()) continue;
        if (row.title == title) return row.path;
        if (found.empty()) found = row.path;
    }
    return found;
}
