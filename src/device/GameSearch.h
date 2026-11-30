#pragma once

#include <string>

// The game search rule shared by every list: every term of the query must match the beginning of a word in the title
// (and, when asked, in the system name).
class GameSearch {
public:
    static bool matches(const std::string &title, const std::string &system,
                        const std::string &query, bool includeSystem);
};
