#include "app/GameOptionsView.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "app/ListDetail.h"
#include "app/ModalInput.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {

namespace {

using ui::Text;

// "Disk 2" before "Disk 10": digit runs compare as numbers, the rest without regard to case.
bool naturalLess(const std::string &a, const std::string &b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char x = static_cast<unsigned char>(a[i]), y = static_cast<unsigned char>(b[j]);
        if (std::isdigit(x) && std::isdigit(y)) {
            size_t ie = i, je = j;
            while (ie < a.size() && std::isdigit(static_cast<unsigned char>(a[ie]))) ++ie;
            while (je < b.size() && std::isdigit(static_cast<unsigned char>(b[je]))) ++je;
            size_t is = i, js = j;
            while (is + 1 < ie && a[is] == '0') ++is;
            while (js + 1 < je && b[js] == '0') ++js;
            if (ie - is != je - js) return ie - is < je - js;
            const int c = a.compare(is, ie - is, b, js, je - js);
            if (c != 0) return c < 0;
            i = ie; j = je;
            continue;
        }
        const int lx = std::tolower(x), ly = std::tolower(y);
        if (lx != ly) return lx < ly;
        ++i; ++j;
    }
    return a.size() - i < b.size() - j;
}

// Which floppy of a set starts first: lower is better. A boot disk, then disk 1, then side A, then the rest in order; a save disk never.
int floppyStartRank(const std::string &label) {
    std::string l = label;
    for (char &c : l) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (l.find("save") != std::string::npos) return 1000;
    const auto has = [&l](const char *word) { return l.find(word) != std::string::npos; };
    const auto numbered = [&l](const char *word, char digit) {   // "disk 1" or "file 1", not "disk 10"
        for (size_t at = l.find(word); at != std::string::npos; at = l.find(word, at + 1)) {
            size_t i = at + std::string(word).size();
            while (i < l.size() && l[i] == ' ') ++i;
            if (i < l.size() && l[i] == digit && (i + 1 >= l.size() || !std::isdigit(static_cast<unsigned char>(l[i + 1])))) return true;
        }
        return false;
    };
    int rank = 100;
    if (has("boot")) rank = 0;
    else if (numbered("disk", '1') || numbered("disc", '1') || numbered("file", '1')) rank = 10;
    else if (has("side a")) rank = 20;
    if (has("side b")) ++rank;
    return rank;
}

}  // namespace

void GameOptionsView::registerStrings(ui::Catalog &c) {
    c.set("options.title", "Game options");
    c.set("sliding.system", "System");
    c.set("sliding.core", "Core");
    c.set("sliding.noinfo.title", "No game information yet");
    c.set("sliding.noinfo.why", "Developer, publisher, genre, year and players come from the libretro database. No account is needed.");
    c.set("sliding.noinfo.next", "Open Settings, then Game data, and choose Game info.");
    c.set("options.field.genre", "Genre");
    c.set("options.field.developer", "Developer");
    c.set("options.field.publisher", "Publisher");
    c.set("options.field.year", "Year");
    c.set("options.field.players", "Players");
    c.set("options.field.rating", "Rating");
    c.set("options.field.overview", "Overview");
    c.set("options.screenshots", "Screenshots");
    c.set("options.versions", "ROMs");   // sentence case is the framework rule
    c.set("options.discs", "Discs");
    c.set("options.floppies", "Floppies");
    c.set("options.standard", "Standard");
    c.set("options.achievements", "Achievements");
    c.set("options.boxart", "Set different box art");
    BoxartPicker::registerStrings(c);
    c.set("options.achievements.none", "None for this game");
    c.set("options.achievements.failed", "Could not check");
    AchievementsList::registerStrings(c);
}

