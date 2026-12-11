// Host tests link ScreenScraperSettings.cpp but have no developer login: the real one is
// generated into the program build from the git-ignored _build/screenscraper.env. This build has none.
#include "ScreenScraperDevLogin.h"

bool ScreenScraperDevLogin::get(std::string &, std::string &) { return false; }
