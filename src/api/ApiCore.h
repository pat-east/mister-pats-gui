#pragma once

// The API's logic without a socket: a Request in, a Response out (docs/API.md, docs/openapi.yaml). The HTTP server (ApiServer) only translates
// between its own request type and this one, so everything here is tested on the host without a network.
//
// Order of checks for every request: Host header (421), route (404, 405), token (401, 429), then the handler.

#include "api/LibrarySource.h"
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "api/ApiConfig.h"
#include "api/GuessLimiter.h"
#include "api/LaunchInbox.h"

class JsonValue;

namespace api {
class EventSubscription;
}

namespace api {

class JsonWriter;
// A parsed JSON value written out again (MiniJson.h to JsonWriter.h).
void writeJsonValue(JsonWriter &j, const JsonValue &v);

struct Request {
    std::string method;          // "GET"
    std::string path;            // "/api/v1/status", without the query
    std::string host;            // the Host header
    std::string authorization;   // the Authorization header
    std::string remote;          // the peer's address
    std::string body;            // the request body (POST), at most 64 KB
    std::map<std::string, std::string> query;   // the decoded query parameters (the first of a repeated one)
    // Only for the body of an upload part, which is read block by block while the handler runs (it is not in `body`).
    long long contentLength = -1;
    std::string uploadOffset;                   // the Upload-Offset header
    std::string ifNoneMatch;                    // the If-None-Match header
    std::function<bool(const std::function<bool(const char *, size_t)> &)> stream;
};

struct Response {
    int status = 200;
    std::string contentType = "application/json";
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
    int delayMs = 0;
    // A file of the card as the body, read in blocks while it is sent (never into memory); `fileHold` lives as long as the transfer does.
    std::string filePath;
    long long fileSize = 0;
    std::shared_ptr<void> fileHold;
    std::shared_ptr<EventSubscription> events;   // GET /events: the server keeps the connection open and writes what this yields             // the server waits this long before it sends (a wrong token while many are guessed)
};

// What the device says about itself. Behind an interface so the tests answer without a MiSTer.
struct StatusSnapshot {
    bool guiShowing = true;      // the menu GUI is on screen; false: a core runs
    std::string coreName = "MENU";
    bool kiosk = false;
    bool libraryScanRunning = false;
    bool discBackupRunning = false;
    // The game that was started last, while its core runs (empty otherwise): from the record the launcher leaves (device/Launcher.h).
    std::string gameSystem, gamePath, gameTitle;
};
class StatusSource {
public:
    virtual ~StatusSource() = default;
    virtual StatusSnapshot read() = 0;
};

// One guide of docs/help (the API serves them; see HelpData.h).
struct HelpTopic {
    std::string id, title, summary, url, text;
};

// Starting a game and leaving it. Behind an interface so the tests answer without a GUI and a MiSTer (PlayControl.h has the device's).
struct PlayOutcome {
    enum Kind { Started, Queued, NeedsVersion, GuiBusy, Failed } kind = Failed;
    std::string error;
};
class PlayControl {
public:
    virtual ~PlayControl() = default;
    // guiShowing: the menu GUI is on screen and takes the request itself; otherwise the request waits for it (a running game is left first).
    virtual PlayOutcome launch(const LaunchRequest &request, bool guiShowing, bool gameRunning) = 0;
    virtual bool returnToMenu(std::string &error) = 0;
};

// The service's own achievement lookup, for while the menu GUI is away (DeviceAchievements.cpp).
class AchievementSource {
public:
    virtual ~AchievementSource() = default;
    // The body of …/achievements; never waits for the network. `refresh`: ask RetroAchievements again.
    virtual std::string answer(const RaRom &rom, bool refresh) = 0;
};

struct ApiSettings {
    std::string version;                      // the GUI release, "0.10.3"
    std::string openApi;                      // docs/openapi.yaml as built in
    std::vector<HelpTopic> help;              // docs/help/*.md as built in
    std::shared_ptr<AchievementSource> achievements;   // empty in the development build and in tests that do not set it
    std::function<void()> onDataChanged;      // called after the API changed data the GUI shows (the refresh signal); empty in tests
    std::vector<std::string> hostNames;       // accepted Host names besides IP addresses and mister.local
    std::function<double()> now;              // seconds; default: a steady clock
    std::string uploadDir;                    // where open uploads keep their state; empty: none is kept
    std::string discCacheDir;                 // the disc artwork of the Disc tab (/media/fat/mister-pat/disc-cache); empty: none is read
    std::string biosCatalog;                  // the BIOS catalog text (BiosCatalogData.h)
    std::string biosBackupDir;                // where a replaced or deleted BIOS file is copied first
    std::string backupRoot;                   // the folder with the GUI's settings files (/media/fat/mister-pat); empty: no settings backup
    std::string backupScript;                 // the script that saves them to a USB drive (Settings -> System)
    std::function<std::string()> backupLists;   // lists that are not in their files (storage::backupLists()); unset: the files are current
    std::string stageDir;                     // the state directory shared with the GUI (/tmp/mister-api): uploads wait there, refresh states are read
};

class LibrarySource;
class PlaylistStore;
class CurationStore;
class MisterFactsSource;
class GuiLink;
class IconSource;
class InstallSource;
class IniSource;
class KeyInput;
class UploadManager;
class BiosService;
class EventHub;

class Api {
public:
    Api(const ApiSettings &settings, std::shared_ptr<StatusSource> status, std::shared_ptr<LibrarySource> library = nullptr, std::shared_ptr<PlayControl> play = nullptr, std::shared_ptr<PlaylistStore> playlists = nullptr);
    // The config can change while the service runs (Allow control, Allow managing games, the token at a new switch-on).
    void setFacts(std::shared_ptr<MisterFactsSource> facts) { facts_ = std::move(facts); }
    void setGui(std::shared_ptr<GuiLink> gui) { gui_ = std::move(gui); }
    void setCuration(std::shared_ptr<CurationStore> curation) { curation_ = std::move(curation); }
    void setInstall(std::shared_ptr<InstallSource> install);
    void setIni(std::shared_ptr<IniSource> ini) { ini_ = std::move(ini); }
    void setKeys(std::shared_ptr<KeyInput> keys) { keys_ = std::move(keys); }
    // Looks at what changed since the last call and tells the open event streams. The service calls it about once a second; it does nothing while no stream is open.
    void pollEvents();
    void setIcons(std::shared_ptr<IconSource> icons) { icons_ = std::move(icons); }
    void setConfig(const ApiConfig &config);
    ApiConfig config() const;
    Response handle(const Request &request);