void GameOptionsView::open(const GameRef &game) {
    if (game.empty()) return;
    game_ = game;
    detail_ = library_.detail(game);
    // Classic lists the versions by label; the game's own path is the one preselected. Versions that differ in their core only (an
    // arcade game in _Arcade and in _Extra) list the newest core first, and the newest core is the one preselected.
    std::stable_sort(detail_.versions.begin(), detail_.versions.end(), [](const GameVersion &a, const GameVersion &b) {
        if (a.group != b.group) return naturalLess(a.group, b.group);
        return a.coreDate > b.coreDate;
    });
    view_.reset();
    int selected = -1;
    std::string group;
    for (size_t i = 0; i < detail_.versions.size(); ++i)
        if (detail_.versions[i].id == game.id) { selected = int(i); group = detail_.versions[i].group; }
    if (selected >= 0) {
        for (size_t i = 0; i < detail_.versions.size(); ++i)   // sorted: the first of the group is its newest core
            if (detail_.versions[i].group == group) { selected = int(i); break; }
        view_.setSelectedVersion(selected);
    }
    if (detail_.floppyBased) {   // the floppies of a game: the one to start from is preselected (boot disk, disk 1, side A), a save disk never
        size_t best = 0;
        for (size_t i = 1; i < detail_.versions.size(); ++i)
            if (floppyStartRank(detail_.versions[i].label) < floppyStartRank(detail_.versions[best].label)) best = i;
        view_.setSelectedVersion(int(best));
    }
    for (size_t i = 0; i < detail_.versions.size(); ++i)   // the version the user chose is what a plain start takes, so it is preselected
        if (detail_.versions[i].id == detail_.chosenVersion) view_.setSelectedVersion(int(i));
    for (size_t i = 0; i < detail_.versions.size(); ++i)   // an MSU-1 patched version is the one to start, whatever else is remembered
        if (isMsuVersion(detail_.versions[i].id)) { view_.setSelectedVersion(int(i)); break; }
    view_.setVersionCount(int(detail_.versions.size()));
    achievements_.setImages([this](const std::string &path) { return library_.achievementImage(path); });
    library_.gameScreenshots(game_);   // starts the online lookup for this game only
    infoWait_ = 0.f;
    infoAge_ = 0.f;
    open_ = true;
}

std::string GameOptionsView::selectedVersionId() const {
    if (detail_.versions.empty()) return std::string();
    return detail_.versions[size_t(std::max(0, std::min(view_.selectedVersion(), int(detail_.versions.size()) - 1)))].id;
}

void GameOptionsView::close() {
    open_ = false;
    achievements_.close();
    boxart_.close();
    viewer_ = ui::ModalStack();
}

