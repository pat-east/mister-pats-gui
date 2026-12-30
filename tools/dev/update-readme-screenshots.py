#!/usr/bin/env python3
"""Rewrites the screenshot gallery in README.md from the pictures in screenshots/.

The gallery lives between the two marker comments in the README:

    <!-- screenshots:start -->
    <!-- screenshots:end -->

Everything between them is generated here; edit GALLERY below instead of the README. A picture
that does not exist yet is left out, with a warning. tools/dev/screenshot.sh runs this after
rendering the standard set; it can also be run on its own.

Usage: update-readme-screenshots.py [README.md]

Running the script refreshes the standard screenshots from the MiSTer and then rewrites the
gallery. It always replaces the PNGs, even when they already exist.
"""

import os
import subprocess
import sys

START = "<!-- screenshots:start -->"
END = "<!-- screenshots:end -->"

# ("pair", [(file name without .png, title), ...]) becomes a two-column table,
# ("text", "...") a paragraph, ("heading", "...") a section headline.
GALLERY = [
    ("pair", [("home", "Home"), ("favorites", "Favorites")]),
    ("text", "Your own game playlists: hold X on any game and choose Favorites, one of your playlists or a new one, with a name and an icon. "
             "The Playlists tab shows them as tiles, Favorites and Recently played first."),
    ("pair", [("playlists", "Playlists"), ("playlist-add-to", "Hold X on a game: Add to...")]),
    ("pair", [("systems", "Systems"), ("arcade", "Arcade")]),
    # The Disc pictures stay in the README but are not rendered any more (owner rule 2026-12-10): the files are kept as they are.
    ("single", ("disc", "Disc")),
    ("text", "Backup disc: back up the PlayStation and Sega Saturn discs you own once, and play them from your USB drive from then on. No more swapping discs, no wear on the disc or the drive, and a scratched disc is no longer the end of a game. Select on the Disc tab backs the disc up as cue/bin and adds it to your library. Unfortunately, RetroAchievements does not support the disc cores that play from the drive. But now you can simply back up your discs and load the games with the RetroAchievements-enabled cores to collect your achievements."),
    # The picture of a disc being backed up is left out on purpose (owner, 2026-12-13).
    # ("single", ("disc-backup", "Backing up a disc")),
    ("text", "Every system's games in the presentation you prefer — Y cycles through them. "
             "Here, SNES in Grid, Boxart small, List and the Sliding view:"),
    ("pair", [("snes-grid", "Grid"), ("snes-small", "Boxart small")]),
    ("pair", [("snes-list", "List"), ("snes-sliding", "Sliding view")]),
    ("pair", [("snes-filter", "Filter games"), ("select-version", "Choose version")]),
    ("text", "With video previews on, the box art turns into the game's preview video after a few "
             "seconds, taken from [ScreenScraper.fr](https://screenscraper.fr). The animation "
             "is the real video placed into a screenshot of the List view:"),
    ("animation", ("video-preview", "List view with a video preview")),
    ("single", ("games", "Games")),
    ("text", "RetroAchievements: your profile with your recent games as tiles and the full achievements of the focused game (kept on the card, so they show at once), "
             "the achievements of a game (Select on a game, then Achievements) and the settings, from the account to the cores:"),
    ("pair", [("profile", "Profile"), ("game-achievements", "Achievements of a game")]),
    ("pair", [("settings-game-data", "Game data settings"), ("settings-retroachievements", "RetroAchievements settings")]),
    ("text", "Settings, including Interface, Accessibility, System, the Changelog, the update page and controller input test:"),
    ("pair", [("settings", "Settings"), ("settings-interface", "Interface settings")]),
    ("pair", [("settings-playlists", "Game playlists"), ("settings-accessibility", "Accessibility settings")]),
    ("pair", [("settings-system", "System settings, with the MiSTer settings"), ("settings-mister", "Set up display")]),
    ("pair", [("settings-mister-all", "All MiSTer.ini settings"), ("settings-mister-hdmi", "HDMI and refresh rate")]),
    ("pair", [("settings-updates", "Updates"), ("controller-test", "Controller input test")]),
    ("heading", "CRT support"),
    ("text", "On a CRT, or any screen of 600 lines or less, the GUI shows its compact layout, with every function of the Full HD one. The tabs are icons, the grids "
             "hold four covers in a row, the lists show the details of the focused game beside them, and Settings keep two columns: an icon "
             "rail for the categories and the explanation of each setting in a bar below. At 640×480:"),
    ("pair", [("crt-home", "Home"), ("crt-favorites", "Favorites")]),
    ("pair", [("crt-snes-grid", "Grid"), ("crt-snes-list", "List")]),
    ("single", ("crt-snes-sliding", "Sliding view")),
    ("pair", [("crt-systems", "Systems"), ("crt-playlists", "Playlists")]),
    ("pair", [("crt-profile", "Profile"), ("crt-arcade", "Arcade")]),
    ("pair", [("crt-settings", "Settings, categories"), ("crt-settings-rows", "Settings, rows")]),
    ("pair", [("crt-settings-interface", "Interface settings"), ("crt-settings-system", "System settings")]),
    ("text", "On a 15 kHz screen with 240 lines, over composite for example, the same layout is drawn inside a safe area, with larger type and icons. The pictures have the proportions the television shows:"),
    ("pair", [("crt240-home", "Home"), ("crt240-snes-list", "List")]),
    ("pair", [("crt240-systems", "Systems"), ("crt240-settings-rows", "Settings")]),
]

