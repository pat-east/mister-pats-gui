# MiSTer Pat's GUI

MiSTer Pat's GUI is a friendlier way to use your [MiSTer](https://github.com/MiSTer-devel/Main_MiSTer).
It helps you find something to play, make the system feel like your own, and take care of the
usual setup without needing to learn MiSTer's inner workings first.

The goal is a GUI that's easy to use, easy to understand, straightforward to configure, and easy
to maintain. Browse and start games, adjust settings, and handle common setup tasks without first
learning MiSTer's inner workings. When something needs attention, the GUI explains what to do.
MiSTer still loads and runs the games; this project makes the experience around them easier.

> **CRT is now officially supported and tested, in 480p as much as in 240p.** Thanks to my wife's dad, who had an old CRT lying
> around, I could get the GUI running on native 240p. Version 0.10.14 brings a lot of UI and UX improvements for CRTs. The GUI
> recognizes by itself whether it runs on a CRT or on a Full HD screen and lays itself out for it. Every function is there on both.

---

**Free and open source, and it stays that way.**
Following the project on [Patreon](https://www.patreon.com/misterpatsgui) is free and already helps: it shows me that people use the GUI and that it is worth the time. 

---

<!-- screenshots:start -->

| Home | Favorites |
| --- | --- |
| ![Home](screenshots/home.png) | ![Favorites](screenshots/favorites.png) |

Your own game playlists: hold X on any game and choose Favorites, one of your playlists or a new one, with a name and an icon. The Playlists tab shows them as tiles, Favorites and Recently played first.

| Playlists | Hold X on a game: Add to... |
| --- | --- |
| ![Playlists tab: the built-in lists Favorites and Recently played and your own playlists as tiles with an icon and the number of games](screenshots/playlists.png) | ![Hold X on a game: the Add to list with Favorites, your playlists and Create new playlist](screenshots/playlist-add-to.png) |

| Systems | Arcade |
| --- | --- |
| ![Systems](screenshots/systems.png) | ![Arcade](screenshots/arcade.png) |

| Disc |
| --- |
| ![Disc tab](screenshots/disc.png) |

Backup disc: back up the PlayStation and Sega Saturn discs you own once, and play them from your USB drive from then on. No more swapping discs, no wear on the disc or the drive, and a scratched disc is no longer the end of a game. Select on the Disc tab backs the disc up as cue/bin and adds it to your library. Unfortunately, RetroAchievements does not support the disc cores that play from the drive. But now you can simply back up your discs and load the games with the RetroAchievements-enabled cores to collect your achievements.

Every system's games in the presentation you prefer — Y cycles through them. Here, SNES in Grid, Boxart small, List and the Sliding view:

| Grid | Boxart small |
| --- | --- |
| ![SNES, grid view](screenshots/snes-grid.png) | ![SNES, small box art view](screenshots/snes-small.png) |

| List | Sliding view |
| --- | --- |
| ![SNES, list view](screenshots/snes-list.png) | ![SNES, sliding view: the game's details on the left, the box art slider on the right](screenshots/snes-sliding.png) |

| Filter games | Choose version |
| --- | --- |
| ![The filter dialog of the Games tab: the filters, the values of the selected one and the number of matching games](screenshots/snes-filter.png) | ![Choose version for Adventures of Batman & Robin on Game Gear](screenshots/select-version.png) |

With video previews on, the box art turns into the game's preview video after a few seconds, taken from [ScreenScraper.fr](https://screenscraper.fr). The animation is the real video placed into a screenshot of the List view:

![List view of Nintendo 64: the box art of Super Mario 64 is replaced by its preview video](screenshots/video-preview.gif)

| Games |
| --- |
| ![Games](screenshots/games.png) |

RetroAchievements: your profile with your recent games as tiles and the full achievements of the focused game (kept on the card, so they show at once), the achievements of a game (Select on a game, then Achievements) and the settings, from the account to the cores:

| Profile | Achievements of a game |
| --- | --- |
| ![Profile](screenshots/profile.png) | ![Achievements of a game](screenshots/game-achievements.png) |

| Game data settings | RetroAchievements settings |
| --- | --- |
| ![Game data settings](screenshots/settings-game-data.png) | ![RetroAchievements settings](screenshots/settings-retroachievements.png) |

Settings, including Interface, Accessibility, System, the Changelog, the update page and controller input test:

| Settings | Interface settings |
| --- | --- |
| ![Settings](screenshots/settings.png) | ![Interface settings](screenshots/settings-interface.png) |

| Game playlists | Accessibility settings |
| --- | --- |
| ![Settings, Library, Game playlists: New playlist, the built-in lists and your playlists with the number of games](screenshots/settings-playlists.png) | ![Accessibility settings](screenshots/settings-accessibility.png) |

| System settings, with the MiSTer settings | Set up display |
| --- | --- |
| ![System settings, with the MiSTer settings](screenshots/settings-system.png) | ![Set up display](screenshots/settings-mister.png) |

| All MiSTer.ini settings | HDMI and refresh rate |
| --- | --- |
| ![All MiSTer.ini settings](screenshots/settings-mister-all.png) | ![HDMI and refresh rate](screenshots/settings-mister-hdmi.png) |

| Updates | Controller input test |
| --- | --- |
| ![Updates](screenshots/settings-updates.png) | ![Controller input test](screenshots/controller-test.png) |

### CRT support

On a CRT, or any screen of 600 lines or less, the GUI shows its compact layout, with every function of the Full HD one. The tabs are icons, the grids hold four covers in a row, the lists show the details of the focused game beside them, and Settings keep two columns: an icon rail for the categories and the explanation of each setting in a bar below. At 640×480:

| Home | Favorites |
| --- | --- |
| ![Home on a 640x480 screen: Recently played open as a list with the details of the focused game on the right, Favorites below it](screenshots/crt-home.png) | ![Favorites](screenshots/crt-favorites.png) |

| Grid | List |
| --- | --- |
| ![SNES on a 640x480 screen, grid view with four small covers in a row](screenshots/crt-snes-grid.png) | ![SNES on a 640x480 screen, list view with the details of the focused game on the right](screenshots/crt-snes-list.png) |

| Sliding view |
| --- |
| ![SNES on a 640x480 screen, sliding view: the details on the left, the cover and the next games on the right](screenshots/crt-snes-sliding.png) |

| Systems | Playlists |
| --- | --- |
| ![Systems](screenshots/crt-systems.png) | ![Playlists](screenshots/crt-playlists.png) |

| Profile | Arcade |
| --- | --- |
| ![Profile](screenshots/crt-profile.png) | ![Arcade](screenshots/crt-arcade.png) |

| Settings, categories | Settings, rows |
| --- | --- |
| ![Settings on a 640x480 screen with the category rail unfolded](screenshots/crt-settings.png) | ![Settings on a 640x480 screen: the rows of a category and the explanation of the focused row below](screenshots/crt-settings-rows.png) |

| Interface settings | System settings |
| --- | --- |
| ![Interface settings](screenshots/crt-settings-interface.png) | ![System settings](screenshots/crt-settings-system.png) |

On a 15 kHz screen with 240 lines, over composite for example, the same layout is drawn inside a safe area, with larger type and icons. The pictures have the proportions the television shows:

| Home | List |
| --- | --- |
| ![Home on a 15 kHz screen with 240 lines: Recently played open as a list with the details of the focused game on the right](screenshots/crt240-home.png) | ![A system's games on a 15 kHz screen with 240 lines, list view with the details of the focused game on the right](screenshots/crt240-snes-list.png) |

| Systems | Settings |
| --- | --- |
| ![Systems on a 15 kHz screen with 240 lines, four tiles in a row](screenshots/crt240-systems.png) | ![Settings on a 15 kHz screen with 240 lines: the rows of a category and the explanation of the focused row below](screenshots/crt240-settings-rows.png) |

<!-- screenshots:end -->

## Why

Some of my favorite games are the ones I grew up with. I still come back to the games that
shaped me as a kid or teenager, and I love discovering the classics I somehow missed. Maybe
you know that feeling too: a game can take you back, or make you wonder how you missed it the
first time.

A few years ago, I built an arcade cabinet from a kit, fitted it with arcade joysticks and
buttons, and added a mini PC. It runs [Lakka](https://www.lakka.tv/), and it still does exactly
what I need. But playing at an arcade cabinet feels different from settling in with a console.
When the SuperStation One was announced, I wanted that kind of experience too.

The MiSTer was exciting to set up, and Console Mode made it much easier to approach. Still, I
kept running into questions: Why would one Arcade game start and another not? Why could a large
library bring the MiSTer down? Why did my controller's buttons behave differently in some
cores? And where was I supposed to set the deadzone? If you've asked yourself questions like
these, you know how quickly the fun of playing can turn into a search through settings and
documentation.

I learned the answers one by one: how to work with a large library without overwhelming the
storage, what an Arcade game needs in order to work, and how to sort out controller layouts and
deadzones. I began writing those things down and building a small program to make my own setup
easier to understand and use. That little personal project became MiSTer Pat's GUI.

Since then, the project has grown beyond my own setup. I want it to help you spend less time
figuring out MiSTer and more time playing: to make the whole system feel like a console, even if
you don't want to learn every detail under the hood. That's the experience I'm working toward
with MiSTer Pat's GUI.

One decision came early: I want you to stay out of the MiSTer menu as far as possible. It is made for a keyboard, and a controller gets stuck there quickly. Setting up buttons is the example I ran into: if your pad has no L2/R2, you cannot skip those buttons without pressing the space bar. So the GUI takes over what it can. The options you would otherwise look for in the MiSTer menu or in MiSTer.ini belong in Settings, in plain words, with a controller as the only thing you need.

## Project principles

These are the premises behind the project, not just aspirations for individual features:

- **Easy to use:** a controller should be enough to browse and launch games from the couch.
- **Easy to understand:** every screen, setting, status and next step should explain itself in
  plain language.
- **Easy to configure:** make useful choices available in the GUI instead of requiring people
  to find and edit configuration files by hand.
- **Easy to maintain:** make installation, updates, library care and recovery understandable
  and safe to carry out.

Manuals and configuration files should not be prerequisites for using the features the GUI
provides. Clear focus, context-sensitive button hints, predictable navigation and useful status
messages are part of that promise. When two approaches work equally well, prefer the simpler
one.

The interface also has to respect the hardware: the DE10-Nano has two Cortex-A9 cores at
800 MHz and **no GPU**. Every pixel is drawn by the CPU into a framebuffer. That rules out the
usual toolkits and calls for careful, measured software rendering — see
[PERFORMANCE.md](docs/PERFORMANCE.md) for what that costs and where the budget went.

## Features

**Find something to play**

- **Everything in one place:** your whole library, by system, by playlist or as one list.
- **Search and filter:** by name, genre, players, decade or publisher.
- **Games on a NAS:** add a mounted network share as a game folder, next to the SD card and USB drives.
- **Looks like a console:** box art, screenshots and preview videos, in four views.

**Play**

- **Controller only:** everything works from the couch, no keyboard needed.
- **Arcade that just works:** the GUI checks the files and tells you what is missing.
- **Attract mode:** your MiSTer plays your games on its own when idle.
- **RetroAchievements:** sign in, play, collect achievements.

**Make it yours**

- **Playlists:** your own lists with names and icons, next to Favorites.
- **22 themes**, large text and high-contrast options.
- **Kiosk mode:** lock the settings for kids, guests or a cabinet.

**Take care of it**

- **Back up your own discs** (PlayStation, Saturn) and play them from USB.
- **Update cores and the GUI** from inside the GUI, with checked downloads.
- **Missing covers found elsewhere:** TheGamesDB and ScreenScraper fill the gaps libretro leaves, and a list shows what is still missing.
- **Fresh card to first game** with one installer and a guided start.
- **BIOS files checked:** Settings → System → BIOS files says which required file is missing or wrong, and the Systems tab marks the consoles that lack one.
- **An API and an MCP server** (off by default) to browse, start and manage games, edit playlists, check BIOS files, change `MiSTer.ini` and press keys or controller buttons from a phone, a script or an AI assistant. It also corrects the library (rename, merge and split games, choose the version that starts, name the right ScreenScraper game) without touching your files, reads your RetroAchievements profile and changes most GUI settings. Every game has one id, with its details, box art and screenshots under `/api/v1/games/{uid}`.

## Features in detail

Everything the GUI does, including where to find each setting.

- **Browse the library:** Home shows recently played games and favourites. Consoles opens each
  system's games, while Games provides one alphabetized list across the library. Hide systems or
  the Games tab when they are not useful.
- **Get started with Jump-Start:** a first-use guide explains the dashboard, then reads up to 20
  games per system and prepares matching box art for that sample. Arcade is capped at 20 games
  that pass the working-game checks. Read the full library and prepare its artwork later in
  Settings → Library.
- **Start from a fresh MiSTer Fusion card:** run MiSTer's `Scripts/update.sh`, then
  `tools/install-mister-pat.sh`. The installer sets up the GUI and startup path; continue with
  the first-use guide to build a small game sample. Core and MRA updates are available later in
  Settings → Library. The installer does not download ROMs or BIOS files.
- **Choose a game view:** use Grid, Boxart small, List or the Sliding view, with a shared setting
  or a remembered view for each game area. The Sliding view shows the game's details on the left
  and a slider of box art on the right: the focused cover large at the bottom, the games that
  follow rising behind it, and the preview video in place of the cover.
- **Know your games and filter them:** Settings → Game data → Game info downloads developer,
  publisher, genre, release year and number of players from the
  [libretro database](https://github.com/libretro/libretro-database) and from the
  [LaunchBox Games Database](https://gamesdb.launchbox-app.com/), without an account. LaunchBox
  also gives the community rating and has entries for disc systems such as PlayStation and Saturn.
  The List and Sliding views and the Game options show it, and in the Games tab you can filter by
  genre, players, decade, rating, developer or publisher. You choose the sources, and the download
  runs only on request. The LaunchBox database is about 110 MB; the device reads it once and
  keeps a few MB.
- **Your own game playlists:** collect games from any console into named lists of your own, next to the favorites, and launch them
  from there. Hold X on a game and choose Favorites or one of your lists (or make a new list, with a name and an icon); Settings → Library → Game
  playlists renames, re-icons and deletes them. The Playlists tab shows them as tiles, with Favorites and Recently played first. The
  attract mode can play one of them. See [PLAYLISTS.md](docs/PLAYLISTS.md).
- **Find games quickly:** search within Home, Favorites, a console, Arcade or Games. With a keyboard, press S to
  search and type; Enter is Done. L2/R2 jump between initial letters in large libraries. In the List and Sliding views the covers of the
  games around the cursor are loaded ahead, so they are there when you get to them.
- **Choose where your games come from:** Settings → Library → Game folders switches the SD card or a
  USB drive off and adds folders of your own. A network share on a NAS works this way: mount it as you
  do today (for example with `cifs_mount.sh`), then add its path. The GUI does not mount or manage
  shares yet. If a system is in several folders, you choose whether they are merged or only the largest
  one is read. Box art for added folders is saved on the SD card. See
  [game-folders.md](docs/help/game-folders.md).
- **Keep regional and language versions together:** choose a ROM version when needed; the last
  successfully started version is remembered.
- **Your region first:** Settings → Game data → Region order sets whether Europe, USA or Japan comes first. It decides what
  the systems are called (Mega Drive or Genesis), which box art is taken and which version is offered first.
- **Zip sets:** a zip with several games, such as a whole ColecoVision set, lists every game on its own.
- **Review a game before starting it:** open a detail panel with large box art, sorted ROM
  versions and up to four screenshots fetched from TheGamesDB when an API key is configured (enter it in Settings → Game data → TheGamesDB → API key).
  Without a key or a match, it shows existing local artwork or fetches one Libretro screenshot.
  The panel starts focused on **Play**; choose a screenshot to view it larger. With **Settings → Interface → Look and
  feel → Descriptions in game options** (off by default) it also shows the description and facts
  that TheGamesDB and ScreenScraper.fr have for the game; **Y** opens a long text in full. **Show screenshots in game
  options** turns the row of screenshots off. Both are always off on the CRT displays.
- **Watch a preview video:** in the List view and the game's detail panel, the box art turns into
  a short video of the game after a few seconds, fetched from ScreenScraper.fr with your own free
  account, cached on the card and played unscaled, with optional sound. Set it up in Settings →
  Game data → ScreenScraper.fr; see [SCREENSCRAPER.md](docs/SCREENSCRAPER.md).
- **Play Arcade games reliably:** check that the core, ROM and every required CRC are present;
  match artwork to the exact ROM revision and explain missing games in a diagnostic view.
- **Use physical discs:** the Disc tab identifies PlayStation and Saturn discs offline, shows
  cached or fetched artwork, and launches through the matching Physical-Disc MGL.
- **Back up your own discs:** Select on the Disc tab backs up a PlayStation or Saturn disc to a USB
  drive as cue/bin, checks the data track, puts the game into your library and fetches its cover.
  Nothing is ever deleted, and a disc that is already backed up is not backed up twice. RetroAchievements
  does not support the disc cores that play from the drive, but a backed-up game loads with the
  RetroAchievements-enabled cores, so you can collect achievements.
- **Prepare box art from Settings:** convert existing covers to view-sized images and fetch
  missing artwork from the libretro thumbnail server. Artwork loads in the background so menus
  remain responsive. Where libretro has no cover, the GUI asks TheGamesDB (with your API key) and
  then ScreenScraper.fr (with your account), and **Settings → Library → Missing box art** lists
  what none of them had, with a way to try one title or all of them again. See
  [BOXART.md](docs/BOXART.md).
- **Choose a different box art for a game:** on a game's detail panel (Select), **Set different box art**
  asks libretro, TheGamesDB and ScreenScraper.fr (the ones you have set up) for every cover they have of the game
  and shows them side by side, with the source and region under each. A saves the one you pick as the game's box art,
  and the game shows it at once. Useful when the cover libretro has is not the one you want (a photo of the cartridge
  instead of the box). See [BOXART.md](docs/BOXART.md).
- **Browse large libraries without waiting:** the GUI builds its own per-system game index and
  fills long lists progressively, including the combined Games view.
- **Update only what changed:** after adding a few games, Settings → Library → Build game list can
  read just the system you choose (say SNES) and keep the rest of the saved list, Arcade included
  unless you choose it. The result shows what happened as short rows, with a shortcut to the games
  that still have no cover. See [INSTALL.md](docs/INSTALL.md).
- **Make the interface yours:** choose from 22 color themes, with Dark mode on by default or
  Bright mode for distinct, theme-colored light backgrounds and dark text. High contrast has a separate highlight color
  (eight options). Also choose which tab opens at startup, tab names or icons, larger text, larger button hints, and separate startup
  and menu sounds. Settings includes clock and time-zone controls, Wi-Fi setup, asset downloads,
  artwork visibility and a confirmed reboot action.
- **Choose the core of each system:** Settings → Cores → System to core association shows which core plays which system and its version. Pick another installed core per system, for example a DB9 build beside the original, or the RetroAchievements core; Automatic keeps the default.
- **Keep official cores current:** Settings → Cores → Core and MRA updates compares
  the official MiSTer distribution with what is installed, lets you pick what to update and
  verifies every download against the official hash before it replaces anything. No BIOS files,
  ROMs or system files are touched.
- **Play with RetroAchievements:** sign in, install the RetroAchievements cores and see your profile: your recent games
  as tiles with their progress and, for the focused game, its full set of achievements (also for disc systems, and kept
  on the card so it shows at once and without the network); Game options show the achievements of a game. Hardcore is a setting. The GUI ships with odelot's
  RetroAchievements MiSTer program; see [RETROACHIEVEMENTS.md](docs/RETROACHIEVEMENTS.md).
- **Attract mode:** after the idle time the MiSTer starts real games from your library one after another (all games, favorites,
  recently played, one of your playlists or one system). Press Start or A to keep playing, Select for the next game, any other button to come back to
  the GUI. See [ATTRACT.md](docs/ATTRACT.md).
- **Extra Cores:** add cores that the official updates do not include, with a guided setup per game: Killer Instinct and Killer Instinct 2 to
  begin with. The GUI installs the verified core and MRA into `_Extra`, tells you which game files you still have to supply (it never provides
  any), and lists the game in your library at once. Settings → Library → Extra Cores. The core's release date is shown behind each version in
  the game options. **Note:** the Killer Instinct core is now part of the official Arcade cores, so the official updates bring it too. Extra
  Cores stays as it is, for cores the official updates do not (yet) include. Where both versions are installed, the newest core is offered first.
- **Kiosk mode:** lock Settings with a 4-digit PIN, for a MiSTer that others use (children, guests, an arcade cabinet).
  Everything else stays usable. A child lock, not security; see [KIOSK.md](docs/KIOSK.md).
- **MiSTer settings:** edit `MiSTer.ini` in plain words: a short wizard for Full HD or a CRT, and every setting in groups with an explanation.
  You see each change before it is saved, a backup is made, and after the restart you have 30 seconds to keep the change; otherwise the
  old file comes back. Settings → System → MiSTer, see [MISTER-SETTINGS.md](docs/MISTER-SETTINGS.md).
- **Update safely:** check for releases, verify downloaded files, install a versioned GUI library
  and choose when to restart. Older installed versions remain available for recovery.
- **Boot straight into the GUI and launch through MiSTer's own loader.** The FPGA and its core
  loading remain unchanged. The interface is designed for 1080p, and it recognizes a CRT and lays itself
  out for it.

## FAQ

**How do I open the MiSTer menu?**
Press **Start + Select** together on your pad, or choose Settings → System → Return to MiSTer menu. Both close the GUI and show the standard MiSTer menu. To start the GUI again, choose "Reboot (hold > cold reboot)" there and hold the confirm button.
In the MiSTer menu, F12 or the menu/guide button of your pad opens its on-screen display.

**How do I open the MiSTer menu while a game is running?**
MiSTer itself does that, not the GUI. On an Xbox 360 pad it is normally the Guide button.

**Do I need a keyboard?**
No. Everything the GUI offers works with a controller. A keyboard works as well, as the only input: see the key list under Controls, or Settings → Help & Support → Keyboard.

## Requirements

- A MiSTer (Terasic DE10-Nano) with a working SD card setup
- A display connected at **1920×1080** (HDMI, a TV or a monitor) or a CRT; the GUI recognizes which and
  adapts
- SSH access for the existing-installation procedure; a new MiSTer Fusion card can use the
  guided first-install script in [INSTALL.md](docs/INSTALL.md)
- Your game library on the SD card, on one or more USB volumes or on a network share you have mounted

## Installation

See **[INSTALL.md](docs/INSTALL.md)** for the full procedure, including how to undo it.

In short: everything the GUI owns lives in one directory on the SD card,
`/media/fat/mister-pat`. Two lines in `MiSTer.ini` point the boot path at it. Nothing else on
the system is modified, and uninstalling means deleting that directory and those two lines.

## Building from source

For the toolchain, dependencies, build and deployment steps, see
[Building from source in INSTALL.md](docs/INSTALL.md#building-from-source).

## Contributing

Bug reports, ideas and pull requests are welcome. Please read **[CONTRIBUTING.md](CONTRIBUTING.md)** first: the project's principles, its
rules and how a new feature starts.

## Controls

| Input | Action |
| --- | --- |
| D-pad / stick / arrow keys | Move |
| A / Space, key A | Open, or start the game |
| B / Escape, key B | Back |
| Start / Return | Move the cursor to the search field (on the field: open the keyboard) |
| Select / Shift | Open game actions: Play, Achievements or Set different box art for the selected game |
| Hold X (key X or F) | Add to…: Favorites, one of your playlists or a new playlist (in a playlist: remove the game from it) |
| X on the search field | Filter games (Games tab, once Game info is downloaded) |
| Y (key Y, Z or V) | Cycle view (Grid, Boxart small, List, Sliding view) |
| LB / RB, Ctrl + Left / Right, Page up/down, Tab | Switch tab |
| 1 to 9, F1 to F9 | Go to the 1st to 9th tab of the row (only the tabs that are shown count: without the Disc tab, 2 is Home) |
| Shift + Return | Start + Select together: Return to MiSTer menu? |
| LT / RT (L2/R2), `,` / `.` | Jump to the previous/next initial letter |
| Menu button, long press | Leave a running game and return to the GUI |
| S | Search: the cursor goes to the search field and the keyboard opens (Home, Games, Favorites, a system's game list, Arcade) |
| Q | Quit |

The face buttons are the GUI's own navigation: Settings → Controllers → **Confirm button** swaps
them, for those who expect the right button to confirm. The MiSTer's controller mappings are not
touched.

In Home, Games, Favorites, a system's game list or Arcade, press **Start** (or **Up** from the first
game row) to move the cursor to the search field, then **A** to open the on-screen keyboard; **Down**
returns to the game you were on. While it is open, **B** cancels
the draft, **Y** inserts a space, **X** deletes the last character, and **Start** submits the
search. In the Games tab, **X** on the search field opens the filter: the filters on the left, the
values of the selected one on the right with their game counts, and the number of matching games
below; **A** sets or clears a value, **Y** clears every filter. Select the on-screen Symbols key with **A** to switch layouts; Shift toggles letter case.
With a physical keyboard, press **S** on any of those tabs: the cursor goes to the search field and the on-screen keyboard
opens at once. While any on-screen keyboard is open (the search, a Wi-Fi password, a name, the Kiosk PIN), the keyboard
types into it: letters, digits and symbols go in, **Backspace** deletes, **Enter** is Done and **Esc** cancels; the shortcuts
(A, B, X, Y, Z, F, V, Q, Space, Return, the number keys, comma, dot) are typing keys then. The keys are read as a US keyboard, so another layout types the US character of
each key. Search terms match the beginnings of words in game titles; Home, Games and Favorites also match
system names. All terms must match, in any order. Clear the field and submit to restore the full
current collection.

While the GUI is running, it grabs controller devices exclusively so button presses do not
also reach the terminal or MiSTer OSD. It releases them when the GUI exits or hands control to
a core, so core input works normally.

## Tested controllers

| Controller | Connection | Notes |
| --- | --- | --- |
| Xbox Series X pad | 8BitDo Adapter 2 | The daily driver used for most of this project's own development |
| Retro-bit Saturn Pro 2.4 GHz Wireless Controller | 2.4 GHz wireless adapter | D-pad only, no analogue stick. Works great in **X-Input mode**, where it shows up as an Xbox 360 pad. To change the mode, hold **Start + B** (see the [pad's manual](https://retro-bit.com/sitepad-data/uploads/2025/07/NA-Saturn-Pro-2.4-GHz-Wireless-Controller_11-16-23.pdf)). In **Switch mode** it is `SWITCH CO.,LTD. Retro-bit Controller` (`2563:0575`) and numbers its buttons differently: in this GUI the left face button then confirms and Start jumps to the next letter. Use X-Input mode |
| Xbox 360 pad ×2 | Xbox 360 Wireless Receiver for Windows | Needs a `deadzone=` set to behave — see [CONTROLLER.md](docs/CONTROLLER.md#3-deadzone) — and [INSTALL.md](docs/INSTALL.md) for the vendor/product gotcha that surfaced along the way |
| PS4 controller (DualShock 4) | Wired (USB cable), and Bluetooth | Bluetooth pairing survives a reboot — the pad reconnects on its own, no re-pairing needed |
| 8BitDo Arcade Stick (Xbox version) | 2.4 GHz wireless dongle, and wired (USB cable) | Works flawlessly over both, no extra setup needed |

A controller whose buttons do the wrong thing? First look at its **mode**: many pads have several (X-Input or Xbox, Switch,
D-Input), and the name in Settings → Controllers tells which one it is in. The Xbox / X-Input mode is the one this GUI expects; the
Retro-bit pad above is an example. Otherwise open Settings → Controllers, choose the pad and open the **Input test**. It shows the pad's Vendor and Product ID, the button codes it reports and every press with its code;
a photo of that screen, together with the `input: opened event…` line of `/media/fat/mister-pat/logs/debug.log`, is everything needed to
add support for it.

Still to try: PS5 (DualSense) and the Saturn pad wired. See [CONTROLLER.md](docs/CONTROLLER.md) for
the controller-management feature this is building towards.

## Configuration

The game list, favorites, playlists, recently played games and settings are kept in the database, `/media/fat/mister-pat/db/pats.db`, with a daily copy in `db/backups/`.
The text files named below that hold the same are read once, when an older installation moves over (see [the help page](docs/help/library-data.md)).

| File | Purpose |
| --- | --- |
| `/media/fat/mister-pat/favorites.txt` | Favourites, one per line |
| `/media/fat/mister-pat/playlists/` | Your game playlists: per playlist `<id>.title.txt` (name, icon) and `<id>.games.txt` (one game per line) |
| `/media/fat/mister-pat/history.txt` | Recently played |
| `/media/fat/mister-pat/hidden-systems.txt` | Consoles hidden from the Consoles tab, one per line — see *Manage systems* in Settings |
| `/media/fat/mister-pat/preferences.txt` | Interface options, including sound, tab visibility, time settings and saved game views |
| `/media/fat/mister-pat/systems.conf` | Per-system loader slot overrides, see [the example](assets/systems.conf.example) |
| `/media/fat/mister-pat/icons/` | Console icons |
| `/media/fat/mister-pat/gamesdb/` | The game database: `catalog.tsv`, `roots.tsv` and one `<System>.tsv` per system |
| `/media/fat/mister-pat/game-info/` | Game information from libretro (developer, publisher, genre, year, players), one `<System>.tsv` per system, written by Settings → Game data → Game info; also one `<game>.txt` per game with the description and facts from TheGamesDB and ScreenScraper.fr, written when the game's options are opened |
| `/media/fat/mister-pat/game-info-launchbox/` | The same facts and the rating from LaunchBox, one `<System>.tsv` per system, written by the same flow; `<System>.names.tsv` holds the games' other names, which the box art search uses |
| `/media/fat/mister-pat/logs/crash.log` | Fatal error details, when a crash log could be written |

The GUI also takes command-line options, which is how every screen can be reached and
captured without a controller:

```
--frames N                               render N frames, then exit
--dump PATH                              write the finished canvas to PATH
--press LIST                             feed button presses first, e.g. down,select,confirm
--dry-run                                print the MGL instead of loading it
--no-wizard                              never open the first-start guide
--boxart-only                            game lists show only games that have box art (for screenshots)
--scan                                   build the game database and exit
--no-input                               do not open the input devices
--exclusive                              grab inputs exclusively (default)
--full-redraw                            repaint everything every frame
--no-splash                              skip the startup splash delay
--splash-ms N                            splash settle wait in ms (default 1000)
```

## Repository layout

```
src/device/       the MiSTer's services (library, scanning, artwork, updates, Wi-Fi, ...), one class per file
src/host/         the process around the new GUI: frame loop, framebuffer, input, and the bridge to the services
src/ui-framework/ the UI framework of the new GUI (components, theme, renderer, host demo, docs)
src/app/          the new GUI on the framework (tabs, settings, library interface, host runner)
src/README.md     how the four source trees relate and which may include which
tests/            host-side checks (damage tracking, letter jump, game database)
tools/            scripts for users: install, update, backup and restore, upload over the API
tools/dev/        build, check, deploy, release and screenshot scripts
docs/             installation, design and performance documentation
assets/           console icons, example configuration
patches/          the patch that makes the MiSTer main binary start this GUI
poc/              the standalone experiments the design was proven with
third_party/      dependency sources; main/ holds the pinned MiSTer program that releases ship
```

## Documentation

| Document | What it covers |
| --- | --- |
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to contribute: principles, rules for code and pull requests, build and test |
| [Feature specifications](docs/issues/README.md) | What is specified before it is built, one file per issue |
| [INSTALL.md](docs/INSTALL.md) | Installing, verifying and uninstalling |
| [DESIGN.md](docs/DESIGN.md) | The shared design system: sizes, spacing, colors, box-art sizes, controls, dialogs and states |
| [GUI.md](docs/GUI.md) | The interface design: layout, tiles, navigation, typography |
| [CRT.md](docs/CRT.md) | The compact layout for a CRT: what it shows, how it switches, how to test it |
| [MISTER-SETTINGS.md](docs/MISTER-SETTINGS.md) | Settings → System → MiSTer: editing MiSTer.ini, the check, keep or undo |
| [PERFORMANCE.md](docs/PERFORMANCE.md) | What was measured, what it cost, and what made it fast |
| [BOXART.md](docs/BOXART.md) | Artwork preparation, formats, scraper matching audit, and the fallback to TheGamesDB and ScreenScraper |
| [WIFI.md](docs/WIFI.md) | Wi-Fi setup behavior and MiSTer configuration notes |
| [POC.md](docs/POC.md) | How the MiSTer boots, where a frontend hooks in, and what was proven on hardware |
| [CONTROLLER.md](docs/CONTROLLER.md) | Controller-first setup — listing pads, an input test, deadzone, button mapping and Bluetooth pairing: the design, and what real hardware testing found along the way |
| [ARCADE.md](docs/ARCADE.md) | Arcade support — the analysis, the design and what was built from it. The MRA format, a ROM-storage-priority bug found on real hardware, how the library, the tab and the box art work, and what is still open |
| [API.md](docs/API.md) | The HTTP API and MCP server: security, what each part does, decisions and what was measured on the device |
| [openapi.yaml](docs/openapi.yaml) | The API contract (OpenAPI 3.1); the GUI serves the copy of its own build at `/api/v1/openapi.yaml` |
| [API-TESTPLAN.md](docs/API-TESTPLAN.md) | What the host tests cannot show: the checks to run on the device |
| [GAME-VERSIONS.md](docs/GAME-VERSIONS.md) | Game version grouping behavior and safeguards for future parser changes |
| [KIOSK.md](docs/KIOSK.md) | Kiosk mode: what it locks, how to turn it on and off, and what to do when the PIN is forgotten |
| [ATTRACT.md](docs/ATTRACT.md) | The attract mode: what it does, the controls, how the helper process works and what keeps it safe |
| [DISCDRIVE.md](docs/DISCDRIVE.md) | Physical PlayStation and Saturn disc detection, artwork lookup, safe MGL launch, backing up discs to USB, and remaining hardware acceptance |
| [THEGAMEDB.md](docs/THEGAMEDB.md) | TheGamesDB API experiments, region/platform matches, screenshot coverage and scraper behavior |
| [SCREENSCRAPER.md](docs/SCREENSCRAPER.md) | ScreenScraper.fr video previews and box art fallback: behavior, settings, cache, request rules and the open developer-login question |
| [UPDATER.md](docs/UPDATER.md) | Core and MRA updates: scope, checking, verified installation, safety rules and what was verified on hardware |
| [RETROACHIEVEMENTS.md](docs/RETROACHIEVEMENTS.md) | RetroAchievements: settings, account and key, profile, achievements of a game, the pinned MiSTer program and its credits |
| [ISSUES.md](docs/ISSUES.md) | Known issues and open investigations, with the evidence collected so far |

## Roadmap

**This roadmap is not set in stone.** It is a statement of intent, not a promise: what is done, and
in what order, will move as testing on real hardware shows what matters most. Nothing here is
dated. Finished work is recorded in [CHANGELOG.md](CHANGELOG.md), not here.

### Backlog

- [ ] **Choose the order of consoles** in the Consoles tab. Hiding unused consoles already works.
- [ ] **Order by.** Lists are sorted alphabetically today. Choose another order while looking at a list, for a
      playlist its own line order (a ranked "Top 100"), remembered per playlist
      ([#19](https://github.com/pat-east/mister-pats-gui/issues/19)). Open: what happens to titles without a value for
      the chosen order, for example 50 of 100 games without a ranking; the usual way is to list them at the end,
      alphabetically.
- [ ] **Disc drive support for more consoles.** Detect, launch and back up discs of the Sega Mega CD,
      NeoGeo CD, PC Engine CD / TurboGrafx-16 CD, Philips CD-i and 3DO, as is already done for
      PlayStation and Sega Saturn.
- [ ] **System updates from the GUI.** Investigate using the official MiSTer updater or Update All;
      show what will change, progress and restart needs, and resolve safe pre-update backup and
      SSH recovery without sourcing or managing ROM or BIOS files.
- [ ] **Set up network shares in the GUI.** Connect an SMB or NFS share from the settings. A share
      that is already mounted can be added as a game folder today.
- [ ] **ScreenScraper for the computer systems.** Game information and video previews come from ScreenScraper
      only for systems the GUI knows a ScreenScraper ID for. The computer systems (Amiga, C64, ZX81 and the
      like, whose "games" are often disks) have none yet, and a game with several disks needs a rule for
      which one to look up.
- [ ] **More naming schemes on floppy systems.** Disks named "(Disk 1)", "(Side A)", the TOSEC style, save disks
      and one folder per game are one game with a choice of floppy. A folder whose files carry different titles
      ("Boot.d64", "Data.d64") is still read file by file, and so are `_a` style names; sample folders are wanted.
- [ ] **Zaparoo.** Work together with Zaparoo: launches started by Zaparoo (NFC tags and similar) must
      not conflict with the GUI, and the GUI must be reachable again afterwards.
- [ ] **Faster start-up.** The GUI needs 5 to 6 seconds to start, after a cold boot and after a game (the cold boot itself
      takes about 13 seconds, of which about 7 are Linux and Main). The time goes to the game database, the version groups, the
      cover index and a fixed one-second wait for the USB drives. Loading the cover index and the version groups after the
      first screen, ending the wait as soon as the drives answer and sparing the API service a second parse of the library
      could bring it down to about 2 to 4 seconds. The measurements and the plan are in
      [PERFORMANCE.md](docs/PERFORMANCE.md#01013-start-up-time-measured-2026-12-23).
- [ ] **Other ways to install.** Evaluate different methods to install the GUI, for example through `update_all.sh`
      and MiSTer Companion ([#16](https://github.com/pat-east/mister-pats-gui/issues/16)).
- [ ] **Localisation.** Everything is English today, with the strings still inline; extracting
      them is the prerequisite.
- [ ] **A web interface for managing the library** from a computer or phone, rather than with
      a game pad: a better search, uploading new games to the MiSTer, deleting and renaming
      them, managing box art, and editing favourites.

### Ideas

Not decided yet; each one waits for a decision before it gets a place in the backlog.

- **Arcade ROM validation as a hint, not a filter** ([#10](https://github.com/pat-east/mister-pats-gui/issues/10)).
  Settings -> Cores -> Skip verification already lists everything; marking the single games is the open part.
 
  Today a game whose ROM check fails is left out of the Arcade tab. The idea is to list every `.mra` that Update All maintains,
  including the alternatives, and to mark a missing ROM or core on the game, or to make the check an optional filter. That would
  stop valid games from disappearing silently when the check and Main's loader differ.
- **Game libraries made of MGL launchers** ([#7](https://github.com/pat-east/mister-pats-gui/issues/7)). Libraries made of
  one MGL launcher per game (a DOS collection in `_DOS Games`) are not read yet, and the question is how they fit the library.

## Acknowledgements

- [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer) — the MiSTer main binary, which
  this project forks for its boot path and relies on for core loading
- [odelot/Main_MiSTer](https://github.com/odelot/Main_MiSTer) and odelot's RetroAchievements cores —
  the MiSTer program that ships with this GUI is this fork, brought up to date with upstream and
  carrying our patch; [RetroAchievements](https://retroachievements.org) and
  [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT) make the achievements work
- [retro-game-console-icons](https://github.com/KyleBing/retro-game-console-icons) — the
  console icon set
- [SQLite](https://sqlite.org) (public domain) — the database of the game library
- [FFmpeg](https://ffmpeg.org) ([LGPL 2.1 or later](third_party/ffmpeg-prebuilt/COPYING.LGPLv2.1)) — plays the preview videos; details in
  [NOTICE](NOTICE)
- [LaunchBox Games Database](https://gamesdb.launchbox-app.com/) — the community rating and further
  game information, fetched by your device from the database's own download on request and not
  redistributed here
- [libretro-database](https://github.com/libretro/libretro-database) — the game information
  (developer, publisher, genre, release year, players) shown in the List and Sliding views and used
  by the filters; its metadata is licensed under
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The libretro thumbnail server
  provides the box art and screenshots.

## A note on how this was built

This project was built with the help of AI.

I want to be honest about that: without it, this project would not have grown from a proof
of concept into something that actually works — a project genuinely capable of replacing the
official Console Mode. Between the lack of documentation and the fact that Console Mode's own
source is no longer publicly available, reaching this point without that help would have
taken several months, if not years.

At the same time, I want to be just as clear that AI alone would not have gotten here either.
A lot of hard, careful work went into this project — done by a person. Me.

## Disclaimer

This is an independent, unofficial hobby project, provided "as is" and without warranty of
any kind, express or implied — including, without limitation, warranties of merchantability,
fitness for a particular purpose, and non-infringement. Use it entirely at your own risk. To
the extent permitted by law, the author accepts no liability for any damage or loss arising
from its use, including but not limited to a corrupted SD card, a bricked device, lost save
data, or any other harm to your hardware or data.

The installer modifies boot-time files on your MiSTer's SD card and replaces the main binary.
Care has been taken to make that reversible — see [INSTALL.md](docs/INSTALL.md) — but as with any
change to a device's boot path, something going wrong is always possible.

This project does not provide, host, link to, or in any way distribute copyrighted game ROMs,
BIOS files, or other game data. It launches files already present on your own storage, exactly as
the MiSTer's own menu does, it can make a backup of a disc you own onto your own storage
(Disc tab, **Backup disc**), and it manages your own files on your own device (checking BIOS files and,
through the API, receiving, renaming and deleting files you send or own). It never downloads game
data and never offers it to anyone else. You are solely responsible for ensuring
you are legally entitled to any game files you use with it and to any disc you back up.

This project is not affiliated with, endorsed by, or sponsored by the MiSTer FPGA project,
Terasic, Retro Remake, or any console manufacturer. "MiSTer" and any console, system or
company names referenced or depicted in this project — including in its bundled console icon
set — are the trademarks of their respective owners and are used here only to describe
compatibility, not to claim any association with them.

## License

GPL-3.0. The project builds on Main_MiSTer and bundles the console icon set, both GPL-3.0,
so it is GPL-3.0 throughout. See [LICENSE](LICENSE) for the terms and [NOTICE](NOTICE) for
what came from where.
