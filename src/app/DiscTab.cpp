// The Disc tab: the optical drive and the disc in it, on the framework.
//
// One calm focus. Two kinds of page:
//   - a notice (no drive, no disc, reading, unsupported, unreadable): why, and what to do next;
//   - the disc page (readable): the artwork on the left; title, facts, overview, the one action and the
//     screenshots on the right. Focus is the Start button or one screenshot; A on a screenshot opens the
//     viewer (the framework's Modal::viewer).
// Everything comes through Library::disc() / discArt() / discScreenshot(); nothing blocks in draw.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string>
#include <vector>

#include "app/DetailView.h"
#include "app/ModalInput.h"
#include "app/Tab.h"
#include "ui-framework/kit/Components.h"
#include "ui-framework/kit/Data.h"
#include "ui-framework/kit/DetailPanel.h"
#include "ui-framework/kit/EmptyPage.h"
#include "ui-framework/kit/Input.h"
#include "ui-framework/kit/Modal.h"
#include "ui-framework/kit/PageHeader.h"
#include "ui-framework/kit/Primitives.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace {

bool isTabNumber(Event e) { int n; return isTabNumberEvent(e, n); }

using Media = DiscStatus::Media;
using Console = DiscStatus::Console;

constexpr int kMaxShots = 4;   // the strip shows the first four, as the Classic screen does

// ---- The tab

class DiscTab : public TabView {
public:
    explicit DiscTab(Services &s) : library_(s.library) {}

    // While the tab is the active one it keeps asking for the disc, so the library keeps watching the drive
    // and the artwork lookup, and a change (a disc inserted, artwork found) is drawn.
    bool update(float) override {
        if (shown_) library_.disc();
        return false;
    }
    void onHide() override { shown_ = false; }

    void onShow() override {
        shown_ = true;
        view_.reset();
        modals_ = ui::ModalStack();
        viewerOpen_ = false;
        infoOpen_ = false;
        backupStep_ = BackupStep::None;
        stopAsk_ = false;
        sync(library_.disc());
    }

    bool handle(Event e) override {
        const DiscStatus disc = sync(library_.disc());
        const DiscBackupState backup = library_.backupState();
        if (backup.phase != DiscBackupState::Phase::Idle) return handleBackupState(e, backup);
        if (backupStep_ != BackupStep::None) return handleBackupStep(e);
        if (viewerOpen_ || infoOpen_) return handleViewer(e);
        // Leaving the tab (or the GUI) abandons a start that is still re-checking, as the Classic screen does.
        if (disc.launching && (e == Event::TabPrev || e == Event::TabNext || isTabNumber(e) || e == Event::Back))
            library_.cancelDiscLaunch();
        if (disc.media == Media::Readable) {
            if (e == Event::Confirm || e == Event::Up || e == Event::Down || e == Event::Left || e == Event::Right) {
                const DetailView::Result r = view_.handle(e, subject(disc));
                if (r.action == DetailView::Action::Start) {
                    if (!disc.canStart() || disc.mglMissing) openWhy(disc);
                    else library_.startDisc();
                } else if (r.action == DetailView::Action::ShowShot) {
                    openViewer(disc, r.index);
                }
                return r.used;
            }
        } else if (e == Event::Confirm) {
            return false;
        }
        switch (e) {
            case Event::Select:     // Backup disc
                if (!canBackup(disc)) return false;
                openBackup();
                return true;
            case Event::X:
                if (disc.launching) return false;
                library_.rescanDisc();
                return true;
            case Event::Y:
                if (disc.media != Media::Readable || disc.console == Console::Unknown) return false;
                library_.reloadDiscArt();
                return true;
            default: return false;
        }
    }

