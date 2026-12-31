#include "app/SampleLibrary.h"

#include "app/LetterJump.h"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstdlib>

namespace patsgui {

namespace {

uint32_t hashOf(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}

uint32_t shade(uint32_t base, int percent) {
    const int r = std::min(255, int((base >> 16 & 255) * percent / 100));
    const int g = std::min(255, int((base >> 8 & 255) * percent / 100));
    const int b = std::min(255, int((base & 255) * percent / 100));
    return 0xFF000000u | uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
}

std::string number(int n, int width) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%0*d", width, n);
    return buf;
}

}  // namespace

SampleLibrary::SampleLibrary() {
    static const int counts[] = {6, 42, 120, 640, 3000, 10000, 18, 75};
    for (int i = 0; i < 8; ++i) {
        Sys s;
        s.id = std::string("sample-") + char('a' + i);
        s.name = std::string("Example system ") + char('A' + i);
        s.group = i < 5 ? "Consoles" : "Computers";
        s.count = counts[i];
        s.hidden = false;
        s.arcade = (i == 7);
        systems_.push_back(s);
    }
    for (int i : {3, 0, 7, 12}) recents_.push_back({systems_[size_t(i % 8)].id, number(i + 1, 5)});
    for (int i : {1, 4, 9, 2}) favorites_.insert(systems_[size_t(i % 8)].id + "/" + number(i + 1, 5));
    for (const char *name : {"Road trip", "Co-op night"}) {
        UserList l;
        l.id = "sample" + std::to_string(nextListId_++);
        l.name = name;
        l.icon = l.name == "Road trip" ? "images" : "people";
        for (int i : {5, 6, 10}) l.keys.insert(systems_[size_t(i % 8)].id + "/" + number(i + 1, 5));
        userLists_.push_back(std::move(l));
    }
    disc_.media = DiscStatus::Media::Readable;
    disc_.console = DiscStatus::Console::PlayStation;
    disc_.device = "/dev/sr0";
    disc_.model = "Example drive";
    disc_.title = "Sample disc";
    disc_.identifier = "SAMP-00001";
    disc_.region = "Region X";
    disc_.coreReady = true;
    disc_.artState = DiscStatus::ArtState::Ready;
    disc_.year = "1999";
    disc_.players = "1-2";
    disc_.coop = "Yes";
    disc_.rating = "8.1";
    disc_.overview = "A generic description of the sample disc. It exists only to fill the layout.";
    disc_.screenshotCount = 3;
    disc_.generation = 1;
    setArcadeScan(ArcadeScanState::Phase::Done, 1.0f);
}

void SampleLibrary::setDisc(DiscStatus::Media media, DiscStatus::Console console) {
    disc_.media = media;
    disc_.console = console;
    if (media != DiscStatus::Media::Readable) {
        disc_.title.clear(); disc_.identifier.clear(); disc_.region.clear();
        disc_.artState = DiscStatus::ArtState::Idle;
        disc_.screenshotCount = 0;
        disc_.overview.clear(); disc_.year.clear(); disc_.players.clear();
    }
    if (media == DiscStatus::Media::NoDrive) { disc_.device.clear(); disc_.model.clear(); }
    if (media == DiscStatus::Media::Unreadable) disc_.error = "Sample read error";
    ++disc_.generation;
    ++revision_;
}

const SampleLibrary::Sys *SampleLibrary::find(const SystemId &id) const {
    for (const Sys &s : systems_) if (s.id == id) return &s;
    return nullptr;
}

GameInfo SampleLibrary::make(const Sys &s, int index) const {
    GameInfo g;
    g.ref = {s.id, number(index + 1, 5)};
    g.title = "Sample title " + number(index + 1, 5);
    g.systemName = s.name;
    g.favorite = favorites_.count(key(g.ref)) != 0;
    g.versionCount = (index % 7 == 3) ? 2 : 1;
    // Varied generic metadata for every game, so tables and detail panels have something to show.
    g.year = std::to_string(1978 + (index * 7 + int(s.id.back())) % 25);
    g.manufacturer = "Example maker " + std::string(1, char('A' + (index * 3) % 6));
    g.category = (index % 3 == 0) ? "Example category one" : (index % 3 == 1) ? "Example category two" : "Example category three";
    if (checkedGame(s)) {
        g.checked = true;
        g.coreFound = index % 5 != 2;
        g.romFound = index % 7 != 3;
        g.romCrcOk = g.romFound && index % 9 != 4;
        g.works = g.coreFound && g.romFound && g.romCrcOk;
    }
    return g;
}

void SampleLibrary::setArcadeScan(ArcadeScanState::Phase phase, float progress) {
    for (const Sys &s : systems_) if (s.arcade) scan_.total = s.count;
    scan_.phase = phase;
    scan_.progress = progress;
    scan_.checked = int(scan_.total * progress);
    scan_.entries = scan_.checked;
    scan_.working = scan_.checked * 3 / 5;
    lists_.clear();
    ++revision_;
}

