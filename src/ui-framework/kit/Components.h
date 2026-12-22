#pragma once

#include <string>
#include <vector>

#include "ui-framework/kit/Primitives.h"

namespace ui {

// ---- ListItem: one list row, seven kinds (docs/components/ListItem.md)
// Entry is a content row (a title, an optional second line, a favorite mark); the other kinds are controls.
enum class ListItemKind { Nav, Value, Switch, Choice, Action, Info, Heading, Entry };
enum class Density { Roomy, Dense };

struct ListItemSpec {
    ListItemKind kind = ListItemKind::Nav;
    Text title;
    Text detail;                 // second line (Choice)
    Text value;                  // Value and Info
    Text status;                 // Choice: status word on the right
    Tone statusTone = Tone::Neutral;
    bool checked = false;        // Switch and Choice
    bool favorite = false;       // Entry: the mark on the right
    bool disabled = false;       // muted, stays focusable
    // Choice: a Bootstrap icon name drawn left of the title instead of the checkbox; `checked` is then a check mark on the right
    // (a list of things that have their own picture, such as playlists). Empty = the checkbox as always.
    std::string icon;
};
struct ListItemState {
    bool cursor = false;         // this row has the cursor
    bool paneActive = true;      // the pane that owns the cursor has focus
};

// Roomy density (menus): frame 56, pitch 64. Dense (content lists): frame 46, pitch 52. Two-line rows:
// frame 62, pitch 68 (M0).
int listItemFrameHeight(const Theme &t, bool twoLine, Density d = Density::Roomy);
int listItemPitch(const Theme &t, bool twoLine, Density d = Density::Roomy);
void drawListItem(Painter &p, const Theme &t, const Rect &frame, const ListItemSpec &spec,
                  const ListItemState &state);

// A row of the centered list (docs/components/CenteredList.md): no fill, no border, only type. `away` is how many rows the row is
// from the middle (fractional while the list glides), `half` how many rows the list shows each way. The size steps down with the
// distance (the cursor row is the largest, bold and primary, muted while the list has no focus; the edge rows are the smallest), the
// color glides, and the last rows fade out towards the background (scenery, below the faint floor on purpose). `favorite` adds the
// mark at the right.
void drawCenteredRow(Painter &p, const Theme &t, const Rect &frame, const std::string &title, bool favorite, double away,
                     int half, bool paneActive);

// ---- Hints: the bottom-left legend, ordered by key rank (docs/components/Hints.md)
enum class HintKey { Dpad, UpDown, LeftRight, Shoulders, Triggers, X, Y, A, AB, Start, Select, B };
struct Hint {
    HintKey key;
    Text action;
    bool essential = false;      // kept when the line has to be shortened
    bool hold = false;           // written "Hold <key> <action>": the action needs the button held
};
// A hint from a catalog key: ui::hint(HintKey::A, "hint.play", true). `hold` writes "Hold <key> <action>".
inline Hint hint(HintKey key, const char *textKey, bool essential = false, bool hold = false) {
    Hint h;
    h.key = key;
    h.action = Text::key(textKey);
    h.essential = essential;
    h.hold = hold;
    return h;
}
// The same with an action that is not a catalog key (a page names its own words).
inline Hint hint(HintKey key, const Text &action, bool essential = false, bool hold = false) {
    Hint h;
    h.key = key;
    h.action = action;
    h.essential = essential;
    h.hold = hold;
    return h;
}
// A hold in progress: "Hold <key> <action>" with a thin bar under it that fills from 0 to 1. Draws inside
// `area` (the bottom bar's help area); returns the width used. See docs/components/HoldProgress.md.
int drawHoldProgress(Painter &p, const Theme &t, const Rect &area, const Hint &hint, float progress);
// Draws the hints inside `area`, sorted by key rank, dropping non-essential hints from the right
// until the line fits. Returns the width used.
int drawHints(Painter &p, const Theme &t, const Rect &area, std::vector<Hint> hints);

// ---- NavItem and FooterText: top-bar items and the static footer (docs/components/NavItem.md)
// One row of a nav item that lists several things, e.g. one per disk: "fat:   7% of 128GB". The three columns line
// up over all rows of the item: label left, value right (so the digits end in one line), note left.
struct NavRow {
    Text label, value, note;
    Tone tone = Tone::Neutral;   // Warning/Error colour the row; say it in the note too ("(!)"), never colour alone
};
struct NavItemSpec {
    Text primary, secondary;
    std::vector<NavRow> rows;    // below the primary line instead of `secondary`; rows that do not fit end in "..."
    IconId icon = IconId::None;
    Tone tone = Tone::Neutral;
    bool isClock = false;        // primary drawn in the Clock role
    int priority = 0;            // higher stays longer on a narrow screen
};
struct FooterTextSpec {
    Text text;
    Tone tone = Tone::Neutral;
    int priority = 0;
    int line = 0;                // 0 = the upper line, 1 = the lower line (only when any text asks for line 1; else one centered line)
    IconId icon = IconId::None;  // drawn before the text, in the text's color
    // The two-line footer is a small grid (docs/DESIGN.md, "Bottom bar, right"): per line one `label` (the column at the left of the block,
    // muted: "Storage", "Network"), then the items. An item is its text, then an optional mini bar (`bar` 0..1, in the item's tone) and an
    // optional `value` ("7%"). `tier` colours a Neutral item (the one-line footer keeps its muted look). `spaceBefore` (px at 1080p) widens the
    // gap before an item that belongs to another group (the version).
    bool label = false;
    float bar = -1.0f;
    Text value;
    TextTier tier = TextTier::Primary;
    int spaceBefore = 0;
    // The widest value this item can show ("100%"): its width is reserved, so the block does not move when the value changes ("1%" to "99%").
    Text valueSample;
    // A leading item stands in a column of its own at the left edge of the block, before the label column: the leading items of both lines
    // line up there (text, bar and value share x), `spaceBefore` is the gap between that column and the label column.
    bool leading = false;
    // An item that stands at the right end of the block on its line (the clock above the version in the compact layout).
    bool atEnd = false;
    // Without a bottom bar (the 240 line screen) this is the only footer item that is shown: this text, with a warning symbol, at the
    // bottom right over the content ("Update available"). Empty = the item is not shown there.
    Text overlayText;
};

// ---- Shell: the main-screen layout (docs/components/Shell.md)
// How the tab row is drawn: names, icons (application-supplied pictures) or both. A user preference;
// when the bar is too narrow the tabs fall back to icons.
enum class TabDisplay { Names, Icons, Both };
struct TabSpec {
    Text label;
    IconPtr icon;                // optional; drawn in the tab's color
    ImagePtr picture;            // optional, the lead tab only: a round picture (the user's avatar) drawn in place of the icon
};
// A hold that is running: while active, the bottom bar shows only this (the hold hint with its bar) in
// place of the help line, so the progress is visible whatever the help contained.
struct HoldSpec {
    bool active = false;
    Hint hint;
    float progress = 0.0f;       // 0..1
};
struct ShellSpec {
    TabDisplay tabDisplay = TabDisplay::Names;
    std::vector<TabSpec> tabs;
    int activeTab = 0;
    bool tabsLocked = false;
    std::vector<NavItemSpec> left, right;
    // A tab of its own at the far left of the top bar, apart from the centered tab row (it counts for the tab order, the application
    // decides where: the Profile tab). `leadActive` highlights it, and then no tab of the row is active (activeTab < 0).
    bool hasLeadTab = false;
    TabSpec leadTab;
    bool leadActive = false;
    int tabIconPx = 0;                       // compact display: the tab icons' real size in px (0 = the scaled 26 design px)
    bool leadIconOnly = false;               // compact display: the lead tab is its icon (or picture) alone, no name
    std::vector<Hint> help;                  // always help, never anything else
    HoldSpec hold;                           // replaces the help line while a hold runs
    std::vector<FooterTextSpec> footer;      // static text only; lines 0 and 1 stack bottom right (see FooterTextSpec::line)
};
// Draws only the bottom bar (the help on the left, the static footer on the right): a modal redraws it above
// its scrim so the help shown is the top modal's.
void drawShellBottomBar(Painter &p, const Theme &t, const ShellSpec &spec);
// Without a bottom bar (Theme::noBottomBar): the note of the footer item with an `overlayText`, over the content at the bottom right.
// Draw it after the page. Does nothing with a bottom bar.
void drawShellOverlayNote(Painter &p, const Theme &t, const ShellSpec &spec);
// Draws page background, top bar and bottom bar; returns the rect of the content window.
Rect drawShell(Painter &p, const Theme &t, const ShellSpec &spec);

// ---- EmptyState: why it is empty and what to do next, centered in `area` with no panel of its own.
// A page of its own (the faint panel, a tone icon, a Details line) is drawEmptyPage() in src/ui-framework/kit/EmptyPage.h; use that
// for a list, grid or table that has nothing to show.
void drawEmptyState(Painter &p, const Theme &t, const Rect &area, const std::string &title,
                    const std::string &why, const std::string &next);

// ---- CrashScreen: the failure takeover; no bars exist, so the one next step is a line inside the card
void drawCrashScreen(Painter &p, const Theme &t, const std::string &title, const std::string &what,
                     const std::string &changed, const std::string &details, const std::string &nextLine);

// ---- Splash: logo, one bar, optionally one calm status line
void drawSplash(Painter &p, const Theme &t, const Image *logo, float fraction, const std::string &status);

}  // namespace ui
