#include "BoxartChooser.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

#include "Artwork.h"
#include "ArtworkIndex.h"
#include "BoxartMisses.h"
#include "DebugLog.h"
#include "Downloader.h"
#include "LibretroIndex.h"
#include "RommClient.h"
#include "MediaScraper.h"
#include "ScreenScraperNames.h"
#include "ScreenScraperService.h"
#include "ScreenScraperSettings.h"
#include "TheGamesDBClient.h"
#include "TheGamesDbBoxart.h"
#include "TheGamesDbPlatforms.h"

namespace {

constexpr int kThumbEdge = 245;          // the grid cover's size: the picker shows no larger picture
constexpr size_t kMaxFromLibretro = 10;
constexpr size_t kMaxFromTheGamesDb = 8;
constexpr size_t kMaxFromScreenScraper = 4;

bool exists(const std::string &path) {
    struct stat info {};
    return stat(path.c_str(), &info) == 0;
}

void makeDirectories(const std::string &path) {
    for (size_t i = 1; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
    mkdir(path.c_str(), 0755);
}

ImagePtr thumbnailOf(const ImagePtr &image) {
    if (!image || !image->valid()) return ImagePtr();
    if (image->width() <= kThumbEdge && image->height() <= kThumbEdge) return image;
    const int w = image->width() >= image->height() ? kThumbEdge : std::max(1, image->width() * kThumbEdge / image->height());
    const int h = image->width() >= image->height() ? std::max(1, image->height() * kThumbEdge / image->width()) : kThumbEdge;
    ImagePtr small = image->scaledTo(w, h);
    return small ? small : image;
}

}  // namespace

BoxartChooser::BoxartChooser(Sources sources) : sources_(std::move(sources)) {}

BoxartChooser::~BoxartChooser() {
    ++generation_;
    cancel_ = true;
    for (int i = 0; i < 250 && running_ > 0; ++i) usleep(20000);   // a worker ends at its next look (a download may take a few seconds)
}

std::string BoxartChooser::regionName(const std::string &code) {
    static const struct { const char *code, *name; } names[] = {
        {"eu", "Europe"}, {"us", "USA"}, {"jp", "Japan"}, {"wor", "World"}, {"fr", "France"}, {"de", "Germany"}, {"uk", "UK"},
        {"ss", "Region-free"}, {"br", "Brazil"}, {"kr", "Korea"}, {"es", "Spain"}, {"it", "Italy"}, {"au", "Australia"}, {"asi", "Asia"}, {"cn", "China"},
    };
    for (const auto &n : names)
        if (code == n.code) return n.name;
    std::string upper = code;
    for (char &c : upper) c = char(toupper((unsigned char)c));
    return upper;
}

std::string BoxartChooser::noteFromName(const std::string &name) {
    std::string note;
    size_t pos = 0;
    while ((pos = name.find('(', pos)) != std::string::npos) {
        const size_t end = name.find(')', pos);
        if (end == std::string::npos) break;
        const std::string part = name.substr(pos + 1, end - pos - 1);
        if (!part.empty()) note += (note.empty() ? "" : ", ") + part;
        pos = end + 1;
    }
    return note;
}

bool BoxartChooser::usable(const std::string &systemKey) const {
    if (!LibretroIndex::platformFor(systemKey).empty()) return true;
    if (sources_.romm && sources_.romm->configured() && access(RommIndex::cacheFile(sources_.rommDirectory, systemKey).c_str(), R_OK) == 0) return true;
    if (sources_.theGamesDb && sources_.theGamesDb->configured() && theGamesDbPlatformName(systemKey)) return true;
    if (sources_.screenScraper && sources_.screenScraperEnabled && sources_.screenScraperEnabled() && ScreenScraperNames::boxartSystemId(systemKey) > 0) {
        const ScreenScraperCredentials c = ScreenScraperSettings::load();
        if (c.hasDeveloper() && c.hasUser()) return true;
    }
    return false;
}

std::string BoxartChooser::tempName() {
    char name[64];
    std::snprintf(name, sizeof(name), "/tmp/mister-pat-choice-%u.img", ++counter_);
    return name;
}

void BoxartChooser::removeFiles() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (Entry &e : entries_)
        if (!e.file.empty()) { unlink(e.file.c_str()); e.file.clear(); }
}

void BoxartChooser::start(const Request &request) {
    cancel();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        request_ = request;
        snapshot_ = Snapshot();
        snapshot_.phase = Phase::Searching;
        entries_.clear();
    }
    cancel_ = false;
    const unsigned generation = ++generation_;
    ++running_;
    std::thread([this, generation, request] { work(generation, request); --running_; }).detach();
}

