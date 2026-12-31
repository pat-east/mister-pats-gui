# Attract mode

After the idle time the MiSTer starts real games from your library, one after another. Pick up a controller and the game on screen is
yours.

## Turning it on

Settings → System:

| Setting | Values | Default |
| --- | --- | --- |
| Screensaver | Disabled, 30 seconds, 5, 10, 20, 30, 60 minutes | Disabled |
| Screensaver style | Dimmed, Boxart slideshow, Boxart collage, **Attract mode** | Dimmed |
| Attract source (only with the style Attract mode) | All games, Favorites, Recently played, one of your game playlists, or one system | All games |
| Attract game time (only with the style Attract mode) | 3, 5, 10, 20 minutes | 5 minutes |

The idle time of **Screensaver** is the time before the first game starts. The first game starts like any other launch; after that the
games change by themselves, for as long as nobody touches the controller (an evening, if that is what you want).

## Controls while it runs

| Input | Result |
| --- | --- |
| **Start** or **A** (the confirm button: the bottom face button, or the right one if you confirm on the right) | Keep this game: the rotation ends and the game is yours. It joins Recently played. |
| **Select** | The next game now (not sooner than about 8 seconds after the last one started). |
| The **main menu button** (the pad's menu/guide button, F12) | The MiSTer's own OSD opens, the rotation ends and the game stays. To leave the game use **Reboot** in the OSD. |
| Any other button, key or direction | Back to Mister Pat's GUI. |

Directions need a firm push, so a stick that drifts, a lever that bounces or a mouse that is moved does not end it. Input in the first two
seconds after a game starts is ignored. On a keyboard Enter and Space are Start, Tab is Select.

## Which games

- **All games:** one game of every system in turn (a system with 20 games is shown as often as one with 3000), and every game once
  before any repeats. **Favorites** and **Recently played** are shuffled; **one system** plays just that system.
- Cartridge systems, handhelds and arcade only for now. Not played: computers (they need a keyboard), disc systems, utilities and the
  games under `_Extra` (some need a disk image chosen in the core's menu first).
- Games whose files are gone, or whose ZIP has no ROM, are left out when the list is made.
- The list holds up to 120 games and is made when the attract mode starts; at the end it is shuffled again (never the same game twice in a row).

## What keeps it safe

- It never starts while a scan, download, update, core install, backup or the first-start guide is running, and not while an error is
  showing; it looks again later.
- A game never runs for less than three minutes. A game that does not start (the menu core stays up) counts as a failure; three in a row end
  the attract mode and leave the menu core, where the GUI starts again.
- The helper ends by itself when the menu core is back (OSD → Reboot), when you take over, or when a new attract mode starts.
- Nothing is written to the SD card by the helper; its files are in RAM (`/tmp/mister-attract/`: the list, a lock, a short log).

## How it works

A running core replaces the GUI: the GUI exits when a game starts. So the GUI starts the first game itself and then a detached helper,
`mister-gui --attract` (the same loader and library, a separate mode that is decided in `main.cpp` before anything else is set up). The helper
reads the list the GUI wrote (`/tmp/mister-attract/queue`), looks at the input devices read-only, and starts each next game by sending
`load_core` to the MiSTer program's command FIFO, as the GUI does. To go back it loads the menu core. It uses no assets, no GUI code, no
threads and no network; `tools/dev/check-attract-lean.sh` checks its sources and objects for that.

While a core runs, the MiSTer program grabs every input device, so no events can be read. The helper looks at the state of each device every
50 ms instead (`EVIOCGKEY`, `EVIOCGABS`, answered from memory even for a grabbed device) and treats a change as a press. That costs next to
no CPU and touches nothing on the SD card.

Source: `src/host/attract/` (the helper), `src/host/AttractStarter.*` (the list and the start), `src/app/settings/system/AttractSourceFlow.cpp`
(the source list), tests `tests/attract_test.cpp` and `src/app/tests/SystemTests.cpp`.

## Known limits

- The result of a launch is read from `/tmp/CORENAME` only. A game that fails to load while a core is still running (the previous game stays
  up) is not noticed.
- No on-screen banner: the core draws the screen, so the helper cannot show the controls. They are explained in the setting.
- No "never show this game again" list yet.
- A press shorter than about 50 ms can be missed, because the devices are looked at every 50 ms.
