#include "bridge/RaAnswer.h"
#include "RegionOrder.h"
#include "MainBinary.h"
#include "bridge/PatsGuiScreen.h"
#include "bridge/LineSqueeze.h"

#include "Image.h"
#include "bridge/ImageConvert.h"
#include "DebugLog.h"
#include "Storage.h"
#include "Version.h"
#include "bridge/AppLibraryAdapter.h"
#include "bridge/LookBridge.h"
#include "app/SampleLibrary.h"
#include "bridge/ApiGuiCalls.h"
#include "api/GuiCall.h"
#include "api/JsonWriter.h"
#include "api/LaunchInbox.h"
#include "MiniJson.h"
#include "api/Refresh.h"

#include <arpa/inet.h>
#include <ctime>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/statvfs.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <unistd.h>

#include "Image.h"
#include "UiSounds.h"
#include "SplashImage.h"
#include "ui-framework/kit/Components.h"
#include "ui-framework/render/soft/SoftPainter.h"

namespace {

constexpr float kSplashSeconds = 1.0f;

// The framework's catalog is filled once per run.
void registerStrings() {
    static bool done = false;
    if (done) return;
    done = true;
    ui::registerFrameworkStrings();
    patsgui::registerStrings();
}

// "128GB" / "512MB": the size of a volume, in the unit that fits.
std::string sizeText(double bytes) {
    char text[32];
    if (bytes >= 1e9) std::snprintf(text, sizeof(text), "%.0fGB", bytes / 1e9);
    else std::snprintf(text, sizeof(text), "%.0fMB", bytes / 1e6);
    return text;
}

// The mounted volumes (Classic TopBar::refreshDisks): /media/fat and /media/usbN, read from the mount list (a virtual
// file) and sized with statvfs, which answers from the file system's own counters. "fat" first, then usb0, usb1, ...
std::vector<patsgui::DiskVolume> diskVolumes() {
    std::vector<patsgui::DiskVolume> found;
    std::FILE *mounts = std::fopen("/proc/mounts", "r");
    if (!mounts) return found;
    char line[512];
    while (std::fgets(line, sizeof(line), mounts)) {
        char device[256], point[256];
        if (std::sscanf(line, "%255s %255s", device, point) != 2) continue;
        const std::string path = point;
        std::string name;
        if (path == "/media/fat") name = "fat";
        else if (path.compare(0, 10, "/media/usb") == 0 && path.size() > 10 &&
                 path.find_first_not_of("0123456789", 10) == std::string::npos)
            name = path.substr(7);
        if (name.empty()) continue;
        struct statvfs vfs;
        if (statvfs(path.c_str(), &vfs) != 0 || vfs.f_blocks == 0) continue;
        const double total = double(vfs.f_blocks) * double(vfs.f_frsize);
        const double available = double(vfs.f_bavail) * double(vfs.f_frsize);
        const double used = total - double(vfs.f_bfree) * double(vfs.f_frsize);
        patsgui::DiskVolume volume;
        volume.name = name;
        volume.percentUsed = int(std::lround(used * 100.0 / total));
        volume.size = sizeText(total);
        volume.low = available * 20.0 <= total;   // 5 % or less is left
        found.push_back(volume);
    }
    std::fclose(mounts);
    std::sort(found.begin(), found.end(), [](const patsgui::DiskVolume &a, const patsgui::DiskVolume &b) {
        if (a.name == "fat" || b.name == "fat") return a.name == "fat" && b.name != "fat";
        return std::atoi(a.name.c_str() + 3) < std::atoi(b.name.c_str() + 3);
    });
    return found;
}

// The first IPv4 address that is up and not the loopback, and whether it belongs to a wireless interface ("wl...",
// as Classic's TopBar::refreshNetwork decides); offline when there is none.
void networkState(std::string &address, patsgui::NetworkLink &link) {
    address.clear();
    link = patsgui::NetworkLink::Offline;
    struct ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0) return;
    for (struct ifaddrs *i = list; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        if ((i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP)) continue;
        char buffer[INET_ADDRSTRLEN];
        const auto *sin = reinterpret_cast<const struct sockaddr_in *>(i->ifa_addr);
        if (!inet_ntop(AF_INET, &sin->sin_addr, buffer, sizeof(buffer))) continue;
        address = buffer;
        link = std::strncmp(i->ifa_name, "wl", 2) == 0 ? patsgui::NetworkLink::Wifi : patsgui::NetworkLink::Ethernet;
        break;
    }
    freeifaddrs(list);
}

}  // namespace

PatsGuiScreen::PatsGuiScreen(Context &context, std::function<void()> onClose)
    : context_(context), onClose_(std::move(onClose)) {
    db::Database *database = context_.library.usingSqlite() ? storage::database() : nullptr;
    if (database) skippedFolders_ = db::skippedFolders(*database);
}

