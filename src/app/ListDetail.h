#pragma once

// "List with details", the third view of a game list: the rows on the left, the detail of the focused game
// (its picture or video preview, title, one facts line, the preview's status) on the right. The one component
// behind Home's results, Games, Arcade and Favorites, so the view looks and behaves alike everywhere:
//
//   rows        a centered list with a favorite mark (left off only where every game is a favorite, D7): the cursor row is always in
//               the middle, in large, bold, white type, the others grey, smaller and fainter towards the ends, no fill and no frame;
//               the rows glide past the cursor;
//   facts line  "system · genre · year · players", each part only when it is known (ui::joinParts), the same everywhere;
//   picture     the preview video while one plays, else the cover art, in the slot the DetailPanel itself
//               defines (ui::detailPanelSlot: one computation of the slot size);
//   status      the preview's status line ("Video plays in: 5 s") from the PreviewSlot;
//   keys        Up/Down move one row, Left/Right turn a page of the visible rows (D10), Up on the first row
//               leaves the list; after a letter jump the row of the letter goes to the top (showRowAtTop()).
//
// A tab owns one ListDetail and gives it its rows:
//
//   ListDetail list_{library_};                                  // member (it owns the PreviewSlot)
//   list_.show() / hide()                                        // onShow() / onHide()
//   list_.update(focusedRef, dt)                                 // every frame while the list is on screen (true: still gliding)
//   list_.draw(p, t, body, count, cursor, paneActive, o, [&](int i, GameInfo &g) { return infoAt(i, g); },
//              [&](int first, int last) { /* fetch the window */ });
//   cursor_ = list_.move(cursor_, count, dx, dy);                // in handle()
//   list_.redrawVideo(p, t, damage)                              // in redrawPreview()

#include <functional>
#include <string>

#include "app/Library.h"
#include "app/PreviewSlot.h"
#include "ui-framework/kit/List.h"

namespace patsgui {

class ListDetail {
public:
    explicit ListDetail(Library &library) : library_(library), slot_(library) {}

    struct Options {
        bool favoriteMark = true;   // D7: off only where every row is a favorite
        ui::Rect detailRect;        // compact display: where the detail goes (the caller owns the whole height); empty = beside the list
        bool sliding = false;       // the Sliding layout: the details on the left, the cover large at the bottom left, the following games rising to the top right
    };
    // Fills `out` with game `index`; false when it is not available yet (a window that is still loading).
    using RowFn = std::function<bool(int index, GameInfo &out)>;
    // Called once per draw with the visible range [first, last), before any RowFn call, so a windowed list can fetch it.
    using PrepareFn = std::function<void(int first, int last)>;

    void show() { slot_.show(); }
    void hide() { slot_.hide(); }
    // Once per frame: asks for the video preview of this game (an empty ref stops it) and glides the rows towards the
    // cursor. True while the rows are still moving (the tab needs another frame).
    bool update(const GameRef &focused, float deltaSeconds);

    // Draws rows and detail into `body`, the rectangle drawPageHeader returned. `paneActive`: the list has the
    // focus (the cursor row is outlined).
    void draw(ui::Painter &p, const ui::Theme &t, const ui::Rect &body, int count, int cursor, bool paneActive,
              const Options &o, const RowFn &row, const PrepareFn &prepare = PrepareFn());

    // The cursor after a move: dy rows up or down, dx pages (the visible rows; in the Sliding view a page is kSlidingPage
    // games, there are no rows). The cursor stays where it cannot go.
    int move(int cursor, int count, int dx, int dy) const;
    // True on the first row: Up goes to the search field.
    bool onTop(int cursor) const { return cursor <= 0; }
    // After a letter jump: the cursor's row goes to the top of the page on the next draw.
    void showRowAtTop() { pendingTop_ = true; }
    // A new list or a new scope: scroll back to the top and look the detail up again.
    void reset() { list_ = ui::ListLayout(); pendingTop_ = false; detailValid_ = false; placed_ = false; }
    // The game's data changed (a favorite toggled, a new revision): read the detail again.
    void invalidateDetail() { detailValid_ = false; }
    int visibleRows() const { return sliding_ ? kSlidingPage : list_.visibleRows(); }
    static constexpr int kSlidingPage = 10;
    static constexpr double kGlideSpeed = 22.0;   // per second: a step is 90 % done after about 100 ms
    static constexpr double kGlideMax = 4.0;      // rows: a longer way lands at once
    static constexpr int kSlidingFollowing = 8;   // the games drawn after the focused one

    // Repaints only the video frame after a full draw (TabView::redrawPreview).
    bool redrawVideo(ui::Painter &p, const ui::Theme &t, ui::Rect &damage) { return slot_.redrawVideo(p, t, damage); }

    // The facts line of a game: system, year, players; the parts that are known, one format for every tab.
    static std::string factsLine(const GameInfo &g, const GameDetail &d);
    // The community rating as the facts show it: "4.7 of 5, 1036 votes" (empty when the game has none), and the short "4.7" for the facts line.
    static std::string ratingValue(const GameDetail &d);
    static std::string ratingShort(const GameDetail &d);

    // How many covers are asked for ahead of the cursor (in its direction) and behind it. The cache holds 400 covers / 48 MB;
    // a cover at the slot's size is about 1.4 MB decoded, so 16 of them are about 22 MB.
    static constexpr int kForecastAhead = 12, kForecastBehind = 4;
    // The Sliding view asks for fewer big covers (they are about 1 MB each) and for many more small ones (0.25 MB): the next
    // games in list order, twice as many as it shows. About 6 + 2 big and 16 small covers, 14 MB in the 48 MB cache.
    static constexpr int kSlidingBigAhead = 6, kSlidingBigBehind = 2, kSlidingForward = 16, kSlidingBehind = 2;

private:
    void drawSliding(ui::Painter &p, const ui::Theme &t, const ui::Rect &area, int count, int cursor, bool paneActive,
                     const RowFn &row, const PrepareFn &prepare);
    // Asks for the covers of the games around the cursor before the cursor gets there: the ones ahead in the direction the
    // cursor moves first, a few behind. Never blocks: the library queues them behind the focused game's cover.
    void forecast(int cursor, int count, int width, int height, int bigAhead, int bigBehind, int smallForward, const RowFn &row,
                  ArtSize smallSize);
    void readDetail(const GameInfo &g);

    bool sliding_ = false;
    int lastCursor_ = 0, direction_ = 1;
    Library &library_;
    PreviewSlot slot_;
    ui::ListLayout list_;
    bool pendingTop_ = false;
    // The centered list: `pos_` is the row at the middle of the list (fractional while it glides), `target_` the cursor.
    double pos_ = 0, target_ = 0;
    bool placed_ = false;
    // The backdrop of the detail panel costs a blend of the whole panel per picture, so it is only for a game the cursor rests on: it is not asked for
    // before the cursor has stayed `kBackdropDwell` seconds on the game (a run through the list loads and draws none), it goes at once when the game
    // changes, and it fades in when it arrives.
    struct Backdrop { ui::ImagePtr image; float level = 0; };
    Backdrop backdrop_;
    GameRef backdropRef_;
    float dwell_ = 0;   // seconds the cursor has been on this game
    static constexpr float kBackdropDwell = 0.3f, kBackdropSeconds = 0.3f;
    GameRef detailRef_;
    GameDetail detail_;
    bool detailValid_ = false;
};

}  // namespace patsgui
