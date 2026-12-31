#include "MraFile.h"
#include "ArtworkIndex.h"
#include "MediaScraper.h"
#include "db/Cache.h"
#include "GameFolders.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "DebugLog.h"
#include "MraFile.h"
#include "RommClient.h"
#include "ScreenScraperNames.h"
#include "ScreenScraperSettings.h"
#include "TheGamesDbBoxart.h"
#include "TheGamesDbPlatforms.h"
#include "Image.h"
#include "GameLibrary.h"
#include "SystemCatalog.h"

namespace {

// /tmp is a RAM disk on a MiSTer, so nothing here ever touches a drive.
const char *kTempImage = "/tmp/mister-pat-scrape.img";
const char *kTempImageSs = "/tmp/mister-pat-scrape-ss.img";

int64_t monotonicMs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

bool statExists(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0;
}

// Asks the in-memory name list first and the file system only when the list cannot judge.
// On exFAT every lookup scans the directory, and one for a file that is not there costs up to
// ~80 ms in a big media folder; the scraper used to make about ten of them per game, which is
// what made a run over an 11,000-game library take hours. Names the scraper writes are added
// to the list by ArtworkIndex::noteFile(), so later checks in the same run stay correct.
bool fileExists(const std::string &path) {
    switch (ArtworkIndex::instance().lookup(path)) {
    case ArtworkIndex::Presence::Present: return true;
    case ArtworkIndex::Presence::Absent: return false;
    case ArtworkIndex::Presence::Unknown: break;
    }
    return statExists(path);
}

bool makeDirectory(const std::string &path) { return gamefolders::makeDirectories(path); }

// Shared by a fresh download and a local re-shrink of art already on disk — the only
// difference is where the source image came from.
bool writeShrunk(ImagePtr image, const std::string &path, int maxEdge, int quality) {
    if (!image || !image->valid()) return false;

    int width = image->width(), height = image->height();
    if (width > maxEdge || height > maxEdge) {
        if (width >= height) {
            height = int(long(height) * maxEdge / width);
            width = maxEdge;
        } else {
            width = int(long(width) * maxEdge / height);
            height = maxEdge;
        }
        if (ImagePtr scaled = image->scaledTo(width, height)) image = scaled;
    }

    // Write beside the target and move into place, so an interrupted write cannot leave a
    // half-finished file that later looks like "already scraped".
    const std::string temporary = path + ".part";
    if (!image->saveJpeg(temporary, quality)) return false;
    if (rename(temporary.c_str(), path.c_str()) != 0) return false;
    ArtworkIndex::instance().noteFile(path);
    return true;
}

bool writeBmpVariant(const ImagePtr &source, const std::string &base,
                     ArtworkVariant variant, bool overwrite) {
    const ArtworkBounds bounds = artworkBounds(variant);
    const std::string path = base + bounds.suffix + ".bmp";
    if (!overwrite && fileExists(path)) return false;

    int width = source->width();
    int height = source->height();
    if (long(width) * bounds.height > long(height) * bounds.width) {
        height = std::max(1, int(long(height) * bounds.width / width));
        width = bounds.width;
    } else {
        width = std::max(1, int(long(width) * bounds.height / height));
        height = bounds.height;
    }

    ImagePtr sized = source->scaledTo(width, height);
    if (!sized) return false;

    const std::string temporary = path + ".part";
    if (!sized->saveBmp(temporary)) {
        unlink(temporary.c_str());
        return false;
    }
    if (rename(temporary.c_str(), path.c_str()) != 0) {
        unlink(temporary.c_str());
        return false;
    }
    ArtworkIndex::instance().noteFile(path);
    return true;
}

} // namespace