void PatsGuiScreen::open(bool atStart) {
    // The adapters made below register what they run (Context::busyProbes). Those of the adapters they replace would point at
    // deleted objects, and the screensaver asks every one of them once the GUI has been idle for a while.
    context_.busyProbes.clear();
    // Fall back to generic sample data when the real library is not ready (nothing scanned yet).
    if (AppLibraryAdapter::ready(context_)) library_.reset(new AppLibraryAdapter(context_));
    else library_.reset(new patsgui::SampleLibrary());
    library_->refresh();
    services_.reset(new patsgui::Services{*library_});
    AdapterEnv adapterEnv{context_, [this] { return theme_.get(); }, [this] { dirty_ = true; }};
    settingsAdapters_.reset(new SettingsAdapters(adapterEnv));
    services_->settings = &settingsAdapters_->services();
    // The achievements of a game in the Game options come from the RetroAchievements adapter, asked through the library.
    if (auto *adapter = dynamic_cast<AppLibraryAdapter *>(library_.get()))
        adapter->setAchievements(settingsAdapters_->services().retroAchievementsService);
    noticeSerial_ = context_.messageSerial;   // what Classic said before the GUI opened is not shown again
    state_ = patsgui::State();
    state_.useStartTab = true;   // Settings > Interface > Start tab (Classic: App::init); falls back to Home for a hidden tab
    patsgui::attach(state_, *services_);
    drawnRevision_ = library_->revision();
    drawnSerial_ = library_->previewFrameSerial();
    previewDirty_ = false;
    stats_ = PreviewStats();
    if (frame_) frame_->invalidate();
    splash_ = !atStart;
    splashSeconds_ = 0.0f;
    lastMinute_ = -1;
    firstRunSeen_ = false;
    sampleHinted_ = false;
    dirty_ = true;
}

void PatsGuiScreen::startFirstRun() {
    firstRunSeen_ = patsgui::startFirstRun(state_);
    dirty_ = true;
}

void PatsGuiScreen::startMigration() {
    firstRunSeen_ = patsgui::startMigration(state_);
    dirty_ = true;
}

void PatsGuiScreen::refreshSystemValues() {
    const std::time_t now = std::time(nullptr);
    std::tm local;
    localtime_r(&now, &local);
    char clock[16], date[48];
    // Classic's TopBar::refreshClock(): the Time format setting (24-hour "09:05", 12-hour "9:05 PM") and the date line
    // "Monday, 23. November" (English names, no locale). The zone is the process TZ that Preferences::applyTimeZone() sets.
    static const char *const kWeekdays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August",
                                          "September", "October", "November", "December"};
    lastUse24_ = context_.preferences.use24HourClock();
    lastZone_ = context_.preferences.timeZone();
    if (lastUse24_) {
        std::snprintf(clock, sizeof(clock), "%02d:%02d", local.tm_hour, local.tm_min);
    } else {
        std::strftime(clock, sizeof(clock), "%I:%M %p", &local);
        if (clock[0] == '0') std::memmove(clock, clock + 1, std::strlen(clock));   // "09:05 PM" -> "9:05 PM"
    }
    std::snprintf(date, sizeof(date), "%s, %d. %s", kWeekdays[local.tm_wday % 7], local.tm_mday, kMonths[local.tm_mon % 12]);
    values_.clock = clock;
    values_.date = date;
    values_.disks = diskVolumes();
    if (mainStamp_.empty()) {
        mainStamp_ = MainBinary::stampOf(MainBinary::Paths().installed());
        if (mainStamp_.empty()) mainStamp_ = "-";
    }
    values_.version = std::string(kDisplayVersion) + (mainStamp_ == "-" ? std::string() : " (" + mainStamp_ + ")");
    networkState(values_.address, values_.link);
    lastMinute_ = local.tm_min;
}

void PatsGuiScreen::ensureResources(int width, int height) {
    half_ = height <= lines240::kMaxFramebufferLines;
    const int fbHeight = height, fbWidth = width;
    int designHeight = height;   // what the sizes in design pixels are scaled to
    if (half_) {
        // A 15 kHz screen: the GUI is laid out for twice the lines and squeezed afterwards, inside a safe area (a CRT hides some of its edges).
        designHeight = height * 2;
        width -= 2 * lines240::kSafeX;
        height = designHeight - lines240::kSafeY;
    }
    if (canvas_ && canvas_->width() == width && canvas_->height() == height) return;
    registerStrings();
    regular_.reset(new ui::Font());
    bold_.reset(new ui::Font());
    theme_.reset(new ui::Theme(width, designHeight));
    // The settings the user has saved (also from the last run) apply from the first frame; the fonts are the
    // GUI's own files (Space Grotesk when enabled and installed), as in Classic.
    appliedLook_ = classicLook(context_);
    patsgui::applyLook(*theme_, appliedLook_);
    patsgui::applyLookFonts(*regular_, *bold_, appliedLook_);
    canvas_.reset(new ui::Canvas(width, height));
    out_.reset(half_ ? new ui::Canvas(fbWidth, fbHeight) : nullptr);
    frame_.reset(new ui::RetainedFrame(width, height, *regular_, *bold_));
    // The real application icon, decoded like the Classic splash does and copied into a framework image.
    ui::ImagePtr logo;
    const char *tempPath = "/tmp/mister-pat-splash-ui.jpg";
    if (FILE *out = std::fopen(tempPath, "wb")) {
        std::fwrite(splash_image::kData, 1, splash_image::kSize, out);
        std::fclose(out);
        if (ImagePtr decoded = Image::load(tempPath)) logo = toUiImage(*decoded);
        unlink(tempPath);
    }
    assets_ = patsgui::makeAssets(*theme_, logo);
    refreshSystemValues();
    dirty_ = true;
}

