#pragma once

// The two questions to RetroAchievements about one game, used by the menu GUI (AppRetroAchievementsSettings) and by the API service while a game
// runs (bridge/RaLookupService.h): which game a ROM hash is, and its achievement set with the user's progress. Each keeps its answer on the card.

#include <atomic>
#include <functional>
#include <string>
#include <unordered_map>

#include "app/settings/RetroAchievementsService.h"
#include "bridge/settings/RaFiles.h"
#include "bridge/settings/RaHttp.h"

namespace RaLookup {

// A GET; the tests answer without a network.
using Http = std::function<RaHttpResult(const std::string &url, size_t maxBytes, int timeoutSeconds, const std::atomic<bool> &cancel)>;
Http defaultHttp();

// The hash -> game id table of one console, from the card (kept for a week) or the network. False with `message` for the user and `detail`.
bool gameList(const RaFiles::Paths &paths, int console, const std::string &key, const Http &http, const std::atomic<bool> &cancel,
              std::unordered_map<std::string, long long> &table, std::string &message, std::string &detail);

// The set of one game with the user's progress, asked at RetroAchievements and saved (RaFiles::gameCachePath).
bool fetchProgress(const RaFiles::Paths &paths, const std::string &user, const std::string &key, long long gameId, const Http &http,
                   const std::atomic<bool> &cancel, patsgui::RaGameProgress &out, std::string &message, std::string &detail);

}  // namespace RaLookup