bool GameOptionsView::update(float dt) {
    // The Achievements row appears (or changes) when RetroAchievements has answered: a redraw then, not at the next key press.
    bool changed = false;
    // The description and facts arrive from the online lookups after the panel is open: look again every two seconds, for a minute.
    // Only the facts are taken over; the versions and the selection stay as they are.
    if (open_ && infoAge_ < 60.f) {
        infoAge_ += dt;
        infoWait_ += dt;
        if (infoWait_ >= 2.f) {
            infoWait_ = 0.f;
            const GameDetail fresh = library_.detail(game_);
            if (fresh.overview != detail_.overview || fresh.year != detail_.year || fresh.players != detail_.players ||
                fresh.genre != detail_.genre || fresh.developer != detail_.developer || fresh.publisher != detail_.publisher ||
                fresh.rating != detail_.rating) {
                detail_.overview = fresh.overview;
                detail_.year = fresh.year;
                detail_.players = fresh.players;
                detail_.genre = fresh.genre;
                detail_.developer = fresh.developer;
                detail_.publisher = fresh.publisher;
                detail_.rating = fresh.rating;
                detail_.ratingVotes = fresh.ratingVotes;
                changed = true;
            }
        }
    }
    // A was pressed while the screenshot was still loading: open the viewer as soon as a picture is there (not forever: ten seconds).
    if (shotPending_) {
        shotWait_ += dt;
        if (!viewer_.empty() || shotWait_ > 10.f) shotPending_ = false;
        else if (openViewer()) { shotPending_ = false; changed = true; }
    }
    // The viewer is open on thumbnails while the large pictures arrive (not for ever: half a minute).
    if (!viewer_.empty() && !viewerComplete_) {
        viewerWait_ += dt;
        if (viewerWait_ > 30.f) viewerComplete_ = true;
        else {
            const int shot = viewerShots_.empty() ? 0 : viewerShots_[size_t(std::max(0, std::min(viewer_.topSelected(), int(viewerShots_.size()) - 1)))];
            std::vector<ui::ImagePtr> images = viewerImages();
            if (!images.empty()) {
                int at = 0;
                for (size_t i = 0; i < viewerShots_.size(); ++i)
                    if (viewerShots_[i] <= shot) at = int(i);
                viewer_.replaceTop(ui::Modal::viewer(images));
                for (int i = 0; i < at; ++i) viewer_.handle(ui::ModalEvent::Right);
                changed = true;
            }
        }
    }
    if (open_) {
        const RaGameProgress ra = library_.gameAchievements(game_, selectedVersionId());
        if (ra.phase != seenPhase_ || ra.earned != seenEarned_ || ra.total != seenTotal_) {
            seenPhase_ = ra.phase;
            seenEarned_ = ra.earned;
            seenTotal_ = ra.total;
            changed = true;
        }
    }
    if (boxart_.isOpen() && boxart_.update(dt)) changed = true;
    // The video preview runs only behind the detail view: not behind the screenshot viewer and not behind the achievements list (a running video
    // there keeps redrawing the whole screen and would paint its last frame over the list).
    if (open_ && viewer_.empty() && !achievements_.isOpen() && !boxart_.isOpen()) slot_.update(game_);
    return changed;
}