void MediaScraper::start(const GameDatabase &database, const Options &options,
                         const std::vector<std::string> &systemKeys) {
    options_ = options;
    systems_.clear();
    jobs_.clear();
    systemPosition_ = jobPosition_ = 0;
    totalGames_ = doneGames_ = fetched_ = prepared_ = skipped_ = missing_ = indexFailed_ = 0;
    startedAtMs_ = monotonicMs();
    missesOpened_ = false;
    currentSystem_.clear();
    currentTitle_.clear();
    error_.clear();
    targetPaths_.clear();
    fromOthers_ = fromRomm_ = 0;
    if (reader_.joinable()) reader_.join();
    coversFetched_ = backgroundsFetched_ = 0;
    ssPending_ = false;
    theGamesDbStopped_ = screenScraperStopped_ = false;
    theGamesDbFailures_ = 0;
    rommLogin_ = fallbacks_.romm ? fallbacks_.romm->credentials() : RommCredentials();
    rommOn_ = rommLogin_.configured();
    rommStopped_ = false;
    rommFailures_ = 0;
    rommIndex_ = RommIndex();
    // Which other sources can be asked in this run.
    theGamesDbKey_ = fallbacks_.theGamesDb ? fallbacks_.theGamesDb->apiKey() : std::string();
    // The key alone is not enough: the user may keep TheGamesDB for discs and game options and not spend its allowance on covers.
    theGamesDbOn_ = !theGamesDbKey_.empty() && (!fallbacks_.theGamesDbBoxart || fallbacks_.theGamesDbBoxart());
    screenScraperOn_ = false;
    if (fallbacks_.screenScraper && fallbacks_.screenScraperEnabled && fallbacks_.screenScraperEnabled()) {
        const ScreenScraperCredentials login = ScreenScraperSettings::load();
        screenScraperOn_ = login.hasDeveloper() && login.hasUser();
    }
    misses_.load();

    for (const DatabaseSystem &system : database.systems()) {
        if (!systemKeys.empty()) {
            bool wanted = false;
            for (const std::string &key : systemKeys)
                if (key == system.key) wanted = true;
            if (!wanted) continue;
        }

        // A system with no thumbnail set on the server is left out here rather than failing
        // game by game, so the count the user sees is the work that will actually happen.
        if (LibretroIndex::platformFor(system.key).empty() && !fallbackPossible(system.key)) continue;

        systems_.push_back(system);
        totalGames_ += system.count;
    }

    if (systems_.empty()) {
        error_ = "No matching covers were found in the online artwork library.";
        DebugLog::warn("scraper: " + error_);
        state_ = State::Failed;
        return;
    }

    // The game lists are read one system at a time, only when that system's turn comes.
    database_ = &database;
    state_ = State::Preparing;

    char line[160];
    std::snprintf(line, sizeof(line), "scraper: starting, %zu systems, %zu games", systems_.size(),
                 totalGames_);
    DebugLog::info(line);
}

void MediaScraper::startGame(const GameDatabase &database, const Options &options,
                             const std::string &systemKey, const std::string &gamePath) {
    startGames(database, options, {{systemKey, gamePath}});
}

void MediaScraper::startGames(const GameDatabase &database, const Options &options, const std::vector<RetryGame> &games) {
    std::vector<std::string> keys;
    std::set<std::string> paths;
    for (const RetryGame &g : games) {
        if (std::find(keys.begin(), keys.end(), g.systemKey) == keys.end()) keys.push_back(g.systemKey);
        paths.insert(g.path);
    }
    start(database, options, keys);
    targetPaths_ = paths;
    if (running()) totalGames_ = paths.size();
}

bool MediaScraper::fallbackPossible(const std::string &systemKey) const {
    if (rommOn_ && access(RommIndex::cacheFile(fallbacks_.rommDirectory, systemKey).c_str(), R_OK) == 0) return true;
    if (theGamesDbOn_ && theGamesDbPlatformName(systemKey)) return true;
    return screenScraperOn_ && ScreenScraperNames::boxartSystemId(systemKey) > 0;
}

void MediaScraper::cancel() {
    if (running()) {
        if (ssPending_ && fallbacks_.screenScraper) fallbacks_.screenScraper->cancel();
        ssPending_ = false;
        error_ = "Cover search stopped. Covers already saved were kept.";
        state_ = State::Failed;
        finishRun();
    }
}

float MediaScraper::progress() const {
    if (state_ == State::Done) return 1.0f;
    if (!totalGames_) return 0.0f;
    return float(doneGames_) / float(totalGames_);
}

int64_t MediaScraper::estimatedRemainingSeconds() const {
    if (state_ == State::Done || (totalGames_ && doneGames_ >= totalGames_)) return 0;
    if (!running() || !doneGames_) return -1;

    // Use the same completed/total counts as the progress display. Elapsed wall time
    // includes downloads, image conversion, index preparation and frame pacing.
    const int64_t elapsedMs = monotonicMs() - startedAtMs_;
    if (elapsedMs <= 0) return -1;
    const double remainingMs = double(elapsedMs) * double(totalGames_ - doneGames_) /
                               double(doneGames_);
    return int64_t((remainingMs + 999.0) / 1000.0);
}