void PatsGuiScreen::syncLook() {
    if (!theme_ || !regular_ || !bold_) return;   // ensureResources() applies the look when it creates them
    const patsgui::LookSettings look = classicLook(context_);
    if (look == appliedLook_) return;
    if (!look.sameTheme(appliedLook_)) patsgui::applyLook(*theme_, look);
    if (!look.sameFonts(appliedLook_)) patsgui::applyLookFonts(*regular_, *bold_, look);
    appliedLook_ = look;
    if (frame_) frame_->invalidate();   // a new look or font changes what unchanged draw calls paint
    dirty_ = true;
}

// What the API service asks the GUI (api/GuiCall.h): one operation per call, answered with a status and a JSON body.
void PatsGuiScreen::answerApiCalls() {
    auto *adapter = dynamic_cast<AppLibraryAdapter *>(library_.get());
    for (const api::GuiCallRequest &call : api::takeGuiCalls(api::kInboxDir)) {
        int status = 404;
        std::string body = "{\"type\":\"about:blank\",\"title\":\"The GUI does not know this\",\"status\":404,\"code\":\"not_found\"}";
        JsonValue args;
        std::string error;
        const bool parsed = parseJson(call.args, args, error);
        if (call.op == "achievements" && adapter && parsed) {
            patsgui::GameRef ref;
            ref.system = args["system"].asString();
            ref.id = args["game"].asString();
            if (args["refresh"].boolean) adapter->refreshGameAchievements(ref, args["version"].asString());
            const patsgui::RaGameProgress progress = adapter->gameAchievements(ref, args["version"].asString());
            using Phase = patsgui::RaGameProgress::Phase;
            api::JsonWriter j;
            j.beginObject().key("phase").value(progress.phase == Phase::Working ? "searching" : progress.phase == Phase::Ready ? "ready"
                                                  : progress.phase == Phase::NoSet ? "notFound" : progress.phase == Phase::Failed ? "failed" : "unsupported");
            if (progress.phase == Phase::Ready) apigui::writeAchievements(j, progress);
            j.endObject();
            status = 200;
            body = j.str();
        }
        else if (call.op == "boxart.set" && adapter && parsed) {   // the API's upload: the service staged a picture file
            const std::string file = args["file"].asString();
            if (file.compare(0, 5, "/tmp/") != 0 || file.find("..") != std::string::npos) {
                body = "{\"type\":\"about:blank\",\"title\":\"The picture is not where the service puts it\",\"status\":400,\"code\":\"invalid_request\"}";
                status = 400;
            } else {
                patsgui::GameRef ref;
                ref.system = args["system"].asString();
                ref.id = args["game"].asString();
                if (adapter->setBoxartFromFile(ref, file)) {
                    body = "{\"saved\":true}";
                    status = 200;
                    dirty_ = true;
                } else {
                    body = "{\"type\":\"about:blank\",\"title\":\"The picture could not be used as box art\",\"detail\":\"It is not a picture the GUI can read, or the card cannot take it.\",\"status\":422,\"code\":\"unusable_picture\"}";
                    status = 422;
                }
            }
        }
        else if (call.op == "profile") {
            status = apigui::profileGet(settingsAdapters_ ? settingsAdapters_->services().retroAchievementsService : nullptr, body);
        }
        else if (call.op.compare(0, 11, "credentials") == 0 && parsed) {
            patsgui::RetroAchievementsService *ra = settingsAdapters_ ? settingsAdapters_->services().retroAchievementsService : nullptr;
            const std::string provider = args["provider"].asString();
            if (call.op == "credentials.list") status = apigui::credentialsList(context_, ra, body);
            else if (call.op == "credentials.put") status = apigui::credentialsPut(context_, ra, provider, call.args, body);
            else if (call.op == "credentials.delete") status = apigui::credentialsDelete(context_, ra, provider, body);
            else if (call.op == "credentials.check") status = apigui::credentialCheckGet(context_, ra, provider, body);
            else if (call.op == "credentials.checkstart") status = apigui::credentialCheckStart(context_, ra, provider, body);
        }
        else if (call.op.compare(0, 4, "job.") == 0 && parsed) {
            patsgui::LibraryService *service = settingsAdapters_ ? settingsAdapters_->services().libraryService : nullptr;
            const std::string job = args["job"].asString();
            if (call.op == "job.get") status = apigui::jobGet(service, job, body);
            else if (call.op == "job.start" && refreshJob_.running())
                body = "{\"type\":\"about:blank\",\"title\":\"A game is being refreshed\",\"status\":409,\"code\":\"busy\"}", status = 409;
            else if (call.op == "job.start") { status = apigui::jobStart(service, job, call.args, body); apiJobsWatch_ = true; }
            else if (call.op == "job.cancel") status = apigui::jobCancel(service, job, body);
        }
        else if (call.op.compare(0, 8, "folders.") == 0 && parsed) {
            patsgui::LibraryService *service = settingsAdapters_ ? settingsAdapters_->services().libraryService : nullptr;
            if (call.op == "folders.get") status = apigui::gameFoldersGet(service, body);
            else if (call.op == "folders.put") status = apigui::gameFoldersPut(service, call.args, body);
        }
        else if (call.op == "refresh.start" && adapter && parsed) {
            patsgui::LibraryService *service = settingsAdapters_ ? settingsAdapters_->services().libraryService : nullptr;
            status = refreshJob_.start(context_, *adapter, apigui::jobsRunning(service) || matchJob_.running(), args, body);
        }
        else if (call.op == "matches.start" && adapter && parsed) {
            patsgui::LibraryService *service = settingsAdapters_ ? settingsAdapters_->services().libraryService : nullptr;
            status = matchJob_.start(context_, *adapter, apigui::jobsRunning(service) || refreshJob_.running(), args, body);
        }
        else if (call.op == "arcade.verdicts") status = apigui::arcadeVerdicts(library_.get(), body);
        else if (call.op.compare(0, 5, "disc.") == 0 && parsed) {
            if (call.op == "disc.get") status = apigui::discGet(library_.get(), body);
            else if (call.op == "disc.start") status = apigui::discStart(library_.get(), body);
            else if (call.op == "disc.backup.get") status = apigui::discBackupGet(library_.get(), body);
            else if (call.op == "disc.backup.start") status = apigui::discBackupStart(library_.get(), call.args, body);
            else if (call.op == "disc.backup.cancel") status = apigui::discBackupCancel(library_.get(), body);
        }
        else if (call.op == "update.get") status = apigui::updateGet(context_, body);
        else if (call.op == "update.check") status = apigui::updateCheck(context_, body);
        else if (call.op == "update.install") status = apigui::updateInstall(context_, body);
        else if (call.op == "update.cancel") status = apigui::updateCancel(context_, body);
        else if (call.op == "settings.get") status = apigui::settingsGet(context_, settingsAdapters_ ? &settingsAdapters_->services() : nullptr, body);
        else if (call.op == "backup.restore") {
            bool changed = false;
            status = apigui::backupRestore(context_, call.args, body, changed);
            if (changed) { if (library_) library_->refresh(); dirty_ = true; }
        }
        else if (call.op == "sources.get") status = apigui::sourcesGet(settingsAdapters_ ? &settingsAdapters_->services() : nullptr, body);
        else if (call.op == "sources.put" && parsed) {
            bool changed = false;
            status = apigui::sourcesPut(settingsAdapters_ ? &settingsAdapters_->services() : nullptr, call.args, body, changed);
            if (changed) dirty_ = true;
        }
        else if (call.op == "settings.patch" && parsed) {
            bool changed = false;
            status = apigui::settingsPatch(context_, settingsAdapters_ ? &settingsAdapters_->services() : nullptr, call.args, body, changed);
            if (changed) dirty_ = true;
        }
        api::writeGuiReply(api::kInboxDir, call.id, status, body);
    }
}

