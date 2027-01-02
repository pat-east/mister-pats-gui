#pragma once

#include <string>
#include <vector>

// The user's order of the sources, per kind of data (docs/CURATION.md, 12.3). No I/O and no pointers to services: a source that is switched
// off or has no login is simply not asked by the code that fetches, and keeps its place here. Preferences loads and saves the order.
namespace sources {

enum class Kind { Title, Boxart, Screenshot, Video, Description, Facts, Rating };
constexpr int kKinds = 7;

struct Item {
    std::string source;   // "file", "libretro", "launchbox", "screenscraper", "thegamesdb"
    bool on = true;
};

const char *code(Kind kind);                              // "title", "boxart", ...
bool kindOf(const std::string &code, Kind &out);
const std::vector<std::string> &delivering(Kind kind);    // the sources that deliver the kind, in the default order

// `stored` without what does not deliver the kind, with what it does not name appended in the default order.
std::vector<Item> complete(Kind kind, const std::vector<Item> &stored);
// `all` with the places its entries of `shown` hold filled in `shown`'s order and state: a source that is not shown does not move.
std::vector<Item> withShown(const std::vector<Item> &all, const std::vector<Item> &shown);

// The order in use: process wide, like the region order.
std::vector<Item> items(Kind kind);                      // a copy: the screenshot worker reads while the GUI writes
void set(Kind kind, const std::vector<Item> &stored);
void reset();
bool isDefault(Kind kind);
std::vector<std::string> order(Kind kind);                // the sources that are on, in order
bool on(Kind kind, const std::string &source);

}  // namespace sources
