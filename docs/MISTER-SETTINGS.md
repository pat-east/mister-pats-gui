# MiSTer settings: Settings → System → MiSTer

The rows under the heading **MiSTer** in Settings → System edit `MiSTer.ini` without a text editor. Every setting has a plain name, a
short explanation and the recommended value. Nothing is written until you have seen the change, and after the restart you have 30
seconds to keep it. If you do nothing, the old file comes back.

## The rows

- **Set up display.** A short wizard for the screen: Full HD over HDMI, a CRT with 480 lines, or a CRT with 240 lines. It asks only what
  fits the screen (scaling, screen clock, sound, HDR, the analog output) and ends in the check. For a CRT with 240 lines the output is RGB (SCART),
  a VGA monitor with separate sync, composite, S-Video or component. Composite and S-Video then ask for the color standard, component asks whether the
  sync is on the green wire (`vga_sog`). It ends in the check. "Keep my settings, show the list" opens
  All settings instead.
- **All settings.** Every setting the MiSTer program of this device knows, in groups: Video output and scaling, HDMI and refresh rate,
  Color, Filters and shaders, Audio, Menu and on-screen display, Start-up, Controllers and input, Bluetooth, and a last group for the rest.
  A choice or a switch is picked from a list, a number is typed in (with its range), "Back to default" comments the line out. Settings that
  take free text (a name, a path, an ID) are not offered: change them in `MiSTer.ini` by hand. **Start** opens the review from any list,
  so you do not have to leave All settings first.
  The settings of a group are a table: **Setting, Value, Default, State**. The State column says where the value comes from: the word
  *default* (not in `MiSTer.ini`, the default applies), a check mark (you set it in `MiSTer.ini`) or a clock (changed, not saved yet).
  Set values are bold. Under the table the focused row shows its key and the state in words. Left and Right page, A changes the value.
  All settings first asks: **Global MiSTer settings** (the `[MiSTer]` section, for every core) or **Settings for one core**. For a core you
  choose *Console cores* (consoles, computers, handhelds: an alphabetical list, the triggers jump by letter) or *Arcade cores*
  (*All arcade games*, the section `[arcade]`, and *Vertical arcade games*, `[arcade_vertical]`), then the groups that make sense per core.
  In a core the table's Default column is called Global and shows the global value. Your choices go into that core's section
  and replace the global value for that core; a setting the core does not set reads "Global (value)", and "Back to global" removes the line
  from the core's section.
- **Review and save.** Appears while changes wait. Shows each change as old value → new value. A saves, Y takes one change back, X takes all
  changes back.

Settings the MiSTer program of this device does not know (read from `MiSTer_example.ini` next to `MiSTer.ini`) are not offered.
`main=` and `gui=` start this GUI and can never be changed here.

## What happens when you save

1. The changes are checked: a key must exist, a number must be in its range, a value must be one line.
2. A backup of `MiSTer.ini` goes to `/media/fat/mister-pat/mister-ini-backups/`.
3. The file is written in one piece. Only the sections you changed are touched (`[MiSTer]`, or a core's section, which is added at the end of the file when it is not there yet); other sections, comments and the spacing of the lines stay as
   they were. A changed line keeps its place, a new one is added at the end of the section.
4. The file is read back and compared. If a change is missing or `main=`/`gui=` differ, the old file is put back.
5. A small marker file records the old file (`ini-pending`, `ini-before.ini` in `/media/fat/mister-pat/`).

The page then offers **Restart now** or **Later**. Either way the 30 seconds start at the next restart of the MiSTer.

## After the restart: keep or undo

The GUI shows the changed settings and a countdown.

- **A** keeps the changes.
- **B** undoes them at once: the old file is copied back and the MiSTer restarts.
- Nothing pressed: after 30 seconds the same as B.

This is for a setting that makes the picture unusable. If the GUI itself hangs, a small script that the GUI starts after the restart does
the same 25 seconds later. The countdown follows the uptime of the MiSTer, so a power cycle in between ends it (the old file comes back).

A restart after an undo shows a note once that the changes were undone.

## Limits

- If a setting makes the MiSTer program crash before the GUI starts, nothing can undo it. Put the card in a computer, or use SSH, and
  copy the newest file from `mister-ini-backups/` over `MiSTer.ini`.
- Values are checked for form, not for taste: a valid video mode can still be one your screen does not show. That is what the 30 seconds are for.
- Core sections are edited only for the settings that make sense per core (video, HDMI, color, filters, audio, controllers). The
  section is named like the core (`[SNES]`, the name of its `.rbf` file without the date). MiSTer matches a section by the name the core
  itself reports (`Main_MiSTer/cfg.cpp`), not by the file name. They are the same for most cores (checked with N64); a core whose reported
  name differs from its file name would ignore the section. Arcade cores share `[arcade]` and `[arcade_vertical]`; a section named like a
  game's `setname` works too but is not offered.

## Display modes

All pages work in Full HD, CRT 480p and CRT 240p. The compact displays show fewer rows at once, with the same functions.

## Code

`src/device/IniEdit.*` (the text layer), `src/device/MisterIni.*` (read, write, verify), `src/device/IniGuard.*` (marker, countdown, undo,
watchdog script), `src/app/settings/mister/` (pages, catalog of settings), `src/host/bridge/settings/AppMisterSettings.*` (the service).
Tests: `tests/ini_edit_test.cpp`, `tests/ini_guard_test.cpp`, `tests/mister_ini_test.cpp`, `src/app/tests/MisterTests.cpp`. Mockups:
`_vnext/mockups/mister-settings/`.