    static Response problem(int status, const std::string &code, const std::string &title, const std::string &detail = std::string());

private:
    Response info() const;
    Response status() const;
    bool playRoute(const Request &request, Response &out);
    bool playlistRoute(const Request &request, Response &out);
    bool curationRoute(const Request &request, Response &out);
    bool folderRoute(const Request &request, Response &out);
    bool misterRoute(const Request &request, Response &out);
    bool iniRoute(const Request &request, Response &out);
    bool controllerRoute(const Request &request, Response &out);
    bool guiRoute(const Request &request, Response &out);
    bool iconsRoute(const Request &request, Response &out);
    bool discRoute(const std::vector<std::string> &p, const Request &request, Response &out);
    bool installRoute(const Request &request, Response &out);
    bool biosRoute(const std::vector<std::string> &p, const Request &request, Response &out);
    bool gameFilesRoute(const std::vector<std::string> &p, const Request &request, Response &out);
    bool gameDownloadRoute(const std::vector<std::string> &p, const Request &request, Response &out);
    std::shared_ptr<std::atomic<bool>> downloading_ = std::make_shared<std::atomic<bool>>(false);
    bool mayManage(Response &out, bool refuseInKiosk, StatusSnapshot &status);
    bool playlistIconKnown(const std::string &icon) const;
    bool credentialsRoute(const Request &request, const std::vector<std::string> &parts, Response &out);
    // Asks the menu GUI (GuiCall.h) and turns its answer into `out`; refuses with 409 when the GUI is not on screen or does not answer.
    void askGui(const std::string &op, const std::string &argsJson, Response &out, int timeoutMs = 3000);
    // The arcade check's verdicts from the GUI (.mra paths); false with the problem in `error` (no check yet, GUI busy or not showing).
    bool arcadeVerdicts(std::set<std::string> &working, std::set<std::string> &broken, Response &error);
    // The game files and system names of one playlist (the library's random pick narrows to them); false with the problem in `error`.
    bool playlistGames(const std::string &id, std::set<std::string> &paths, std::set<std::string> &systems, Response &error);
    // Allow control (and, when asked, Kiosk mode) for a call that changes something; false with the refusal in `out`.
    bool mayWrite(Response &out, bool refuseInKiosk, StatusSnapshot &status);
    Response mcp(const Request &request);
    Response internal(const std::string &method, const std::string &path, const std::map<std::string, std::string> &query, const std::string &body, const Request &origin);
    Response helpList() const;
    Response helpTopic(const std::string &id) const;
    double now() const;

    ApiSettings settings_;
    std::shared_ptr<StatusSource> source_;
    std::shared_ptr<LibrarySource> library_;
    std::shared_ptr<PlayControl> play_;
    std::shared_ptr<PlaylistStore> playlists_;
    std::shared_ptr<CurationStore> curation_;
    std::shared_ptr<MisterFactsSource> facts_;
    std::shared_ptr<GuiLink> gui_;
    std::shared_ptr<IconSource> icons_;
    std::shared_ptr<InstallSource> install_;
    std::shared_ptr<IniSource> ini_;
    std::shared_ptr<KeyInput> keys_;
    std::mutex keysMutex_;
    std::shared_ptr<BiosService> bios_;
    std::shared_ptr<UploadManager> uploads_;
    std::shared_ptr<EventHub> hub_;
    std::string lastStatus_, lastScan_, lastBackup_, lastLists_, lastUploads_;
    bool scanWas_ = false, backupWas_ = false;
    int pollCount_ = 0;
    mutable std::mutex mutex_;
    ApiConfig config_;
    GuessLimiter limiter_;
};

}  // namespace api