std::string MediaScraper::statusLine() const {
    char buffer[200];

    switch (state_) {
    case State::Idle:
        return "Waiting to prepare covers";
    case State::Preparing:
        return "Loading the cover list for " + currentSystem_ + "…";
    case State::Working:
        std::snprintf(buffer, sizeof(buffer), "Game %zu of %zu\n%s - %s", doneGames_,
                      totalGames_, currentSystem_.c_str(), currentTitle_.c_str());
        return buffer;
    case State::Done:
        std::snprintf(buffer, sizeof(buffer),
                      "Covers downloaded %zu  ·  Prepared %zu  ·  Already ready %zu  ·  Not found %zu",
                      fetched_, prepared_, skipped_, missing_);
        if (fromOthers_) {
            std::string more;
            char part[96];
            if (fromRomm_) {
                std::snprintf(part, sizeof(part), "  ·  %zu of the covers from RomM", fromRomm_);
                more += part;
            }
            if (fromOthers_ > fromRomm_) {
                std::snprintf(part, sizeof(part), "  ·  %zu from TheGamesDB or ScreenScraper", fromOthers_ - fromRomm_);
                more += part;
            }
            return std::string(buffer) + more;
        }
        if (indexFailed_) {
            // Not "not found": nothing could be looked up for these systems at all.
            char more[96];
            std::snprintf(more, sizeof(more), "  ·  No cover list for %zu system%s (offline?)",
                          indexFailed_, indexFailed_ == 1 ? "" : "s");
            return std::string(buffer) + more;
        }
        return buffer;
    case State::Failed:
    default:
        return error_.empty() ? "Cover preparation failed" : "Could not prepare covers: " + error_;
    }
}

void MediaScraper::noteMiss(const std::string &system, const std::string &title) {
    ++missing_;

    std::ofstream out(options_.missesFile, missesOpened_ ? std::ios::app : std::ios::trunc);
    if (!out) return;

    if (!missesOpened_) {
        const std::time_t now = std::time(nullptr);
        char stamp[32] = "";
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", std::localtime(&now));
        out << "# artwork not found, run of " << stamp << "\n";
        missesOpened_ = true;
    }

    out << system << "\t" << title << "\n";
}

bool MediaScraper::fetchOne(const std::string &url, const std::string &base,
                            bool makeViewVariants) {
    if (!downloader_.fetch(url, kTempImage, 25)) return false;

    ImagePtr image = Image::load(kTempImage);
    if (!image) {
        // An alias on libretro's GitHub mirror is a symlink, which the raw server answers with the text of its target (a file name of a few bytes,
        // not a picture): "Axelay (USA) (MSU1)" matched "Axelay (USA) (Sample)" and got no cover for that reason. Ask for the target once.
        std::string content;
        {
            std::ifstream in(kTempImage, std::ios::binary);
            char buffer[256];
            in.read(buffer, sizeof(buffer));
            content.assign(buffer, size_t(in.gcount()));
        }
        const std::string target = LibretroIndex::aliasTarget(content);
        const std::string next = target.empty() ? std::string() : LibretroIndex::aliasUrl(url, target);
        if (!next.empty() && Downloader::safeUrl(next) && downloader_.fetch(next, kTempImage, 25)) image = Image::load(kTempImage);
    }
    unlink(kTempImage);
    return storeImage(image, base, makeViewVariants);
}

bool MediaScraper::storeCover(ImagePtr image, const std::string &base) {
    MediaScraper scraper;
    return scraper.storeImage(image, base, true);
}

bool MediaScraper::storeImage(ImagePtr image, const std::string &base, bool makeViewVariants) {
    if (!image) return false;

    // Keep JPEG fallbacks for compatibility, then write all view-sized BMPs from the decoded
    // download so we do not decode the JPEG again for each presentation.
    const bool full = writeShrunk(image, base + ".jpg", options_.maxEdge, options_.quality);
    writeShrunk(image, base + "-sm.jpg", options_.smallMaxEdge, options_.quality);
    if (makeViewVariants && prepareViewVariants(base, image, true)) ++prepared_;
    return full;
}