void PatsGuiScreen::update(float deltaSeconds) {
    if (input_.start != 0) logInputStats(false);
    // A game started through the API (docs/API.md): the service leaves a request, the GUI starts the game as if it had been chosen here (the
    // RetroAchievements core, MSU-1 cheats, Recently played and the hand-over of the screen are all part of that) and answers.
    inboxSeconds_ += deltaSeconds;
    if (inboxSeconds_ >= 0.4f) {
        inboxSeconds_ = 0.0f;
        // The API changed a list the GUI shows (a favorite, a playlist): read the files again and show the views anew.
        if (api::refreshChanged(api::kInboxDir, refreshSeen_)) {
            context_.favorites.load();
            context_.history.load();
            context_.playlists.load();
            // Games renamed, merged or split (docs/CURATION.md): the lists are built anew.
            db::Database *database = context_.library.usingSqlite() ? storage::database() : nullptr;
            if (database && db::curationSeq(*database) != curationSeq_) {
                curationSeq_ = db::curationSeq(*database);
                context_.library.dropGames();
                ++context_.libraryRevision;
            }
            // Folders left out or taken back (U22): the systems and their counts are read again.
            if (database && db::skippedFolders(*database) != skippedFolders_) {
                skippedFolders_ = db::skippedFolders(*database);
                context_.library.load();
                ++context_.libraryRevision;
            }
            if (library_) library_->refresh();
            dirty_ = true;
        }
        if (api::hasGuiCalls(api::kInboxDir)) answerApiCalls();
        if (matchJob_.running()) matchJob_.step(context_);
        if (refreshJob_.running()) {
            auto *adapter = dynamic_cast<AppLibraryAdapter *>(library_.get());
            if (adapter && refreshJob_.step(context_, *adapter)) dirty_ = true;
        }
        if (apiJobsWatch_ && settingsAdapters_) {
            // The end of a scan or a job is handled in the service's update() (it reloads the game list); nobody calls it while another tab is shown.
            patsgui::LibraryService *service = settingsAdapters_->services().libraryService;
            if (service) service->update(0.4f);
            if (!apigui::jobsRunning(service)) { apiJobsWatch_ = false; if (library_) library_->refresh(); dirty_ = true; }
        }
        if (api::hasLaunchRequest(api::kInboxDir)) {
            api::LaunchRequest request;
            auto *adapter = dynamic_cast<AppLibraryAdapter *>(library_.get());
            if (adapter && !context_.standDown && api::takeLaunchRequest(api::kInboxDir, request)) {
                patsgui::GameRef ref;
                ref.system = request.system;
                ref.id = request.game;
                const patsgui::LaunchResult launched = adapter->launch(ref, request.version);
                api::LaunchResult answer;
                answer.kind = launched.status == patsgui::LaunchStatus::Started ? api::LaunchResult::Started
                              : launched.status == patsgui::LaunchStatus::NeedsVersion ? api::LaunchResult::NeedsVersion : api::LaunchResult::Failed;
                answer.error = launched.error;
                api::writeLaunchResult(api::kInboxDir, request.id, answer);
                DebugLog::info("api: launch of " + request.title + (launched.status == patsgui::LaunchStatus::Started ? " started" : " failed"));
                dirty_ = true;
            }
        }
    }
    // The first-start guide ended (not because the GUI closes): the library it built replaces the sample data the screen was opened
    // with (open() chooses the real library when it is ready), and the user lands on the start tab without a second splash.
    if (firstRunSeen_ && !patsgui::firstRunActive(state_)) {
        firstRunSeen_ = false;
        open(true);
    }
    if (!databaseSaid_ && !splash_ && storage::databaseUnavailable()) {
        databaseSaid_ = true;
        state_.notice.toast(ui::Text::data("Database cannot be opened. Showing your files."), ui::Tone::Warning, 15.0f);
        dirty_ = true;
    }
    // The screen was opened with sample data (nothing scanned yet) and a scan has built the library since: the real games show after the next start.
    if (!sampleHinted_ && !splash_ && library_ && !dynamic_cast<AppLibraryAdapter *>(library_.get()) && AppLibraryAdapter::ready(context_)) {
        sampleHinted_ = true;
        state_.notice.toast(ui::Text::data("Your game list is ready. Restart the MiSTer to see your games."), ui::Tone::Done, 10.0f);
        dirty_ = true;
    }
    syncLook();
    // Every Classic notify() (an App-level task finishing, a service the new GUI's pages started) is a toast here:
    // the Classic bottom bar that draws them is not shown while the new GUI owns the screen.
    if (context_.messageSerial != noticeSerial_) {
        noticeSerial_ = context_.messageSerial;
        if (context_.messageTimer > 0.0f && !context_.message.empty()) {
            state_.notice.toast(ui::Text::data(context_.message));
            dirty_ = true;
        }
    }
    // Progress of the X / B holds, for the shell's bottom bar. The App only lets a hold run while the
    // active tab gave a key for it (favoritePath / removablePath above).
    {
        const TabDisplay pref = context_.preferences.tabDisplay();
        const ui::TabDisplay wanted = pref == TabDisplay::Icons ? ui::TabDisplay::Icons
                                      : pref == TabDisplay::Both ? ui::TabDisplay::Both : ui::TabDisplay::Names;
        if (wanted != state_.tabDisplay) {
            state_.tabDisplay = wanted;
            dirty_ = true;
        }
    }
    if (context_.input && !splash_) {
        const float fav = context_.input->favoriteHoldActive() && !patsgui::favoriteKey(state_).empty()
                              ? context_.input->favoriteHoldProgress() : 0.0f;
        const float rem = context_.input->removeHoldActive() && !patsgui::removeKey(state_).empty()
                              ? context_.input->removeHoldProgress() : 0.0f;
        if (fav != state_.favoriteHold || rem != state_.removeHold) {
            state_.favoriteHold = fav;
            state_.removeHold = rem;
            dirty_ = true;
        }
    }
    if (library_) {
        // The Disc tab watches the drive every frame while it is the active tab (the Classic screen polls
        // in its update()); the library only polls and requests artwork for what a tab asked about.
        if (state_.tab == patsgui::Tab::Disc && !splash_) library_->disc();
        library_->update(deltaSeconds);
        if (library_->revision() != drawnRevision_) {
            drawnRevision_ = library_->revision();
            dirty_ = true;
        }
        // A new video frame alone is not a redraw of the screen: renderFull() repaints just the picture.
        if (library_->previewFrameSerial() != drawnSerial_) previewDirty_ = true;
        if (patsgui::update(state_, deltaSeconds)) dirty_ = true;
    }
    if (splash_) {
        splashSeconds_ += deltaSeconds;
        // The splash stays until the console icons are in memory (the library decodes them meanwhile), so the Systems tab has them at once.
        if (splashSeconds_ >= kSplashSeconds && (!library_ || library_->ready())) {
            splash_ = false;
            DebugLog::info("boot: splash over after " + std::to_string(int(splashSeconds_ * 1000.0f)) + " ms");
            patsgui::playStartSound(state_);   // Classic: after the splash; plays only when this GUI owns the sounds (it does not while hosted by App)
        }
        dirty_ = true;
        return;
    }
    // The clock changes once a minute, at once when the Time format or the time zone changes (Classic: TopBar::update
    // refreshes when the format preference differs); nothing else moves on its own.
    const std::time_t now = std::time(nullptr);
    std::tm local;
    localtime_r(&now, &local);
    if (local.tm_min != lastMinute_ || context_.preferences.use24HourClock() != lastUse24_ ||
        context_.preferences.timeZone() != lastZone_) {
        refreshSystemValues();
        networkTimer_ = values_.link == patsgui::NetworkLink::Offline ? 3.0f : 10.0f;
        diskTimer_ = 30.0f;
        dirty_ = true;
    }
    // Classic (TopBar::update): the network every 10 s, the drives every 30 s. Offline: every 3 s, so the address shows up soon after it exists.
    networkTimer_ -= deltaSeconds;
    if (networkTimer_ <= 0.0f) {
        std::string address;
        patsgui::NetworkLink link;
        networkState(address, link);
        if (address != values_.address || link != values_.link) {
            values_.address = address;
            values_.link = link;
            dirty_ = true;
        }
        networkTimer_ = link == patsgui::NetworkLink::Offline ? 3.0f : 10.0f;
    }
    // The network came up after the GUI (half a minute after power-on). Seen here, whichever of the two looks above found it.
    const int online = values_.link != patsgui::NetworkLink::Offline ? 1 : 0;
    if (online == 1 && online_ == 0) {
        // A profile that failed for lack of the network is asked for once now, not on a timer. refreshProfile does nothing without a key,
        // while a request is out, or when the saved answer is fresh.
        if (settingsAdapters_)
            if (patsgui::RetroAchievementsService *ra = settingsAdapters_->services().retroAchievementsService) ra->refreshProfile(false);
        // A CRT shows no network line (240p) or a small one: say it (bottom right).
        if (state_.compact) {
            state_.notice.toast(ui::Text::key("nav.network.connected"));
            dirty_ = true;
        }
    }
    online_ = online;
    // Developer mode (hidden): CPU and RAM use in the footer, sampled every 2 s from /proc (no storage access).
    patsgui::DeveloperService *dev = settingsAdapters_ ? patsgui::usable(settingsAdapters_->services().developerService) : nullptr;
    if (dev && dev->developerMode()) {
        usageTimer_ -= deltaSeconds;
        if (usageTimer_ <= 0.0f) {
            ResourceUsage::Sample u;
            if (usage_.sample(u) && (u.cpuPercent != values_.cpuPercent || u.ramPercent != values_.ramPercent || u.ramUsedMb != values_.ramUsedMb)) {
                values_.cpuPercent = u.cpuPercent;
                values_.ramPercent = u.ramPercent;
                values_.ramUsedMb = u.ramUsedMb;
                values_.ramTotalMb = u.ramTotalMb;
                dirty_ = true;
            }
            usageTimer_ = 2.0f;
        }
    } else if (values_.cpuPercent >= 0) {
        values_.cpuPercent = values_.ramPercent = -1;
        dirty_ = true;
    }
    diskTimer_ -= deltaSeconds;
    if (diskTimer_ <= 0.0f) {
        std::vector<patsgui::DiskVolume> disks = diskVolumes();
        bool same = disks.size() == values_.disks.size();
        for (size_t i = 0; same && i < disks.size(); ++i)
            same = disks[i].name == values_.disks[i].name && disks[i].percentUsed == values_.disks[i].percentUsed && disks[i].low == values_.disks[i].low;
        if (!same) { values_.disks = std::move(disks); dirty_ = true; }
        diskTimer_ = 30.0f;
    }
}

