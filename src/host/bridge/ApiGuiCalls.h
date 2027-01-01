#pragma once

#include <string>

struct Context;
namespace patsgui { class RetroAchievementsService; class LibraryService; class Library; }

// What the API service asks the menu GUI (api/GuiCall.h) that touches the GUI's own state. Each returns the HTTP status and the JSON body.
namespace patsgui { struct SettingsServices; }

namespace apigui {

// GET /gui/settings.
// The order of the data sources per kind (docs/CURATION.md, 12.3).
int sourcesGet(patsgui::SettingsServices *services, std::string &body);
int sourcesPut(patsgui::SettingsServices *services, const std::string &args, std::string &body, bool &changed);

int settingsGet(Context &context, patsgui::SettingsServices *services, std::string &body);
// PATCH /gui/settings: every field is checked first, then all are applied (a bad one changes nothing). `args` is the request body.
// `changed` says whether the screen has to draw again.
int settingsPatch(Context &context, patsgui::SettingsServices *services, const std::string &args, std::string &body, bool &changed);

// GET and PUT /library/folders: where the games are read from, the same service as the Game folders window. PUT replaces the added
// folders and switches drives and folders; everything is checked first. It does not build the game list.
int gameFoldersGet(patsgui::LibraryService *service, std::string &body);
int gameFoldersPut(patsgui::LibraryService *service, const std::string &args, std::string &body);

// The online services' keys and logins (/gui/credentials). A secret never leaves: the answers say only whether a field is set.
// `provider` is thegamesdb, screenscraper or retroachievements; `ra` is the RetroAchievements adapter (null: not available).
int credentialsList(Context &context, patsgui::RetroAchievementsService *ra, std::string &body);
int credentialsPut(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, const std::string &args, std::string &body);
int credentialsDelete(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, std::string &body);
int credentialCheckGet(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, std::string &body);
int credentialCheckStart(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, std::string &body);

// Where RetroAchievements serves a picture ("Badge/123.png", "Images/001234.png", "UserPic/name.png"): public, no key needed.
inline std::string raImageUrl(const std::string &path) { return "https://media.retroachievements.org/" + path; }

// GET /profile: the RetroAchievements account and what the Profile tab shows. Loads it when the saved answer is old; never carries the key.
int profileGet(patsgui::RetroAchievementsService *ra, std::string &body);

// The GUI's own update (/gui/update), on the one UpdateService the Settings → Updates page uses.
int updateGet(Context &context, std::string &body);
int updateCheck(Context &context, std::string &body);     // 202
int updateInstall(Context &context, std::string &body);   // 202: confirms and downloads, verifies and installs; stops at "ready"
int updateCancel(Context &context, std::string &body);    // 204

// The library jobs (/library/scan, /library/artwork, /library/gameinfo): job is "scan", "artwork" or "gameinfo". They are the Settings → Game data jobs,
// on the same LibraryService. `args` of a start is the request body ({"systems": [systemId, ...]} or empty).
int jobGet(patsgui::LibraryService *service, const std::string &job, std::string &body);
int jobStart(patsgui::LibraryService *service, const std::string &job, const std::string &args, std::string &body);   // 202
int jobCancel(patsgui::LibraryService *service, const std::string &job, std::string &body);                           // 204
// Whether any of the three runs (the screen steps the service while one does, so its end is handled).
bool jobsRunning(patsgui::LibraryService *service);

// The arcade check's verdicts, for the games filter `works` (library/ApiLibrary.cpp): {"available": bool, "working": [mra paths], "broken": [mra paths]}.
int arcadeVerdicts(patsgui::Library *library, std::string &body);

// POST /gui/restore: the service staged a settings archive; this runs the restore script and loads what the GUI holds in memory again.
// `args` is {"archive": path, "names": [file names inside]}; `changed` says whether the screen has to draw again.
int backupRestore(Context &context, const std::string &args, std::string &body, bool &changed);

// The optical drive (/disc, /disc/start, /disc/backup).
int discGet(patsgui::Library *library, std::string &body);
int discStart(patsgui::Library *library, std::string &body);   // 202
int discBackupGet(patsgui::Library *library, std::string &body);
int discBackupStart(patsgui::Library *library, const std::string &args, std::string &body);   // 202
int discBackupCancel(patsgui::Library *library, std::string &body);                            // 204

}  // namespace apigui
