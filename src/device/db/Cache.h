#pragma once

// The cache database (docs/DATABASE.md, "The cache database"): what can be had again. Nothing in it is needed, the callers do their work
// again without it. So it has no migrations and no backup: a file of another layout is emptied, a damaged one deleted.
// It spares the card: the database that is read and written lives in RAM (/tmp); mister-pat/db/cache.db on the card is its copy, read
// once after a start of the machine and written in one piece by persist(), only when something changed.
// Entries are (name of the cache, key) -> stamp and value, all text; the stamp is whatever the caller checks an entry with.
// Callable from any thread and from both processes. Without the card's folder reads find nothing and writes return false.

#include <string>
#include <vector>

namespace db {
namespace cache {

struct Item { std::string key, stamp, value; };

void setFile(const std::string &file);   // tests: the card file (the copy in RAM is then beside it); empty: the default

bool get(const std::string &name, const std::string &key, Item &out);
std::vector<Item> all(const std::string &name);
bool put(const std::string &name, const Item &item);
bool putAll(const std::string &name, const std::vector<Item> &items);    // adds or replaces these
bool replace(const std::string &name, const std::vector<Item> &items);   // the cache then holds exactly these
bool clear(const std::string &name);
bool clearAll();   // Settings -> System -> Clear cache: empty in RAM, and the card's file is deleted
// Writes the copy to the card when something changed since the last time. For the ends of long jobs, what the user just set, and the end
// of the GUI; not for every change.
bool persist();

}  // namespace cache
}  // namespace db
