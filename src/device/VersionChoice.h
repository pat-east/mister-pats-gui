#pragma once

#include "Paths.h"

#include <string>
#include <vector>

namespace db { class Database; }

// Which version of a game the user started last (the ROM or disc chosen in Game options, or named in a launch call). A plain start of that game
// begins this one, until another is chosen. Kept apart from Recently played: that list holds 40 games and the user can empty it, while this stays.
// One line per game: system, title, the version's file (tab separated). A file that is missing or damaged means "no choice made yet".
class VersionChoice {
public:
    bool load(const std::string &file = kDefaultFile);
    // Writes the file when the choice changed. False when it could not be written.
    bool remember(const std::string &system, const std::string &title, const std::string &path);
    // Writes the choices held into the database (the take-over of the flat file).
    bool storeIn(db::Database &database) const;
    // The remembered version when it is one of `candidates` (a file that was renamed or deleted no longer matches), else empty.
    std::string lookup(const std::string &system, const std::string &title, const std::vector<std::string> &candidates) const;

    static constexpr const char *kDefaultFile = MISTER_PAT_ROOT "/version-choice.txt";

private:
    struct Row { std::string system, title, path; };
    std::vector<Row> rows_;
    std::string file_ = kDefaultFile;
};