bool MediaScraper::prepareViewVariants(const std::string &base, ImagePtr source, bool overwrite) {
    const ArtworkVariant variants[] = {ArtworkVariant::Home, ArtworkVariant::Grid,
                                       ArtworkVariant::Small, ArtworkVariant::Detail,
                                       ArtworkVariant::Arcade};
    bool needsWrite = overwrite;
    if (!overwrite) {
        for (ArtworkVariant variant : variants) {
            const ArtworkBounds bounds = artworkBounds(variant);
            if (!fileExists(base + bounds.suffix + ".bmp")) {
                needsWrite = true;
                break;
            }
        }
    }
    if (!needsWrite) return false;

    if (!source) source = Image::load(base + ".jpg");
    if (!source) source = Image::load(base + "-sm.jpg");
    if (!source) source = Image::load(base + ".png");
    if (!source || !source->valid()) return false;

    bool written = false;
    for (ArtworkVariant variant : variants)
        written = writeBmpVariant(source, base, variant, overwrite) || written;
    return written;
}

bool MediaScraper::refreshSmall(const std::string &base) {
    ImagePtr source = Image::load(base + ".jpg");
    const bool refreshed = writeShrunk(source, base + "-sm.jpg", options_.smallMaxEdge,
                                       options_.quality);
    if (prepareViewVariants(base, source, false)) ++prepared_;
    return refreshed;
}

bool MediaScraper::prepareNextSystem() {
    jobs_.clear();
    jobPosition_ = 0;

    while (systemPosition_ < systems_.size()) {
        const DatabaseSystem &system = systems_[systemPosition_];
        currentSystem_ = system.name;

        currentKey_ = system.key;
        noLibretro_ = LibretroIndex::platformFor(system.key).empty();
        fallbackTried_ = false;
        fallbackAvailable_ = false;
        const std::string rommFile = RommIndex::cacheFile(fallbacks_.rommDirectory, system.key);
        if (!rommOn_ || !rommIndex_.load(rommFile)) rommIndex_ = RommIndex();
        struct stat rommInfo {};
        rommIndexTime_ = stat(rommFile.c_str(), &rommInfo) == 0 ? static_cast<long long>(rommInfo.st_mtime) : 0;
        if (options_.launchBoxDir.empty() || !launchBoxNames_.load(LaunchBoxMetadata::namesFile(options_.launchBoxDir, system.key))) launchBoxNames_ = LaunchBoxMetadata::Names();
        indexAvailable_ = !noLibretro_ && index_.open(LibretroIndex::platformFor(system.key), downloader_,
                                      "Named_Boxarts", nullptr, false,
                                      true);
        if (!indexAvailable_ && !noLibretro_) {
            ++indexFailed_;
            // Existing local artwork can still be prepared as view-sized BMPs without the
            // network. Only missing artwork needs the thumbnail index.
            std::printf("scraper: %s index unavailable, local artwork only: %s\n",
                         system.name.c_str(),
                         index_.lastError().c_str());

            char line[256];
            std::snprintf(line, sizeof(line),
                          "scraper: %s index unavailable, local artwork only: %s",
                          system.name.c_str(), index_.lastError().c_str());
            DebugLog::warn(line);

        }

        // Its root did not resolve — the drive it lives on is not attached right now, so
        // there is nowhere to write artwork for it even if the thumbnail lookup succeeds.
        if (system.dir.empty()) {
            doneGames_ += system.count;
            ++systemPosition_;
            continue;
        }

        GameSystem shape;
        shape.discBased = system.discBased;
        shape.romDirs.push_back(system.dir);
        for (const std::string &dir : gamefolders::otherSystemDirs(system.dir, GameDatabase::mountPoints(), &SystemCatalog::keyFor)) shape.romDirs.push_back(dir);

        arcade_ = system.key == "Arcade";

        const std::string mediaDir = system.dir + "/media";
        for (const std::string &path : database_->pathsFor(system.key)) {
            if (!targetPaths_.empty() && !targetPaths_.count(path)) continue;
            // An older database may still contain boot media until it is rebuilt. Do not
            // waste thumbnail lookups on those entries or list them as missing artwork.
            if (SystemCatalog::isSystemFile(system.key, path)) {
                ++doneGames_;
                continue;
            }
            // Every other system keeps its games in one directory, so one media folder does
            // for all of them. Arcade's .mra files sit on every mounted volume, each with
            // its own _Arcade folder, and artwork belongs next to the volume its game is on
            // — the place GameLibrary::resolveArtwork looks.
            std::string where = mediaDir;
            if (gamefolders::isInAddedFolder(path)) where = gamefolders::cardMediaDir(system.key);
            else if (arcade_) {
                const std::string arcadeRoot = MraFile::arcadeRootOf(path);   // "_Arcade" or "_Extra" of the game's own volume
                where = arcadeRoot.empty() ? mediaDir : arcadeRoot + "/media";
            }
            jobs_.push_back({path, GameLibrary::nameFor(shape, path), where});
        }

        // The list of the files there may be of the last start: covers moved or deleted since are to be had again. Reading a folder with
        // thousands of files takes seconds, so not on this thread.
        if (targetPaths_.empty()) {
            std::set<std::string> folders;
            for (const Job &job : jobs_) folders.insert(job.mediaDir);
            const std::vector<std::string> list(folders.begin(), folders.end());
            if (reader_.joinable()) reader_.join();
            reading_ = true;
            try {
                reader_ = std::thread([this, list] { ArtworkIndex::instance().refresh(list); reading_ = false; });
            } catch (...) {
                reading_ = false;   // no thread: the list stays as it is
            }
        }

        ++systemPosition_;
        return true;
    }

    return false;
}