const std::vector<SampleLibrary::Item> &SampleLibrary::list(const SystemId &scope, Works filter) {
    const std::string k = scope + "|" + std::to_string(int(filter)) + "|" + std::to_string(int(scan_.phase)) + "|" + filter_.genre +
                          "|" + filter_.players + "|" + filter_.rating + "|" + (scope == folderSystem_ ? folder_ : std::string());
    auto found = lists_.find(k);
    if (found != lists_.end()) return found->second;
    std::vector<Item> items;
    for (size_t si = 0; si < systems_.size(); ++si) {
        const Sys &s = systems_[si];
        if (!scope.empty() && scope != s.id) continue;
        for (int i = 0; i < s.count; ++i) {
            if (filter != Works::All) {
                const GameInfo g = make(s, i);
                if (!g.checked || (filter == Works::Working) != g.works) continue;
            }
            if (!scope.empty() && !inFolder(s.id, i)) continue;
            if (!filter_.genre.empty() && filter_.genre != genreOf(i)) continue;
            if (!filter_.players.empty() && (filter_.players == "1" ? i % 2 == 0 : i % 2 != 0)) continue;
            if (!filter_.rating.empty() && (i + 1) % 3 == 0) continue;   // every third sample game has no rating
            items.push_back({int(si), i});
        }
    }
    // Title order across systems; within one system the order is already by title.
    if (scope.empty())
        std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
            return a.index < b.index;   // the title is the zero-padded number
        });
    return lists_.emplace(k, std::move(items)).first->second;
}

std::vector<SystemInfo> SampleLibrary::systems() {
    std::vector<SystemInfo> out;
    for (const Sys &s : systems_) {
        SystemInfo i;
        i.id = s.id; i.name = s.name; i.group = s.group;
        i.gameCount = s.count; i.hidden = s.hidden; i.isArcade = s.arcade;
        i.order = int(out.size());
        i.noCore = i.id == "sample-c";   // one system without a core, so the tile's "No core" line shows
        out.push_back(i);
    }
    return out;
}

namespace {
struct SampleCore { const char *id, *label, *version, *group; };
const SampleCore kSampleCores[] = {
    {"_Console/GBA", "GBA", "2026-10-01", "Consoles"},
    {"_Console/GBA (DB9)", "GBA (DB9)", "2026-10-24", "Consoles"},
    {"_Console/MegaDrive", "MegaDrive", "2026-09-12", "Consoles"},
    {"_Console/SNES", "SNES", "2026-11-03", "Consoles"},
    {"_Console/TurboGrafx16 (DB9)", "TurboGrafx16 (DB9)", "2026-10-24", "Consoles"},
    {"_Computer/Minimig", "Minimig", "2026-10-24", "Computers"},
    {"_Computer/MinimigUSERIO2", "MinimigUSERIO2", "2026-10-24", "Computers"},
    {"mister-pat/retroachievements/cores/GBA (RetroAchievements)", "GBA (RetroAchievements)", "2026-11-29", "RetroAchievements"},
};
}  // namespace

std::vector<SystemCore> SampleLibrary::systemCores() {
    if (cores_.empty()) {
        auto row = [](const char *id, const char *name, int core) {
            SystemCore c;
            c.id = id;
            c.name = name;
            if (core >= 0) { c.core = kSampleCores[core].label; c.version = kSampleCores[core].version; }
            return c;
        };
        cores_ = {row("amiga", "Amiga", 5), row("gba", "Game Boy Advance", 1), row("megadrive", "Mega Drive", 2), row("snes", "Super Nintendo", 3),
                  row("tgfx16", "TurboGrafx-16", 4), row("tgfx16cd", "TurboGrafx-16 CD", -1)};
        cores_[1].chosen = true;
    }
    return cores_;
}

std::vector<CoreChoice> SampleLibrary::coreChoices(const SystemId &system) {
    std::vector<SystemCore> rows = systemCores();
    std::string current;
    for (const SystemCore &r : rows) if (r.id == system && r.chosen) current = r.core;
    CoreChoice automatic;
    automatic.core = "GBA";
    automatic.version = "2026-10-01";
    automatic.current = current.empty();
    std::vector<CoreChoice> out = {automatic};
    for (const SampleCore &c : kSampleCores) {
        CoreChoice choice;
        choice.id = c.id;
        choice.core = c.label;
        choice.version = c.version;
        choice.group = c.group;
        choice.current = current == c.label;
        out.push_back(choice);
    }
    return out;
}

bool SampleLibrary::chooseCore(const SystemId &system, const std::string &choiceId) {
    systemCores();
    for (SystemCore &r : cores_) {
        if (r.id != system) continue;
        r.chosen = !choiceId.empty();
        for (const SampleCore &c : kSampleCores)
            if (choiceId == c.id) { r.core = c.label; r.version = c.version; }
        if (choiceId.empty()) { r.core = "GBA"; r.version = "2026-10-01"; }
    }
    ++revision_;
    return true;
}

