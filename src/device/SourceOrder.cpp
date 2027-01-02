#include "SourceOrder.h"

#include <algorithm>
#include <mutex>

namespace sources {
namespace {

const char *const kCodes[kKinds] = {"title", "boxart", "screenshot", "video", "description", "facts", "rating"};

std::mutex &guard() {
    static std::mutex mutex;
    return mutex;
}

std::vector<Item> *state() {
    static std::vector<Item> all[kKinds];
    static bool filled = false;
    if (!filled) {
        filled = true;
        for (int k = 0; k < kKinds; ++k) all[k] = complete(Kind(k), {});
    }
    return all;
}

bool has(const std::vector<Item> &items, const std::string &source) {
    return std::any_of(items.begin(), items.end(), [&](const Item &item) { return item.source == source; });
}

}  // namespace

const char *code(Kind kind) { return kCodes[int(kind)]; }

bool kindOf(const std::string &text, Kind &out) {
    for (int k = 0; k < kKinds; ++k)
        if (text == kCodes[k]) { out = Kind(k); return true; }
    return false;
}

const std::vector<std::string> &delivering(Kind kind) {
    static const std::vector<std::string> all[kKinds] = {
        {"file", "launchbox", "screenscraper", "thegamesdb"},          // title: libretro's names are the file names
        {"libretro", "screenscraper", "thegamesdb"},                   // box art
        {"libretro", "thegamesdb"},                                    // screenshots (ScreenScraper's come only with a fetch the user asks for)
        {"screenscraper"},                                             // video
        {"screenscraper", "thegamesdb"},                               // description
        {"libretro", "launchbox", "screenscraper", "thegamesdb"},      // facts
        {"launchbox", "screenscraper"},                                // rating
    };
    return all[int(kind)];
}

std::vector<Item> complete(Kind kind, const std::vector<Item> &stored) {
    const std::vector<std::string> &known = delivering(kind);
    std::vector<Item> out;
    for (const Item &item : stored)
        if (std::find(known.begin(), known.end(), item.source) != known.end() && !has(out, item.source)) out.push_back(item);
    for (const std::string &source : known)
        if (!has(out, source)) out.push_back({source, true});
    return out;
}

std::vector<Item> withShown(const std::vector<Item> &all, const std::vector<Item> &shown) {
    std::vector<Item> out = all;
    size_t next = 0;
    for (Item &slot : out) {
        if (!has(shown, slot.source)) continue;
        while (next < shown.size() && !has(all, shown[next].source)) ++next;
        if (next < shown.size()) slot = shown[next++];
    }
    return out;
}

std::vector<Item> items(Kind kind) {
    std::lock_guard<std::mutex> lock(guard());
    return state()[int(kind)];
}

void set(Kind kind, const std::vector<Item> &stored) {
    std::vector<Item> all = complete(kind, stored);
    std::lock_guard<std::mutex> lock(guard());
    state()[int(kind)] = std::move(all);
}

void reset() {
    for (int k = 0; k < kKinds; ++k) set(Kind(k), {});
}

bool isDefault(Kind kind) {
    const std::vector<Item> now = items(kind);
    const std::vector<Item> base = complete(kind, {});
    for (size_t i = 0; i < base.size(); ++i)
        if (now[i].source != base[i].source || !now[i].on) return false;
    return true;
}

std::vector<std::string> order(Kind kind) {
    std::vector<std::string> out;
    for (const Item &item : items(kind))
        if (item.on) out.push_back(item.source);
    return out;
}

bool on(Kind kind, const std::string &source) {
    const std::vector<Item> all = items(kind);
    return std::any_of(all.begin(), all.end(), [&](const Item &item) { return item.on && item.source == source; });
}

}  // namespace sources