void MediaScraper::step() {
    switch (state_) {
    case State::Preparing:
        {
        if (!prepareNextSystem()) {
            state_ = State::Done;
            finishRun();

            char line[200];
            std::snprintf(line, sizeof(line),
                         "scraper: done, %zu fetched, %zu optimized, %zu already there, %zu not found",
                         fetched_, prepared_, skipped_, missing_);
            DebugLog::info(line);
            return;
        }
        state_ = State::Working;
        return;
        }

    case State::Working: {
        if (reading_) { usleep(2000); return; }   // the caller steps on for a few ms per frame: not in a tight loop
        if (ssPending_) { pollScreenScraper(); return; }   // a ScreenScraper request is out for the previous game
        if (jobPosition_ >= jobs_.size()) {
            state_ = State::Preparing;
            return;
        }

        const Job &job = jobs_[jobPosition_++];
        ++doneGames_;
        currentTitle_ = job.name;

        struct Wanted {
            bool enabled;
            const char *suffix;
            const char *folder;
        };
        // The backgrounds first: the box art may have to wait for an answer of ScreenScraper, which ends this step early.
        const Wanted wanted[] = {
            {options_.backgrounds, "-BG", "Named_Snaps"},
            {options_.boxart, "", "Named_Boxarts"},
        };

        bool matched = false;
        bool anyWanted = false;
        bool boxartMissing = false;   // the box art was wanted, is not there, and no source had it

        for (const Wanted &kind : wanted) {
            if (!kind.enabled) continue;
            const bool boxart = kind.suffix[0] == '\0';

            // MAME's "snaps" are gameplay screenshots, which may not make a pleasant
            // full-screen background the way console fan art does. Not looked at yet, so
            // not fetched — see docs/ARCADE.md. Box art only for Arcade until that is settled.
            if (arcade_ && !boxart) continue;

            anyWanted = true;

            const std::string base = job.mediaDir + "/" + job.name + kind.suffix;
            const bool hasFull = fileExists(base + ".jpg");

            // Pictures that already lie next to a game of an added folder are used where they are.
            if (!options_.overwrite && gamefolders::isInAddedFolder(job.path)) {
                const std::string beside = job.path.substr(0, job.path.find_last_of('/')) + "/media/" + job.name + kind.suffix;
                if (fileExists(beside + ".jpg") || fileExists(beside + ".png")) {
                    ++skipped_;
                    matched = true;
                    if (boxart) misses_.remove(job.path);
                    continue;
                }
            }

            if (boxart && !options_.overwrite &&
                (hasFull || fileExists(base + "-sm.jpg") || fileExists(base + ".png")) &&
                prepareViewVariants(base))
                ++prepared_;

            // Scraped before -sm.jpg existed: make the small copy from the full-size file
            // already on disk instead of treating this as new work. No network involved, so
            // it runs regardless of whether the index below can even be reached.
            if (!options_.overwrite && hasFull && !fileExists(base + "-sm.jpg")) {
                if (refreshSmall(base)) ++fetched_;
                matched = true;
                if (boxart) misses_.remove(job.path);
                continue;
            }

            // Artwork that is already there — ours or anyone else's — is left alone. That is
            // also what makes an interrupted run resume instead of starting over.
            if (!options_.overwrite &&
                (hasFull || fileExists(base + "-sm.jpg") || fileExists(base + ".png"))) {
                ++skipped_;
                matched = true;
                if (boxart) misses_.remove(job.path);
                continue;
            }

            // The user's RomM server first, before libretro: when it has the game's cover, that is the one.
            if (boxart && rommOn_) {
                const FallbackStart fromRomm = tryRommCover(job, base);
                if (fromRomm == FallbackStart::Found) { matched = true; continue; }
            }

            // Offline (or the list could not be had): nothing to look up. A system libretro has no covers for goes on to the other sources.
            if (!indexAvailable_ && !noLibretro_) {
                ++skipped_;
                matched = true;
                continue;
            }

            // Arcade first by the whole title, brackets and all: every ROM revision has its
            // own cover, and the loose match below would pick one of them at random. The
            // loose match stays as the fallback for a renamed .mra or a revision the server
            // does not carry, which gets a cover for the right game, if not the right build.
            std::string remote;
            if (indexAvailable_) {
                if (arcade_) remote = index_.matchExact(job.name);
                if (remote.empty()) remote = index_.match(job.name);
            }

            // Not in the system's own set: the sibling system's (SNES -> NES, Mega Drive -> Master System, ...).
            const LibretroIndex *source = &index_;
            if (remote.empty() && indexAvailable_) {
                const std::string sibling = LibretroIndex::fallbackPlatformFor(currentKey_);
                if (!sibling.empty() && !fallbackTried_) {
                    fallbackTried_ = true;
                    fallbackAvailable_ = fallbackIndex_.open(sibling, downloader_, "Named_Boxarts",
                                                             nullptr, false, true);
                }
                if (fallbackAvailable_) {
                    remote = fallbackIndex_.match(job.name);
                    if (!remote.empty()) source = &fallbackIndex_;
                }
            }
            // The game under its other names (LaunchBox knows "Rockman 2" for "Mega Man 2"), each with the ROM's own brackets so the region still counts.
            if (remote.empty() && indexAvailable_ && boxart && launchBoxNames_.size() != 0) {
                const size_t brackets = job.name.find_first_of("([");
                const std::string tail = brackets == std::string::npos ? std::string() : " " + job.name.substr(brackets);
                for (const std::string &alternate : launchBoxNames_.alternatesOf(job.name)) {
                    remote = index_.match(alternate + tail);
                    if (!remote.empty()) break;
                }
            }
            if (!arcade_) remote = source->preferred(remote);
            if (remote.empty()) {
                if (boxart) {   // neither RomM nor libretro has it: TheGamesDB, then ScreenScraper
                    const FallbackStart result = startFallback(job, base);
                    if (result == FallbackStart::Pending) { ssMatchedBefore_ = matched; ssAnyWanted_ = anyWanted; return; }
                    if (result == FallbackStart::Found) { matched = true; continue; }
                    boxartMissing = true;
                }
                continue;
            }
            matched = true;

            if (!makeDirectory(job.mediaDir)) continue;

            const std::string url = source->imageUrl(kind.folder, remote);

            if (fetchOne(url, base, boxart)) {
                ++fetched_;
                if (boxart) { ++coversFetched_; misses_.remove(job.path); }
                else ++backgroundsFetched_;
            }
        }

        concludeJob(job, matched, anyWanted, boxartMissing);
        return;
    }

    default:
        return;
    }
}