void SampleLibrary::setSystemHidden(const SystemId &system, bool hidden) {
    for (Sys &s : systems_) if (s.id == system) s.hidden = hidden;
    ++revision_;
}

ui::ImagePtr SampleLibrary::art(const std::string &seed, int w, int h, bool icon) {
    const std::string k = seed + "|" + std::to_string(w) + "x" + std::to_string(h) + (icon ? "i" : "c");
    auto found = artCache_.find(k);
    if (found != artCache_.end()) return found->second;
    // Covers are about 3:4; icons are square. A diagonal gradient of one hue per seed with a lighter
    // frame and a block in the middle, so each picture is recognisable and clearly not real art.
    int iw = icon ? std::min(w, h) : std::min(w, h * 3 / 4);
    int ih = icon ? iw : std::min(h, w * 4 / 3);
    iw = std::max(8, iw); ih = std::max(8, ih);
    const uint32_t hs = hashOf(seed);
    const int hue = int(hs % 360);
    // Hue to RGB, fixed saturation and value.
    const int sector = hue / 60, f = (hue % 60) * 255 / 60;
    const int v = 200, p = 60, q = v - (v - p) * f / 255, t = p + (v - p) * f / 255;
    int r, g, b;
    switch (sector) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    const uint32_t base = 0xFF000000u | uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
    ui::ImagePtr image = std::make_shared<ui::Image>(iw, ih);
    const int border = std::max(2, iw / 40);
    for (int y = 0; y < ih; ++y) {
        uint32_t *row = image->row(y);
        for (int x = 0; x < iw; ++x) {
            const int percent = 45 + 55 * (x + y) / (iw + ih);
            uint32_t c = shade(base, percent);
            const bool frame = x < border || y < border || x >= iw - border || y >= ih - border;
            const bool block = x > iw / 4 && x < iw * 3 / 4 && y > ih / 3 && y < ih * 2 / 3;
            if (frame) c = shade(base, 150);
            else if (block) c = icon ? 0xFFFFFFFFu : shade(base, 60);
            row[x] = c;
        }
    }
    image->setOpaque(true);
    artCache_[k] = image;
    return image;
}

Art SampleLibrary::systemArt(const SystemId &system, ArtSize size) {
    const ArtBounds b = artBounds(size);
    Art a;
    a.image = art(system, b.width, b.height, true);
    return a;
}

std::vector<GameFolder> SampleLibrary::gameFolders(const SystemId &system) {
    static const char *names[] = {"Action", "Puzzle", "Role-playing"};
    std::vector<GameFolder> out;
    const Sys *s = find(system);
    if (!s || folderCount_ <= 0) return out;
    for (int f = 0; f <= folderCount_; ++f) {
        GameFolder folder;
        folder.key = std::to_string(f);
        folder.label = f == folderCount_ ? std::string() : f < 3 ? names[f] : "Folder " + number(f + 1, 2);
        for (int i = f; i < s->count; i += folderCount_ + 1) ++folder.games;
        folder.hidden = hiddenFolders_.count(system + "/" + folder.key) > 0;
        out.insert(f == folderCount_ ? out.begin() : out.end(), folder);   // the games in no folder come first
    }
    return out;
}

bool SampleLibrary::inFolder(const SystemId &system, int index) const {
    return system != folderSystem_ || folder_.empty() || std::to_string(index % (folderCount_ + 1)) == folder_;
}

int SampleLibrary::gameCount(const SystemId &system, Works filter) {
    if (!system.empty() && !find(system)) return 0;
    if (!system.empty() && filter == Works::All && !filter_.active() && (system != folderSystem_ || folder_.empty())) return find(system)->count;
    return int(list(system, filter).size());
}

std::vector<GameInfo> SampleLibrary::games(const SystemId &system, int offset, int count, Works filter) {
    std::vector<GameInfo> out;
    if (!system.empty() && !find(system)) return out;
    const std::vector<Item> &items = list(system, filter);
    for (int i = std::max(0, offset); i < std::min(int(items.size()), offset + count); ++i)
        out.push_back(make(systems_[size_t(items[size_t(i)].system)], items[size_t(i)].index));
    return out;
}

int SampleLibrary::jumpLetter(const SystemId &system, int fromIndex, int direction, Works filter) {
    // The same rule as the Classic GUI's Alphabet (LetterJump). The sample titles all start with "S", so in the
    // sample data a jump finds no other letter and the cursor stays, exactly as Classic would on such a list.
    const int n = gameCount(system, filter);
    if (n == 0) return fromIndex;
    std::string name;
    return LetterJump::jump(fromIndex, n, direction, [&](int i) -> const std::string & {
        const std::vector<GameInfo> one = games(system, i, 1, filter);
        name = one.empty() ? std::string() : one[0].title;
        return name;
    });
}

// "Show box art" off: no cover on tiles and the list's detail panel; "Load small boxarts": a Grid tile gets the Small image.
Art SampleLibrary::gameArt(const GameRef &game, ArtSize size, bool) {
    if (!showBoxArt_) return Art();
    if (size == ArtSize::Grid) { ++askedGrid; if (smallGrid_) size = ArtSize::Small; }
    if (size == ArtSize::Small) ++askedSmall;
    return coverArt(game, size);
}