void BoxartChooser::cancel() {
    ++generation_;   // a running search notices at its next look and adds nothing more
    cancel_ = true;
    removeFiles();
    std::lock_guard<std::mutex> lock(mutex_);
    if (snapshot_.phase == Phase::Searching) snapshot_.phase = Phase::Idle;
    if (save_ != Save::Saving) { snapshot_ = Snapshot(); entries_.clear(); }
}

BoxartChooser::Snapshot BoxartChooser::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return snapshot_;
}

void BoxartChooser::add(unsigned generation, Entry entry) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stale(generation)) { if (!entry.file.empty()) unlink(entry.file.c_str()); return; }
    snapshot_.candidates.push_back(entry.shown);
    ++snapshot_.serial;
    entries_.push_back(std::move(entry));
}

void BoxartChooser::work(unsigned generation, Request request) {
    Downloader downloader;
    std::vector<std::string> asked;
    auto finish = [&](const std::string &error) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stale(generation)) return;
        snapshot_.error = error;
        snapshot_.phase = Phase::Ready;
        ++snapshot_.serial;
    };

    const RommCredentials rommLogin = sources_.romm ? sources_.romm->credentials() : RommCredentials();
    RommIndex rommIndex;
    const bool romm = rommLogin.configured() && rommIndex.load(RommIndex::cacheFile(sources_.rommDirectory, request.systemKey));
    const bool libretro = !LibretroIndex::platformFor(request.systemKey).empty();
    const bool theGamesDb = sources_.theGamesDb && sources_.theGamesDb->configured() && theGamesDbPlatformName(request.systemKey);
    bool screenScraper = false;
    if (sources_.screenScraper && sources_.screenScraperEnabled && sources_.screenScraperEnabled() &&
        (request.refGameId > 0 || ScreenScraperNames::boxartSystemId(request.systemKey) > 0)) {
        const ScreenScraperCredentials c = ScreenScraperSettings::load();
        screenScraper = c.hasDeveloper() && c.hasUser();
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (romm) snapshot_.sources.push_back({"RomM", false, ""});
        if (libretro) snapshot_.sources.push_back({"libretro", false, ""});
        if (theGamesDb) snapshot_.sources.push_back({"TheGamesDB", false, ""});
        if (screenScraper) snapshot_.sources.push_back({"ScreenScraper", false, ""});
        ++snapshot_.serial;
    }
    // A source is done: what it had to say about it going wrong (empty: nothing went wrong, it may simply have had no cover).
    auto report = [&](const char *name, const std::string &problemText) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stale(generation)) return;
        for (Snapshot::SourceState &s : snapshot_.sources)
            if (s.name == name) { s.done = true; s.problem = problemText; }
        ++snapshot_.serial;
    };
    const std::string problems;   // the Failed phase is not used: a search always ends Ready, and each source says what it had to say

    // ---- RomM: the cover of the very file
    if (romm) {
        std::string problem;
        const RommIndex::Entry *entry = rommIndex.find(request.path);
        for (size_t i = 0; !entry && i < request.versions.size(); ++i) entry = rommIndex.find(request.versions[i]);
        if (entry && !entry->cover.empty()) {
            Entry e;
            e.file = tempName();
            int status = 0;
            std::string why;
            const bool got = RommClient::fetchCover(rommLogin, entry->cover, e.file, status, &why) && status == 200;
            ImagePtr image = got ? Image::load(e.file) : nullptr;
            if (image && image->valid()) {
                e.shown.id = "rm" + std::to_string(++counter_);
                e.shown.source = "RomM";
                e.shown.thumb = thumbnailOf(image);
                add(generation, std::move(e));
            } else {
                unlink(e.file.c_str());
                if (status == 401 || status == 403) problem = "RomM did not accept the login";
                else if (status == 0) problem = "RomM could not be reached";
            }
        }
        report("RomM", problem);
        if (stale(generation)) return;
    }

    // ---- libretro: every entry of the cover list that is this title
    std::string lrProblem;
    if (libretro) {
        LibretroIndex index;
        std::vector<std::string> names;
        std::string folder = "Named_Boxarts";
        std::string platform = LibretroIndex::platformFor(request.systemKey);
        bool opened = index.open(platform, downloader, folder, &cancel_, false, true);
        if (opened) names = index.matchAll(request.title, kMaxFromLibretro);
        if (names.empty() && !stale(generation)) {   // the sibling system's set: the same game often exists only there
            const std::string sibling = LibretroIndex::fallbackPlatformFor(request.systemKey);
            LibretroIndex other;
            if (!sibling.empty() && other.open(sibling, downloader, folder, &cancel_, false, true)) {
                names = other.matchAll(request.title, kMaxFromLibretro);
                if (!names.empty()) { index = other; opened = true; }
            }
        }
        if (!opened && names.empty()) lrProblem = "libretro could not be reached";
        for (const std::string &name : names) {
            if (stale(generation)) return;
            const std::string url = index.imageUrl(folder, name);
            if (!Downloader::safeUrl(url)) continue;
            Entry e;
            e.file = tempName();
            if (!downloader.fetch(url, e.file, 25)) { unlink(e.file.c_str()); continue; }
            ImagePtr image = Image::load(e.file);
            if (!image) {   // an alias on the GitHub mirror is a link: a file of a few bytes naming its target
                std::string content;
                {
                    std::ifstream in(e.file, std::ios::binary);
                    char buffer[256];
                    in.read(buffer, sizeof(buffer));
                    content.assign(buffer, size_t(in.gcount()));
                }
                const std::string target = LibretroIndex::aliasTarget(content);
                const std::string next = target.empty() ? std::string() : LibretroIndex::aliasUrl(url, target);
                if (!next.empty() && Downloader::safeUrl(next) && downloader.fetch(next, e.file, 25)) image = Image::load(e.file);
            }
            if (!image || !image->valid()) { unlink(e.file.c_str()); continue; }
            e.shown.id = "lr" + std::to_string(++counter_);
            e.shown.source = "libretro";
            e.shown.note = noteFromName(name);
            e.shown.thumb = thumbnailOf(image);
            add(generation, std::move(e));
        }
    }
    if (libretro) report("libretro", lrProblem);
    if (stale(generation)) return;

    // ---- TheGamesDB: every front cover of the matching entries
    std::string tgProblem;
    if (theGamesDb) {
        std::vector<TheGamesDbBoxart::Cover> covers;
        std::string note;
        const std::string scratch = tempName();
        const TheGamesDbBoxart::Outcome outcome = TheGamesDbBoxart::candidates(downloader, sources_.theGamesDb->apiKey(), request.systemKey, request.title, scratch, covers, note);
        unlink(scratch.c_str());
        const bool tgdbProblem = outcome == TheGamesDbBoxart::Outcome::Failed || outcome == TheGamesDbBoxart::Outcome::LimitReached;
        if (tgdbProblem) tgProblem = note;
        for (size_t i = 0; i < covers.size() && i < kMaxFromTheGamesDb; ++i) {
            if (stale(generation)) return;
            const std::string file = tempName();
            int status = 0;
            if (!downloader.fetchWithStatus(covers[i].thumbUrl, file, status, 30, &cancel_, 4u * 1024u * 1024u, true) || status != 200) { unlink(file.c_str()); continue; }
            ImagePtr image = Image::load(file);
            unlink(file.c_str());
            if (!image || !image->valid()) continue;
            Entry e;
            e.url = covers[i].url;   // the original is fetched only when this one is chosen
            e.shown.id = "tg" + std::to_string(++counter_);
            e.shown.source = "TheGamesDB";
            e.shown.note = covers[i].note;
            e.shown.thumb = thumbnailOf(image);
            add(generation, std::move(e));
        }
    }
    if (theGamesDb) report("TheGamesDB", tgProblem);
    if (stale(generation)) return;

    // ---- ScreenScraper.fr: the regions that have a front cover, one request each
    std::string ssProblem;
    if (screenScraper) {
        ScreenScraperService &service = *sources_.screenScraper;
        const std::string preferred = sources_.screenScraperRegion ? sources_.screenScraperRegion() : std::string();
        // One request, then wait for its answer (the service works on one at a time, at its own pace).
        auto ask = [&](const ScreenScraperService::Request &request, ScreenScraperService::Snapshot &answer) {
            service.request(request);
            const unsigned id = service.snapshot().id;
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(120);
            while (!stale(generation) && std::chrono::steady_clock::now() < until) {
                answer = service.snapshot();
                if (answer.id != id) return false;   // something else used the service
                if (answer.phase == ScreenScraperService::Phase::Ready || answer.phase == ScreenScraperService::Phase::NotAvailable ||
                    answer.phase == ScreenScraperService::Phase::Failed)
                    return true;
                usleep(100000);
            }
            service.cancel();
            return false;
        };
        ScreenScraperService::Request search;
        search.kind = ScreenScraperService::Request::Kind::BoxartRegions;
        search.systemKey = request.systemKey;
        search.systemId = ScreenScraperNames::boxartSystemId(request.systemKey);
        search.searchTitle = ScreenScraperNames::searchTitle(request.title);
        search.titleKey = ScreenScraperNames::titleKey(request.title);
        search.region = preferred;
        search.romName = request.romName;
        search.use({request.refPlatformId, request.refGameId});
        ScreenScraperService::Snapshot answer;
        if (ask(search, answer) && answer.phase == ScreenScraperService::Phase::Ready) {
            for (size_t i = 0; i < answer.regions.size() && i < kMaxFromScreenScraper; ++i) {
                if (stale(generation)) return;
                ScreenScraperService::Request media;
                media.kind = ScreenScraperService::Request::Kind::BoxartMedia;
                media.systemKey = request.systemKey;
                media.systemId = search.systemId;
                media.gameId = answer.gameId;
                media.mediaRegion = answer.regions[i];
                media.outPath = tempName();
                ScreenScraperService::Snapshot got;
                if (!ask(media, got) || got.phase != ScreenScraperService::Phase::Ready) {
                    unlink(media.outPath.c_str());
                    if (got.phase == ScreenScraperService::Phase::Failed && !got.message.empty()) ssProblem = got.message;
                    if (got.phase == ScreenScraperService::Phase::Failed) break;   // a limit or a closed service: no use asking on
                    continue;
                }
                ImagePtr image = Image::load(media.outPath);
                if (!image || !image->valid()) { unlink(media.outPath.c_str()); continue; }
                Entry e;
                e.file = media.outPath;
                e.shown.id = "ss" + std::to_string(++counter_);
                e.shown.source = "ScreenScraper";
                e.shown.note = regionName(answer.regions[i]);
                e.shown.thumb = thumbnailOf(image);
                add(generation, std::move(e));
            }
        } else if (answer.phase == ScreenScraperService::Phase::Failed && !answer.message.empty()) {
            ssProblem = answer.message;
        }
    }
    if (screenScraper) report("ScreenScraper", ssProblem);
    if (stale(generation)) return;
    finish(problems);
}