// ---- The other sources -------------------------------------------------------------------------------------------------------------------
// The user's own RomM server comes before every other source, libretro included: it holds the very file (RommIndex matches by file name), so its
// cover is the one the user chose. Asked only for the systems a Game info run with RomM has read. Found: the cover is stored.
MediaScraper::FallbackStart MediaScraper::tryRommCover(const Job &job, const std::string &base) {
    const long long now = static_cast<long long>(std::time(nullptr));
    long long maxAge = options_.retry ? kRetryAfterSeconds : 0;
    // A Game info run since the last miss may have brought a cover: only a miss noted after it counts.
    const long long indexAge = now - rommIndexTime_;
    if (rommIndexTime_ > 0 && indexAge >= 0) maxAge = std::max<long long>(1, maxAge > 0 ? std::min(maxAge, indexAge) : indexAge);
    bool tried = false;
    if (rommOn_ && !rommStopped_ && rommIndex_.size() != 0 && !misses_.askedRecently(job.path, "romm", now, maxAge)) {
        const RommIndex::Entry *entry = rommIndex_.find(job.path);
        if (entry && !entry->cover.empty()) {
            tried = true;
            int status = 0;
            std::string why;
            if (RommClient::fetchCover(rommLogin_, entry->cover, kTempImage, status, &why) && status == 200) {
                ImagePtr image = Image::load(kTempImage);
                unlink(kTempImage);
                rommFailures_ = 0;
                if (image && makeDirectory(job.mediaDir) && storeImage(image, base, true)) {
                    ++fetched_;
                    ++coversFetched_;
                    ++fromOthers_;
                    ++fromRomm_;
                    misses_.remove(job.path);
                    DebugLog::info("scraper: " + job.name + ": cover from RomM");
                    return FallbackStart::Found;
                }
                misses_.noteMiss(currentKey_, job.name, job.path, "romm", now);   // a picture that could not be read
            } else {
                unlink(kTempImage);
                if (status == 404) {
                    rommFailures_ = 0;
                    misses_.noteMiss(currentKey_, job.name, job.path, "romm", now);
                } else {
                    // A login that is no longer accepted ends it for the run at once; so does a server that does not answer five times in a row.
                    if (status == 401 || status == 403 || ++rommFailures_ >= 5) rommStopped_ = true;
                    DebugLog::warn("scraper: RomM: HTTP " + std::to_string(status) + (why.empty() ? std::string() : ", " + why));
                }
            }
        } else {
            tried = true;   // RomM has the system but not this game, or the game without a cover
            misses_.noteMiss(currentKey_, job.name, job.path, "romm", now);
        }
    }

    return tried ? FallbackStart::NotFound : FallbackStart::NotTried;
}

