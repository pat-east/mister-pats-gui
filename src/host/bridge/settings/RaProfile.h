#pragma once

// Reads RetroAchievements' answers (Web API) into the structures the Profile tab and the game pages show. Pure text in, structures out, so the
// tests can run on the host. The shapes follow API_GetUserSummary (RecentlyPlayed, Awarded, RecentAchievements, TotalPoints, ...).

#include <string>
#include <unordered_map>

#include "app/settings/RetroAchievementsService.h"

namespace RaProfile {

// "2026-11-29 22:40:11" -> "29 Nov 2026"; anything else comes back as it is (or empty).
std::string niceDate(const std::string &isoDateTime);
// The relative picture path of a game icon ("/Images/001234.png" -> "Images/001234.png"), or empty when it is not a plain RetroAchievements path.
std::string imagePath(const std::string &raw);
// A badge name ("12345"): kept when it has only letters, digits and "_", else empty.
std::string badgeName(const std::string &raw);
// An epoch -> "29 Nov 22:41" in the process time zone.
std::string niceTime(long long epochSeconds);

// API_GetUserSummary. False with `error` when the answer is not what the API sends (an "Error" member, no object, ...).
bool parseSummary(const std::string &json, patsgui::RaProfile &out, std::string &error);

// API_GetGameList (with hashes): fills `hashToGame` (lower-case hash -> RetroAchievements game id). False when the answer is not a list.
bool parseGameList(const std::string &json, std::unordered_map<std::string, long long> &hashToGame, std::string &error);
// API_GetGameInfoAndUserProgress: the achievements of one game with the user's progress, sorted for the page (achieved newest first, the rest by points).
bool parseGameProgress(const std::string &json, patsgui::RaGameProgress &out, std::string &error);

}  // namespace RaProfile