    bool locked() const override {
        const DiscBackupState::Phase phase = library_.backupState().phase;
        // A running backup lets the user change tabs (it goes on in the background); its outcome waits to be read.
        return !modals_.empty() || (phase != DiscBackupState::Phase::Idle && phase != DiscBackupState::Phase::Running);
    }
    std::vector<ui::Hint> hints() const override {
        const DiscBackupState backup = library_.backupState();
        if (backup.phase != DiscBackupState::Phase::Idle) {
            if (backup.phase == DiscBackupState::Phase::Finishing) return {};
            return stateStack(backup, stopAsk_).hints();
        }
        if (viewerOpen_ || infoOpen_ || backupStep_ != BackupStep::None) return modals_.hints();
        const DiscStatus disc = library_.disc();
        std::vector<ui::Hint> h;
        const int shots = shotCount(disc);
        if (disc.media == Media::Readable && shots > 0)
            h.push_back(ui::hint(ui::HintKey::UpDown, "hint.move"));
        if (view_.onShot() && shots > 1) h.push_back(ui::hint(ui::HintKey::LeftRight, "hint.choose"));
        if (!disc.launching) h.push_back(ui::hint(ui::HintKey::X, "disc.hint.check"));
        if (disc.media == Media::Readable && disc.console != Console::Unknown)
            h.push_back(ui::hint(ui::HintKey::Y, "disc.hint.reloadArt"));
        if (canBackup(disc)) h.push_back(ui::hint(ui::HintKey::Select, "disc.hint.backup"));
        if (disc.media == Media::Readable && view_.onShot())
            h.push_back(ui::hint(ui::HintKey::A, "hint.viewShot", true));
        else if (disc.canStart() && !disc.mglMissing)
            h.push_back(ui::hint(ui::HintKey::A, "hint.startGame", true));
        else if (disc.media == Media::Readable)
            h.push_back(ui::hint(ui::HintKey::A, "disc.hint.why", true));
        return h;
    }

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area) override {
        const DiscStatus disc = sync(library_.disc());
        driveModel_ = disc.model;
        using namespace ui;
        PageHeaderSpec header;          // the page header, as on every tab: the title only
        header.title = Text::key("tab.disc");
        const Rect content = drawPageHeader(p, t, area, header);
        switch (disc.media) {
            case Media::NoDrive: {
                ui::EmptyPageSpec n;
                n.title = Text::key("disc.nodrive.title");
                n.why = Text::key("disc.nodrive.why");
                n.next = Text::key("disc.nodrive.next");
                drawCard(p, t, content, n);
                break;
            }
            case Media::NoDisc: {
                ui::EmptyPageSpec n;
                n.title = Text::key("disc.nodisc.title");
                n.why = Text::key("disc.nodisc.why");
                n.next = Text::key("disc.nodisc.next");
                drawCard(p, t, content, n);
                break;
            }
            case Media::Checking: {
                ui::EmptyPageSpec n;
                n.tone = Tone::Neutral;
                n.icon = IconId::Clock;
                n.title = Text::key("disc.checking.title");
                n.why = Text::key("disc.checking.why");
                drawCard(p, t, content, n);
                break;
            }
            case Media::Unsupported: {
                ui::EmptyPageSpec n;
                n.tone = Tone::Warning;
                n.icon = IconId::Alert;
                n.title = Text::key("disc.unsupported.title");
                n.why = Text::key("disc.unsupported.why");
                n.next = Text::key("disc.unsupported.next");
                drawCard(p, t, content, n);
                break;
            }
            case Media::Unreadable: {
                ui::EmptyPageSpec n;
                n.tone = Tone::Error;
                n.icon = IconId::Cross;
                n.title = Text::key("disc.unreadable.title");
                n.why = Text::key("disc.unreadable.why");
                n.next = Text::key("disc.unreadable.next");
                n.details = disc.error;
                drawCard(p, t, content, n);
                break;
            }
            case Media::Readable:
                drawDisc(p, t, content, disc);
                break;
        }
        const DiscBackupState backup = library_.backupState();
        if (backup.phase != DiscBackupState::Phase::Idle) {
            stateStack(backup, stopAsk_).draw(p, t, p.bounds());
        } else if (viewerOpen_ || infoOpen_ || backupStep_ != BackupStep::None) {
            if (viewerOpen_) refreshViewer(disc);
            modals_.draw(p, t, p.bounds());
        }
    }

