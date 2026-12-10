#pragma once

#include <string>

// The exact platform label TheGamesDB uses for a MiSTer system (its database key, compared without regard to case), or
// nullptr when TheGamesDB is not asked about that system. A similar name on another platform is never accepted.
const char *theGamesDbPlatformName(const std::string &key);