// Neither RomM (asked first, tryRommCover) nor libretro had a cover for the game. In this order, each only when it can be asked: TheGamesDB (the
// user's API key), ScreenScraper.fr (the user's
// account, the switch on). A source that found nothing is remembered for 30 days (BoxartMisses), so a repeated run does not ask again; a retry from
// Settings -> Library -> Missing box art does. A source that hits a limit or an error is left out for the rest of the run.

MediaScraper::FallbackStart MediaScraper::startFallback(const Job &job, const std::string &base) {
    const long long now = static_cast<long long>(std::time(nullptr));
    if (!noLibretro_) misses_.noteMiss(currentKey_, job.name, job.path, "libretro", now);
    bool tried = false;
    // A retry asks the other sources again, but not what they answered a few hours ago: a second "Try all again" would otherwise wait out
    // every game's turn at ScreenScraper once more for the same answer.
    const long long maxAge = options_.retry ? kRetryAfterSeconds : 0;

    if (theGamesDbOn_ && !theGamesDbStopped_ && theGamesDbPlatformName(currentKey_) &&
        !misses_.askedRecently(job.path, "thegamesdb", now, maxAge)) {
        tried = true;
        std::string note;
        const TheGamesDbBoxart::Outcome outcome = TheGamesDbBoxart::fetch(downloader_, theGamesDbKey_, currentKey_, job.name, kTempImage, note);
        if (outcome == TheGamesDbBoxart::Outcome::Found) {
            ImagePtr image = Image::load(kTempImage);
            unlink(kTempImage);
            if (image && makeDirectory(job.mediaDir) && storeImage(image, base, true)) {
                ++fetched_;
                ++coversFetched_;
                ++fromOthers_;
                misses_.remove(job.path);
                theGamesDbFailures_ = 0;
                DebugLog::info("scraper: " + job.name + ": cover from TheGamesDB");
                return FallbackStart::Found;
            }
        } else if (outcome == TheGamesDbBoxart::Outcome::NoMatch) {
            theGamesDbFailures_ = 0;
            misses_.noteMiss(currentKey_, job.name, job.path, "thegamesdb", now);
        } else {
            // A limit ends it for the run at once; so does a service that does not answer five times in a row (no network, DNS down).
            if (outcome == TheGamesDbBoxart::Outcome::LimitReached || ++theGamesDbFailures_ >= 5) theGamesDbStopped_ = true;
            DebugLog::warn("scraper: TheGamesDB: " + note);
        }
    }

    // With the user's reference the game is asked for by its id, even where a search by title found nothing before.
    const ScreenScraperService::Reference ref = fallbacks_.screenScraper ? fallbacks_.screenScraper->reference(job.path) : ScreenScraperService::Reference();
    const int systemId = ref.gameId > 0 ? ref.platformId : ScreenScraperNames::boxartSystemId(currentKey_);
    if (screenScraperOn_ && !screenScraperStopped_ && systemId > 0 && fallbacks_.screenScraper &&
        (ref.gameId > 0 || !misses_.askedRecently(job.path, "screenscraper", now, maxAge))) {
        ScreenScraperService::Request request;
        request.kind = ScreenScraperService::Request::Kind::Boxart;
        request.systemKey = currentKey_;
        request.systemId = systemId;
        request.searchTitle = ScreenScraperNames::searchTitle(job.name);
        request.titleKey = ScreenScraperNames::titleKey(job.name);
        request.region = fallbacks_.screenScraperRegion ? fallbacks_.screenScraperRegion() : std::string();
        request.outPath = kTempImageSs;
        if (arcade_) {   // an .mra's name is no game title: ask by the ROM's zip name
            ArcadeEntry entry;
            if (MraFile::parse(job.path, entry) && !entry.romBlocks.empty()) {
                std::string zip = entry.romBlocks.front().zip;
                zip = zip.substr(0, zip.find('|'));
                const size_t slash = zip.find_last_of('/');
                if (slash != std::string::npos) zip = zip.substr(slash + 1);
                request.romName = zip;
            }
        }
        request.use(ref);
        if (ref.gameId <= 0 && request.romName.empty() && request.titleKey.empty()) return tried ? FallbackStart::NotFound : FallbackStart::NotTried;
        fallbacks_.screenScraper->request(request);
        ssId_ = fallbacks_.screenScraper->snapshot().id;
        ssJob_ = job;
        ssBase_ = base;
        ssPending_ = true;
        return FallbackStart::Pending;
    }
    return tried ? FallbackStart::NotFound : FallbackStart::NotTried;
}