private:
    static int shotCount(const DiscStatus &d) { return std::max(0, std::min(d.screenshotCount, kMaxShots)); }

    // Reads the disc and resets the transient state when another disc was seen.
    DiscStatus sync(const DiscStatus &disc) {
        if (!haveGeneration_ || generation_ != disc.generation) {
            haveGeneration_ = true;
            generation_ = disc.generation;
            view_.reset();
            modals_ = ui::ModalStack();
            viewerOpen_ = false;
            infoOpen_ = false;
            backupStep_ = BackupStep::None;
            stopAsk_ = false;
        }
        if (disc.media != Media::Readable) view_.reset();
        return disc;
    }

    void drawCard(ui::Painter &p, const ui::Theme &t, const ui::Rect &content, ui::EmptyPageSpec n) {
        if (!driveModel_.empty()) n.extra = ui::Text::key("disc.field.drive").str() + ": " + driveModel_;
        ui::drawEmptyPage(p, t, content, n);
    }

    // ---- Backup disc
    enum class BackupStep { None, Choose, Confirm };

    // A PlayStation or Saturn disc that was read, with the drive free.
    static bool canBackup(const DiscStatus &d) {
        return d.media == Media::Readable && d.console != Console::Unknown && !d.launching && !d.backupBusy;
    }

    static std::string sizeText(uint64_t bytes) {
        char text[32];
        if (bytes >= (1ull << 30)) std::snprintf(text, sizeof text, "%.1f GB", double(bytes) / double(1ull << 30));
        else std::snprintf(text, sizeof text, "%.0f MB", double(bytes) / double(1ull << 20));
        return text;
    }

    void showInfo(const char *titleKey, const std::string &body) {
        modals_ = ui::ModalStack();
        modals_.push(ui::Modal::info(ui::Text::key(titleKey), ui::Text::data(body)));
        infoOpen_ = true;
    }

    // Start: what can be done with this disc right now: already backed up, no USB drive, or choose where to put it.
    void openBackup() {
        const DiscBackupPlan plan = library_.backupPlan();
        if (!plan.available) {
            showInfo("disc.backup.title.unavailable", ui::Text::key("disc.backup.unavailable").str());
            return;
        }
        if (!plan.existing.empty()) {
            showInfo("disc.backup.title.exists", ui::format("disc.backup.exists", {plan.existing}));
            return;
        }
        if (plan.targets.empty()) {
            showInfo("disc.backup.title.nousb", ui::Text::key("disc.backup.nousb").str());
            return;
        }
        targets_ = plan.targets;
        backupName_ = plan.name;
        std::vector<ui::ModalChoice> choices;
        for (const BackupTarget &t : targets_) {
            ui::ModalChoice c;
            c.title = ui::Text::data(t.name);
            c.detail = ui::Text::data(ui::format("disc.backup.free", {sizeText(t.freeBytes), sizeText(t.totalBytes)}));
            choices.push_back(c);
        }
        modals_ = ui::ModalStack();
        modals_.push(ui::Modal::choose(ui::Text::key("disc.backup.title.choose"), choices));
        backupStep_ = BackupStep::Choose;
    }

    void closeBackupStep() {
        backupStep_ = BackupStep::None;
        modals_ = ui::ModalStack();
    }

    bool handleBackupStep(Event e) {
        ui::ModalEvent me;
        if (!toModalEvent(e, me, modals_)) return true;   // tab switches wait while a question is open
        const int selected = modals_.topSelected();
        const ui::ModalResult r = modals_.handle(me);
        const bool left = r == ui::ModalResult::Closed || r == ui::ModalResult::Cancelled;
        if (backupStep_ == BackupStep::Choose) {
            if (r == ui::ModalResult::Confirmed && selected >= 0 && selected < int(targets_.size())) {
                chosen_ = targets_[size_t(selected)];
                modals_ = ui::ModalStack();
                modals_.push(ui::Modal::confirm(
                    ui::Text::key("disc.backup.title.confirm"),
                    ui::Text::data(ui::format("disc.backup.confirm", {backupName_, chosen_.name}))));
                backupStep_ = BackupStep::Confirm;
            } else if (left) {
                closeBackupStep();
            }
        } else if (backupStep_ == BackupStep::Confirm) {
            if (r == ui::ModalResult::Confirmed) {
                closeBackupStep();
                if (!library_.startBackup(chosen_.id)) showInfo("disc.backup.title.notstarted", ui::Text::key("disc.backup.notstarted").str());
            } else if (left) {
                closeBackupStep();
            }
        }
        return true;
    }

    // While a backup runs or its outcome is waiting. The running one lets the tab switches through: it goes on in the background.
    bool handleBackupState(Event e, const DiscBackupState &backup) {
        const bool running = backup.phase == DiscBackupState::Phase::Running;
        if (running && (e == Event::TabPrev || e == Event::TabNext || isTabNumber(e))) return false;
        ui::ModalEvent me;
        if (backup.phase == DiscBackupState::Phase::Finishing) return true;   // a moment: the library is being updated
        if (!toModalEvent(e, me, modals_)) return true;
        if (running) {
            if (stopAsk_) {
                if (me == ui::ModalEvent::Confirm) library_.cancelBackup();
                if (me == ui::ModalEvent::Confirm || me == ui::ModalEvent::Back) stopAsk_ = false;
            } else if (me == ui::ModalEvent::Back) {
                stopAsk_ = true;
            }
            return true;
        }
        if (me == ui::ModalEvent::Confirm || me == ui::ModalEvent::Back) library_.clearBackup();
        return true;
    }

    std::string progressLine(const DiscBackupState &b) const {
        std::string line = ui::format("disc.backup.progress", {sizeText(b.doneBytes), sizeText(b.totalBytes)});
        if (b.secondsLeft < 0) return line + " \xC2\xB7 " + ui::Text::key("disc.backup.measuring").str();
        char speed[32];
        std::snprintf(speed, sizeof speed, "%.1f MB/s", b.bytesPerSecond / 1e6);
        line += std::string(" \xC2\xB7 ") + speed + " \xC2\xB7 ";
        if (b.secondsLeft < 60) return line + ui::Text::key("disc.backup.leftSoon").str();
        return line + ui::format("disc.backup.left", {std::to_string((b.secondsLeft + 30) / 60)});
    }

    // The dialog for a running backup or its outcome; rebuilt from the library's state each time, so it is right after a tab change too.
    ui::ModalStack stateStack(const DiscBackupState &b, bool askStop) const {
        using Phase = DiscBackupState::Phase;
        using Failure = DiscBackupState::Failure;
        ui::ModalStack stack;
        switch (b.phase) {
            case Phase::Running: {
                const float fraction = b.totalBytes ? float(double(b.doneBytes) / double(b.totalBytes)) : 0.0f;
                stack.push(ui::Modal::progress(ui::Text::key("disc.backup.title.running"),
                                               ui::Text::data(progressLine(b)), fraction));
                if (askStop)
                    stack.push(ui::Modal::confirm(ui::Text::key("disc.backup.title.stop"), ui::Text::key("disc.backup.stop")));
                break;
            }
            case Phase::Done:
                stack.push(ui::Modal::result(ui::Tone::Done, ui::Text::key("disc.backup.title.done"), ui::Text::key("disc.backup.status.done"),
                                             ui::Text::data(ui::format(b.listed ? "disc.backup.done" : "disc.backup.doneUnlisted", {b.name, b.target, sizeText(b.totalBytes)}))));
                break;
            case Phase::Finishing:
                stack.push(ui::Modal::result(ui::Tone::Neutral, ui::Text::key("disc.backup.title.adding"), ui::Text::key("disc.backup.status.adding"),
                                             ui::Text::key("disc.backup.adding")));
                break;
            case Phase::Cancelled:
                stack.push(ui::Modal::info(ui::Text::key("disc.backup.title.stopped"), ui::Text::key("disc.backup.stopped")));
                break;
            case Phase::Failed: {
                const char *title = "disc.backup.title.failed.drive", *happened = "disc.backup.failed.drive", *todo = "disc.backup.todo.drive";
                std::string happenedText;
                switch (b.failure) {
                    case Failure::NoSpace:
                        title = "disc.backup.title.failed.space"; todo = "disc.backup.todo.space";
                        happenedText = ui::format("disc.backup.failed.space", {b.target, sizeText(b.freeBytes), sizeText(b.neededBytes)});
                        break;
                    case Failure::Unreadable:
                        title = "disc.backup.title.failed.read"; todo = "disc.backup.todo.read";
                        happenedText = ui::format("disc.backup.failed.read", {std::to_string(b.badSector)});
                        break;
                    case Failure::Write:
                        title = "disc.backup.title.failed.write"; happened = "disc.backup.failed.write"; todo = "disc.backup.todo.write";
                        break;
                    case Failure::Exists:
                        title = "disc.backup.title.exists"; todo = "disc.backup.todo.exists";
                        happenedText = ui::format("disc.backup.exists", {b.path});
                        break;
                    default: break;
                }
                if (happenedText.empty()) happenedText = ui::Text::key(happened).str();
                stack.push(ui::Modal::error(ui::Text::key(title), ui::Text::data(happenedText), ui::Text::key(todo), ui::Text::data(b.detail), false));
                break;
            }
            case Phase::Idle: break;
        }
        return stack;
    }

    // ---- the viewer
    bool handleViewer(Event e) {
        ui::ModalEvent me;
        if (!toModalEvent(e, me)) return true;   // tab switches and the other buttons wait while the viewer is open
        const ui::ModalResult r = modals_.handle(me);
        if (r == ui::ModalResult::Closed || r == ui::ModalResult::Cancelled || modals_.empty()) {
            viewerOpen_ = false;
            infoOpen_ = false;
            modals_ = ui::ModalStack();
        }
        return true;
    }

    // A on an unavailable Start button: the Classic screen showed a toast; here a dialog says why and what to do.
    void openWhy(const DiscStatus &disc) {
        const char *body = "disc.why.core";
        if (disc.packageBusy) body = "disc.why.busy";
        else if (disc.launching) body = "disc.why.launching";
        else if (disc.blocker == DiscStatus::Blocker::CoreMissing) body = "disc.why.core";
        else if (disc.mglMissing) body = "disc.why.mgl";
        else body = "disc.why.package";
        modals_ = ui::ModalStack();
        modals_.push(ui::Modal::info(ui::Text::key("disc.why.title"), ui::Text::key(body)));
        infoOpen_ = true;
    }

    // The pictures the viewer can show right now: the large size when it has arrived, the tile size otherwise.
    std::vector<ui::ImagePtr> viewerImages(const DiscStatus &disc, bool &complete) {
        std::vector<ui::ImagePtr> images;
        complete = true;
        for (int i = 0; i < shotCount(disc); ++i) {
            Art a = library_.discScreenshot(i, ArtSize::Detail);
            if (!a.image) {
                complete = false;
                a = library_.discScreenshot(i, ArtSize::Grid);
            }
            if (a.image) images.push_back(a.image);
        }
        return images;
    }

    void openViewer(const DiscStatus &disc, int index) {
        bool complete = false;
        std::vector<ui::ImagePtr> images = viewerImages(disc, complete);
        if (images.empty()) return;
        modals_ = ui::ModalStack();
        modals_.push(ui::Modal::viewer(images));
        for (int i = 0; i < index && i + 1 < int(images.size()); ++i) modals_.handle(ui::ModalEvent::Right);
        viewerOpen_ = true;
        viewerComplete_ = complete;
        viewerCount_ = int(images.size());
    }

    // While large pictures are still arriving the viewer is rebuilt in place, keeping the position.
    void refreshViewer(const DiscStatus &disc) {
        if (viewerComplete_) return;
        bool complete = false;
        std::vector<ui::ImagePtr> images = viewerImages(disc, complete);
        if (images.empty() || int(images.size()) < viewerCount_) return;
        const int at = modals_.topSelected();
        modals_.replaceTop(ui::Modal::viewer(images));
        for (int i = 0; i < at && i + 1 < int(images.size()); ++i) modals_.handle(ui::ModalEvent::Right);
        viewerComplete_ = complete;
    }

    // ---- the disc page
    std::string titleOf(const DiscStatus &disc) const {
        if (!disc.title.empty()) return disc.title;
        switch (disc.console) {
            case Console::PlayStation: return ui::Text::key("disc.title.psx").str();
            case Console::Saturn: return ui::Text::key("disc.title.saturn").str();
            default: return ui::Text::key("disc.title.generic").str();
        }
    }

    const char *startLabelKey(const DiscStatus &disc) const {
        if (disc.packageBusy) return "disc.button.packageBusy";
        if (disc.launching) return "disc.button.starting";
        if (!disc.coreReady)
            return disc.blocker == DiscStatus::Blocker::CoreMissing ? "disc.button.noCore" : "disc.button.noPackage";
        return "hint.startGame";
    }

    // What the shared DetailView shows for the disc in the drive.
    DetailSubject subject(const DiscStatus &disc) {
        DetailSubject s;
        const Art art = library_.discArt(ArtSize::Detail);
        s.picture = art.image;
        // "Missing" is final: the service looked and found nothing, so there is no 'loading' however the
        // image cache feels about a path that never existed. While searching (or before the first request)
        // the picture is on its way; once found, it loads from disk.
        s.pictureLoading = !art.image && disc.artState != DiscStatus::ArtState::Missing &&
                           (art.loading || disc.artState == DiscStatus::ArtState::Searching ||
                            disc.artState == DiscStatus::ArtState::Idle);
        s.pictureLoadingText = ui::Text::key("picture.loading");
        s.pictureNoneText = ui::Text::key("picture.none");
        s.title = titleOf(disc);
        if (disc.console == Console::PlayStation || disc.console == Console::Saturn) {
            s.sublineIcon = "disc";
            s.subline = ui::Text::key(disc.console == Console::PlayStation ? "disc.console.psx" : "disc.console.saturn").str();
        }
        s.sublineRest = ui::joinParts({disc.year, disc.region});
        if (!disc.players.empty()) {
            DetailChip c;
            c.icon = "person-fill";
            c.text = disc.players;
            s.chips.push_back(c);
        }
        std::string coop = disc.coop;
        for (char &ch : coop) ch = char(std::tolower((unsigned char)ch));
        if (coop == "yes") {
            DetailChip c;
            c.icon = "people-fill";
            c.label = ui::Text::key("disc.field.coop");
            s.chips.push_back(c);
        }
        if (!disc.rating.empty()) {
            DetailChip c;
            c.icon = "star-fill";
            c.text = disc.rating;
            c.warm = true;
            s.chips.push_back(c);
        }
        const std::string idPart = disc.identifier.empty() ? std::string() : ui::Text::key("disc.field.id").str() + " " + disc.identifier;
        const std::string drivePart = disc.model.empty() ? std::string() : ui::Text::key("disc.field.drive").str() + " " + disc.model;
        s.techLine = ui::joinParts({idPart, drivePart});
        s.warning = disc.error;
        // The CRT displays show the disc like the Game options do: no description (little room), but the screenshots as a low strip.
        if (!compactDisplay()) {
            s.overviewLabel = ui::Text::key("disc.field.overview");
            s.overview = disc.overview;
        }
        s.startLabel = ui::Text::key(startLabelKey(disc));
        s.startReady = disc.canStart();
        // Screenshots follow the same rule as the Game options: found ones only, "loading" while the lookup
        // runs, "none" when it found nothing.
        switch (disc.artState) {
            case DiscStatus::ArtState::Idle:
            case DiscStatus::ArtState::Searching: s.shotsPhase = ShotsPhase::Searching; break;
            case DiscStatus::ArtState::Ready:
                s.shotsPhase = disc.screenshotCount > 0 ? ShotsPhase::Ready : ShotsPhase::Missing;
                break;
            case DiscStatus::ArtState::Missing: s.shotsPhase = ShotsPhase::Missing; break;
        }
        s.shotCount = disc.screenshotCount;
        s.shot = [this](int index, ArtSize size) { return library_.discScreenshot(index, size); };
        return s;
    }

    void drawDisc(ui::Painter &p, const ui::Theme &t, const ui::Rect &c, const DiscStatus &disc) {
        view_.draw(p, t, c, subject(disc));
    }

    Library &library_;
    std::string driveModel_;
    bool infoOpen_ = false;            // the "why can't I start" dialog
    DetailView view_;                  // the shared detail layout: focus on the button or a screenshot
    bool shown_ = false;
    bool haveGeneration_ = false;
    uint64_t generation_ = 0;
    ui::ModalStack modals_;
    BackupStep backupStep_ = BackupStep::None;   // the questions before a backup (which USB drive, sure?)
    bool stopAsk_ = false;                       // "Stop the backup?" is open over the progress
    std::vector<BackupTarget> targets_;
    BackupTarget chosen_;
    std::string backupName_;
    bool viewerOpen_ = false;
    bool viewerComplete_ = true;
    int viewerCount_ = 0;
};