// The cover sized to the detail panel's slot: the sample art is generated at exactly that size.
Art SampleLibrary::gameArtFit(const GameRef &game, int width, int height, bool, bool) {
    if (!showBoxArt_ || width <= 0 || height <= 0) return Art();
    Art a;
    if (std::atoi(game.id.c_str()) % 11 == 0) return a;
    a.image = art(key(game), width, height, false);
    return a;
}

// A backdrop for every second sample game (the others have none), a wide picture so the cover-fit crop is exercised.
Art SampleLibrary::gameBackground(const GameRef &game, int width, int height) {
    Art a;
    if (!showBoxArt_ || width <= 0 || height <= 0 || std::atoi(game.id.c_str()) % 2 != 1) return a;
    a.image = art("bg|" + key(game), width * 2, height, false);
    return a;
}

// The Game options panel ignores "Show box art" (Classic).
Art SampleLibrary::gameOptionsArt(const GameRef &game, ArtSize size, bool) { return coverArt(game, size); }

Art SampleLibrary::coverArt(const GameRef &game, ArtSize size) {
    const ArtBounds b = artBounds(size);
    Art a;
    const auto chosen = boxartOverride_.find(key(game));
    if (chosen != boxartOverride_.end()) { a.image = art("boxart|" + chosen->second, b.width, b.height, false); return a; }
    // Every 11th game has no art, to exercise the placeholder.
    if (std::atoi(game.id.c_str()) % 11 == 0) return a;
    a.image = art(key(game), b.width, b.height, false);
    return a;
}

std::vector<GameInfo> SampleLibrary::favorites() {
    std::vector<GameInfo> out;
    for (const std::string &k : favorites_) {
        const size_t slash = k.find('/');
        const Sys *s = find(k.substr(0, slash));
        if (s) out.push_back(make(*s, std::atoi(k.c_str() + slash + 1) - 1));
    }
    std::sort(out.begin(), out.end(), [](const GameInfo &a, const GameInfo &b) { return a.title < b.title; });
    return out;
}

std::vector<GameInfo> SampleLibrary::recents() {
    std::vector<GameInfo> out;
    for (const GameRef &r : recents_)
        if (const Sys *s = find(r.system)) out.push_back(make(*s, std::atoi(r.id.c_str()) - 1));
    return out;
}

bool SampleLibrary::toggleFavorite(const GameRef &game) {
    const std::string k = key(game);
    const bool now = favorites_.erase(k) == 0;
    if (now) favorites_.insert(k);
    ++revision_;
    return now;
}

void SampleLibrary::removeRecent(const GameRef &game) {
    recents_.erase(std::remove_if(recents_.begin(), recents_.end(),
                                  [&](const GameRef &r) { return r.system == game.system && r.id == game.id; }),
                   recents_.end());
    ++revision_;
}

namespace {
// The words of a text (letters, digits and any non-ASCII byte), lower case.
void words(const std::string &text, std::vector<std::string> &out) {
    std::string w;
    for (unsigned char ch : text) {
        if (ch >= 0x80 || std::isalnum(ch)) w.push_back(char(std::tolower(ch)));
        else if (!w.empty()) { out.push_back(w); w.clear(); }
    }
    if (!w.empty()) out.push_back(w);
}
}  // namespace

// The Classic rule: every term of the query starts a word of the title or the system name.
bool SampleLibrary::matchesSearch(const std::string &title, const std::string &systemName, const std::string &query) {
    std::vector<std::string> terms, hay;
    words(query, terms);
    if (terms.empty()) return false;
    words(title, hay);
    words(systemName, hay);
    for (const std::string &term : terms) {
        bool found = false;
        for (const std::string &w : hay)
            if (w.compare(0, term.size(), term) == 0) { found = true; break; }
        if (!found) return false;
    }
    return true;
}

void SampleLibrary::setSearch(const std::string &query, const SystemId &scope, int owner) {
    ++revision_;
    if (query.empty()) { searches_.erase(owner); return; }
    SearchState &state = searches_[owner];
    state = SearchState();
    state.query = query;
    // Synchronous, so done at once. Like the device: all systems also match the system's name.
    for (const Sys &s : systems_) {
        if (s.hidden || (!scope.empty() && scope != s.id)) continue;
        for (int i = 0; i < s.count && int(state.results.size()) <= SearchState::kMaxSearchResults; ++i) {
            GameInfo g = make(s, i);
            if (matchesSearch(g.title, scope.empty() ? g.systemName : std::string(), query)) state.results.push_back(g);
        }
    }
    if (int(state.results.size()) > SearchState::kMaxSearchResults) {   // one more than shown: "500+"
        state.results.pop_back();
        state.more = true;
    }
}

SearchState SampleLibrary::searchState(int owner) {
    const auto it = searches_.find(owner);
    return it == searches_.end() ? SearchState() : it->second;
}

