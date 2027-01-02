#include "bridge/ApiGuiCalls.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <map>

#include "AttractStarter.h"
#include "ScreenScraperService.h"
#include "ScreenScraperSettings.h"
#include "TheGamesDBClient.h"
#include "UpdateService.h"
#include "Version.h"
#include "app/Library.h"
#include "app/settings/AccessibilityService.h"
#include "app/settings/ControllersService.h"
#include "app/settings/InterfaceService.h"
#include "app/settings/LibraryService.h"
#include "app/settings/SettingsServices.h"
#include "app/settings/RetroAchievementsService.h"
#include "bridge/settings/RaFiles.h"
#include "GameLibrary.h"
#include "MiniJson.h"
#include "Paths.h"
#include "Preferences.h"
#include "Screen.h"
#include "api/ApiCore.h"
#include "api/ApiLibrary.h"
#include "api/JsonWriter.h"

namespace apigui {
namespace {

int fail(std::string &body, int status, const std::string &code, const std::string &title, const std::string &detail = std::string()) {
    body = api::Api::problem(status, code, title, detail).body;
    return status;
}

bool oneOf(const std::string &value, std::initializer_list<const char *> values) {
    for (const char *v : values) if (value == v) return true;
    return false;
}

// "system:<systemId>" in the API, "system:<name>" in the preference.
std::string attractSourceOf(Context &context, const std::string &source) {
    if (source.compare(0, 7, "system:") != 0) return source;
    for (const GameSystem &system : context.library.systems())
        if (api::systemIdOf(system.name) == source.substr(7) && AttractStarter::isEligible(system) && context.library.hasGames(system)) return "system:" + system.name;
    return std::string();
}

std::string attractSourceForApi(const std::string &source) {
    return source.compare(0, 7, "system:") == 0 ? "system:" + api::systemIdOf(source.substr(7)) : source;
}

// The settings that go through the GUI's own settings services, so that a change applies as if it had been made on the page.
using S = patsgui::SettingsServices;
enum class Kind { Bool, Int, Text, Choice };
struct Plain {
    const char *name;
    Kind kind;
    std::vector<std::string> texts;   // Text, Choice: what is accepted
    std::vector<int> numbers;         // Int: what is accepted
    bool (*there)(S &);
    void (*write)(S &, api::JsonWriter &);
    bool (*apply)(S &, const JsonValue &);
};

int indexOf(const std::vector<std::string> &names, const std::string &name) { return int(std::find(names.begin(), names.end(), name) - names.begin()); }
std::string nameAt(const std::vector<std::string> &names, int index) { return index >= 0 && size_t(index) < names.size() ? names[size_t(index)] : std::string(); }

const Plain kPlain[] = {
    {"organizeGameVersions", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(bool(s->organizeGameVersions())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const bool on = v.boolean; s->setOrganizeGameVersions(on); return true; }},
    {"theGamesDbBoxart", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(bool(s->theGamesDbBoxart())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const bool on = v.boolean; s->setTheGamesDbBoxart(on); return true; }},
    {"screenScraper", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(bool(s->screenScraperEnabled())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const bool on = v.boolean; s->setScreenScraperEnabled(on); return true; }},
    {"videoPreviews", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(bool(s->videoPreviews())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const bool on = v.boolean; s->setVideoPreviews(on); return true; }},
    {"videoSoundPercent", Kind::Int, {}, {0, 10, 25, 50, 75, 100},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(long(s->screenScraperVolume())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const int n = int(v.asInteger()); s->setScreenScraperVolume(n); return true; }},
    {"videoRegion", Kind::Text, {"eu", "us", "jp"}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(s->screenScraperRegion()); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; s->setScreenScraperRegion(v.text); return true; }},
    {"regionOrder", Kind::Text, {"us,eu,jp", "us,jp,eu", "eu,us,jp", "eu,jp,us", "jp,us,eu", "jp,eu,us"}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(s->regionOrder()); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; s->setRegionOrder(v.text); return true; }},
    {"descriptionLanguage", Kind::Text, {"en", "de", "fr", "es", "it", "pt"}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(s->language()); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; s->setLanguage(v.text); return true; }},
    {"picturesFollow", Kind::Choice, {"region", "file"}, {},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(nameAt({"region", "file"}, s->artRegionFromFile() ? 1 : 0)); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; s->setArtRegionFromFile(v.text == "file"); return true; }},
    {"videoPreviewDelaySeconds", Kind::Int, {}, {5, 10, 15, 20, 25, 30},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(long(s->screenScraperDelay())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const int n = int(v.asInteger()); s->setScreenScraperDelay(n); return true; }},
    {"videoStorageLimitMb", Kind::Int, {}, {0, 256, 512, 1024, 2048, 4096, 8192},
     [](S &all) { return patsgui::usable(all.libraryService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.libraryService; j.value(long(s->screenScraperStorageLimitMb())); },
     [](S &all, const JsonValue &v) { auto *s = all.libraryService; const int n = int(v.asInteger()); s->setScreenScraperStorageLimitMb(n); return true; }},
    {"retroAchievements", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.retroAchievementsService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.retroAchievementsService; j.value(bool(s->enabled())); },
     [](S &all, const JsonValue &v) { auto *s = all.retroAchievementsService; const bool on = v.boolean; s->setEnabled(on); return true; }},
    {"retroAchievementsHardcore", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.retroAchievementsService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.retroAchievementsService; j.value(bool(s->hardcore())); },
     [](S &all, const JsonValue &v) { auto *s = all.retroAchievementsService; const bool on = v.boolean; std::string why; if (!s->setHardcore(on, why)) return false; return true; }},
    {"faceButtonLabels", Kind::Text, {"xbox", "playstation", "nintendo"}, {},
     [](S &all) { return patsgui::usable(all.controllersService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.controllersService; j.value(s->faceButtonStyle()); },
     [](S &all, const JsonValue &v) { auto *s = all.controllersService; s->setFaceButtonStyle(v.text); return true; }},
    {"confirmButton", Kind::Choice, {"bottom", "right"}, {},
     [](S &all) { return patsgui::usable(all.controllersService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.controllersService; j.value(nameAt({"bottom", "right"}, s->confirmOnRight() ? 1 : 0)); },
     [](S &all, const JsonValue &v) { auto *s = all.controllersService; const int n = indexOf({"bottom", "right"}, v.text); s->setConfirmOnRight(n == 1); return true; }},
    {"showFavoritesTab", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showFavoritesTab())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowFavoritesTab(on); return true; }},
    {"showPlaylistsTab", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showPlaylistsTab())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowPlaylistsTab(on); return true; }},
    {"showGamesTab", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showGamesTab())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowGamesTab(on); return true; }},
    {"showArcadeTab", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showArcadeTab())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowArcadeTab(on); return true; }},
    {"showArcadeInConsoles", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showArcadeInConsoles())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowArcadeInConsoles(on); return true; }},
    {"tabDisplay", Kind::Choice, {"names", "icons", "both"}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(nameAt({"names", "icons", "both"}, s->tabDisplay())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const int n = indexOf({"names", "icons", "both"}, v.text); s->setTabDisplay(n); return true; }},
    {"colorTheme", Kind::Choice, {"MiSTer Pat", "Nintendo", "PlayStation", "XBOX", "Batman", "Superman", "Flash", "Green Lantern", "Iron Man", "Gold", "Silver", "Mint", "Barby", "Violet", "Amber", "Teal", "Ruby", "Ice", "Orange", "Lime", "Lavender", "Coral"}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(nameAt({"MiSTer Pat", "Nintendo", "PlayStation", "XBOX", "Batman", "Superman", "Flash", "Green Lantern", "Iron Man", "Gold", "Silver", "Mint", "Barby", "Violet", "Amber", "Teal", "Ruby", "Ice", "Orange", "Lime", "Lavender", "Coral"}, s->colorTheme())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const int n = indexOf({"MiSTer Pat", "Nintendo", "PlayStation", "XBOX", "Batman", "Superman", "Flash", "Green Lantern", "Iron Man", "Gold", "Silver", "Mint", "Barby", "Violet", "Amber", "Teal", "Ruby", "Ice", "Orange", "Lime", "Lavender", "Coral"}, v.text); s->setColorTheme(n); return true; }},
    {"darkMode", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->darkMode())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setDarkMode(on); return true; }},
    {"showBoxArt", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showBoxArt())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowBoxArt(on); return true; }},
    {"showScreenshots", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showScreenshots())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowScreenshots(on); return true; }},
    {"showDescriptions", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->showDescriptions())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setShowDescriptions(on); return true; }},
    {"smallBoxartInGridView", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->loadSmallBoxartsInGridView())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setLoadSmallBoxartsInGridView(on); return true; }},
    {"startSound", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(bool(s->startSound())); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; const bool on = v.boolean; s->setStartSound(on); return true; }},
    {"gameView", Kind::Text, {"grid", "small", "list", "sliding", "individual"}, {},
     [](S &all) { return patsgui::usable(all.interfaceService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.interfaceService; j.value(s->gameView()); },
     [](S &all, const JsonValue &v) { auto *s = all.interfaceService; s->setGameView(v.text); return true; }},
    {"spaceGroteskFont", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.accessibilityService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.accessibilityService; j.value(bool(s->fontEnabled())); },
     [](S &all, const JsonValue &v) { auto *s = all.accessibilityService; const bool on = v.boolean; if (s->fontEnabled() != on) s->activateFont(); return true; }},
    {"fontSizePercent", Kind::Int, {}, {100, 115, 130},
     [](S &all) { return patsgui::usable(all.accessibilityService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.accessibilityService; j.value(long(s->fontSizeScale())); },
     [](S &all, const JsonValue &v) { auto *s = all.accessibilityService; const int n = int(v.asInteger()); s->setFontSizeScale(n); return true; }},
    {"hintSizePercent", Kind::Int, {}, {100, 115, 130},
     [](S &all) { return patsgui::usable(all.accessibilityService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.accessibilityService; j.value(long(s->hintSizeScale())); },
     [](S &all, const JsonValue &v) { auto *s = all.accessibilityService; const int n = int(v.asInteger()); s->setHintSizeScale(n); return true; }},
    {"highContrast", Kind::Bool, {}, {},
     [](S &all) { return patsgui::usable(all.accessibilityService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.accessibilityService; j.value(bool(s->highContrast())); },
     [](S &all, const JsonValue &v) { auto *s = all.accessibilityService; const bool on = v.boolean; s->setHighContrast(on); return true; }},
    {"highContrastColor", Kind::Choice, {"White", "Pink", "Yellow", "Cyan", "Lime Green", "Electric Blue", "Orange", "Lavender"}, {},
     [](S &all) { return patsgui::usable(all.accessibilityService) != nullptr; },
     [](S &all, api::JsonWriter &j) { auto *s = all.accessibilityService; j.value(nameAt({"White", "Pink", "Yellow", "Cyan", "Lime Green", "Electric Blue", "Orange", "Lavender"}, s->highContrastColor())); },
     [](S &all, const JsonValue &v) { auto *s = all.accessibilityService; const int n = indexOf({"White", "Pink", "Yellow", "Cyan", "Lime Green", "Electric Blue", "Orange", "Lavender"}, v.text); s->setHighContrastColor(n); return true; }},
};

// Empty when the value is accepted, else what is.
std::string refusal(const Plain &p, const JsonValue &v) {
    bool ok = false;
    std::string accepted;
    if (p.kind == Kind::Bool) { ok = v.type == JsonValue::Type::Bool; accepted = "true or false"; }
    else if (p.kind == Kind::Int) {
        ok = v.isNumber() && std::find(p.numbers.begin(), p.numbers.end(), int(v.asInteger(-1))) != p.numbers.end();
        for (int n : p.numbers) accepted += (accepted.empty() ? "" : ", ") + std::to_string(n);
    } else {
        ok = v.isString() && std::find(p.texts.begin(), p.texts.end(), v.text) != p.texts.end();
        for (const std::string &t : p.texts) accepted += (accepted.empty() ? "" : ", ") + t;
    }
    return ok ? std::string() : std::string(p.name) + " is one of: " + accepted + ".";
}

}  // namespace

int gameFoldersGet(patsgui::LibraryService *service, std::string &body) {
    patsgui::LibraryService *s = patsgui::usable(service);
    if (!s) return fail(body, 404, "not_found", "There is no such service");
    const patsgui::GameFolderSettings folders = s->gameFolders();
    api::JsonWriter j;
    j.beginObject().key("mergeSameSystem").value(folders.merge).key("folders").beginArray();
    for (const patsgui::GameFolderEntry &e : folders.entries)
        j.beginObject().key("path").value(e.path).key("added").value(e.added).key("enabled").value(e.on)
            .key("reachable").value(e.reachable).key("systems").value(long(e.systems)).endObject();
    j.endArray().endObject();
    body = j.str();
    return 200;
}

int gameFoldersPut(patsgui::LibraryService *service, const std::string &args, std::string &body) {
    patsgui::LibraryService *s = patsgui::usable(service);
    if (!s) return fail(body, 404, "not_found", "There is no such service");
    const char *title = "The request is not valid";
    JsonValue in;
    std::string error;
    if (!parseJson(args, in, error) || !in.isObject() || in.members.empty())
        return fail(body, 400, "invalid_request", title, "Send mergeSameSystem, folders or both.");
    patsgui::GameFolderSettings edited = s->gameFolders();
    for (const auto &member : in.members) {
        const JsonValue &v = member.second;
        if (member.first == "mergeSameSystem") {
            if (v.type != JsonValue::Type::Bool) return fail(body, 400, "invalid_request", title, "mergeSameSystem is true or false.");
            edited.merge = v.boolean;
        } else if (member.first == "folders") {
            if (v.type != JsonValue::Type::Array) return fail(body, 400, "invalid_request", title, "folders is a list of {path, enabled}.");
            // The drives stay (switched as sent); the added folders are exactly the ones sent.
            const patsgui::GameFolderSettings before = edited;
            edited.entries.erase(std::remove_if(edited.entries.begin(), edited.entries.end(), [](const patsgui::GameFolderEntry &e) { return e.added; }),
                                 edited.entries.end());
            for (const JsonValue &item : v.items) {
                const std::string path = item.isObject() ? item["path"].asString() : std::string();
                if (path.empty()) return fail(body, 400, "invalid_request", title, "Every folder needs a path.");
                const JsonValue &enabled = item["enabled"];
                patsgui::GameFolderEntry *known = nullptr;
                for (patsgui::GameFolderEntry &e : edited.entries)
                    if (e.path == path) known = &e;
                if (!known) {
                    patsgui::GameFolderEntry entry;
                    const patsgui::GameFolderEntry *old = nullptr;
                    for (const patsgui::GameFolderEntry &e : before.entries)
                        if (e.added && e.path == path) old = &e;
                    if (old) entry = *old;   // kept as it is, also while its share is not mounted
                    else if (s->checkGameFolder(edited, path, entry) != patsgui::GameFolderAdd::Ok)
                        return fail(body, 400, "invalid_request", title, "Not a folder that can be added: " + path);
                    edited.entries.push_back(entry);
                    known = &edited.entries.back();
                }
                if (enabled.type == JsonValue::Type::Bool) known->on = enabled.boolean;
            }
        } else {
            return fail(body, 400, "invalid_request", title, "Unknown field: " + member.first);
        }
    }
    s->saveGameFolders(edited);
    return gameFoldersGet(s, body);
}

int settingsGet(Context &context, patsgui::SettingsServices *services, std::string &body) {
    const Preferences &p = context.preferences;
    api::JsonWriter j;
    j.beginObject().key("startTab").value(p.startTab()).key("use24HourClock").value(p.use24HourClock()).key("timeZone").value(p.timeZone())
        .key("screensaverDelay").value(long(p.screensaverDelay())).key("screensaverStyle").value(p.screensaverStyle())
        .key("attractSource").value(attractSourceForApi(p.attractSource())).key("attractGameMinutes").value(long(p.attractGameMinutes()))
        .key("checkForUpdatesAutomatically").value(p.checkForUpdates());
    if (services) {
        for (const Plain &plain : kPlain) {
            if (!plain.there(*services)) continue;
            j.key(plain.name);
            plain.write(*services, j);
        }
        if (auto *s = patsgui::usable(services->interfaceService)) {
            j.key("hiddenSystems").beginArray();
            for (const auto &row : s->systemsWithGames()) if (row.hidden) j.value(api::systemIdOf(row.name));
            j.endArray();
        }
    }
    j.endObject();
    body = j.str();
    return 200;
}

namespace {
const char *const kSourceKinds[] = {"title", "boxart", "screenshot", "video", "description", "facts", "rating"};
}

int sourcesGet(patsgui::SettingsServices *services, std::string &body) {
    auto *s = services ? patsgui::usable(services->libraryService) : nullptr;
    if (!s) return fail(body, 409, "not_available", "This is not available on this MiSTer");
    api::JsonWriter j;
    j.beginObject().key("kinds").beginArray();
    for (const char *kind : kSourceKinds) {
        j.beginObject().key("kind").value(std::string(kind)).key("sources").beginArray();
        for (const auto &choice : s->sourceOrder(kind)) j.beginObject().key("id").value(choice.id).key("enabled").value(choice.on).endObject();
        j.endArray().endObject();
    }
    j.endArray().endObject();
    body = j.str();
    return 200;
}

// {"kind": "facts", "order": ["launchbox", ...], "disabled": []}; without `kind` every kind; "order": null and no "disabled" restores.
int sourcesPut(patsgui::SettingsServices *services, const std::string &args, std::string &body, bool &changed) {
    changed = false;
    auto *s = services ? patsgui::usable(services->libraryService) : nullptr;
    if (!s) return fail(body, 409, "not_available", "This is not available on this MiSTer");
    const auto bad = [&body](const std::string &why) { return fail(body, 400, "invalid_request", "The request is not valid", why); };
    JsonValue in;
    std::string error;
    if (!parseJson(args, in, error) || !in.isObject() || in.members.empty()) return bad("Send a JSON object with order or disabled.");
    for (const auto &m : in.members)
        if (m.first != "kind" && m.first != "order" && m.first != "disabled") return bad("Unknown field: " + m.first);
    std::vector<std::string> kinds(std::begin(kSourceKinds), std::end(kSourceKinds));
    if (in["kind"].type != JsonValue::Type::Null) {
        const std::string kind = in["kind"].isString() ? in["kind"].text : std::string();
        if (std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) return bad("kind is title, boxart, screenshot, video, description, facts or rating.");
        kinds = {kind};
    }
    std::vector<std::string> offered;
    for (const std::string &kind : kinds)
        for (const auto &choice : s->sourceOrder(kind)) offered.push_back(choice.id);
    const auto names = [&](const JsonValue &list, std::vector<std::string> &out) {
        if (list.type == JsonValue::Type::Null) return true;
        if (!list.isArray()) return false;
        for (const JsonValue &id : list.items) {
            if (!id.isString() || std::find(offered.begin(), offered.end(), id.text) == offered.end()) return false;
            out.push_back(id.text);
        }
        return true;
    };
    std::vector<std::string> order, disabled;
    if (!names(in["order"], order) || !names(in["disabled"], disabled))
        return bad("order and disabled are lists of the ids that GET /library/sources gives for the kind.");
    if (std::find(disabled.begin(), disabled.end(), "file") != disabled.end()) return bad("The file name cannot be switched off.");
    const bool reset = order.empty() && in["disabled"].type == JsonValue::Type::Null;
    for (const std::string &kind : kinds) {
        std::vector<patsgui::LibraryService::SourceChoice> now = s->sourceOrder(kind), next;
        if (reset) { s->setSourceOrder(kind, {}); continue; }
        if (now.empty()) continue;
        const auto listed = [&](const std::string &id) { return std::find(order.begin(), order.end(), id) != order.end(); };
        // The named ones in the order given, the others behind; for every kind at once the file name keeps its place.
        const bool keepFile = kinds.size() > 1 && !listed("file");
        for (const std::string &id : order)
            for (const auto &choice : now)
                if (choice.id == id && std::none_of(next.begin(), next.end(), [&](const patsgui::LibraryService::SourceChoice &c) { return c.id == id; }))
                    next.push_back(choice);
        for (size_t i = 0; i < now.size(); ++i) {
            if (listed(now[i].id)) continue;
            if (keepFile && now[i].id == "file") next.insert(next.begin() + std::min(i, next.size()), now[i]);
            else next.push_back(now[i]);
        }
        if (in["disabled"].type != JsonValue::Type::Null)
            for (auto &choice : next) choice.on = std::find(disabled.begin(), disabled.end(), choice.id) == disabled.end();
        s->setSourceOrder(kind, next);
    }
    changed = true;
    return sourcesGet(services, body);
}

int settingsPatch(Context &context, patsgui::SettingsServices *services, const std::string &args, std::string &body, bool &changed) {
    changed = false;
    JsonValue in;
    std::string error;
    if (!parseJson(args, in, error) || !in.isObject() || in.members.empty()) return fail(body, 400, "invalid_request", "The request is not valid", "Send a JSON object with the settings to change.");
    // Check everything first.
    std::string zone, attract;
    for (const auto &m : in.members) {
        const std::string &key = m.first;
        const JsonValue &v = m.second;
        const bool isBool = v.type == JsonValue::Type::Bool;
        if (key == "startTab") {
            if (!v.isString() || !oneOf(v.text, {"home", "favorites", "playlists", "systems", "games", "arcade"})) return fail(body, 400, "invalid_request", "The request is not valid", "startTab is home, favorites, playlists, systems, games or arcade.");
        } else if (key == "use24HourClock" || key == "checkForUpdatesAutomatically") {
            if (!isBool) return fail(body, 400, "invalid_request", "The request is not valid", key + " is true or false.");
        } else if (key == "timeZone") {
            if (!v.isString()) return fail(body, 400, "invalid_request", "The request is not valid", "timeZone is Region/City.");
            zone = v.text;
            {
                const size_t slash = zone.find('/');
                const std::vector<std::string> cities = slash == std::string::npos ? std::vector<std::string>() : Preferences::timeZonesIn(zone.substr(0, slash));
                if (slash == std::string::npos || std::find(cities.begin(), cities.end(), zone.substr(slash + 1)) == cities.end())
                    return fail(body, 400, "invalid_request", "The request is not valid", "That is not a known time zone (Region/City, for example Europe/Berlin; it cannot be empty).");
            }
        } else if (key == "screensaverDelay") {
            const long long n = v.asInteger(-1);
            if (!v.isNumber() || !(n == 0 || n == 30 || n == 300 || n == 600 || n == 1200 || n == 1800 || n == 3600)) return fail(body, 400, "invalid_request", "The request is not valid", "screensaverDelay is 0, 30, 300, 600, 1200, 1800 or 3600 seconds.");
        } else if (key == "screensaverStyle") {
            if (!v.isString() || !oneOf(v.text, {"dimmed", "boxart", "boxart-collage", "attract"})) return fail(body, 400, "invalid_request", "The request is not valid", "screensaverStyle is dimmed, boxart, boxart-collage or attract.");
        } else if (key == "attractGameMinutes") {
            const long long n = v.asInteger(-1);
            if (!v.isNumber() || !(n == 3 || n == 5 || n == 10 || n == 20)) return fail(body, 400, "invalid_request", "The request is not valid", "attractGameMinutes is 3, 5, 10 or 20.");
        } else if (key == "attractSource") {
            if (!v.isString()) return fail(body, 400, "invalid_request", "The request is not valid", "attractSource is a text.");
            if (oneOf(v.text, {"all", "favorites", "recent"})) attract = v.text;
            else if (v.text.compare(0, 9, "playlist:") == 0) {
                bool found = false;
                for (const Playlists::List &list : context.playlists.lists()) if ("playlist:" + list.id == v.text) found = true;
                if (!found) return fail(body, 400, "invalid_request", "The request is not valid", "There is no such playlist.");
                attract = v.text;
            } else if (v.text.compare(0, 7, "system:") == 0) {
                attract = attractSourceOf(context, v.text);
                if (attract.empty()) return fail(body, 400, "invalid_request", "The request is not valid", "There is no such system with games to show.");
            } else return fail(body, 400, "invalid_request", "The request is not valid", "attractSource is all, favorites, recent, playlist:<id> or system:<systemId>.");
        } else if (key == "hiddenSystems") {
            auto *s = services ? patsgui::usable(services->interfaceService) : nullptr;
            bool ok = s && v.isArray();
            if (ok) {
                const auto rows = s->systemsWithGames();
                for (const JsonValue &id : v.items)
                    ok = ok && id.isString() && std::any_of(rows.begin(), rows.end(), [&](const patsgui::InterfaceService::SystemRow &row) { return api::systemIdOf(row.name) == id.text; });
            }
            if (!ok) return fail(body, 400, "invalid_request", "The request is not valid", "hiddenSystems is the list of the ids of all systems to hide.");
        } else {
            const Plain *plain = std::find_if(std::begin(kPlain), std::end(kPlain), [&](const Plain &p) { return key == p.name; });
            if (plain == std::end(kPlain)) return fail(body, 400, "invalid_request", "The request is not valid", "Unknown setting: " + key);
            if (!services || !plain->there(*services)) return fail(body, 409, "not_available", "This setting is not available on this MiSTer", key);
            const std::string why = refusal(*plain, v);
            if (!why.empty()) return fail(body, 400, "invalid_request", "The request is not valid", why);
        }
    }
    // One is a shorthand for the first place of the other: which of the two would count is not clear.
    if (in["regionOrder"].type != JsonValue::Type::Null && in["videoRegion"].type != JsonValue::Type::Null)
        return fail(body, 400, "invalid_request", "The request is not valid", "Send regionOrder or videoRegion, not both.");
    // Then apply.
    Preferences &p = context.preferences;
    for (const auto &m : in.members) {
        const std::string &key = m.first;
        const JsonValue &v = m.second;
        if (key == "startTab") p.setStartTab(v.text);
        else if (key == "use24HourClock") p.setUse24HourClock(v.boolean);
        else if (key == "checkForUpdatesAutomatically") p.setCheckForUpdates(v.boolean);
        else if (key == "timeZone") {
            if (!p.setTimeZone(zone)) return fail(body, 500, "internal", "The time zone could not be set");
        } else if (key == "screensaverDelay") p.setScreensaverDelay(int(v.asInteger()));
        else if (key == "screensaverStyle") p.setScreensaverStyle(v.text);
        else if (key == "attractGameMinutes") p.setAttractGameMinutes(int(v.asInteger()));
        else if (key == "attractSource") p.setAttractSource(attract);
        else if (key == "hiddenSystems") {
            patsgui::InterfaceService *s = services->interfaceService;
            for (const auto &row : s->systemsWithGames()) {
                const std::string id = api::systemIdOf(row.name);
                s->setSystemHidden(row.name, std::any_of(v.items.begin(), v.items.end(), [&](const JsonValue &i) { return i.text == id; }));
            }
        } else {
            for (const Plain &plain : kPlain) {
                if (key != plain.name) continue;
                changed = true;   // what was applied before a failure stays, and is drawn
                if (!plain.apply(*services, v)) return fail(body, 500, "internal", "The setting could not be saved", key);
            }
        }
    }
    changed = true;
    return settingsGet(context, services, body);
}

// ---- Credentials

namespace {

struct Field { const char *id, *label; bool secret; bool set; std::string value; };

bool known(const std::string &p) { return p == "thegamesdb" || p == "screenscraper" || p == "retroachievements"; }

std::string nameOf(const std::string &p) { return p == "thegamesdb" ? "TheGamesDB" : p == "screenscraper" ? "ScreenScraper.fr" : "RetroAchievements"; }

std::vector<Field> fieldsOf(Context &context, patsgui::RetroAchievementsService *ra, const std::string &p) {
    if (p == "thegamesdb") return {{"apiKey", "API key", true, context.theGamesDB.configured(), ""}};
    if (p == "screenscraper") {
        const ScreenScraperCredentials c = ScreenScraperSettings::load();
        return {{"user", "User name", false, !c.userId.empty(), c.userId}, {"password", "Password", true, !c.userPassword.empty(), ""}};
    }
    RaFiles::Credentials c;
    RaFiles::loadCredentials(RaFiles::Paths(), c);
    const patsgui::RaAccount account = ra ? ra->account() : patsgui::RaAccount();
    const std::string user = account.signedIn && !account.user.empty() ? account.user : c.user;
    return {{"user", "User name", false, !user.empty(), user}, {"password", "Password", true, !c.password.empty(), ""},
            {"apiKey", "Web API key", true, ra && ra->hasApiKey(), ""}};
}

bool configuredOf(const std::string &p, const std::vector<Field> &fields) {
    if (p == "retroachievements") return fields[0].set && fields[1].set;   // the Web API key is extra (the profile), the sign-in is what counts
    for (const Field &f : fields) if (!f.set) return false;
    return true;
}

void writeProvider(api::JsonWriter &j, Context &context, patsgui::RetroAchievementsService *ra, const std::string &p) {
    const std::vector<Field> fields = fieldsOf(context, ra, p);
    j.beginObject().key("id").value(p).key("name").value(nameOf(p)).key("configured").value(configuredOf(p, fields)).key("fields").beginArray();
    for (const Field &f : fields) {
        j.beginObject().key("id").value(f.id).key("label").value(f.label).key("secret").value(f.secret).key("set").value(f.set);
        if (!f.secret && !f.value.empty()) j.key("value").value(f.value);
        j.endObject();
    }
    j.endArray().endObject();
}

bool cleanValue(const std::string &v) {
    if (v.size() > 256) return false;
    for (unsigned char c : v) if (c < 0x20 || c == 0x7f) return false;
    return true;
}

int notThere(std::string &body) { return fail(body, 404, "not_found", "There is no such service"); }
int noRa(std::string &body) { return fail(body, 404, "not_found", "RetroAchievements is not available on this MiSTer"); }
int badValue(std::string &body, const std::string &detail) { return fail(body, 400, "invalid_request", "The request is not valid", detail); }

}  // namespace

int credentialsList(Context &context, patsgui::RetroAchievementsService *ra, std::string &body) {
    api::JsonWriter j;
    j.beginObject().key("items").beginArray();
    for (const char *p : {"thegamesdb", "screenscraper", "retroachievements"}) writeProvider(j, context, ra, p);
    j.endArray().endObject();
    body = j.str();
    return 200;
}

int credentialsPut(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, const std::string &args, std::string &body) {
    if (!known(provider)) return notThere(body);
    if (provider == "retroachievements" && !ra) return noRa(body);
    JsonValue in;
    std::string error;
    if (!parseJson(args, in, error) || !in.isObject()) return badValue(body, "Send {\"values\": {...}}.");
    const JsonValue &values = in["values"];
    if (!values.isObject() || values.members.empty()) return badValue(body, "values is an object with the fields to set.");
    std::map<std::string, std::string> v;
    const std::vector<Field> fields = fieldsOf(context, ra, provider);
    for (const auto &m : values.members) {
        bool ok = false;
        for (const Field &f : fields) if (m.first == f.id) ok = true;
        if (!ok) return badValue(body, "Unknown field: " + m.first);
        if (!m.second.isString() || !cleanValue(m.second.text)) return badValue(body, m.first + " must be a text of at most 256 characters without line breaks.");
        v[m.first] = m.second.text;
    }
    if (provider == "thegamesdb") {
        if (!context.theGamesDB.saveKey(v["apiKey"])) return badValue(body, "That key cannot be saved (no spaces, quotes or backslashes).");
    } else if (provider == "screenscraper") {
        bool saved = true;
        if (v.count("user")) saved = ScreenScraperSettings::save("SCREENSCRAPER_SSID", v["user"]) && saved;
        if (v.count("password")) saved = ScreenScraperSettings::save("SCREENSCRAPER_SSPASSWORD", v["password"]) && saved;
        if (!saved) return fail(body, 500, "internal", "The login could not be saved");
        context.preview.service().forgetAccount();
        if (context.preferences.screenScraperEnabled()) context.preview.service().checkAccount();
    } else {
        if (v.count("user") != v.count("password")) return badValue(body, "user and password are sent together: RetroAchievements checks them as a pair.");
        std::string problem;
        if (v.count("apiKey") && !v["apiKey"].empty() && !RaFiles::keyUsable(v["apiKey"])) return badValue(body, "The Web API key is 8 to 64 letters and digits.");
        if (v.count("password") && !v["password"].empty() && !RaFiles::passwordUsable(v["password"], problem)) return badValue(body, problem);
        if (v.count("user") && (v["user"].empty() || v["password"].empty())) return badValue(body, "user and password cannot be empty; use DELETE to sign out.");
        if (v.count("apiKey") && !ra->saveApiKey(v["apiKey"])) return fail(body, 500, "internal", "The key could not be saved");
        if (v.count("user") && !ra->startLogin(v["user"], v["password"])) return fail(body, 409, "busy", "A sign-in is already running", "Ask for the check and try again.");
    }
    api::JsonWriter j;
    writeProvider(j, context, ra, provider);
    body = j.str();
    return 200;
}

int credentialsDelete(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, std::string &body) {
    if (!known(provider)) return notThere(body);
    body.clear();
    if (provider == "thegamesdb") {
        if (!context.theGamesDB.saveKey("")) return fail(body, 500, "internal", "The key could not be removed");
    } else if (provider == "screenscraper") {
        const bool ok = ScreenScraperSettings::save("SCREENSCRAPER_SSID", "") && ScreenScraperSettings::save("SCREENSCRAPER_SSPASSWORD", "");
        if (!ok) return fail(body, 500, "internal", "The login could not be removed");
        context.preview.service().forgetAccount();
    } else {
        if (!ra) return noRa(body);
        std::string problem;
        if (!ra->signOut(problem) || !ra->saveApiKey("")) return fail(body, 500, "internal", "The login could not be removed", problem);
    }
    return 204;
}

namespace {

void writeCheck(api::JsonWriter &j, const char *phase, const std::string &detail) {
    j.beginObject().key("phase").value(phase);
    if (!detail.empty()) j.key("detail").value(detail);
    j.endObject();
}

}  // namespace

int credentialCheckGet(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, std::string &body) {
    if (!known(provider)) return notThere(body);
    api::JsonWriter j;
    if (provider == "thegamesdb") {
        using S = TheGamesDBClient::CheckState;
        const S s = context.theGamesDB.checkState();
        writeCheck(j, s == S::NotChecked ? "idle" : s == S::Checking ? "checking" : s == S::Success ? "valid" : s == S::InvalidOrLimited ? "invalid" : "failed", s == S::NotChecked ? "" : context.theGamesDB.checkStatus());
    } else if (provider == "screenscraper") {
        using S = ScreenScraperService::AccountState;
        const ScreenScraperService::Account a = context.preview.service().account();
        const char *phase = a.state == S::Unknown ? "idle" : a.state == S::Checking ? "checking" : a.state == S::Ok ? "valid"
                            : (a.state == S::Rejected || a.state == S::DeveloperRejected || a.state == S::NoUserLogin || a.state == S::NoDeveloperLogin) ? "invalid" : "failed";
        writeCheck(j, phase, a.state == S::Unknown ? "" : a.detail);
    } else {
        if (!ra) return noRa(body);
        using S = patsgui::RaLoginProgress::State;
        const patsgui::RaLoginProgress l = ra->login();
        writeCheck(j, l.state == S::Idle ? "idle" : l.state == S::Working ? "checking" : l.state == S::Done ? "valid" : l.state == S::Rejected ? "invalid" : "failed",
                   l.state == S::Done ? std::string() : l.detail);
    }
    body = j.str();
    return 200;
}

int credentialCheckStart(Context &context, patsgui::RetroAchievementsService *ra, const std::string &provider, std::string &body) {
    if (!known(provider)) return notThere(body);
    body.clear();
    if (provider == "thegamesdb") {
        if (!context.theGamesDB.configured()) return fail(body, 409, "not_set", "There is no key to check", "Save the key first.");
        if (!context.theGamesDB.startApiKeyCheck()) return fail(body, 409, "busy", "A check is already running");
    } else if (provider == "screenscraper") {
        if (!ScreenScraperSettings::load().hasUser()) return fail(body, 409, "not_set", "There is no login to check", "Save the user name and password first.");
        context.preview.service().forgetAccount();
        context.preview.service().checkAccount();
    } else {
        if (!ra) return noRa(body);
        RaFiles::Credentials c;
        if (!RaFiles::loadCredentials(RaFiles::Paths(), c) || c.user.empty() || c.password.empty()) return fail(body, 409, "not_set", "There is no login to check", "Save the user name and password first.");
        if (!ra->startLogin(c.user, c.password)) return fail(body, 409, "busy", "A sign-in is already running");
    }
    return 202;
}

// ---- The profile

int profileGet(patsgui::RetroAchievementsService *ra, std::string &body) {
    if (!ra) return noRa(body);
    using S = patsgui::RaProfile::State;
    static std::time_t asked = 0;
    patsgui::RaProfile p = ra->profile();
    // A failed load is tried again once a minute at most: a client that polls must not send a request each time.
    const std::time_t now = std::time(nullptr);
    if (p.state != S::Failed || now - asked >= 60) {
        asked = now;
        ra->refreshProfile(false);   // does nothing without a key or while the answer is fresh
        p = ra->profile();
    }
    const patsgui::RaAccount account = ra->account();

    api::JsonWriter j;
    j.beginObject().key("phase").value(p.state == S::NeedsKey ? "needsKey" : p.state == S::Ready ? "ready" : p.state == S::Failed ? "failed" : "loading");
    j.key("account").beginObject().key("signedIn").value(account.signedIn).key("enabled").value(ra->enabled()).key("hardcore").value(ra->hardcore());
    if (!account.user.empty()) j.key("user").value(account.user);
    if (!p.userPic.empty()) j.key("pictureUrl").value(raImageUrl(p.userPic));
    j.endObject();
    const long long points = p.points >= 0 ? p.points : account.score, softcore = p.softcore >= 0 ? p.softcore : account.softcoreScore;
    if (points >= 0) j.key("points").value(long(points));
    if (softcore >= 0) j.key("softcorePoints").value(long(softcore));
    if (p.rank >= 0) j.key("rank").value(long(p.rank));
    if (!p.fetchedAt.empty()) j.key("fetchedAt").value(p.fetchedAt);
    if (p.state == S::Failed && !p.message.empty()) j.key("message").value(p.message);
    j.key("recentGames").beginArray();
    for (const patsgui::RaRecentGame &g : p.games) {
        j.beginObject().key("title").value(g.title).key("console").value(g.console).key("earned").value(long(g.earned)).key("total").value(long(g.total));
        if (!g.lastPlayed.empty()) j.key("lastPlayedOn").value(g.lastPlayed);
        if (!g.icon.empty()) j.key("imageUrl").value(raImageUrl(g.icon));
        j.endObject();
    }
    j.endArray().key("recentAchievements").beginArray();
    for (const patsgui::RaRecentAchievement &r : p.achievements) {
        j.beginObject().key("title").value(r.title).key("description").value(r.description).key("game").value(r.game).key("points").value(long(r.points)).key("hardcore").value(r.hardcore);
        if (!r.when.empty()) j.key("earnedOn").value(r.when);
        if (!r.badge.empty()) j.key("imageUrl").value(raImageUrl("Badge/" + r.badge + ".png"));
        j.endObject();
    }
    j.endArray().endObject();
    body = j.str();
    return 200;
}

// ---- Library jobs

namespace {

bool scanRunning(const patsgui::ScanProgress &s) {
    using S = patsgui::ScanProgress::State;
    return s.state == S::Discovering || s.state == S::Scanning || s.state == S::Writing;
}
bool artworkRunning(const patsgui::ArtworkProgress &a) { return a.state == patsgui::ArtworkProgress::State::Preparing || a.state == patsgui::ArtworkProgress::State::Working; }
bool infoRunning(const patsgui::GameInfoProgress &g) { return g.state == patsgui::GameInfoProgress::State::Working; }

bool cancelled(const std::string &text) {
    std::string lower;
    for (char c : text) lower += char(std::tolower(static_cast<unsigned char>(c)));
    return lower.find("cancel") != std::string::npos || lower.find("stopped") != std::string::npos;
}

// The database keys of the systems named by their ids; false with the id that is unknown.
bool keysOf(const std::vector<patsgui::ArtworkSystem> &systems, const JsonValue &ids, std::vector<std::string> &keys, std::string &unknown) {
    for (const JsonValue &id : ids.items) {
        bool found = false;
        for (const patsgui::ArtworkSystem &s : systems) {
            if (api::systemIdOf(s.name) != id.text) continue;
            keys.push_back(s.key);
            found = true;
        }
        if (!found) { unknown = id.text; return false; }
    }
    return true;
}

}  // namespace

bool jobsRunning(patsgui::LibraryService *s) { return s && (scanRunning(s->scan()) || artworkRunning(s->artwork()) || infoRunning(s->gameInfo())); }

int jobGet(patsgui::LibraryService *s, const std::string &job, std::string &body) {
    if (!s) return fail(body, 404, "not_found", "The library jobs are not available");
    api::JsonWriter j;
    j.beginObject();
    if (job == "scan") {
        const patsgui::ScanProgress p = s->scan();
        using S = patsgui::ScanProgress::State;
        const char *phase = scanRunning(p) ? "running" : p.state == S::Done ? "done" : p.state == S::Failed ? (cancelled(p.error) ? "cancelled" : "failed") : "idle";
        j.key("phase").value(phase).key("systemsFound").value(long(p.systemsFound)).key("gamesFound").value(long(p.gamesFound));
        const std::string &detail = p.state == S::Failed ? p.error : p.statusLine;
        if (!detail.empty() && (p.state != S::Idle)) j.key("detail").value(detail);
    } else if (job == "artwork") {
        const patsgui::ArtworkProgress p = s->artwork();
        using S = patsgui::ArtworkProgress::State;
        const char *phase = artworkRunning(p) ? "running" : p.state == S::Done ? "done" : p.state == S::Failed ? (cancelled(p.error) ? "cancelled" : "failed") : "idle";
        j.key("phase").value(phase).key("done").value(long(p.progress * float(p.totalGames))).key("total").value(long(p.totalGames));
        const std::string &detail = p.state == S::Failed ? p.error : p.statusLine;
        if (!detail.empty() && p.state != S::Idle) j.key("detail").value(detail);
    } else {
        const patsgui::GameInfoProgress p = s->gameInfo();
        using S = patsgui::GameInfoProgress::State;
        const char *phase = infoRunning(p) ? "running" : p.state == S::Done ? "done" : p.state == S::Failed ? (cancelled(p.error) ? "cancelled" : "failed") : "idle";
        j.key("phase").value(phase).key("done").value(long(p.progress * 100.0f)).key("total").value(100L);
        const std::string &detail = p.state == S::Failed ? p.error : p.statusLine;
        if (!detail.empty() && p.state != S::Idle) j.key("detail").value(detail);
    }
    j.endObject();
    body = j.str();
    return 200;
}

int jobStart(patsgui::LibraryService *s, const std::string &job, const std::string &args, std::string &body) {
    body.clear();
    if (!s || !s->available()) return fail(body, 404, "not_found", "The library jobs are not available");
    JsonValue in;
    std::string error;
    if (!args.empty() && (!parseJson(args, in, error) || !in.isObject())) return badValue(body, "Send a JSON object or nothing.");
    if (jobsRunning(s)) return fail(body, 409, "busy", "A library job is already running", "Read its state, or stop it first.");
    const JsonValue &systems = in["systems"];
    const JsonValue &reload = in["reload"];   // box art: replace covers of another region (docs/CURATION.md, 12.8)
    if (reload.type != JsonValue::Type::Null && (job != "artwork" || reload.type != JsonValue::Type::Bool))
        return badValue(body, "reload is true or false, for the box art job only.");
    if (job == "gameinfo") {
        if (systems.type != JsonValue::Type::Null) return badValue(body, "Game info is fetched for every system.");
        s->startGameInfo(patsgui::kGameInfoLibretro | patsgui::kGameInfoLaunchBox);
        return 202;
    }
    std::vector<std::string> keys;
    if (systems.type != JsonValue::Type::Null) {
        if (!systems.isArray() || systems.items.empty()) return badValue(body, "systems is a list of system ids.");
        for (const JsonValue &id : systems.items) if (!id.isString()) return badValue(body, "systems is a list of system ids.");
        std::string unknown;
        if (!keysOf(job == "scan" ? s->scanSystems() : s->artworkSystems(), systems, keys, unknown))
            return fail(body, 404, "not_found", "There is no such system", unknown.size() > 60 ? std::string() : unknown);
    }
    if (job == "scan") {
        if (keys.empty()) s->startScan(s->scanRoots());
        else s->startScanSystems(s->scanRoots(), keys);
    } else {
        s->startArtwork(keys, reload.boolean);
    }
    return 202;
}

int jobCancel(patsgui::LibraryService *s, const std::string &job, std::string &body) {
    body.clear();
    if (!s) return 204;
    if (job == "scan") s->cancelScan();
    else if (job == "artwork") s->cancelArtwork();
    else s->cancelGameInfo();
    return 204;
}

// ---- Disc

int discGet(patsgui::Library *library, std::string &body) {
    if (!library) return fail(body, 404, "not_found", "There is no disc drive support");
    const patsgui::DiscStatus d = library->discPeek();
    using M = patsgui::DiscStatus::Media;
    using C = patsgui::DiscStatus::Console;
    api::JsonWriter j;
    j.beginObject().key("media").value(d.media == M::NoDrive ? "noDrive" : d.media == M::NoDisc ? "noDisc" : d.media == M::Checking ? "checking" : d.media == M::Readable ? "readable" : d.media == M::Unsupported ? "unsupported" : "unreadable")
        .key("console").value(d.console == C::PlayStation ? "playStation" : d.console == C::Saturn ? "saturn" : "unknown");
    if (!d.model.empty()) j.key("model").value(d.model);
    if (!d.title.empty()) j.key("title").value(d.title);
    if (!d.identifier.empty()) j.key("identifier").value(d.identifier);
    if (!d.region.empty()) j.key("region").value(d.region);
    j.key("coreReady").value(d.coreReady).key("canStart").value(d.canStart())
        .key("blocker").value(d.blocker == patsgui::DiscStatus::Blocker::CoreMissing ? "coreMissing" : d.blocker == patsgui::DiscStatus::Blocker::PackageMissing ? "packageMissing" : "none");
    if (!d.artworkId.empty()) j.key("artworkId").value(d.artworkId);
    if (d.artworkSearching) j.key("artworkState").value("searching");
    j.endObject();
    body = j.str();
    return 200;
}

int arcadeVerdicts(patsgui::Library *library, std::string &body) {
    if (!library) return fail(body, 404, "not_found", "There is no arcade check");
    std::vector<std::string> working, broken;
    const bool available = library->arcadeVerdicts(working, broken);
    api::JsonWriter j;
    j.beginObject().key("available").value(available).key("working").beginArray();
    for (const std::string &p : working) j.value(p);
    j.endArray().key("broken").beginArray();
    for (const std::string &p : broken) j.value(p);
    j.endArray().endObject();
    body = j.str();
    return 200;
}

int discStart(patsgui::Library *library, std::string &body) {
    body.clear();
    if (!library) return fail(body, 404, "not_found", "There is no disc drive support");
    const patsgui::DiscStatus d = library->disc();
    if (d.backupBusy) return fail(body, 409, "busy", "A disc backup is using the drive");
    if (d.media != patsgui::DiscStatus::Media::Readable) return fail(body, 409, "no_disc", "There is no readable disc");
    if (!d.coreReady) return fail(body, 409, "core_missing", "The core for this disc is not installed", "Install the Disc cores in Settings → Cores.");
    if (!d.canStart()) return fail(body, 409, "busy", "The disc cannot be started right now", "Try again in a moment.");
    library->startDisc();
    return 202;
}

int discBackupGet(patsgui::Library *library, std::string &body) {
    if (!library) return fail(body, 404, "not_found", "There is no disc drive support");
    const patsgui::DiscBackupPlan plan = library->backupPlan();
    const patsgui::DiscBackupState s = library->backupState();
    using P = patsgui::DiscBackupState::Phase;
    using F = patsgui::DiscBackupState::Failure;
    api::JsonWriter j;
    j.beginObject().key("phase").value(s.phase == P::Running ? "running" : s.phase == P::Finishing ? "finishing" : s.phase == P::Done ? "done" : s.phase == P::Cancelled ? "cancelled" : s.phase == P::Failed ? "failed" : "idle");
    if (s.phase == P::Failed)
        j.key("failure").value(s.failure == F::Exists ? "exists" : s.failure == F::NoSpace ? "noSpace" : s.failure == F::Unreadable ? "unreadable" : s.failure == F::Write ? "write" : s.failure == F::Drive ? "drive" : "none");
    j.key("available").value(plan.available);
    const std::string &name = s.phase == P::Idle ? plan.name : s.name;
    if (!name.empty()) j.key("name").value(name);
    j.key("alreadyBackedUp").value(!plan.existing.empty()).key("targets").beginArray();
    for (const patsgui::BackupTarget &t : plan.targets)
        j.beginObject().key("id").value(t.name).key("name").value(t.name).key("freeBytes").value((long long)(t.freeBytes)).key("totalBytes").value((long long)(t.totalBytes)).endObject();
    j.endArray();
    if (s.phase == P::Running || s.phase == P::Finishing)
        j.key("progress").beginObject().key("doneBytes").value((long long)(s.doneBytes)).key("totalBytes").value((long long)(s.totalBytes)).key("secondsLeft").value(long(s.secondsLeft)).key("verifiedSectors").value(long(s.verified)).endObject();
    if (s.phase == P::Failed && !s.detail.empty()) j.key("detail").value(s.detail);
    j.endObject();
    body = j.str();
    return 200;
}

int discBackupStart(patsgui::Library *library, const std::string &args, std::string &body) {
    body.clear();
    if (!library) return fail(body, 404, "not_found", "There is no disc drive support");
    JsonValue in;
    std::string error;
    if (!parseJson(args, in, error) || !in.isObject() || !in["targetId"].isString()) return badValue(body, "Send {\"targetId\": \"<id from GET /disc/backup>\"}.");
    const patsgui::DiscBackupPlan plan = library->backupPlan();
    std::string target;
    for (const patsgui::BackupTarget &t : plan.targets) if (t.name == in["targetId"].text) target = t.id;
    if (target.empty()) return badValue(body, "targetId is not one of the targets of GET /disc/backup.");
    if (library->backupState().phase == patsgui::DiscBackupState::Phase::Running) return fail(body, 409, "busy", "A backup is already running");
    if (!plan.available) return fail(body, 409, "no_disc", "There is no readable PlayStation or Saturn disc to back up");
    if (!plan.existing.empty()) return fail(body, 409, "exists", "This disc is already on a connected USB device");
    if (!library->startBackup(target)) return fail(body, 409, "busy", "The backup could not start");
    return 202;
}

int discBackupCancel(patsgui::Library *library, std::string &body) {
    body.clear();
    if (library) library->cancelBackup();
    return 204;
}

// ---- Update

int updateGet(Context &context, std::string &body) {
    UpdateService *service = context.settingsHost.updates;
    if (!service) return fail(body, 404, "not_found", "Updates are not available");
    const UpdateSnapshot s = service->snapshot();
    const char *phase = "idle";
    switch (s.phase) {
        case UpdatePhase::Idle: phase = "idle"; break;
        case UpdatePhase::WaitingForInternet: case UpdatePhase::Checking: phase = "checking"; break;
        case UpdatePhase::Current: phase = "upToDate"; break;
        case UpdatePhase::Available: case UpdatePhase::Confirming: phase = "available"; break;
        case UpdatePhase::Blocked: phase = "blocked"; break;
        case UpdatePhase::Downloading: phase = "downloading"; break;
        case UpdatePhase::Verifying: phase = "verifying"; break;
        case UpdatePhase::Installing: phase = "installing"; break;
        case UpdatePhase::RestartRequired: phase = "ready"; break;
        case UpdatePhase::Error: phase = "failed"; break;
    }
    api::JsonWriter j;
    j.beginObject().key("phase").value(phase).key("currentVersion").value(s.runningVersion.empty() ? std::string(kAppVersion) : s.runningVersion).key("latestVersion");
    if (s.targetVersion.empty()) j.null(); else j.value(s.targetVersion);
    j.key("canInstall").value(s.canInstall).key("pinned").value(s.pinned);
    if (!s.releaseNotes.empty()) j.key("releaseNotes").value(s.releaseNotes);
    j.key("downloadedBytes").value((long long)(s.bytesDone)).key("totalBytes").value((long long)(s.bytesTotal));
    const std::string &detail = s.errorText.empty() ? s.statusText : s.errorText;
    if (!detail.empty()) j.key("detail").value(detail);
    j.endObject();
    body = j.str();
    return 200;
}

int updateCheck(Context &context, std::string &body) {
    UpdateService *service = context.settingsHost.updates;
    body.clear();
    if (!service) return fail(body, 404, "not_found", "Updates are not available");
    if (context.settingsHost.startUpdateCheck) context.settingsHost.startUpdateCheck();
    else service->startCheck(false);
    const UpdatePhase phase = service->snapshot().phase;
    if (phase == UpdatePhase::Checking || phase == UpdatePhase::WaitingForInternet) return 202;
    return fail(body, 409, "busy", "An update step is already running", "Read GET /gui/update.");
}

int updateInstall(Context &context, std::string &body) {
    UpdateService *service = context.settingsHost.updates;
    body.clear();
    if (!service) return fail(body, 404, "not_found", "Updates are not available");
    const UpdateSnapshot s = service->snapshot();
    if (s.phase == UpdatePhase::Current || s.phase == UpdatePhase::Idle || s.phase == UpdatePhase::Error)
        return fail(body, 409, "not_found", "No newer version is known", "Check for an update first (POST /gui/update/check).");
    if (s.phase == UpdatePhase::Available && !s.canInstall) return fail(body, 409, "busy", "This update cannot be installed now", s.statusText);
    if (s.phase == UpdatePhase::Available && !service->beginConfirmation()) return fail(body, 409, "busy", "This update cannot be installed now");
    if (!service->startInstall()) return fail(body, 409, "busy", "An update step is already running", "Read GET /gui/update.");
    return 202;
}

int updateCancel(Context &context, std::string &body) {
    body.clear();
    if (UpdateService *service = context.settingsHost.updates) service->cancelBeforeCommit();
    return 204;
}

int backupRestore(Context &context, const std::string &args, std::string &body, bool &changed) {
    changed = false;
    JsonValue in;
    std::string error;
    if (!parseJson(args, in, error) || !in.isObject() || !in["archive"].isString() || !in["names"].isArray())
        return fail(body, 400, "invalid_request", "The request is not valid");
    const std::string archive = in["archive"].asString();
    if (archive.compare(0, 5, "/tmp/") != 0 || archive.find('\'') != std::string::npos || archive.find("..") != std::string::npos)
        return fail(body, 400, "invalid_request", "The archive is not where the service puts it");
    std::vector<std::string> names;
    for (const JsonValue &n : in["names"].items) if (n.isString()) names.push_back(n.asString());
    // The same script as the restore in tools/: it checks every file first and replaces them one by one.
    std::string output;
    FILE *p = popen(("'" MISTER_PAT_ROOT "/tools/restore-mister-pat.sh' '" + archive + "' 2>&1").c_str(), "r");
    if (p) { char buffer[512]; size_t n; while ((n = fread(buffer, 1, sizeof(buffer), p)) > 0 && output.size() < 2048) output.append(buffer, n); }
    const int result = p ? pclose(p) : -1;
    if (result != 0) {
        const size_t at = output.find("[ERROR] ");
        std::string why = at == std::string::npos ? std::string("The restore failed.") : output.substr(at + 8);
        while (!why.empty() && (why.back() == '\n' || why.back() == '\r')) why.pop_back();
        return fail(body, 409, "restore_failed", "The settings were not restored", why);
    }
    // The GUI keeps these in memory and would write its old state back over the restored files.
    bool restart = false;
    for (const std::string &n : names) {
        if (n == "favorites.txt") context.favorites.load();
        else if (n == "history.txt") context.history.load();
        else if (n.compare(0, 10, "playlists/") == 0) context.playlists.load();
        else if (n == "hidden-systems.txt") context.hiddenSystems.load();
        else if (n == "preferences.txt") { context.preferences.load(); restart = true; }
        else if (n == "systems.conf") restart = true;
    }
    changed = true;
    api::JsonWriter j;
    j.beginObject().key("restored").beginArray();
    for (const std::string &n : names) j.value(n);
    j.endArray().key("restartRequired").value(restart).endObject();
    body = j.str();
    return 200;
}

}  // namespace apigui