namespace {
double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

void PatsGuiScreen::notePresent(double milliseconds) {
    if (input_.start != 0) {
        const double now = nowSeconds();
        ++input_.presents;
        input_.presentMs += milliseconds;
        input_.presentMax = std::max(input_.presentMax, milliseconds);
        for (double stamp : inFlight_) {
            const double latency = (now - stamp) * 1000.0;
            ++input_.latencies;
            input_.latencySum += latency;
            input_.latencyMax = std::max(input_.latencyMax, latency);
        }
    }
    inFlight_.clear();
    if (stats_.start == 0) return;
    ++stats_.presents;
    stats_.presentMs += milliseconds;
}

// One line per ~5 s window that saw key presses: how many redraws they caused, what a frame cost in its three steps, what
// App's present cost, how long a key took from handle() to the presented frame, and what the sound calls cost the frame loop.
void PatsGuiScreen::logInputStats(bool force) {
    if (input_.start == 0) return;
    const double span = nowSeconds() - input_.start;
    if (span < 5.0 && !force) return;
    const UiSounds::Stats sounds = UiSounds::takeStats();
    auto avg = [](double sum, int n) { return n ? sum / n : 0.0; };
    char line[480];
    std::snprintf(line, sizeof(line),
                  "pats-gui input: %d keys, %d redraws (%d whole screen, repainted %.1f %% of the screen on average); "
                  "draw %.2f/%.2f ms avg/max, paint %.2f/%.2f, copy %.2f/%.2f, present %.2f/%.2f (%d); "
                  "key to screen %.1f/%.1f ms avg/max (%d); sounds %d calls %.2f ms in calls (max %.2f), %d dropped; window %.1f s",
                  input_.keys, input_.frames, input_.fullFrames,
                  input_.frames ? 100.0 * input_.dirtyPixels / input_.frames / (double(canvas_ ? canvas_->width() : 1) * (canvas_ ? canvas_->height() : 1)) : 0.0,
                  avg(input_.recordMs, input_.frames), input_.recordMax, avg(input_.paintMs, input_.frames), input_.paintMax,
                  avg(input_.copyMs, input_.frames), input_.copyMax, avg(input_.presentMs, input_.presents), input_.presentMax,
                  input_.presents, avg(input_.latencySum, input_.latencies), input_.latencyMax, input_.latencies,
                  sounds.calls, sounds.totalMs, sounds.maxMs, sounds.dropped, span);
    DebugLog::info(line);
    input_ = InputStats();
}

// One line every ~5 s while a video plays: the frames shown per second and what a frame costs.
void PatsGuiScreen::logPreviewStats() {
    const double now = nowSeconds();
    if (stats_.start == 0) { stats_.start = now; return; }
    const double span = now - stats_.start;
    if (span < 5.0) return;
    if (stats_.partial + stats_.full > 0) {
        char line[256];
        std::snprintf(line, sizeof(line),
                      "pats-gui video: %.1f frames/s shown; partial redraw+copy %.2f ms avg (%d), present %.2f ms avg (%d); "
                      "full redraws %d (%.1f ms avg); window %.1f s",
                      (stats_.partial + stats_.full) / span, stats_.partial ? stats_.partialMs / stats_.partial : 0.0,
                      stats_.partial, stats_.presents ? stats_.presentMs / stats_.presents : 0.0, stats_.presents,
                      stats_.full, stats_.full ? stats_.fullMs / stats_.full : 0.0, span);
        DebugLog::info(line);
    }
    stats_ = PreviewStats();
    stats_.start = now;
}

const std::vector<ui::Rect> &PatsGuiScreen::paintFrame(bool everything) {
    if (everything) frame_->invalidate();
    const double t0 = nowSeconds();
    frame_->begin();
    if (splash_) {
        ui::drawSplash(*frame_, *theme_, assets_.logo.get(), std::min(1.0f, splashSeconds_ / kSplashSeconds), std::string());
    } else {
        const ui::ShellSpec shell = patsgui::shellFor(state_, values_, assets_);
        const ui::Rect content = ui::drawShell(*frame_, *theme_, shell);
        patsgui::drawTab(*frame_, *theme_, state_, content);
        patsgui::drawOverlays(*frame_, *theme_, state_, shell);
    }
    const double t1 = nowSeconds();
    const std::vector<ui::Rect> &damage = frame_->commit(*canvas_);
    const double t2 = nowSeconds();
    if (input_.start != 0) {
        ++input_.frames;
        if (frame_->stats().full) ++input_.fullFrames;
        input_.dirtyPixels += double(frame_->stats().dirtyPixels);
        input_.recordMs += (t1 - t0) * 1000.0;
        input_.recordMax = std::max(input_.recordMax, (t1 - t0) * 1000.0);
        input_.paintMs += (t2 - t1) * 1000.0;
        input_.paintMax = std::max(input_.paintMax, (t2 - t1) * 1000.0);
    }
    return damage;
}

ui::Rect PatsGuiScreen::halve(const ui::Rect &logical) { return lines240::squeeze(*canvas_, *out_, logical, halfBuf_); }

PatsGuiScreen::Presentation PatsGuiScreen::renderFull(int width, int height, bool fullRedraw,
                                                      std::vector<ui::Rect> &regions) {
    const Presentation what = renderLogical(width, height, fullRedraw, regions);
    if (!half_ || !out_ || what == Presentation::None) return what;
    if (what == Presentation::Whole) {
        out_->fillRect(out_->bounds(), ui::Color::rgb(0x000000));
        halve(canvas_->bounds());
        regions.clear();
    } else {
        for (ui::Rect &r : regions) r = halve(r);
    }
    return what;
}

PatsGuiScreen::Presentation PatsGuiScreen::renderLogical(int width, int height, bool fullRedraw,
                                                         std::vector<ui::Rect> &regions) {
    regions.clear();
    if (patsgui::systemRegion() != regions::primary()) {   // the systems are called by the first region of the settings
        patsgui::systemRegion() = regions::primary();
        dirty_ = true;
        fullRedraw = true;
    }
    {   // Compact display (CRT.md prototype): chosen by the framebuffer, the way Auto will: a screen of 600 lines or less.
        // Before ensureResources(): the tab icons are made at a size that depends on it.
        const bool compact = height <= 600;
        patsgui::compactTabIconPx() = height <= lines240::kMaxFramebufferLines ? 32 : 16;
        if (compact != state_.compact || compact != patsgui::compactDisplay()) {
            state_.compact = compact;
            patsgui::compactDisplay() = compact;
            dirty_ = true;
            fullRedraw = true;
        }
    }
    ensureResources(width, height);
    if (theme_) theme_->setCompact(patsgui::compactDisplay(), half_ ? lines240::kFontFactor : ui::Theme::kCompactFontFactor);
    if (!dirty_ && !fullRedraw && !previewDirty_) return Presentation::None;

    ui::SoftPainter painter(*canvas_, *regular_, *bold_);
    const double begin = nowSeconds();
    // Only the video moved: repaint its picture on the last full frame and copy just that rectangle.
    if (!dirty_ && !fullRedraw && !splash_ && library_) {
        ui::Rect damage;
        if (patsgui::redrawPreview(state_, painter, *theme_, damage)) {
            regions.push_back(damage);
            drawnSerial_ = library_->previewFrameSerial();
            previewDirty_ = false;
            ++stats_.partial;
            stats_.partialMs += (nowSeconds() - begin) * 1000.0;
            logPreviewStats();
            return Presentation::Regions;
        }
    }
    // Everything else: the display list is rebuilt and only the tiles whose draw calls changed are repainted and copied.
    // The flag is cleared BEFORE painting: a worker thread (a picture or an answer arrived: AdapterEnv::invalidate) that sets it while the frame
    // is painted asks for the next frame. Cleared after painting, that request was lost, and a picture that had just arrived stayed unseen.
    dirty_ = false;
    std::vector<ui::Rect> changed = paintFrame(fullRedraw);
    // The video picture is drawn outside the display list (it changes without the page changing): when a new frame is
    // waiting, paint it on top of the repainted tiles; if that is not possible (a toast over it), repaint everything.
    if (previewDirty_ && !splash_ && library_) {
        ui::Rect video;
        if (patsgui::redrawPreview(state_, painter, *theme_, video)) changed.push_back(video);
        else changed = paintFrame(true);
    }
    // The picture is the framework canvas itself; what changed is handed to the host, which copies just that to the framebuffer.
    if (!fullRedraw) regions = changed;
    if (input_.start != 0) inFlight_.insert(inFlight_.end(), keyStamps_.begin(), keyStamps_.end());
    keyStamps_.clear();
    if (library_) {
        drawnSerial_ = library_->previewFrameSerial();
        if (previewDirty_ && library_->preview().playing) {   // a frame shown for a video frame
            ++stats_.full;
            stats_.fullMs += (nowSeconds() - begin) * 1000.0;
        }
        previewDirty_ = false;
        if (library_->preview().playing) logPreviewStats();
        else stats_ = PreviewStats();
    }
    return fullRedraw ? Presentation::Whole : Presentation::Regions;
}

namespace {
// For the developer mode's log. A typed character is only "text": passwords and keys are typed with the same actions.
const char *actionName(Action action) {
    static const char *const names[] = {"None", "Up", "Down", "Left", "Right", "Confirm", "Start", "Back", "Select", "MenuChord", "X",
                                        "ToggleFavorite", "RemoveRecent", "CycleView", "TabPrev", "TabNext", "JumpPrev", "JumpNext",
                                        "Profile", "Quit", "Search", "Delete"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(Action::Delete) + 1, "a name for every action");
    char typed;
    int tab;
    if (isTextAction(action, typed)) return "text";
    if (isTabAction(action, tab)) return "tab number";
    return size_t(action) < sizeof(names) / sizeof(names[0]) ? names[size_t(action)] : "?";
}
const char *tabName(patsgui::Tab tab) {
    static const char *const names[] = {"Disc", "Home", "Favorites", "Playlists", "Systems", "Arcade", "Games", "Settings", "Profile"};
    static_assert(sizeof(names) / sizeof(names[0]) == size_t(patsgui::Tab::Count), "a name for every tab");
    return names[size_t(tab)];
}
}  // namespace

void PatsGuiScreen::handle(Action action) {
    if (splash_) return;   // the splash is not interactive; Back works once the shell is up
    {   // latency probe: stamped here, closed in notePresent() when the frame that shows the result is on the framebuffer
        if (input_.start == 0) input_.start = nowSeconds();
        ++input_.keys;
        if (keyStamps_.size() < 16) keyStamps_.push_back(nowSeconds());
    }
    // Developer mode: every input with where it went, so that a crash can be told from what was done before it.
    patsgui::DeveloperService *dev = settingsAdapters_ ? patsgui::usable(settingsAdapters_->services().developerService) : nullptr;
    const bool trace = dev && dev->developerMode();
    const patsgui::Tab tabBefore = state_.tab;
    if (trace)
        DebugLog::info(std::string("dev: input ") + actionName(action) + " on " + tabName(tabBefore) +
                       (patsgui::firstRunActive(state_) ? " (first run or library update)" : ""));
    patsgui::Event event;
    switch (action) {
        case Action::TabPrev: event = patsgui::Event::TabPrev; break;
        case Action::TabNext: event = patsgui::Event::TabNext; break;
        case Action::Profile: event = patsgui::Event::Profile; break;
        case Action::Up:      event = patsgui::Event::Up; break;
        case Action::Down:    event = patsgui::Event::Down; break;
        case Action::Left:    event = patsgui::Event::Left; break;
        case Action::Right:   event = patsgui::Event::Right; break;
        case Action::Confirm: event = patsgui::Event::Confirm; break;
        case Action::Back:    event = patsgui::Event::Back; break;
        case Action::ToggleFavorite: event = patsgui::Event::XHold; break;
        case Action::RemoveRecent: event = patsgui::Event::BHold; break;
        case Action::JumpPrev: event = patsgui::Event::LetterPrev; break;
        case Action::JumpNext: event = patsgui::Event::LetterNext; break;
        case Action::CycleView: event = patsgui::Event::Y; break;
        case Action::FaceXPress:
            // The press arrives the moment X goes down. On a game it only starts the 2 s hold (XHold follows),
            // so it is not a short action there; elsewhere (keyboard, nothing focused) it is a plain X.
            if (!patsgui::favoriteKey(state_).empty()) return;
            event = patsgui::Event::X;
            break;
        case Action::Start:   event = patsgui::Event::Start; break;
        case Action::Select:  event = patsgui::Event::Select; break;
        case Action::MenuChord: event = patsgui::Event::MenuChord; break;
        case Action::Search:  event = patsgui::Event::Search; break;
        case Action::Delete:  event = patsgui::Event::X; break;   // Backspace in a keyboard: the delete key of the dialog
        default: {
            int tab;
            if (isTabAction(action, tab)) { event = patsgui::tabNumberEvent(tab); break; }
            char typed;
            if (!isTextAction(action, typed)) return;
            event = patsgui::textEvent(typed);
        }
    }
    const bool close = patsgui::handle(state_, event);
    if (trace && state_.tab != tabBefore) DebugLog::info(std::string("dev: tab ") + tabName(state_.tab));
    if (close) {
        if (onClose_) onClose_();
        return;
    }
    dirty_ = true;
}
