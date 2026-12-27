#pragma once

// DetailView: the one detail layout of the application. A picture on the left (the box art, or the video
// preview in its place) with an optional status line under it; on the right the title, facts, an optional
// list of versions, the one action (the Start button) and a strip of screenshots. It draws inside any
// rectangle: the Disc tab shows it inline, the Game options show it inside a modal frame.
//
// The view holds no data. The caller fills a DetailSubject every time it draws (and when it handles an
// event) and the view draws and handles it: the focus (Start button <-> versions <-> screenshots), the
// selected version, and what each press means (Result). The caller acts on the result (start, open the
// viewer) and owns everything with a consequence.
//
// Screenshots follow one rule everywhere: only the thumbnails that exist are drawn (never empty frames for
// slots beyond the found count); a thumbnail whose picture has not arrived is a calm empty tile; while the
// lookup runs the strip says "Loading screenshots..."; when it found none, "No screenshots available".

#include <functional>
#include <string>
#include <vector>

#include "app/Library.h"
#include "app/Tab.h"
#include "ui-framework/kit/List.h"

namespace patsgui {

struct DetailFact {
    ui::Text label;
    std::string value;           // data; a fact with an empty value is not shown
    ui::Text valueText;          // used instead of `value` when it is not empty (a catalog word)
};

// A chip under the title: a small icon and a short value ("1-2", "Co-op", "8.1"). Chips with no text are not drawn.
struct DetailChip {
    std::string icon;            // a Bootstrap icon name
    std::string text;            // data; may be empty for an icon-only chip such as Co-op (then `label` is used)
    ui::Text label;              // a catalog word, used when `text` is empty
    bool warm = false;           // the icon in the warm (star) tone
};

enum class ShotsPhase { None, Searching, Ready, Missing };   // None: no strip at all

struct DetailSubject {
    // The picture.
    ui::ImagePtr picture;
    bool pictureIsVideo = false;         // drawn with square corners, like PreviewSlot::redrawVideo() repaints it
    bool pictureLoading = false;         // the placeholder says "loading" rather than "none"
    ui::Text pictureLoadingText, pictureNoneText;   // empty: the view's own words
    std::string pictureStatus;           // the preview's status line under the picture (data)

    // The text column.
    std::string title;
    std::string sublineIcon;             // an icon before the subline ("disc"); empty: none
    std::string subline;                 // the first part of the line under the title (the system), in the primary tone
    std::string sublineRest;             // the rest ("1999  \xC2\xB7  Region X"), muted; each is optional
    std::vector<DetailChip> chips;       // players, co-op, rating
    std::vector<DetailFact> facts;
    std::string techLine;                // data: the technical details (disc ID, drive), small and muted, above the Start button
    std::string warning;                 // a technical reason in warning tone (data), e.g. a read error
    ui::Text readMoreLabel;              // "Read more...", offered when the description does not fit under the picture
    ui::Text overviewLabel;
    std::string overview;                // data; shown when there is room
    bool overviewUnderPicture = false;   // the Game options: the text stands below the picture (as on the CRT displays) and not in the text column, which is full there

    // The ROMs of the game, listed top right (read-only, a round mark on the one that starts). With several, the Start button names the chosen one and Left / Right step it.
    ui::Text versionsLabel;                  // the caption of the list ("ROMs")
    std::vector<std::string> versions;       // data
    std::vector<std::string> versionSizes;   // data, parallel to `versions` ("424 MB"); empty text = not known

    // The action.
    ui::Text startLabel;
    bool startReady = true;              // false: drawn as unavailable (it still takes focus)

    // The RetroAchievements row above the Start button ("Achievements   1 / 32"); only when the lookup found the game's set.
    bool achievementsShown = false;
    ui::Text achievementsLabel;
    std::string achievementsValue;       // data: "1 / 32", or a word ("None") when there is nothing to open
    bool achievementsFocusable = true;   // false: the row only informs (the game has no achievements, or the lookup failed); it takes no focus

    // The "Set different box art" row above the Start button (below the Achievements row); shown when some source can offer other covers.
    bool boxartShown = false;
    ui::Text boxartLabel;

    // Screenshots. `shot(i, size)` returns thumbnail i (ArtSize::Grid) or the large picture.
    ShotsPhase shotsPhase = ShotsPhase::None;
    int shotCount = 0;                   // how many exist (Ready); at most kMaxShots are shown
    ui::Text shotsLabel;                 // empty: no label above the strip
    std::function<Art(int index, ArtSize size)> shot;
};

class DetailView {
public:
    static constexpr int kMaxShots = 4;

    enum class Action { None, Start, ShowShot, VersionChosen, Achievements, Boxart, ReadMore };
    struct Result {
        bool used = false;               // the view used the event (a move or a press)
        Action action = Action::None;
        int index = 0;                   // ShowShot: the thumbnail; VersionChosen: the version
    };

    void reset();                        // focus on the Start button, first version selected
    void setSelectedVersion(int index) { selected_ = index; }
    // How many versions the game has, known when the panel opens, so the hints (asked without a subject) are right on the very first frame.
    void setVersionCount(int count) { versionCount_ = count; }
    int selectedVersion() const { return selected_; }

    // Focus, for hints: 0 the button, kAchievements the Achievements row, kBoxart the box art row, kShotBase.. a screenshot.
    bool onButton() const { return cursor_ == 0; }
    bool onShot() const { return cursor_ >= kShotBase; }
    int shotFocus() const { return onShot() ? cursor_ - kShotBase : -1; }

    // Up/Down/Left/Right move the focus; Confirm presses what is focused. Other events are not used.
    Result handle(Event event, const DetailSubject &subject);

    // The generic hints for the focus: move, browse, change version (Left/Right on the Start button, with several versions), and A: start / select version / view screenshot.
    std::vector<ui::Hint> hints(const DetailSubject &subject) const;

    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, const DetailSubject &subject);

    // The parts the Sliding view shares with the Game options. drawHeader draws the subline and the chips of the subject at y and returns the y below them;
    // drawTechLine draws the small technical line at the bottom of the free room (above `limit`) and returns the new limit.
    static int drawHeader(ui::Painter &p, const ui::Theme &t, const ui::Rect &col, int y, const DetailSubject &subject);
    static int drawTechLine(ui::Painter &p, const ui::Theme &t, const ui::Rect &col, int y, int limit, const std::string &text);

    // The picture's rectangle as last drawn (real pixels): the slot a video must fit into.
    const ui::Rect &pictureRect() const { return picture_; }

    static void registerStrings(ui::Catalog &catalog);

private:
    static constexpr int kShotBase = 100;
    static constexpr int kAchievements = 50;   // the Achievements row, above the box art row
    static constexpr int kBoxart = 60;         // the "Set different box art" row, just above the Start button
    static constexpr int kReadMore = 70;       // "Read more...", a button under the picture when the description does not fit there; reached with Left from the first screenshot, or Down from Start
    int shownShots(const DetailSubject &s) const;
    bool shotsFocusable(const DetailSubject &s) const { return s.shotsPhase == ShotsPhase::Ready && shownShots(s) > 0; }

    int cursor_ = 0;
    bool readMore_ = false;   // the last draw cut the description short and offered "Read more..." (the focus stop exists only then)
    int selected_ = 0;
    int versionCount_ = 0;   // how many versions the last draw / event saw (the hints are asked without a subject)
    ui::Rect picture_;
};

}  // namespace patsgui
