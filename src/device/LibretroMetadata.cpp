#include "LibretroMetadata.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <unistd.h>

#include "Downloader.h"
#include "LibretroIndex.h"
#include "SafeFileWrite.h"

namespace {

// The text between the first and the last double quote, or the rest of the line when there are none (`users 2`).
std::string valueOf(const std::string &line, size_t afterKey) {
    const size_t first = line.find('"', afterKey);
    if (first != std::string::npos) {
        const size_t last = line.rfind('"');
        if (last > first) return line.substr(first + 1, last - first - 1);
    }
    size_t start = line.find_first_not_of(" \t", afterKey);
    if (start == std::string::npos) return std::string();
    size_t end = line.find_last_not_of(" \t\r\n");
    return line.substr(start, end - start + 1);
}

// Tabs and line breaks would break the cache file's columns.
std::string clean(std::string text) {
    for (char &c : text)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return text;
}

}  // namespace

const std::vector<std::string> &LibretroMetadata::fields() {
    static const std::vector<std::string> kFields = {"developer", "publisher", "genre", "releaseyear", "maxusers"};
    return kFields;
}

std::string LibretroMetadata::datUrl(const std::string &field, const std::string &platform) {
    return std::string(kHost) + "/" + field + "/" + Downloader::encodeComponent(platform) + ".dat";
}

std::string LibretroMetadata::cacheFile(const std::string &directory, const std::string &systemKey) {
    return directory + "/" + systemKey + ".tsv";
}

std::string LibretroMetadata::key(const std::string &title) { return LibretroIndex::normalise(title); }

size_t LibretroMetadata::parseDat(const std::string &path, const std::string &keyName,
                                  std::map<std::string, std::string> &valueByTitle) {
    std::ifstream in(path);
    if (!in) return 0;
    std::string line, title, value;
    bool inGame = false;
    size_t titles = 0;
    auto finish = [&]() {
        if (inGame && !title.empty() && !value.empty()) {
            const std::string k = key(title);
            if (!k.empty() && valueByTitle.emplace(k, clean(value)).second) ++titles;
        }
        title.clear();
        value.clear();
        inGame = false;
    };
    while (std::getline(in, line)) {
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        if (line.compare(first, 6, "game (") == 0) { finish(); inGame = true; continue; }
        if (!inGame) continue;
        if (line[first] == ')') { finish(); continue; }
        if (line.compare(first, 8, "comment ") == 0) title = valueOf(line, first + 7);
        else if (line.compare(first, keyName.size() + 1, keyName + " ") == 0) value = valueOf(line, first + keyName.size());
    }
    finish();
    return titles;
}

bool LibretroMetadata::writeCache(const std::string &file,
                                  const std::vector<std::map<std::string, std::string>> &byField) {
    std::map<std::string, std::vector<std::string>> rows;   // sorted, so the file is stable
    const size_t columns = fields().size();
    for (size_t f = 0; f < byField.size() && f < columns; ++f)
        for (const auto &entry : byField[f]) {
            std::vector<std::string> &row = rows[entry.first];
            if (row.empty()) row.assign(columns, std::string());
            row[f] = entry.second;
        }
    if (rows.empty()) return false;
    std::ostringstream out;
    for (const auto &entry : rows) {
        out << entry.first;
        for (const std::string &cell : entry.second) out << '\t' << cell;
        out << '\n';
    }
    return SafeFileWrite::atomicWrite(file, out.str());
}

LibretroMetadata::Job LibretroMetadata::begin(const std::string &systemKey, const std::string &platform,
                                              const std::string &directory) {
    Job job;
    job.systemKey = systemKey;
    job.platform = platform;
    job.file = cacheFile(directory, systemKey);
    job.byField.resize(fields().size());
    return job;
}

bool LibretroMetadata::step(Job &job, Downloader &downloader, const std::string &scratchFile) {
    if (job.done()) return false;
    const std::string &field = fields()[job.next];
    // The key inside a block differs from the folder name for the players.
    const std::string keyName = field == "maxusers" ? "users" : field;
    if (downloader.fetch(datUrl(field, job.platform), scratchFile, 30)) {
        if (parseDat(scratchFile, keyName, job.byField[job.next]) > 0) ++job.fetched;
    } else if (job.error.empty()) {
        job.error = downloader.lastError();
    }
    unlink(scratchFile.c_str());
    ++job.next;
    if (job.done()) {
        if (job.fetched == 0) {
            if (job.error.empty()) job.error = "no game information for " + job.platform;
        } else {
            job.error.clear();   // some fields arrived: a partial cache is still useful
            if (!writeCache(job.file, job.byField)) job.error = "could not write " + job.file;
        }
    }
    return !job.done();
}

bool LibretroMetadata::load(const std::string &file) {
    byTitle_.clear();
    std::ifstream in(file);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::vector<std::string> cells;
        size_t from = 0;
        while (true) {
            const size_t tab = line.find('\t', from);
            if (tab == std::string::npos) { cells.push_back(line.substr(from)); break; }
            cells.push_back(line.substr(from, tab - from));
            from = tab + 1;
        }
        if (cells.size() < 6 || cells[0].empty()) continue;
        GameMeta meta;
        meta.developer = cells[1];
        meta.publisher = cells[2];
        meta.genre = cells[3];
        meta.year = cells[4];
        meta.players = cells[5];
        if (!meta.empty()) byTitle_[cells[0]] = meta;
    }
    return !byTitle_.empty();
}

bool LibretroMetadata::lookup(const std::string &title, GameMeta &out) const {
    const auto found = byTitle_.find(key(title));
    if (found == byTitle_.end()) return false;
    out = found->second;
    return true;
}
