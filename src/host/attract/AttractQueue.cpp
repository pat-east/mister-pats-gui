#include "attract/AttractQueue.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>

#include <sys/stat.h>
#include <unistd.h>

namespace attract {
namespace {

const char *const kHeader = "mister-attract-queue 1";

std::string escape(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\t': out += "\\t"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default: out += c;
        }
    }
    return out;
}

std::string unescape(const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\' || i + 1 >= text.size()) { out += text[i]; continue; }
        const char next = text[++i];
        switch (next) {
            case 't': out += '\t'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            default: out += next;
        }
    }
    return out;
}

std::vector<std::string> splitTabs(const std::string &line) {
    std::vector<std::string> parts;
    size_t start = 0;
    for (;;) {
        const size_t tab = line.find('\t', start);
        if (tab == std::string::npos) { parts.push_back(line.substr(start)); break; }
        parts.push_back(line.substr(start, tab - start));
        start = tab + 1;
    }
    return parts;
}

}  // namespace

std::string serializeQueue(const Queue &queue) {
    std::string out = std::string(kHeader) + "\n";
    out += "gametime\t" + std::to_string(queue.gameTimeSec) + "\n";
    if (queue.firstLoaded) out += "started\t1\n";
    out += std::string("confirm\t") + (queue.confirmOnRight ? "east" : "south") + "\n";
    for (const Entry &entry : queue.entries) {
        out += "g\t" + escape(entry.name) + "\t" + escape(entry.system) + "\t" +
               (entry.kind == Entry::Kind::Mra ? "mra" : "mgl") + "\t" + escape(entry.path) + "\t" + escape(entry.value) + "\n";
    }
    return out;
}

bool parseQueue(const std::string &text, Queue &out) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != kHeader) return false;
    Queue queue;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        const std::vector<std::string> parts = splitTabs(line);
        if (parts[0] == "gametime" && parts.size() == 2) {
            const int seconds = std::atoi(parts[1].c_str());
            if (seconds > 0 && seconds <= 24 * 3600) queue.gameTimeSec = seconds;
        } else if (parts[0] == "started" && parts.size() == 2) {
            queue.firstLoaded = parts[1] == "1";
        } else if (parts[0] == "confirm" && parts.size() == 2) {
            queue.confirmOnRight = parts[1] == "east";
        } else if (parts[0] == "g" && parts.size() == 6) {
            Entry entry;
            entry.name = unescape(parts[1]);
            entry.system = unescape(parts[2]);
            if (parts[3] == "mra") entry.kind = Entry::Kind::Mra;
            else if (parts[3] == "mgl") entry.kind = Entry::Kind::Mgl;
            else continue;
            entry.path = unescape(parts[4]);
            entry.value = unescape(parts[5]);
            if (entry.value.empty()) continue;
            queue.entries.push_back(std::move(entry));
        }
    }
    out = std::move(queue);
    return true;
}

bool writeQueueFile(const std::string &path, const Queue &queue) {
    const std::string temporary = path + ".new";
    const std::string text = serializeQueue(queue);
    FILE *file = std::fopen(temporary.c_str(), "w");
    if (!file) return false;
    const bool written = std::fwrite(text.data(), 1, text.size(), file) == text.size();
    const bool closed = std::fclose(file) == 0;
    if (!written || !closed || std::rename(temporary.c_str(), path.c_str()) != 0) {
        std::remove(temporary.c_str());
        return false;
    }
    return true;
}

bool readQueueFile(const std::string &path, Queue &out) {
    FILE *file = std::fopen(path.c_str(), "r");
    if (!file) return false;
    std::string text;
    char buffer[4096];
    size_t got;
    while ((got = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
        text.append(buffer, got);
        if (text.size() > 8u * 1024u * 1024u) { std::fclose(file); return false; }   // a queue is ~100 KB; refuse nonsense
    }
    std::fclose(file);
    return parseQueue(text, out);
}

}  // namespace attract
