// Prepare box art: Classic's ScanScreen pages ArtworkOffer, ArtworkWorking (Scan:382-444). Also the second half of
// "Build game list" (the scan ends in the offer). The Done page both flows end in is addDonePage() in ScanFlow.cpp.

#include <memory>

#include "app/settings/library/FlowShared.h"
#include "app/SystemNames.h"
#include "app/settings/library/LibraryPages.h"
#include "app/settings/library/Values.h"
#include "app/settings/StandardPages.h"
#include "ui-framework/kit/List.h"
#include "ui-framework/kit/Text.h"

namespace patsgui {
namespace library {
namespace {

bool artworkRunning(const ArtworkProgress &a) {
    return a.state == ArtworkProgress::State::Preparing || a.state == ArtworkProgress::State::Working;
}

// ---- ArtworkOffer (Scan:382-418, changed by the owner: a list with multiple selection instead of one choice)
// One page, laid out like the Drives page of "Build game list": the question, one muted line, the systems as a list ("All
// systems" first, chosen by default), and under it the scope line. Choosing a system takes "All systems" off; choosing "All
// systems" clears the others; clearing the last system chooses "All systems" again (ChooseList::setExclusiveFirst). A toggles
// the row, Start downloads, B skips; the scope line follows the choice. Why no extra explanation page: the one muted line says
// what happens, and the chain Start -> Drives -> Working -> this page is long enough already.
struct OfferData {
    std::vector<ArtworkSystem> systems;
    ui::ChooseList list{ui::ChooseMode::Multiple};
    ui::ChooseList existing{ui::ChooseMode::Single};   // what happens with box art that is there (docs/CURATION.md, 12.8)
};

uint64_t scopeGames(LibraryService *svc, const OfferData &d) {
    if (d.list.items().empty() || d.list.items()[0].checked) return svc->libraryGameCount();
    uint64_t games = 0;
    for (int row : d.list.checked()) if (row >= 1) games += d.systems[size_t(row - 1)].games;
    return games;
}

std::vector<std::string> chosenKeys(const OfferData &d) {   // empty = all systems
    std::vector<std::string> keys;
    if (d.list.items().empty() || d.list.items()[0].checked) return keys;
    for (int row : d.list.checked()) if (row >= 1) keys.push_back(d.systems[size_t(row - 1)].key);
    return keys;
}

// Settings only: after the systems, keep what is there or reload it for the region.
void addExisting(WizardFlowPage &flow, LibraryService *svc, VisitPtr visit, std::shared_ptr<OfferData> data, ui::PageId id, ui::PageId offerId) {
    std::unique_ptr<ui::FnPage> pg(new ui::FnPage(ui::WizardPage::Kind::Step, ui::Text::key("settings.library.artwork.offer.title")));
    pg->onEnter = [data](ui::Wizard &) {
        std::vector<ui::ChooseItem> items(2);
        items[0].title = ui::Text::key("settings.library.artwork.existing.keep");
        items[0].detail = ui::Text::key("settings.library.artwork.existing.keep.detail");
        items[1].title = ui::Text::key("settings.library.artwork.existing.reload");
        items[1].detail = ui::Text::key("settings.library.artwork.existing.reload.detail");
        data->existing.setItems(items);
        data->existing.setCurrent(0);
    };
    pg->onDraw = [svc, data](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        const ui::Text region = svc->artworkFollowsFile()
            ? ui::Text::key("settings.library.artwork.existing.region.file")
            : ui::Text::data(ui::format("settings.library.artwork.existing.region", {svc->artworkRegion()}));
        drawQuestionList(p, t, body, ui::Text::key("settings.library.artwork.existing.headline"), region, data->existing, 0);
    };
    pg->onHints = [] {
        return std::vector<ui::Hint>{ui::hint(ui::HintKey::UpDown, "hint.move"), ui::hint(ui::HintKey::A, "hint.start", true),
                                     ui::hint(ui::HintKey::B, "hint.back", true)};
    };
    pg->onEvent = [svc, visit, data, offerId](ui::WizardEvent e, ui::Wizard &w) {
        if (data->existing.handle(e) != ui::ChooseOutcome::Chosen) return;
        svc->startArtwork(chosenKeys(*data), data->existing.cursor() == 1);
        visit->artworkRan = true;
        visit->artworkCancelled = false;
        w.go(offerId + 1);
    };
    pg->onBack = [offerId] { return offerId; };
    flow.add(id, std::move(pg));
}

void addOffer(WizardFlowPage &flow, LibraryService *svc, VisitPtr visit, ui::PageId offerId, ui::PageId doneId,
              ui::PageId existingId = ui::kNoPage) {
    std::shared_ptr<OfferData> data(new OfferData);
    if (existingId != ui::kNoPage) addExisting(flow, svc, visit, data, existingId, offerId);
    data->list.setExclusiveFirst(true);
    std::unique_ptr<ui::FnPage> pg(new ui::FnPage(ui::WizardPage::Kind::Step, ui::Text::key("settings.library.artwork.offer.title")));
    pg->continueKey_ = ui::HintKey::Start;
    pg->onEnter = [svc, data](ui::Wizard &) {   // refreshArtworkSystems(): read when the page opens
        data->systems = svc->artworkSystems();
        std::vector<ui::ChooseItem> items;
        ui::ChooseItem all;
        all.title = ui::Text::key("settings.library.artwork.offer.all");
        all.checked = true;
        items.push_back(all);
        for (const ArtworkSystem &s : data->systems) {
            ui::ChooseItem it;
            it.title = ui::Text::data(getSystemName(s.name));
            items.push_back(it);
        }
        data->list.setItems(items);
        data->list.setCursor(0);
    };
    pg->onDraw = [svc, data](ui::Painter &p, const ui::Theme &t, const ui::Rect &body) {
        const int statusH = ui::wizardStatusHeight(p, t);
        const ui::Rect area{body.x, body.y, body.w, body.h - statusH - t.px(8)};
        if (data->systems.empty()) {   // nothing to choose between: one centred question for all games
            ui::WizardCentered c;
            c.icon = ui::IconId::Search;
            c.headline = ui::Text::key("settings.library.artwork.offer.headline.all");
            ui::drawWizardCentered(p, t, area, c);
        } else {
            drawQuestionList(p, t, area, ui::Text::key("settings.library.artwork.offer.headline"),
                             ui::Text(), data->list, 0);
        }
        ui::drawWizardStatus(p, t, {body.x, body.bottom() - statusH, body.w, statusH}, ui::Tone::Neutral, ui::Text(),
                             ui::Text::data(ui::format("settings.library.artwork.offer.scope", {std::to_string(scopeGames(svc, *data))})));
    };
    pg->onHints = [data, existingId]() {
        std::vector<ui::Hint> h;
        if (!data->systems.empty()) {
            h.push_back(ui::hint(ui::HintKey::UpDown, "hint.move"));
            h.push_back(ui::hint(ui::HintKey::A, "hint.select", false));
        }
        h.push_back(ui::hint(ui::HintKey::Start, existingId != ui::kNoPage ? "hint.continue" : "settings.library.artwork.offer.download", true));
        h.push_back(ui::hint(ui::HintKey::B, "hint.skip", true));
        return h;
    };
    pg->onEvent = [svc, visit, data, offerId, existingId](ui::WizardEvent e, ui::Wizard &w) {
        if (e == ui::WizardEvent::Start || (e == ui::WizardEvent::Confirm && data->systems.empty())) {
            if (existingId != ui::kNoPage) { w.go(existingId); return; }
            svc->startArtwork(chosenKeys(*data));
            visit->artworkRan = true;
            visit->artworkCancelled = false;
            w.go(offerId + 1);
        } else if (!data->systems.empty()) {
            data->list.handle(e);
        }
    };
    // B = Skip (Classic): with a scan behind it the Done page, otherwise the visit just ends.
    pg->onBack = [visit, doneId]() { return visit->scanRan ? doneId : ui::kClose; };
    pg->onLeave = [svc, visit](bool cancelled) { if (cancelled && !visit->scanRan) svc->libraryTaskClosed(); };
    flow.add(offerId, std::move(pg));
}

// ---- ArtworkWorking (Scan:420-444): centred like the scan: one status phrase, one short detail line, a bar. The finish
// estimate is not shown; the Done page prints the complete counts.
}  // namespace

// Public: the first-run Jump Start shows the same page for its cover step (src/app/FirstRun.cpp).
void addArtworkWorking(WizardFlowPage &flow, LibraryService *svc, VisitPtr visit, ui::PageId id, ui::PageId doneId, const ui::Text &title) {
    std::unique_ptr<ui::BusyPage> pg(new ui::BusyPage(title.empty() ? ui::Text::key("settings.library.artwork.working.title") : title));
    pg->centered = true;
    pg->detailLines = 2;   // "Game 15 of 50" and "<System> - <Title>": two lines, kept free from the start
    ui::BusyPage *page = pg.get();
    auto stopping = std::make_shared<bool>(false);
    auto fill = [svc, page, stopping]() {
        const ArtworkProgress ap = svc->artwork();
        // One phrase for the whole job: the service goes through Preparing (cover list of a system) and Working again for
        // every system, so showing the two states made the text flip all the time. What now goes to the detail line, which
        // may change (the page shows a new value once a second at most).
        page->status = ui::Text::key(*stopping ? "settings.library.artwork.working.stopping"
                                               : "settings.library.artwork.working.status");
        page->waitNote = ui::Text::key("settings.library.artwork.working.wait");
        page->fraction = ap.progress;
        if (*stopping) { page->detail = ui::Text(); page->facts = ui::Text(); return; }
        ui::Text facts;
        if (ap.covers != 0)
            facts = ui::Text::data(ui::format(ap.backgrounds != 0 ? "settings.library.artwork.working.counts.bg"
                                                                  : "settings.library.artwork.working.counts",
                                              {std::to_string(ap.covers), std::to_string(ap.backgrounds)}));
        page->setDetail(ap.statusLine.empty() ? ui::Text() : ui::Text::data(ap.statusLine), facts);
    };
    pg->onEnter = [fill, page, stopping](ui::Wizard &) {
        *stopping = false;
        page->cancelable = true;
        page->detail = ui::Text();
        page->facts = ui::Text();
        fill();
    };
    pg->onUpdate = [svc, fill, doneId](float, ui::Wizard &w) {
        const ArtworkProgress ap = svc->artwork();
        if (ap.state == ArtworkProgress::State::Done || ap.state == ArtworkProgress::State::Failed) { w.go(doneId); return true; }
        fill();
        return true;
    };
    // Stopping is harmless: whatever arrived stays, and the next run fills the rest (Scan:113). The service ends the
    // job (Failed with "stopped"); `artworkCancelled` lets the Done page tell it from a failure.
    pg->onCancel = [svc, visit, page, stopping, doneId](ui::Wizard &w) {
        if (artworkRunning(svc->artwork())) visit->artworkCancelled = true;
        svc->cancelArtwork();
        if (artworkRunning(svc->artwork())) {
            *stopping = true;
            page->status = ui::Text::key("settings.library.artwork.working.stopping");
            page->detail = ui::Text();
            page->cancelable = false;
        } else {
            w.go(doneId);
        }
    };
    // The GUI closing while the job runs ends it here: covers fetched so far must reach the image cache, as after B on the result page.
    pg->onLeave = [svc](bool) { if (artworkRunning(svc->artwork())) { svc->cancelArtwork(); svc->libraryTaskClosed(); } };
    flow.add(id, std::move(pg));
}

void addArtworkPages(WizardFlowPage &flow, LibraryService *svc, VisitPtr visit, ui::PageId offerId, ui::PageId doneId) {
    addOffer(flow, svc, visit, offerId, doneId);
    addArtworkWorking(flow, svc, visit, offerId + 1, doneId);
}

// Settings -> Library -> Prepare box art (and the host runner's artwork.offer): offer, working, done.
void openArtworkOffer(LibraryService &svc, PageStack &pages, bool atExisting) {
    enum { kOffer = 0, kDone = 2, kExisting = 3 };   // the working page is kOffer + 1
    VisitPtr visit(new Visit);
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(kLibraryFlowFrame));
    addOffer(*flow, &svc, visit, kOffer, kDone, kExisting);
    addArtworkWorking(*flow, &svc, visit, kOffer + 1, kDone, ui::Text());
    addDonePage(*flow, &svc, visit, kDone, ui::kNoPage, kOffer);
    flow->wizard().open(atExisting ? kExisting : kOffer);
    pages.push(std::unique_ptr<SettingsPage>(flow.release()));
}

// A run that is already started (Missing box art: ask again for some games): the progress page, then the result page, as in "Prepare box art".
void openArtworkRun(LibraryService &svc, PageStack &pages) {
    enum { kWorking = 0, kDone = 1 };
    VisitPtr visit(new Visit);
    visit->artworkRan = true;
    std::unique_ptr<WizardFlowPage> flow(new WizardFlowPage(kLibraryFlowFrame));
    addArtworkWorking(*flow, &svc, visit, kWorking, kDone, ui::Text::key("settings.library.missing.title"));
    addDonePage(*flow, &svc, visit, kDone, ui::kNoPage, ui::kNoPage);
    flow->wizard().open(kWorking);
    pages.push(std::unique_ptr<SettingsPage>(flow.release()));
}

void registerArtworkStrings(ui::Catalog &c) {
    // Prepare box art (Scan:382-444)
    c.set("settings.library.artwork.offer.title", "Prepare box art");
    c.set("settings.library.artwork.offer.headline", "Which systems should get box art?");
    c.set("settings.library.artwork.offer.headline.all", "Get box art for your games?");
    c.set("settings.library.artwork.offer.all", "All systems");
    c.set("settings.library.artwork.offer.scope", "Covers checked for {1} games");
    c.set("settings.library.artwork.offer.download", "Download");
    c.set("settings.library.artwork.existing.headline", "Existing box art?");
    c.set("settings.library.artwork.existing.keep", "Keep existing box art");
    c.set("settings.library.artwork.existing.keep.detail", "Recommended. Only gaps are filled");
    c.set("settings.library.artwork.existing.reload", "Reload for your region");
    c.set("settings.library.artwork.existing.reload.detail", "Takes longer. Chosen covers stay");
    c.set("settings.library.artwork.existing.region", "Your region: {1}");
    c.set("settings.library.artwork.existing.region.file", "Region: as in each game's file name");
    c.set("settings.library.artwork.working.title", "Prepare box art");
    c.set("settings.library.artwork.working.status", "Downloading and preparing covers");
    c.set("settings.library.artwork.working.stopping", "Stopping the download");
    c.set("settings.library.artwork.working.counts", "Covers found {1}");
    c.set("settings.library.artwork.working.counts.bg", "Covers found {1}, backgrounds {2}");
    c.set("settings.library.artwork.working.wait", "Missing covers are downloaded one by one. Without Internet only the covers on your drives are prepared.");
}

}  // namespace library
}  // namespace patsgui