void BoxartChooser::choose(const std::string &id) {
    Entry chosen;
    Request request;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (save_ == Save::Saving) return;
        bool found = false;
        for (const Entry &e : entries_)
            if (e.shown.id == id) { chosen = e; found = true; break; }
        if (!found) return;
        request = request_;
        save_ = Save::Saving;
        for (Entry &e : entries_)   // the pictures of the others are not needed any more; the chosen one's file goes to the saver
            if (e.shown.id != id && !e.file.empty()) { unlink(e.file.c_str()); e.file.clear(); }
        for (Entry &e : entries_)
            if (e.shown.id == id) e.file.clear();
    }
    ++generation_;   // the search (if it still runs) ends
    cancel_ = true;
    ++running_;
    std::thread([this, chosen, request] { saveWork(chosen, request, generation_.load()); --running_; }).detach();
}

bool BoxartChooser::storeFile(const std::string &file, const std::string &base, const std::string &gamePath) {
    ImagePtr image = Image::load(file);
    const size_t slash = base.find_last_of('/');
    if (!image || !image->valid() || slash == std::string::npos) return false;
    makeDirectories(base.substr(0, slash));
    if (!MediaScraper::storeCover(image, base)) return false;
    ArtworkIndex &index = ArtworkIndex::instance();
    index.noteFile(base + ".jpg");
    index.noteFile(base + "-sm.jpg");
    const ArtworkVariant variants[] = {ArtworkVariant::Home, ArtworkVariant::Grid, ArtworkVariant::Small, ArtworkVariant::Detail, ArtworkVariant::Arcade};
    for (ArtworkVariant v : variants)
        if (exists(base + artworkBounds(v).suffix + ".bmp")) index.noteFile(base + artworkBounds(v).suffix + ".bmp");
    index.persistNow();   // the saved index is what the next start trusts; without this the new cover is "absent" after a restart
    BoxartMisses misses;   // a game with a cover of its own is no longer one without
    misses.load();
    if (misses.find(gamePath)) { misses.remove(gamePath); misses.saveIfChanged(); }
    return true;
}

void BoxartChooser::saveWork(Entry entry, Request request, unsigned) {
    bool ok = false;
    std::string file = entry.file;
    if (file.empty() && !entry.url.empty()) {
        Downloader downloader;
        file = tempName();
        int status = 0;
        if (!downloader.fetchWithStatus(entry.url, file, status, 45, nullptr, 12u * 1024u * 1024u, true) || status != 200) { unlink(file.c_str()); file.clear(); }
    }
    if (!file.empty()) {
        ok = storeFile(file, request.base, request.path);
        unlink(file.c_str());
    }
    DebugLog::info(std::string("box art: ") + (ok ? "saved a different cover for " : "could not save a different cover for ") + request.base);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (Entry &e : entries_) if (!e.file.empty()) { unlink(e.file.c_str()); e.file.clear(); }
        entries_.clear();
        snapshot_ = Snapshot();
        savedPath_ = request.path;
        savedPending_ = ok;
    }
    save_ = ok ? Save::Done : Save::Failed;
}

bool BoxartChooser::takeSaved(std::string &path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!savedPending_) return false;
    savedPending_ = false;
    path = savedPath_;
    return true;
}