ui::ImagePtr SampleLibrary::achievementImage(const std::string &path) {
    uint32_t h = 2166136261u;
    for (char c : path) h = (h ^ uint8_t(c)) * 16777619u;
    auto img = std::make_shared<ui::Image>(64, 64);
    const bool locked = path.find("_lock") != std::string::npos;
    const uint32_t base = locked ? 0xFF4A4F5Cu : (0xFF000000u | (((h >> 3) & 0x7F) + 0x50) << 16 | (((h >> 11) & 0x7F) + 0x50) << 8 | (((h >> 19) & 0x7F) + 0x50));
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) img->row(y)[x] = (x < 4 || y < 4 || x >= 60 || y >= 60) ? 0xFF1E2230u : base;
    img->setOpaque(true);
    return img;
}

RaGameProgress SampleLibrary::gameAchievements(const GameRef &ref, const std::string &) {
    RaGameProgress g;
    // The host runner can show the other answers: PATSGUI_SAMPLE_ACH=noset|failed (a development aid; the device never sets it).
    if (const char *mode = std::getenv("PATSGUI_SAMPLE_ACH")) {
        if (std::string(mode) == "noset") { g.phase = RaGameProgress::Phase::NoSet; return g; }
        if (std::string(mode) == "failed") { g.phase = RaGameProgress::Phase::Failed; return g; }
    }
    (void)ref;
    g.phase = RaGameProgress::Phase::Ready;
    g.title = "Street Fighter II Turbo: Hyper Fighting";
    g.achieved = {{"Protagonist's Pride", "Win a round with Ryu on any difficulty", "2001", 2, "29 Nov 2026", false}};
    g.notAchieved = {{"National Pride", "Win a match as the fighter of your country", "2002", 2, "", false},
                     {"Knock Out", "Win a round by a knock out", "2003", 3, "", false},
                     {"Masked Fighter", "Win a match as Balrog", "2004", 3, "", false},
                     {"Tiger Victory", "Win a match as Sagat without losing a round", "2005", 5, "", false},
                     {"Karate Baka Ichidai", "Beat the game as Ken on the default difficulty", "2006", 10, "", false},
                     {"Washizaki", "Beat the game as M. Bison on level 8 difficulty", "2007", 25, "", false}};
    g.earned = 1;
    g.total = 7;
    g.pointsEarned = 2;
    g.pointsTotal = 50;
    return g;
}

ScreenshotState SampleLibrary::gameScreenshots(const GameRef &game) {
    ScreenshotState s;
    // Every 5th game has none, to exercise the empty state.
    if (std::atoi(game.id.c_str()) % 5 == 0) { s.phase = ScreenshotState::Phase::Missing; return s; }
    s.phase = ScreenshotState::Phase::Ready;
    s.count = 4;
    return s;
}

Art SampleLibrary::gameScreenshot(const GameRef &game, int index, ArtSize size, bool) {
    Art a;
    if (index < 0 || index >= gameScreenshots(game).count) return a;
    const ArtBounds b = artBounds(size);
    a.image = art(key(game) + "|shot" + std::to_string(index), b.width, b.width * 3 / 4, false);
    return a;
}

std::vector<FilterChoice> SampleLibrary::filterChoices(FilterField field, const SystemId &scope) {
    std::vector<FilterChoice> out;
    int games = 0;
    for (const Sys &s : systems_) if (scope.empty() || s.id == scope) games += s.count;
    if (field == FilterField::Genre) out = {{"Platform", games / 3}, {"Puzzle", games / 3}, {"Sports", games / 3}};
    if (field == FilterField::Players) out = {{"1", games / 2}, {"2+", games / 2}};
    if (field == FilterField::Rating) out = {{"3+", games * 2 / 3}, {"4+", games / 3}};
    return out;
}

GameDetail SampleLibrary::detail(const GameRef &game) {
    GameDetail d;
    if (const Sys *s = find(game.system)) d.info = make(*s, std::atoi(game.id.c_str()) - 1);
    d.file = d.info.title + ".sample";
    if (d.info.versionCount > 1) d.versions = {{"v1", "Region X", "Region X", "", 3145728}, {"v2", "Region Y (MSU-1)", "Region Y (MSU-1)", "", 424227544}};
    d.year = d.info.year;
    d.coreFile = d.info.coreFound ? "Example-core_20260101.rbf" : std::string();
    d.romFile = d.info.checked ? d.info.title + ".zip" : std::string();
    d.players = "1-2";
    d.genre = genreOf(std::atoi(game.id.c_str()) - 1);
    d.developer = "Sample Works";
    d.publisher = "Example Games";
    {   // every third sample game has too few votes for a rating
        const int n = std::atoi(game.id.c_str());
        if (n % 3 != 0) { d.rating = std::to_string(3 + n % 3) + "." + std::to_string(n % 10) + "0"; d.ratingVotes = std::to_string(120 + n * 7); }
    }
    if (showDescriptions_) {   // every other sample game has a long one, to show the "Read more..." row
        d.overview = "A generic description of a sample title. It exists only to fill the layout.";
        if (std::atoi(game.id.c_str()) % 2 == 1)
            d.overview += " It goes on for a while, as a real one does: the story of the game, who plays whom, where it happens, what the player does there and why. "
                          "It mentions the levels, the bosses and the music, and it is far too long to stand below the picture in full. Then it tells how the game was made, by whom "
                          "and in which year, how it was received at the time and what the critics wrote about it, and which of the sequels is the one to play first.";
    }
    return d;
}