void strings(ui::Catalog &c) {
    // Hints (the vocabulary: one word per concept)
    c.set("disc.hint.check", "Check again");
    c.set("disc.hint.reloadArt", "Reload artwork");
    c.set("disc.hint.why", "Why not?");
    c.set("disc.hint.backup", "Backup disc");
    c.set("disc.why.title", "Cannot start yet");
    // The texts of Classic's toasts for a Start that cannot go ahead (DiscScreen::handle), word for word.
    c.set("disc.why.busy", "Wait for the Physical Disc package update to finish.");
    c.set("disc.why.launching", "Checking disc and core before launch\xE2\x80\xA6");
    c.set("disc.why.core", "Install the matching PlayStation or Saturn core from the Downloader.");
    c.set("disc.why.package", "Install the scoped Physical Disc package in Settings.");
    c.set("disc.why.mgl", "The Physical Disc MGL is unavailable.");
    c.set("disc.field.drive", "Drive");
    c.set("disc.field.overview", "Overview");

    // Backup disc
    c.set("disc.backup.title.choose", "Back up to which USB drive?");
    c.set("disc.backup.free", "{1} free of {2}");
    c.set("disc.backup.title.confirm", "Back up this disc?");
    c.set("disc.backup.confirm", "{1} will be copied to {2}. It takes about 5 to 10 minutes. The disc drive is in use meanwhile, so the disc cannot be started. You can stop at any time; nothing is kept then.");
    c.set("disc.backup.title.running", "Backing up the disc");
    c.set("disc.backup.progress", "{1} of {2}");
    c.set("disc.backup.measuring", "Measuring the speed\xE2\x80\xA6");
    c.set("disc.backup.left", "about {1} min left");
    c.set("disc.backup.leftSoon", "less than a minute left");
    c.set("disc.backup.title.adding", "Adding to your library");
    c.set("disc.backup.status.adding", "One moment");
    c.set("disc.backup.adding", "The game is being added. The screen stands still for a few seconds.");
    c.set("disc.backup.title.stop", "Stop the backup?");
    c.set("disc.backup.stop", "The unfinished copy is removed. Nothing is left on the USB drive.");
    c.set("disc.backup.title.stopped", "Backup stopped");
    c.set("disc.backup.stopped", "Nothing was kept on the USB drive.");
    c.set("disc.backup.title.done", "Backup finished");
    c.set("disc.backup.status.done", "Done");
    c.set("disc.backup.done", "{1} is on {2}. {3} copied; the data track was checked sector by sector. Audio tracks cannot be checked. It is in your library, ready to play.");
    c.set("disc.backup.doneUnlisted", "{1} is on {2}. {3} copied; the data track was checked sector by sector. Audio tracks cannot be checked. To see it in the library, build the game list.");
    c.set("disc.backup.title.unavailable", "No backup possible");
    c.set("disc.backup.unavailable", "A backup needs a PlayStation or Sega Saturn disc that was read, and a free drive.");
    c.set("disc.backup.title.exists", "Already backed up");
    c.set("disc.backup.exists", "This disc is already on a USB drive: {1}. Nothing was copied.");
    c.set("disc.backup.todo.exists", "Nothing to do. Delete the old copy yourself if you want to copy again.");
    c.set("disc.backup.title.nousb", "No USB drive found");
    c.set("disc.backup.nousb", "Connect a USB drive with enough free space, then try again.");
    c.set("disc.backup.title.notstarted", "The backup did not start");
    c.set("disc.backup.notstarted", "Nothing was copied. Check the disc and the USB drive, then try again.");
    c.set("disc.backup.title.failed.space", "Not enough space");
    c.set("disc.backup.failed.space", "{1} has {2} free; this disc needs about {3}. Nothing was copied.");
    c.set("disc.backup.todo.space", "Free some space or use another USB drive.");
    c.set("disc.backup.title.failed.read", "The disc could not be copied completely");
    c.set("disc.backup.failed.read", "Sector {1} could not be read correctly. The disc may be dirty or scratched. Nothing was kept on the USB drive.");
    c.set("disc.backup.todo.read", "Clean the disc and try again.");
    c.set("disc.backup.title.failed.write", "Could not write to the USB drive");
    c.set("disc.backup.failed.write", "Writing to the USB drive failed. The unfinished copy was removed.");
    c.set("disc.backup.todo.write", "Check that the drive is connected and not write-protected, then try again.");
    c.set("disc.backup.title.failed.drive", "The disc drive did not answer");
    c.set("disc.backup.failed.drive", "The disc could not be read. Nothing was copied.");
    c.set("disc.backup.todo.drive", "Check the drive and the disc, then try again.");
    // Notices
    c.set("disc.nodrive.title", "No disc drive found");
    c.set("disc.nodrive.why", "A USB disc drive lets you play PlayStation and Sega Saturn discs.");
    c.set("disc.nodrive.next", "Connect a drive. It is noticed on its own.");
    c.set("disc.nodisc.title", "No disc in the drive");
    c.set("disc.nodisc.why", "Insert a PlayStation or Sega Saturn disc.");
    c.set("disc.nodisc.next", "The game shows up here as soon as the disc is read.");
    c.set("disc.checking.title", "Reading the disc");
    c.set("disc.checking.why", "This takes some time, hang on! Nothing is stuck or broken.");
    c.set("disc.unsupported.title", "No game found on this disc");
    c.set("disc.unsupported.why", "Only PlayStation and Sega Saturn games can be started from here.");
    c.set("disc.unsupported.next", "Insert another disc.");
    c.set("disc.unreadable.title", "The disc could not be read");
    c.set("disc.unreadable.why", "It may be dirty or scratched. Nothing was changed.");
    c.set("disc.unreadable.next", "Clean the disc and check it again, or insert another one.");
    // The disc page
    c.set("disc.title.psx", "PlayStation disc detected");      // Classic's heading when the disc has no title
    c.set("disc.title.saturn", "Sega Saturn disc detected");
    c.set("disc.title.generic", "Supported disc detected");
    c.set("disc.console.psx", "PlayStation");
    c.set("disc.console.saturn", "Sega Saturn");
    c.set("disc.field.system", "System");
    c.set("disc.field.year", "Year");
    c.set("disc.field.region", "Region");
    c.set("disc.field.id", "Disc ID");
    c.set("disc.field.players", "Players");
    c.set("disc.field.coop", "Co-op");
    c.set("disc.field.rating", "Rating");
    c.set("disc.button.starting", "Rechecking disc and core\xE2\x80\xA6");   // the Start button's labels, as Classic words them
    c.set("disc.button.packageBusy", "Physical Disc package is updating");
    c.set("disc.button.noCore", "Install matching FPGA core");
    c.set("disc.button.noPackage", "Configure Physical Disc package");
}

}  // namespace

PATSGUI_REGISTER_TAB(Tab::Disc, DiscTab, strings);

}  // namespace patsgui