ALT = {
    "crt240-home": "Home on a 15 kHz screen with 240 lines: Recently played open as a list with the details of the focused game on the right",
    "crt240-snes-list": "A system's games on a 15 kHz screen with 240 lines, list view with the details of the focused game on the right",
    "crt240-systems": "Systems on a 15 kHz screen with 240 lines, four tiles in a row",
    "crt240-settings-rows": "Settings on a 15 kHz screen with 240 lines: the rows of a category and the explanation of the focused row below",
    "crt-home": "Home on a 640x480 screen: Recently played open as a list with the details of the focused game on the right, Favorites below it",
    "crt-snes-grid": "SNES on a 640x480 screen, grid view with four small covers in a row",
    "crt-snes-sliding": "SNES on a 640x480 screen, sliding view: the details on the left, the cover and the next games on the right",
    "crt-snes-list": "SNES on a 640x480 screen, list view with the details of the focused game on the right",
    "crt-settings": "Settings on a 640x480 screen with the category rail unfolded",
    "crt-settings-rows": "Settings on a 640x480 screen: the rows of a category and the explanation of the focused row below",
    "video-preview": "List view of Nintendo 64: the box art of Super Mario 64 is replaced by its preview video",
    "playlists": "Playlists tab: the built-in lists Favorites and Recently played and your own playlists as tiles with an icon and the number of games",
    "playlist-add-to": "Hold X on a game: the Add to list with Favorites, your playlists and Create new playlist",
    "settings-playlists": "Settings, Library, Game playlists: New playlist, the built-in lists and your playlists with the number of games",
    "disc": "Disc tab",
    "disc-backup": "The Disc tab while a Sega Saturn disc is backed up: the title, a progress bar, the size done, the speed and the time left",
    "snes-grid": "SNES, grid view",
    "snes-small": "SNES, small box art view",
    "snes-list": "SNES, list view",
    "snes-sliding": "SNES, sliding view: the game's details on the left, the box art slider on the right",
    "snes-filter": "The filter dialog of the Games tab: the filters, the values of the selected one and the number of matching games",
    "select-version": "Choose version for Adventures of Batman & Robin on Game Gear",
}


def main():
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    readme = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "README.md")

    # This entry point is also the refresh command: always render a fresh set first so an
    # existing PNG can never cause stale README images to be kept. screenshot.sh invokes us
    # again after rendering; the environment marker makes that second call gallery-only.
    if os.environ.get("MISTER_SCREENSHOTS_GALLERY_ONLY") != "1":
        env = os.environ.copy()
        env["MISTER_SCREENSHOTS_GALLERY_ONLY"] = "1"
        subprocess.run([os.path.join(root, "tools", "dev", "screenshot.sh"), "set"],
                       cwd=root, env=env, check=True)

    with open(readme, encoding="utf-8") as handle:
        text = handle.read()
    start, end = text.find(START), text.find(END)
    if start < 0 or end < start:
        raise SystemExit(f"{readme}: missing the {START} / {END} markers")

    def have(name, extension="png"):
        if os.path.exists(os.path.join(root, "screenshots", name + "." + extension)):
            return True
        print(f"  warning: screenshots/{name}.{extension} does not exist, left out", file=sys.stderr)
        return False

    blocks = []
    for kind, content in GALLERY:
        if kind == "text":
            blocks.append(content)
            continue
        if kind == "heading":
            blocks.append("### " + content)
            continue
        if kind == "animation":
            # An animated GIF, not rendered by screenshot.sh: made from a MiSTer's preview video
            # (see docs/SCREENSCRAPER.md) and kept in screenshots/ by hand.
            name, title = content
            if have(name, "gif"):
                blocks.append(f"![{ALT.get(name, title)}](screenshots/{name}.gif)")
            continue
        if kind == "single":
            name, title = content
            if have(name):
                blocks.append("\n".join((f"| {title} |", "| --- |",
                                          f"| ![{ALT.get(name, title)}](screenshots/{name}.png) |")))
            continue
        cells = [(name, title) for name, title in content if have(name)]
        if not cells:
            continue
        lines = ["| " + " | ".join(title for _, title in cells) + " |",
                 "| " + " | ".join("---" for _ in cells) + " |",
                 "| " + " | ".join(f"![{ALT.get(name, title)}](screenshots/{name}.png)"
                                    for name, title in cells) + " |"]
        blocks.append("\n".join(lines))

    new = text[:start + len(START)] + "\n\n" + "\n\n".join(blocks) + "\n\n" + text[end:]
    if new != text:
        with open(readme, "w", encoding="utf-8") as handle:
            handle.write(new)
    print("  README.md gallery " + ("updated" if new != text else "already current"))


if __name__ == "__main__":
    main()