LaunchResult SampleLibrary::launch(const GameRef &game, const std::string &versionId) {
    LaunchResult r;
    const GameDetail d = detail(game);
    r.status = (d.versions.size() > 1 && versionId.empty()) ? LaunchStatus::NeedsVersion : LaunchStatus::Started;
    if (r.status == LaunchStatus::Started) standDown_ = true;
    return r;
}

Art SampleLibrary::discArt(ArtSize size) {
    Art a;
    if (disc_.media != DiscStatus::Media::Readable) return a;
    const ArtBounds b = artBounds(size);
    a.image = art("disc", b.width, b.height, false);
    return a;
}

Art SampleLibrary::discScreenshot(int index, ArtSize size) {
    Art a;
    if (index < 0 || index >= disc_.screenshotCount) return a;
    const ArtBounds b = artBounds(size);
    a.image = art("shot" + std::to_string(index), b.width, b.width * 3 / 4, false);
    return a;
}

// ---- the sample preview

void SampleLibrary::focusPreview(const GameRef &game, int slotWidth, int slotHeight) {
    previewTouched_ = true;
    previewSlotW_ = slotWidth;
    previewSlotH_ = slotHeight;
    const std::string key = game.system + "|" + game.id;
    if (key != previewKey_) { previewKey_ = key; previewTime_ = 0.0f; previewImage_.reset(); ++revision_; }
}

DiscBackupPlan SampleLibrary::backupPlan() {
    DiscBackupPlan plan;
    if (disc_.media != DiscStatus::Media::Readable || disc_.console == DiscStatus::Console::Unknown) return plan;
    plan.available = true;
    plan.name = "Sample Disc (Europe)";
    plan.targets.push_back({"/media/usb0", "usb0", 27ull << 30, 477ull << 30});
    return plan;
}

bool SampleLibrary::startBackup(const std::string &targetId) {
    const DiscBackupPlan plan = backupPlan();
    if (!plan.available || backup_.phase == DiscBackupState::Phase::Running) return false;
    backup_ = DiscBackupState();
    backup_.phase = DiscBackupState::Phase::Running;
    backup_.name = plan.name;
    backup_.target = targetId.empty() ? "usb0" : targetId.substr(targetId.find_last_of('/') + 1);
    backup_.totalBytes = 514ull << 20;
    backupSeconds_ = 0.0f;
    ++revision_;
    return true;
}

DiscBackupState SampleLibrary::backupState() { return backup_; }

BoxartSearch SampleLibrary::boxartSearch() {
    BoxartSearch s;
    if (boxartClock_ < 0) return s;
    const char *names[3] = {"libretro", "TheGamesDB", "ScreenScraper"};
    const bool none = std::atoi(boxartGame_.id.c_str()) % 6 == 0;
    const char *notes[3][2] = {{"USA", "Europe"}, {"Front", "Alternate"}, {"Japan", "World"}};
    for (int source = 0; source < 3 && !none; ++source) {
        if (boxartClock_ < 0.6f * float(source + 1)) break;
        for (int i = 0; i < 2; ++i) {
            BoxartCandidate c;
            c.id = key(boxartGame_) + "#" + std::to_string(source * 2 + i);
            c.source = names[source];
            c.note = notes[source][i];
            s.candidates.push_back(c);
        }
    }
    // Every ninth game: TheGamesDB refuses (limit reached), to show a source that went wrong next to ones that did not.
    const bool refused = std::atoi(boxartGame_.id.c_str()) % 9 == 0;
    for (int source = 0; source < 3; ++source) {
        BoxartSourceResult r;
        r.name = names[source];
        r.done = boxartClock_ >= 0.6f * float(source + 1);
        for (const BoxartCandidate &c : s.candidates) if (c.source == r.name) ++r.found;
        if (r.done && source == 1 && refused) r.problem = "TheGamesDB refused the request (limit reached or key not accepted)";
        s.sources.push_back(r);
    }
    if (refused) {   // nothing from TheGamesDB for such a game
        std::vector<BoxartCandidate> kept;
        for (const BoxartCandidate &c : s.candidates) if (c.source != "TheGamesDB") kept.push_back(c);
        s.candidates = kept;
        for (BoxartSourceResult &r : s.sources) if (r.name == "TheGamesDB") r.found = 0;
    }
    s.phase = boxartClock_ < 1.8f ? BoxartSearch::Phase::Searching : BoxartSearch::Phase::Ready;
    return s;
}