void MediaScraper::pollScreenScraper() {
    const ScreenScraperService::Snapshot snap = fallbacks_.screenScraper->snapshot();
    if (snap.id == ssId_ && (snap.phase == ScreenScraperService::Phase::Scraping || snap.phase == ScreenScraperService::Phase::Downloading ||
                             snap.phase == ScreenScraperService::Phase::Verifying || snap.phase == ScreenScraperService::Phase::Idle))
        return;   // still asking
    ssPending_ = false;
    const long long now = static_cast<long long>(std::time(nullptr));
    bool found = false;
    if (snap.id != ssId_) {
        DebugLog::warn("scraper: ScreenScraper was used by something else; not asked for " + ssJob_.name);
    } else if (snap.phase == ScreenScraperService::Phase::Ready) {
        ImagePtr image = Image::load(snap.imagePath);
        unlink(snap.imagePath.c_str());
        if (image && makeDirectory(ssJob_.mediaDir) && storeImage(image, ssBase_, true)) {
            found = true;
            ++fetched_;
            ++coversFetched_;
            ++fromOthers_;
            misses_.remove(ssJob_.path);
            DebugLog::info("scraper: " + ssJob_.name + ": cover from ScreenScraper");
        }
    } else if (snap.phase == ScreenScraperService::Phase::NotAvailable) {
        misses_.noteMiss(currentKey_, ssJob_.name, ssJob_.path, "screenscraper", now);
    } else {
        screenScraperStopped_ = true;   // a limit, a closed service, a rejected login or no network: not again in this run
        DebugLog::warn("scraper: ScreenScraper: " + (snap.message.empty() ? std::string("no answer") : snap.message));
    }
    concludeJob(ssJob_, ssMatchedBefore_ || found, ssAnyWanted_, !found);
}

void MediaScraper::concludeJob(const Job &job, bool matched, bool anyWanted, bool boxartMissing) {
    (void)boxartMissing;
    if (anyWanted && !matched) noteMiss(currentSystem_, job.name);
    if (misses_.pendingChanges() >= 20) misses_.saveIfChanged();   // gentle on the card: a write every twenty changes, and at the end
}

void MediaScraper::finishRun() {
    misses_.saveIfChanged();
    if (!ArtworkIndex::instance().persistNow()) db::cache::persist();   // the next start trusts the saved list of covers
}