DetailSubject GameOptionsView::subject() {
    DetailSubject s;
    const PreviewSlot::Picture pic = slot_.picture(game_, ArtSize::Detail, true, true);   // Classic: the Game options ignore "Show box art"
    s.picture = pic.image;
    s.pictureIsVideo = pic.video;
    s.pictureLoading = pic.loading;
    s.pictureLoadingText = Text::key("picture.loading");
    s.pictureNoneText = Text::key("picture.none");
    s.pictureStatus = slot_.status();
    s.title = detail_.info.title;
    // The CRT displays (480p, 240p) do not show the description (little room); the screenshots are back, as a low strip.
    if (!detail_.overview.empty() && !compactDisplay()) {   // the description, once a service has told it (DetailView shows it where there is room)
        s.overviewLabel = Text::key("options.field.overview");
        s.readMoreLabel = Text::key("detail.readMore");
        s.overview = detail_.overview;
        s.overviewUnderPicture = true;
    }
    {   // the game's facts (libretro database, Settings -> Game data -> Game info); a fact that is unknown is not shown
        auto add = [&](const char *labelKey, const std::string &value) {
            DetailFact f;
            f.label = Text::key(labelKey);
            f.value = value;
            s.facts.push_back(f);
        };
        s.subline = detail_.genre;
        s.sublineRest = detail_.year;
        const std::string dev = detail_.developer.empty() ? std::string() : Text::key("options.field.developer").str() + " " + detail_.developer;
        const std::string pub = detail_.publisher.empty() ? std::string() : Text::key("options.field.publisher").str() + " " + detail_.publisher;
        s.techLine = ui::joinParts({dev, pub});
        if (!detail_.players.empty()) {
            DetailChip c;
            c.icon = "person-fill";
            c.text = detail_.players;
            s.chips.push_back(c);
        }
        const std::string stars = ListDetail::ratingShort(detail_);
        if (!stars.empty()) {
            DetailChip c;
            c.icon = "star-fill";
            c.text = stars;
            c.warm = true;
            s.chips.push_back(c);
        }
    }
    for (const GameVersion &v : detail_.versions) {
        s.versions.push_back(v.label.empty() ? Text::key("options.standard").str() : v.label);
        s.versionSizes.push_back(std::string());   // the file size is not shown (nobody needs it)
    }
    if (s.versions.empty()) { s.versions.push_back(Text::key("options.standard").str()); s.versionSizes.push_back(std::string()); }   // one ROM: one row, as in Classic
    s.versionsLabel = Text::key(detail_.discBased ? "options.discs" : detail_.floppyBased ? "options.floppies" : "options.versions");
    s.startLabel = Text::key("hint.startGame");
    s.boxartShown = library_.canChooseBoxart(game_);
    s.boxartLabel = Text::key("options.boxart");
    // RetroAchievements: a row once the lookup has an answer. With a set: "1 / 32" and A opens the list. Without one: "None" (muted). When the lookup failed:
    // "Could not check" (muted; it is asked again later). While it is still working, and for a system the host cannot hash, there is no row.
    const RaGameProgress ra = library_.gameAchievements(game_, selectedVersionId());
    if (ra.phase == RaGameProgress::Phase::Ready && ra.total > 0) {
        s.achievementsShown = true;
        s.achievementsLabel = Text::key("options.achievements");
        s.achievementsValue = std::to_string(ra.earned) + " / " + std::to_string(ra.total);
    } else if (ra.phase == RaGameProgress::Phase::NoSet || (ra.phase == RaGameProgress::Phase::Ready && ra.total == 0)) {
        s.achievementsShown = true;
        s.achievementsFocusable = false;
        s.achievementsLabel = Text::key("options.achievements");
        s.achievementsValue = Text::key("options.achievements.none").str();
    } else if (ra.phase == RaGameProgress::Phase::Failed) {
        s.achievementsShown = true;
        s.achievementsFocusable = false;
        s.achievementsLabel = Text::key("options.achievements");
        s.achievementsValue = Text::key("options.achievements.failed").str();
    }
    if (!compactDisplay()) s.shotsLabel = Text::key("options.screenshots");   // CRT: the thumbnails speak for themselves, the line goes to the facts
    const ScreenshotState shots = library_.gameScreenshots(game_);
    switch (shots.phase) {
        case ScreenshotState::Phase::Idle: s.shotsPhase = ShotsPhase::Missing; break;
        case ScreenshotState::Phase::Searching: s.shotsPhase = ShotsPhase::Searching; break;
        case ScreenshotState::Phase::Ready: s.shotsPhase = ShotsPhase::Ready; break;
        case ScreenshotState::Phase::Missing: s.shotsPhase = ShotsPhase::Missing; break;
    }
    s.shotCount = shots.count;
    if (!library_.showGameScreenshots()) s.shotsPhase = ShotsPhase::None;   // no strip: the room goes to the rest
    s.shot = [this](int index, ArtSize size) { return library_.gameScreenshot(game_, index, size, true); };
    return s;
}

void GameOptionsView::start() {
    const std::string version = detail_.versions.empty() ? std::string() : detail_.versions[size_t(view_.selectedVersion())].id;
    library_.launch(game_, version);   // on failure the host shows the error and the panel stays
}

std::vector<ui::ImagePtr> GameOptionsView::viewerImages() {
    std::vector<ui::ImagePtr> images;
    viewerShots_.clear();
    viewerComplete_ = true;
    const int count = std::min(library_.gameScreenshots(game_).count, DetailView::kMaxShots);
    for (int i = 0; i < count; ++i) {
        Art art = library_.gameScreenshot(game_, i, ArtSize::Detail, true);
        if (!art.image) {
            viewerComplete_ = false;
            art = library_.gameScreenshot(game_, i, ArtSize::Grid, true);   // the thumbnail of the strip until the large picture is there
        }
        if (!art.image) continue;
        viewerShots_.push_back(i);
        images.push_back(art.image);
    }
    return images;
}

