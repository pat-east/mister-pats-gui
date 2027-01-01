#pragma once

#include <string>

// One game a source's search found (docs/CURATION.md, U9).
struct SourceMatch {
    long long id = 0;
    long long platformId = 0;
    std::string platform, name, year, developer;   // empty where the source's search does not say
};