Art SampleLibrary::boxartCandidateArt(const std::string &id) {
    const ArtBounds b = artBounds(ArtSize::Grid);
    Art a;
    a.image = art("boxart|" + id, b.width, b.height, false);
    return a;
}

void SampleLibrary::update(float dt) {
    if (boxartClock_ >= 0) boxartClock_ += dt;
    if (boxartSaveClock_ >= 0 && boxartSaveClock_ < 1.0f) {
        boxartSaveClock_ += dt;
        if (boxartSaveClock_ >= 1.0f) { boxartOverride_[key(boxartGame_)] = boxartChosen_; ++revision_; }
    }
    if (backup_.phase == DiscBackupState::Phase::Running) {
        backupSeconds_ += dt;
        const float done = std::min(1.0f, backupSeconds_ / 10.0f);
        backup_.doneBytes = uint64_t(double(backup_.totalBytes) * done);
        backup_.bytesPerSecond = double(backup_.totalBytes) / 10.0;
        backup_.secondsLeft = backupSeconds_ > 2.0f ? int((1.0f - done) * 10.0f + 0.5f) : -1;
        if (done >= 1.0f) {
            backup_.phase = DiscBackupState::Phase::Done;
            backup_.path = "/media/usb0/games/Saturn/" + backup_.name;
            backup_.verified = 215410;
        }
        ++revision_;
    }
    const bool was = previewActive_;
    previewActive_ = previewTouched_;
    previewTouched_ = false;
    if (!previewActive_) {
        if (was) { previewTime_ = 0.0f; previewKey_.clear(); previewImage_.reset(); ++revision_; }
        return;
    }
    const float before = previewTime_;
    previewTime_ += dt;
    constexpr float kCountdown = 3.0f;
    if (previewTime_ < kCountdown) {
        if (int(before) != int(previewTime_)) ++revision_;   // the status line counts down
        return;
    }
    // Playing: a new frame about every 1/15 s, drawn into the one buffer.
    previewFrameTime_ += dt;
    if (!previewImage_ || previewFrameTime_ >= 1.0f / 15.0f) {
        previewFrameTime_ = 0.0f;
        const std::shared_ptr<ui::Image> before = previewImage_;
        paintPreviewFrame();
        if (previewImage_ != before) ++revision_;   // the first frame (or a new size) changes what is shown
        ++previewSerial_;
    }
}

PreviewState SampleLibrary::preview() {
    PreviewState p;
    if (!previewActive_ && !previewTouched_) return p;
    if (previewTime_ < 3.0f) p.status = "Video plays in: " + std::to_string(3 - int(previewTime_)) + " s";
    else p.playing = previewImage_ != nullptr;
    return p;
}

// A moving test pattern: diagonal bars over a gradient, with a bouncing block.
void SampleLibrary::paintPreviewFrame() {
    const int w = std::min(320, std::max(16, previewSlotW_)), h = std::min(240, std::max(16, previewSlotH_));
    if (!previewImage_ || previewImage_->width() != w || previewImage_->height() != h) {
        previewImage_ = std::make_shared<ui::Image>(w, h);
        previewImage_->setOpaque(true);
    }
    const int t = int((previewTime_ - 3.0f) * 60.0f);
    const int rangeX = std::max(1, w - 40), rangeY = std::max(1, h - 40);
    const int bx = std::abs((t * 3) % (2 * rangeX) - rangeX), by = std::abs((t * 2) % (2 * rangeY) - rangeY);
    for (int y = 0; y < h; ++y) {
        uint32_t *row = previewImage_->row(y);
        for (int x = 0; x < w; ++x) {
            const int bar = ((x + y + t * 2) / 24) % 2;
            const int r = 40 + 120 * x / w, g = 40 + 120 * y / h, b = bar ? 200 : 90;
            uint32_t c = 0xFF000000u | uint32_t(r) << 16 | uint32_t(g) << 8 | uint32_t(b);
            if (x >= bx && x < bx + 40 && y >= by && y < by + 40) c = 0xFFFFFFFFu;
            row[x] = c;
        }
    }
}

}  // namespace patsgui

// ---- Game playlists (the sample keeps them in memory)