bool GameOptionsView::openViewer() {
    const int focus = view_.shotFocus();
    std::vector<ui::ImagePtr> images = viewerImages();
    if (images.empty()) return false;
    viewer_.push(ui::Modal::viewer(images));
    viewerWait_ = 0;
    int at = 0;
    for (size_t i = 0; i < viewerShots_.size(); ++i)
        if (viewerShots_[i] <= focus) at = int(i);
    for (int i = 0; i < at; ++i) viewer_.handle(ui::ModalEvent::Right);
    return true;
}

bool GameOptionsView::handle(Event event) {
    if (!open_) return false;
    shotPending_ = false;   // any key ends the wait for a screenshot
    if (!viewer_.empty()) {
        ui::ModalEvent me;
        if (toModalEvent(event, me)) viewer_.handle(me);   // the viewer ignores Up and Down; the rest waits
        return true;
    }
    if (achievements_.isOpen()) { achievements_.handle(event); return true; }   // Back goes back to the options
    if (boxart_.isOpen()) { boxart_.handle(event); return true; }
    if (event == Event::Back) { close(); return true; }
    const DetailView::Result r = view_.handle(event, subject());
    if (r.action == DetailView::Action::Start) start();
    else if (r.action == DetailView::Action::ShowShot) { if (!openViewer()) { shotPending_ = true; shotWait_ = 0; } }
    else if (r.action == DetailView::Action::Boxart) boxart_.open(game_);
    else if (r.action == DetailView::Action::ReadMore) {   // the whole description in a panel of its own (the viewer's stack holds any modal; A or B closes it)
        viewer_.push(ui::Modal::read(Text::key("options.field.overview"), Text::data(detail_.overview)));
        viewerComplete_ = true;
    }
    else if (r.action == DetailView::Action::Achievements) achievements_.open(library_.gameAchievements(game_, selectedVersionId()));
    return true;   // tabs, Select and the rest wait until the panel is closed
}

std::vector<ui::Hint> GameOptionsView::hints() const {
    if (!viewer_.empty()) return viewer_.hints();
    if (achievements_.isOpen()) return achievements_.hints();
    if (boxart_.isOpen()) return boxart_.hints();
    std::vector<ui::Hint> o = view_.hints(DetailSubject());
    o.push_back(ui::hint(ui::HintKey::B, "hint.close", true));
    return o;
}

void GameOptionsView::draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &all) {
    if (!open_) return;
    p.fillRect(all, ui::Color{0, 0, 0, uint8_t(ui::Alpha::scrimDialog)});
    const int usable = all.h - t.bottomBarHeight();
    const int W = std::min(t.px(1776), all.w - t.px(64)), H = std::min(t.px(800), usable - t.px(32));
    const ui::Rect panel{(all.w - W) / 2, std::max(t.px(16), (usable - H) / 2), W, H};
    ui::drawSurface(p, t, panel, ui::SurfaceRole::Raised, t.px(ui::Radius::panel));
    const ui::Rect in = panel.inset(t.px(ui::Space::pad));
    if (boxart_.isOpen()) {
        boxart_.draw(p, t, {in.x, in.y, in.w, std::max(0, in.h)});   // in place of the whole panel content (it has its own heading)
        return;
    }
    if (achievements_.isOpen()) {
        achievements_.draw(p, t, {in.x, in.y, in.w, std::max(0, in.h)});   // in place of the whole panel content (it has its own heading)
        return;
    }
    const int titleH = p.lineHeight(ui::FontRole::Bold, t.size(ui::TextRole::Heading));
    ui::drawLabel(p, t, {in.x, in.y, in.w, titleH}, Text::key("options.title").str(), ui::TextRole::Heading,
                  ui::TextTier::Primary, ui::Align::Left, true);
    const int top = in.y + titleH + t.px(ui::Space::titleGap);
    view_.draw(p, t, {in.x, top, in.w, std::max(0, in.bottom() - top)}, subject());
    // The video must fit the picture slot the view just drew.
    slot_.setSlotSize(view_.pictureRect().w, view_.pictureRect().h);
    slot_.noteSlot(view_.pictureRect());
    viewer_.draw(p, t, all);
}

}  // namespace patsgui