namespace patsgui {

SampleLibrary::UserList *SampleLibrary::userList(const std::string &id) {
    for (UserList &l : userLists_)
        if (l.id == id) return &l;
    return nullptr;
}

std::vector<PlaylistInfo> SampleLibrary::playlists() {
    std::vector<PlaylistInfo> out;
    out.push_back({kFavoritesList, "Favorites", "star", true, int(favorites().size())});
    out.push_back({kRecentList, "Recently played", "clock-history", true, int(recents().size())});
    for (const UserList &l : userLists_) out.push_back({l.id, l.name, l.icon, false, int(l.keys.size())});
    return out;
}

std::vector<GameInfo> SampleLibrary::playlistGames(const std::string &list) {
    if (list == kFavoritesList) return favorites();
    if (list == kRecentList) return recents();
    std::vector<GameInfo> out;
    if (const UserList *l = userList(list)) {
        for (const std::string &k : l->keys) {
            const size_t slash = k.find('/');
            if (const Sys *s = find(k.substr(0, slash))) out.push_back(make(*s, std::atoi(k.c_str() + slash + 1) - 1));
        }
        std::sort(out.begin(), out.end(), [](const GameInfo &a, const GameInfo &b) { return a.title < b.title; });
    }
    return out;
}

std::vector<std::string> SampleLibrary::playlistsWithGame(const GameRef &game) {
    std::vector<std::string> out;
    if (favorites_.count(key(game))) out.push_back(kFavoritesList);
    for (const UserList &l : userLists_)
        if (l.keys.count(key(game))) out.push_back(l.id);
    return out;
}

PlaylistResult SampleLibrary::addToPlaylist(const GameRef &game, const std::string &list) {
    if (list == kRecentList) return PlaylistResult::Reserved;
    if (list == kFavoritesList) {
        if (favorites_.count(key(game))) return PlaylistResult::Duplicate;
        toggleFavorite(game);
        return PlaylistResult::Ok;
    }
    UserList *l = userList(list);
    if (!l) return PlaylistResult::NotFound;
    if (!l->keys.insert(key(game)).second) return PlaylistResult::Duplicate;
    ++revision_;
    return PlaylistResult::Ok;
}

PlaylistResult SampleLibrary::removeFromPlaylist(const GameRef &game, const std::string &list) {
    if (list == kRecentList) { removeRecent(game); return PlaylistResult::Ok; }
    if (list == kFavoritesList) {
        if (favorites_.count(key(game))) toggleFavorite(game);
        return PlaylistResult::Ok;
    }
    UserList *l = userList(list);
    if (!l) return PlaylistResult::NotFound;
    l->keys.erase(key(game));
    ++revision_;
    return PlaylistResult::Ok;
}

PlaylistResult SampleLibrary::checkPlaylistName(const std::string &name, std::string &clean, const std::string &ignoreList) {
    size_t a = 0, b = name.size();
    while (a < b && name[a] == ' ') ++a;
    while (b > a && name[b - 1] == ' ') --b;
    clean = name.substr(a, b - a);
    if (clean.empty()) return PlaylistResult::Empty;
    size_t chars = 0;
    for (unsigned char c : clean) if ((c & 0xC0) != 0x80) ++chars;
    if (chars > 32) return PlaylistResult::TooLong;
    auto low = [](std::string t) { for (char &c : t) c = char(std::tolower((unsigned char)c)); return t; };
    const std::string k = low(clean);
    if (k == "favorites" || k == "recently played") return PlaylistResult::Reserved;
    for (const UserList &l : userLists_)
        if (l.id != ignoreList && low(l.name) == k) return PlaylistResult::Exists;
    return PlaylistResult::Ok;
}

PlaylistResult SampleLibrary::createPlaylist(const std::string &name, const std::string &icon, std::string &idOut) {
    std::string clean;
    const PlaylistResult r = checkPlaylistName(name, clean);
    if (r != PlaylistResult::Ok) return r;
    UserList l;
    l.id = "sample" + std::to_string(nextListId_++);
    l.name = clean;
    l.icon = icon.empty() ? "images" : icon;
    idOut = l.id;
    userLists_.push_back(std::move(l));
    std::sort(userLists_.begin(), userLists_.end(), [](const UserList &a, const UserList &b) {
        std::string x = a.name, y = b.name;
        for (char &c : x) c = char(std::tolower((unsigned char)c));
        for (char &c : y) c = char(std::tolower((unsigned char)c));
        return x < y;
    });
    ++revision_;
    return PlaylistResult::Ok;
}

PlaylistResult SampleLibrary::renamePlaylist(const std::string &list, const std::string &name) {
    UserList *l = userList(list);
    if (!l) return PlaylistResult::NotFound;
    std::string clean;
    const PlaylistResult r = checkPlaylistName(name, clean, list);
    if (r != PlaylistResult::Ok) return r;
    l->name = clean;
    std::sort(userLists_.begin(), userLists_.end(), [](const UserList &a, const UserList &b) {
        std::string x = a.name, y = b.name;
        for (char &c : x) c = char(std::tolower((unsigned char)c));
        for (char &c : y) c = char(std::tolower((unsigned char)c));
        return x < y;
    });
    ++revision_;
    return PlaylistResult::Ok;
}

PlaylistResult SampleLibrary::setPlaylistIcon(const std::string &list, const std::string &icon) {
    UserList *l = userList(list);
    if (!l) return PlaylistResult::NotFound;
    l->icon = icon;
    ++revision_;
    return PlaylistResult::Ok;
}

PlaylistResult SampleLibrary::deletePlaylist(const std::string &list) {
    for (size_t i = 0; i < userLists_.size(); ++i)
        if (userLists_[i].id == list) {
            userLists_.erase(userLists_.begin() + long(i));
            ++revision_;
            return PlaylistResult::Ok;
        }
    return PlaylistResult::NotFound;
}

}  // namespace patsgui
