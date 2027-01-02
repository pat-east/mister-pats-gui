# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this
project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- **Reload box art for your region.** Settings -> Library -> Prepare box art now asks what to do with the covers you already have. **Keep existing box art** only fills gaps, as before. **Reload for your region** replaces covers of another region where a source has one of yours. Covers you pick from now on stay, and a replaced file is kept in `media/.previous/` next to your games. Over the API and MCP it is `reload`. The help page **Box art** has the details.
- **Data sources.** Settings -> Game data -> Data sources: choose which source is asked first for titles, box art, screenshots, videos, descriptions, facts and ratings, and switch one off for a kind. Also over the API and MCP.
- **Find the right game of a source, over the API and MCP.** Search ScreenScraper or TheGamesDB for a game, take the right result, or say that the source does not have it. The GUI then fetches by that choice.
- **Leave folders out, over the API and MCP.** Choose folders of a system, for example betas or other regions, that the GUI does not show or count. Your files are not touched, and favorites and playlists keep their entries.
- **Use ScreenScraper** is its own switch in Settings -> Game data. Until now **Video previews** turned ScreenScraper on and off; it now only concerns the videos, so covers, screenshots and game information work without them. If you had it on, both switches are on. Over the API and MCP they are `screenScraper` and `videoPreviews`.

### Changed

- **With the new default order of sources**, facts from libretro and LaunchBox come before ScreenScraper's, box art asks ScreenScraper before TheGamesDB, and screenshots come from libretro before TheGamesDB. Nothing already on the card changes by this.
- **Pictures follow** is chosen in a window that says what each of the two choices does.
- **Shorter descriptions in Settings,** so they are not cut off on the CRT displays.

### Fixed

- **ScreenScraper follows "Pictures follow: game file".** It used to take your first region whatever the file name said.
- **A file put back under its old name keeps its favorite.** When a copy of another game had taken that name in between, favorites, playlists and the chosen version stayed on the temporary name. The next scan also repairs entries that 0.11.0 left this way.
- **Game options preselects the version you chose,** also one chosen over the API or MCP.

## [0.11.0] - 2027-01-01

### Added

- **Your library is kept in a database** on the SD card: the game list, favorites, playlists, recently played games, settings and keys. At the first start after the update the GUI offers to move your library over. It reads every game file once, which takes a few minutes with a large collection. The old text files and your box art stay on the card. If you skip it, the GUI stays on the old files and asks again at the next start. The help page **Your library data** has the details.
- **Moved and renamed game files keep their favorite, playlist places and chosen version.** Scan the library after moving them. The GUI recognizes a game by its content, also when another file has taken the old name, and when a file could be one of several it does not guess.
- **Database backups.** A copy a day, the last 7 days and 4 weeks, and the newest sound one takes over if the database is damaged. The newest copy also goes to each USB drive, so a broken SD card does not take it with it. **Settings -> System -> Database backups on USB** turns that off. The copies contain your saved keys and passwords.
- **Rename, merge and split games over the API and MCP.** Give a game another title, join two entries of one game or take a ROM hack out into its own. The GUI shows the change at once, your game files are not touched and every change can be undone. There are also suggestions for games that look like one, or like several. Writing needs **Allow control** and is refused in Kiosk mode.
- **Choose the version that starts, over the API and MCP.** Say which file of a game a plain start takes, or take the choice away again. It is the same choice as on the MiSTer, so the one made last counts. An MSU-1 version still starts first.
- **Point the GUI to a lost file, over the API and MCP.** When it cannot tell for sure where a moved file went, list the lost games and say which file it is. Favorites, playlists and the chosen version stay with the game. A file that is still where it was, but is no longer listed as a game, does not count as lost. A file you put back is found when you read the lost games, without a scan. An entry you no longer want can be forgotten; this cannot be undone and deletes no file. Needs **Allow control**.
- **Name the right game yourself.** When ScreenScraper found the wrong game or none, give the address of the game's page (or its platform and game number) over the API or MCP, also for a game listed under another platform. The GUI keeps it through later scans and fetches. Information and video come from that game the next time you look at it on the MiSTer, or at once with the next point. A cover that is already there stays until you choose another one.
- **Region and language over the API and MCP.** Region order, description language and Pictures follow can be read and changed, and systems are called by the names of your region, as on the screen.
- **Fetch one game's data now over the API and MCP.** Information, video, cover and screenshots of one game come from ScreenScraper at once, so a corrected match shows without touching the MiSTer. The cover is only replaced when you ask for it.

### Changed

- **The API answers much faster.** It keeps the library in memory until something changes. A search over 17,500 games took 5 to 8 seconds and now takes about half a second. The first one after a change still takes a few seconds.
- **Covers over the API** in the sizes `small`, `grid` and `home` are now the GUI's prepared pictures, as `image/bmp`, and much smaller than a large PNG. `detail` is as before. Without `size` you get `grid`. Clients should take the picture type from `Content-Type`.
- **Many requests at once** now wait their turn over the API. Before, some were closed without an answer.
- **Forgot the Kiosk PIN?** Over SSH it is now `echo > /media/fat/mister-pat/kiosk.txt`.
- **Text files after the move.** `kiosk.txt`, `api.txt`, `api-port.txt` and `systems.conf` still count when you edit them by hand. The other old files are no longer read, so an older version of the GUI would not see what you changed afterwards.

### Fixed

- **Saving the game list is faster.** What a scan has read of your files is no longer read again for the save, also not of systems you did not scan. Thanks to circuitcreature.
- **Prepare box art notices moved or deleted covers.** It reads the media folders again instead of trusting the saved list. Thanks to circuitcreature.

## [0.10.20] - 2026-12-30

### Added

- **Zip files with several games.** Every ROM in such a zip is listed and started on its own, for example a whole ColecoVision set in one file. A zip with a single game, a pack with MSU-1 tracks or the disks of one game stay one entry.
- **Settings -> System -> Clear cache.** Forgets what the GUI saved to be faster: cover lists, what it read of your game files and earlier check results. These are now kept in one small database instead of many text files. The GUI works with it in memory and writes it to the SD card only now and then. Because of the move they are built once more after the update, so the first game list build and cover download take longer, and Missing box art is empty until the next cover download.
- **Region order.** Settings -> Game data -> Region order: which of Europe, USA and JP comes first, picked from a list. Systems are then called as they were sold there (Mega Drive or Genesis, PC Engine or TurboGrafx-16, SNES or Super Famicom), box art is taken for that region and versions are offered in that order. Two more settings decide whether pictures follow this order or the game file, and the language of ScreenScraper descriptions.
- **Settings -> Help & Support.** Two new pages with a QR code: **Support this project** and **Found a bug or a feature is missing?**

### Changed

- **The default region order is USA, Europe, JP** (a game file marked World counts right after your first region). With it, Mega Drive is listed as Genesis and Mega CD as Sega CD. A ScreenScraper region chosen before is now the first region of the order.
- **Games with the same name are one entry** with versions, also without tags such as `(USA)` in the name, for example a game you have as a disc folder and as a CHD.
- **Back up GUI settings** now includes your playlists and version choices.
- **Waiting screens** now say "This takes some time, hang on! Nothing is stuck or broken."
- **Updates: more of the release notes on a screen**, above all on the CRT displays.

### Removed

- **Restarting the MiSTer over the API and MCP** (`POST /mister/reboot`, `reboot_mister`). The restart could leave the MiSTer hanging, so that only switching it off helped. Restart it at the device.

### Fixed

- **A button pressed while the GUI is still starting** is ignored. It used to act on the first screen as soon as that appeared.
- **Home shows the title** of a recently played game or favorite whose file is gone or lies outside the game folders, instead of its file name.
- **Files over 2 GB,** such as large MSU-1 zips, are now read like any other.
- **Disks with TOSEC names** such as `[cr PDY](Disk 1 of 3)` are now recognized as the disks of one game.
- **A system folder written with other capitals** (such as `Neogeo`) now counts as that system, with its name, box art and game data.
- **Zip files made on a Mac** no longer offer the Mac's hidden helper files as the game.
- **Save memory files are no longer listed as games** (`.nvr`, `.eep`, such as `MacLC.nvr`). A system that holds nothing else, as several Macs did, no longer appears until you add games for it. Build the game list once more to see the change.

## [0.10.18] - 2026-12-29

### Added

- **Games on a NAS, through game folders.** Settings -> Library -> Game folders: add your own folders such as a mounted network share, switch the SD card or a USB drive off, and choose whether a system found in several folders is merged. Box art for added folders is saved on the SD card. The share is mounted as before (for example with `cifs_mount.sh`); setting up shares in the GUI is not part of this yet.
- **API: game folders.** `GET` and `PUT /api/v1/library/folders` read and change them (MCP: `get_game_folders`, `set_game_folders`). Changing needs **Allow control**.
- **More than the official cores.** Settings -> Cores -> Core - Arcade: **Alternative cores** (the official `_alternatives` MRAs), **JTCORES cores** and **JTCORES MRAs**. All off by default; Core and MRA updates then covers them too.
- **API: the MiSTer Main version.** `GET /api/v1/mister` now returns `mainVersion`, the build stamp the GUI shows next to its version.
- **API: cover and game data of the inserted disc.** `GET /api/v1/disc` returns what the Disc tab has stored (year, players, co-op, rating, overview, pictures), and `/api/v1/disc/artworks/...` serves cover and screenshots. Reading the disc through the API no longer starts an online lookup.
- **RetroAchievements for PlayStation games.** The Game options and the API now show the achievements of `.cue`, `.iso` and `.bin` games. `.chd` images have none yet.
- **API: achievements while a game runs.** `GET /api/v1/games/{system}/{game}/achievements` now works for the game you just started, also one never opened in the GUI, and `POST` fetches what you unlocked since (MCP: `refresh_achievements`).
- **API: download your game files.** With **Allow managing games**, `GET /api/v1/games/{system}/{game}/files` lists a game's files and `.../files/content?name=` sends one, with resume.
- **Settings -> Cores -> Core - Arcade.** **Skip verification** (off by default) lists every Arcade game without checking its core and ROM files; it applies when the game list is next built. **Clear MRA cache** forgets earlier check results.

### Fixed

- **API: a disc game got the achievements of another game.** While it ran, the answer was the set of the game looked up last.
- **Disc drive status showed "v verified" (#18).** The version was missing until the GUI had reached GitHub. The lines now show the installed version.
- **Game Boy Advance games did not start (#7).** The core stayed on its start screen. The ROM now goes to the slot of the chosen GBA core.
- **RetroAchievements: no achievements for a system whose core is named with a date** (on such a list SNES games showed none, in the GUI and in the API).
- **Arcade: more games pass the check (#10).** ROM archives named from the games folder (`/hbmame/...`, `/sound/...`) are found, and games without any ROM archive (such as Pong or Breakout) are listed.

### Changed

- **CRT: notice when the network is up.** A short "Network connected" appears at the bottom right when the connection is established after the GUI started.
- **CRT: larger marks and icons.** The round marks and icons in selection lists and the icon of the button at the top right are bigger on the CRT displays.
- **Icon for TurboGrafx-16 CD.** It now shows a disc under the pad, as Sega CD does. On an existing installation, run Settings -> System -> Download missing icons once.
- **CRT: more of the changelog on a screen.** Settings -> Updates -> Read full changelog starts with the newest version right under the heading, and on a CRT the text uses the whole width.

## [0.10.16] - 2026-12-28

### Added

- **API: your RetroAchievements profile.** `GET /api/v1/profile` (MCP: `get_profile`) tells who is signed in and returns points, rank, recently played games and the latest achievements. The profile and the achievements of a game come with picture links.
- **API: most GUI settings.** `/api/v1/gui/settings` now also reads and changes the Library, RetroAchievements, Controllers, Interface and Accessibility options and the hidden systems.
- **Keyboard as an input.** A physical keyboard now stands for the whole controller: arrow keys, **A** or **Space** (A), **B** or **Esc** (B), **Return** (Start), **X**, **Y** or **Z** (Y), **Ctrl + Left / Right** (L1 / R1, switch tab), **Shift** pressed on its own (Select) and **Shift + Return** (Start + Select: Return to MiSTer menu). The number keys **1 to 9** and **F1 to F9** go to the 1st to 9th tab of the row; only the tabs that are shown count, so without the Disc tab 2 is Home. While an on-screen keyboard is open the keys type, as before. Return was A and is now Start, as on a pad. The key list is in Settings -> Help -> Keyboard.
- **CRT: short system names.** On the CRT displays the long names no longer run off a tile or the header: Commodore 64 is C64, Game Boy Advance GBA, TurboGrafx-16 TGFX-16, Master System SMS (and a few more, such as GBC, N64, Jaguar, Coleco). They are used on the Systems tab, in the header and the tiles of a game list and in the line under a game's title. Settings, search and Full HD keep the full names.
- **TheGamesDB as a box art source (switch).** Settings -> Game data -> TheGamesDB has a new switch, **Use as boxart source**, off by default. When libretro has no cover for a game, Prepare box art and Missing box art ask TheGamesDB only if it is on. Each game costs two requests of TheGamesDB's monthly allowance, so a large library could use it up; with the switch off, the API key is still used for the Game options, the Disc tab and the box art picker.

### Fixed

- **API: the game list is in title order.** `GET /api/v1/games` listed the games system by system; it now sorts over all systems before paging, and takes `sort=title`, `year` or `rating`.
- **The GUI no longer freezes or stops while idle** after it reloaded the library (for example after building the game list).
- **API: playlists and favorites answer much faster,** and a game whose favorite is one of its other versions is reported as a favorite.
- **CRT 240p: labels in result rows** are no longer cut off.
- **Crash screen on a CRT.** The screen shown after the GUI stopped is now laid out for Full HD, 480p and 240p like every other screen.

## [0.10.14] - 2026-12-27

### Added

- **DOS games (PC (486)).** The DOS collections of 0mhz.net come as one launcher per game in `_DOS Games` (with the hard disk image under `games/ao486/media`). The scan finds these launchers on every drive and lists them as games of PC (486); a start loads the launcher as it is. The drivers in `games/AO486/drv` (MFSLFN) are no longer listed as games. How the files are laid out is in docs/LIBRARY.md.
- **A continue button in every wizard and flow (#11).** The title row of a step has a button at the right: **Next (A)** where A continues, **Begin (Start)** where A is taken for selecting several rows and only Start continued before (build the game list, box art download, game info sources, the core list). Press Up from the top of the page to reach it, and A to press it in both forms; Down returns to the page. It is greyed while the step cannot continue. A page that only says "Continue" gets the button's own word.

- **Search depth for the game list (#7).** Build the game list has a last step, "How deep should folders be searched?", with 1, 2, 3, 5, 8 or 13 folder levels below a system's folder, the cursor on 3. A collection sorted into folders within folders (genre, then letter range) is found now. Depth 1 is what the scan read before. The disc systems read at least three levels. The folders are walked only during this scan, never while browsing; a scan started by the API or the first-start guide still reads one level.

### Changed

- **Details: one layout, and "Play".** The Disc tab, the Game options and the Sliding view show the same parts: the title, a line with the system, genre and year (or year and region on a disc), chips for players, co-op and rating (a star and the value), and a small line below with the rest (disc ID and drive, developer and publisher; the arcade core file in the Sliding view). The Start button is called **Play** everywhere, also in the hints and in the messages about a disc; "Start game" did not fit on the CRT displays.
- **CRT displays: details.** The screenshots are back as a low strip in the Game options and on the Disc tab. The list of ROMs, floppies or discs is left out there (the Play button names the chosen one, Left / Right step it), and so is the hint about the video preview ("Video plays in ...", "No video preview for this system"), which did not fit and ran over the list.
- **CRT displays: Sliding view.** The focused cover is as large as the video and sits at the bottom left like it. It is the large cover scaled down (the small one was never enlarged and stayed small); landscape covers (SNES, N64) are still smaller than portrait ones.
- **Build the game list and Prepare box art: shorter pages.** The explanations under "Which drives should be searched?", "Which systems should be searched?" and "Which systems should get box art?" are gone, so the list starts right under the question and more rows fit, on the CRT displays most of all.
- **Headings in lists.** A heading (Device, MiSTer, Clock, Network ...) has more room above it, so a group is set apart from the rows before it; the line under it stays. On the CRT displays the rows leave less room, so the gap is smaller there.
- **CRT 240p: more room at the bottom.** The safe area keeps 28 lines at the top and only 8 at the bottom (of the 480 line picture; it was 28 at both), so the content reaches further down.
- **CRT: small dialogs are wider.** Small dialogs ("Return to MiSTer menu?", questions, results, progress) take four fifths of the screen width on the CRT displays, so their titles and lines are not cut ("Return to MiSTer Me...").
- **Search field.** The field in the page header says what its buttons do: "Search (A) or Filter (X)" on the game lists that have a filter, "Search (A)" elsewhere. The button names follow the button layout. What is searched ("Search all games") is still the title of the keyboard. On the CRT displays the field is wider.
- **Scraped videos.** The list uses the whole width, so titles and sizes can be read on the CRT displays. The top right has a button **[trash] Delete all (Start)**; Up from the first row reaches it, and A presses it.
- **Game info: shorter source list.** The descriptions under Libretro and LaunchBox are gone. On the CRT displays they ran over the list cursor.
- **CRT: Arcade game status.** The table keeps the status mark (without a label), the name and the three checks Core, ROM and CRC. Year, manufacturer and ROM file are left out. The header says only "3042 of 7246".
- **CRT: Game playlists.** The list of playlists takes the whole screen. A opens the details of the focused playlist (its games) in a window, B closes it, and A in the window goes on to Rename, Change icon and Delete.
- **CRT: check and cross marks in tables.** The marks are much larger with a heavier stroke on the CRT displays, in every table (Arcade game status, Extra games, BIOS).
- **CRT: type sizes.** On the CRT displays Font size has its own steps: Standard 115 %, Larger 130 %, Largest 140 % (Full HD stays 100, 115, 130). Standard on a CRT is now as large as Larger was.
- **CRT: Disc tab like Game options.** The Disc tab no longer shows the description and the screenshots on the CRT displays, the same as Game options.
- **CRT: Home.** A closed section shows only its header with the count, not its first game.
- **CRT: Profile.** The played games are tiles, three in a row and three rows, the first one stays "Latest". A opens the achievements of the focused tile in a window, B closes it.
- **CRT: splash screen.** The logo and the loading bar are much larger on the CRT displays.
- **CRT: Settings.** The explanation under the rows always has room for three lines at any type size, and seven help texts were shortened to fit. Hint size is left out on the CRT displays (there is no hint bar to size). The Cores category has its own icon in the rail instead of a dot.
- **Game options.** The headings are "ROMs", "Discs" and "Floppies" (no "Available"), and the file size no longer stands behind a version.
- **Start-up times in the log.** `logs/debug.log` has `boot:` lines now: how long the library, the version groups and the cover index took during the splash. See [docs/PERFORMANCE.md](docs/PERFORMANCE.md).

### Fixed

- **ColecoVision games started on the BIOS screen (#13).** Main_MiSTer takes the last matching file slot of a core for a game that is started with a launcher file (since its change #1443), and ColecoVision has two unnumbered file lines, the cartridge and SG-1000. The Main that ships with the GUI takes the first match now (`patches/0002-mgl-first-matching-file-entry.patch`, also sent upstream as Main_MiSTer#1495), and ColecoVision games are handed to file slot 0.
- **PlayStation pads: Square and Triangle were swapped (#14).** A DualShock or DualSense reports the top button (Triangle) and the left one (Square) the other way round than an Xbox pad. The GUI now follows the position: Square is the left button, Triangle the top one, in the menus and in the input test. The button mapping is not affected, it stores what the pad reports.
- **A DualSense over Bluetooth showed up as three controllers.** The touchpad and the motion sensors are devices of their own. Only the one with the buttons counts as a controller now, so the button mapping after pairing listens to the right device.
- **CRT displays: the button mapping.** The pad drawing is smaller and cuts nothing off, the texts of the last steps and the hint to cancel are shorter, and the pairing entry reads "Pair via BT".
- **Arcade game status had two scroll bars.** The table drew its own and the screen added a second one beside it. There is one now, at the right edge.
- **Boxart screensaver on 240 lines.** The covers had the wrong proportions on a 240 line screen, where a pixel is twice as high as wide. They keep their proportions now.
- **Arcade games and alternatives that were left out (#10).** The ROM check looked for the parts of a game only in the first zip of the list (`dino.zip|qsound.zip` found `dino.zip` and never looked into `qsound.zip`), and only by file name. Main looks into every zip of the list and finds a part by its CRC first, so files in a folder of a merged set count, too. The check follows that now, so games and alternatives that start fine are no longer hidden. Rebuild the arcade list to pick it up.
- **A core whose name begins another one (#7).** With `GBA_20261024_512d970_DB9.rbf` and `GBA_accuracy_20261024_8d3c74d_DB9.rbf` side by side, Main loads the file that sorts last when a core is named by its short name, so GBA started GBA_accuracy. The generated MGL now names the file itself whenever another file of the folder would win the short name.
- **Shortcut MGLs of the distribution (#7).** `_Console/Atari 2600.mgl`, `GameboyColor.mgl`, Game Gear and others only point at another core and give a set name. The GUI named them as an rbf, and Main answered "No RBF found". The generated MGL now takes the rbf and the set name from that file.
- **A game list built under the sample games.** On a first start, when the list was built outside the first-start guide, the GUI kept showing the sample games until the next start. A message now says that the games show after a restart.
- **Amiga disks went into DF1:.** The loader slot of the Amiga was 1; it is 0 now, so the disk is in the first drive (DF0:).

## [0.10.12] - 2026-12-23

### Added

- **Controller history.** Settings -> Controllers -> Controllers now remembers the last 20 controllers it has seen and lists them below the connected ones, greyed out, under **Not connected**. For each one the detail shows its ID, its last port and whether a button mapping and a deadzone exist. Testing, the deadzone and the button mapping need the controller to be connected. **Clear controller history** in the Settings group forgets the controllers that are not connected; mappings and MiSTer.ini are not touched. The list is kept in `mister-pat/controller-history.tsv`. Switching **Mapping per port** clears it, because the mapping names change with that setting.
- **Port and controllers with the same ID in the detail.** The detail of a controller now always shows its USB port (or Bluetooth address) and names every other controller with the same VID:PID, connected or remembered. That makes two adapters with a shared default ID, such as the Arduino Leonardo's `2341:8036` in some DIY adapters, easy to tell apart.

- **System to core association (#7).** Settings -> Cores -> **System to core association** lists every system that has games (not Arcade) with the core it plays with and that core's version (the date of its newest build). A system without a core says "not associated". A opens the installed cores, sorted by name, with **Automatic** on top; the one you choose is used for every game of that system from then on and is kept in `mister-pat/core-associations.txt`. An original and a DB9 build of one core are two entries ("GBA" and "GBA (DB9)"). Automatic is the plain core before its variants, then the newest. With RetroAchievements on, Automatic is the RetroAchievements core of the system when one is installed, and the list says **Automatic (RetroAchievements)**. The cores in `mister-pat/retroachievements/cores` are a group of their own, **RetroAchievements**, next to Consoles, Computers, Handhelds, Other and Ports, so you can also pick one by hand. A core chosen by hand is never swapped for another.

### Fixed

- **Attract mode used the wrong core.** It started a game with the core it had noted when the library loaded, so it ignored a DB9 core copied in since, a core chosen by hand and the RetroAchievements core. It now resolves the core of each system before it starts, like a game started by hand.
- **NES games did not load.** The NES core opens its ROM file with `FS,NESFDSNSF` (no number, slot 0), and the GUI handed the game to slot 1. The core started, but Main dropped the game silently. NES now uses slot 0. (Found with #7.)

### Changed

- The first group of the controllers list is called **Connected** (it was "Controllers", like the page).
- **Core builds and variants (#7).** A core file's name now ends where its date starts: `TurboGrafx16_20261024_963be1d_DB9.rbf` is the core `TurboGrafx16`, built as the variant `DB9`. Before, such names matched no system, so TurboGrafx-16 CD was missing with DB9 cores. Where several cores fit a folder, the closest name wins (`Minimig`, not `MinimigUSERIO2`; `GBA`, not `GBA2P`), and where an original and a DB9 build sit side by side, the original is the automatic one.
- A folder of a system the GUI knows is now listed even when no core of that system is installed; it shows its games and says that it has no core.

## [0.10.10] - 2026-12-22

### Added

- **Multi-disk games on floppy systems.** Disk images whose names differ only in the trailing tags ("Game (USA) (Disk 1).d64", "Game (USA) (Disk 2).d64", "Game (Europe) (Side A).d64") are one game, as the regions of a ROM are. Game options show them as **Available floppies** in numeric order ("USA, Disk 1", "USA, Disk 2, Data"), and the floppy you choose is inserted into the drive. Rebuild the game list to pick it up. TOSEC names work too: the year and publisher (`(1985)(Activision)`) and dump tags (`[cr BB]`, `[Up]`) are left out of the title and the label, and a `[save disk ...]` file is a version labelled "Save disk". The floppy to start is preselected (a boot disk, else disk 1, else side A; a save disk never), and a plain start with A takes it. A folder below the system's folder that holds the disks (or tapes) of one game is that game, named like the folder, whatever the files are called; a folder with several different titles only sorts, and its files stay games of their own. Names without a disk or side in them, outside such a folder, stay separate games. See [docs/LIBRARY.md](docs/LIBRARY.md).
- **Load and run automatically (Commodore 64).** A new switch under Settings -> Cores -> Core - Commodore 64 (Off by default). On, the GUI types `LOAD"*",8,1` and `RUN` for you a few seconds after a C64 disk was started, so the first program of the disk starts without a keyboard. A cartridge, a tape and a save disk are left alone. It does not suit a disk that only holds data or a game with its own loader, and a game that asks for the next disk still needs the core's menu (Mount #8). The keys are typed by a short helper process on the virtual keyboard of the API, so it also works with the API switched off.
- **A new Settings category, Cores.** It holds **Core and MRA updates** (General, moved from Library) and **Disc drive status** and **Install/update Disc cores** (Disc, moved from System), and one group for each core with a setting of its own, today Core - Commodore 64. Extra Cores stay hidden for now.

### Fixed

- **Systems tab order after scanning single systems.** After a scan of only some systems, those appeared at the end of the Systems tab. The tab is now always sorted alphabetically by name.

### Changed

- **Commodore 64: disks are mounted, programs are left out.** A disk image (`.d64`, `.g64`, `.t64`, `.d81`) is now handed to the core's disk slot (drive #8) instead of the file slot, where it did nothing. Cartridges (`.crt`) and tapes (`.tap`) keep using the file slot. The disk is only inserted; you start it in the core with `LOAD"*",8,1`, or let the GUI type that for you (Settings -> Cores). `.prg` files are no longer listed for the C64, and `.d81` files are now found. Rebuild the game list to pick it up.

## [0.10.8] - 2026-12-22

### Added

- **A description for the games of the library.** The Game options show a description below the picture (and the facts that ScreenScraper knows: genre, developer, publisher, year, players, rating). The text
  comes from TheGamesDB, from the same lookup that already finds the screenshots when you open a game (the request now asks for the description and player count too, so it costs no further call), and from
  ScreenScraper.fr when you have set up its login: the lookup that finds the video preview brings the information with it, and a game whose video answer is already stored asks once, after the preview delay.
  ScreenScraper's values come first, TheGamesDB fills what is missing, and the libretro and LaunchBox facts stay for what neither has. Everything is stored for good in `/media/fat/mister-pat/game-info/` and asked once per game.
  Games you opened before have no description until their lookup runs again. It is shown only with **Settings -> Interface -> Look and feel -> Show available descriptions in game options** (Off by default,
  because the picture gets a little smaller for it). A description that does not fit below the picture ends with **Read more…**, which opens the whole text in a panel; Y opens it from anywhere in the options, and the hint at the bottom says so (the text is cut at about 1200 characters when stored). On the CRT displays (480p and 240p) the description and the screenshots are always off, and their rows in Settings say so; the lookups follow the ScreenScraper.fr switch and login and the TheGamesDB key. See [docs/THEGAMEDB.md](docs/THEGAMEDB.md) and [docs/SCREENSCRAPER.md](docs/SCREENSCRAPER.md).
- **Show screenshots in game options.** A new switch under Settings -> Interface -> Look and feel (On by default). Off, the game options have no row of screenshots, which gives the rest of the panel room, most of all on the small CRT display.

### Changed

- **No bottom bar on the 240 line display.** The content uses the room of the bar. Only a waiting update still shows, as "Update available" over the content at the bottom right.
- **Controllers on the CRT displays.** The explanation of **Mapping per port** is shorter, so it fits the small screen. The input test shows Vendor ID and Product ID on separate lines instead of cutting them off, and leaves out the list of codes and the press history, which were not readable at that size.
- **The preview's status line stands on the picture.** "Video plays in: 5 s", "No video found" and the other notes under the picture now stand on a dark band at its foot (Game options, list detail and Disc tab), so the layout around the
  picture no longer moves when the text comes and goes.

### Fixed

- **A box art you set by hand was gone after a restart.** Set different box art (and the API call that sets a cover) saved the picture, but the saved list of artwork that the next start trusts was only written
  when a library reload ended. Reset the MiSTer before that and the new cover counted as missing until a game was played. The list is now written as soon as the cover is stored (not while a scan is
  still reading, which writes its own result at the end). A cover that was already lost this way: set it again.
- **Games sorted into folders on disc systems.** On PlayStation, Saturn and the other disc systems, every folder below the system folder counted as one game. Folders that only sort,
  such as `PSX/NTSC/` and `PSX/PAL/` with a folder per game inside, showed up as one game each. Now the games inside are listed, down to three folder levels. Loose disc images of several
  titles in one folder are listed one by one. A multi-disc game stays one game, whether its discs are files named `(Disc 1)`, `(Disc 2)` or folders named `Disc 1`, `CD2` and so on.
  A game kept as `Game/PAL/` and `Game/NTSC/` is one game with the regions as versions. Rebuild the game list to pick it up.
- **The Amiga is found.** The games in `games/Amiga` belong to the Minimig core, whose name does not match the folder, so the system was missing from the library.
- **Games in `games/Genesis` are found.** A library that keeps its Mega Drive games in `games/Genesis` (the folder of MiSTer's older Genesis core) was skipped when the installed core is `MegaDrive`, and with a `Genesis` core its zipped games
  failed with "no ROM inside". The folder is now read as the Mega Drive, with its extensions, system files and metadata. If both `games/Genesis` and `games/MegaDrive` exist, the one that holds more games is used.
- **A system with two folders uses the one that holds more games**, not the one that holds more files. A folder with nothing but a mounted share in it used to lose against a folder of a few support files, and its games did not appear.

## [0.10.6] - 2026-12-21

### Added

- **Set a different box art for a game.** On a game's detail panel, Select opens the game options, and **Set different box art** asks libretro, TheGamesDB and ScreenScraper.fr (the ones you have set up) for every cover they have of the game.
  The covers appear side by side as they arrive, with the source and region under each. A saves the one you pick, and the game shows it at once. Each source has its own result line, and **Try again** asks them again. See [docs/BOXART.md](docs/BOXART.md).
- **Controllers: mapping in the v4 format.** The button setup now saves the newer v4 mapping file (`input_<ID>_v4.map`). It adds the analog triggers L2 and R2 and the stick clicks L3 and R3, so the setup asks for these too
  (a pad drawing shows which one; steps for parts the controller does not have skip themselves). An older v3 file of the same controller is read as the starting point and stays in place.
- **Controllers: Mapping per port.** A new row in Settings → Controllers switches `controller_unique_mapping` in `MiSTer.ini` on or off (it asks first and makes a backup). With it on, two identical controllers no longer share one mapping:
  MiSTer keeps one for each USB port. The controller's detail shows the port, and the list follows MiSTer's own ID. After switching, set up every controller again.
- **API: box art and controllers.** `PUT /games/{uid}/artworks/boxart` sets a game's box art from a PNG or JPEG, `GET /library/missing-boxart` lists the games without a cover, and a general file upload in pieces (`/files`) carries the picture.
  Every game now has one `uid` with `GET /games/{uid}` for everything about it. `GET /controller` lists the connected controllers, and `POST /controller/{id}/press` presses keys on a virtual keyboard or buttons on a copy of a gamepad,
  for example to skip a button in a core's own controller mapping when no keyboard is at hand (needs Allow control, refused in Kiosk mode). New MCP tools: `get_game_by_uid`, `list_games_missing_boxart`, `prepare_boxart_upload`, `set_game_boxart`,
  `begin_file_upload`, `upload_file_chunk`, `get_file_upload`, `cancel_file_upload`, `list_controllers`, `get_controller`, `press_keys` and `press_buttons`. The contract is in [docs/openapi.yaml](docs/openapi.yaml).
- **Help guides.** Twelve short guides in `docs/help/` (controllers, box art, RetroAchievements, playlists and favourites, CRT output, Kiosk mode, Wi-Fi, updates, BIOS files, the disc drive, game info, the API and assistants) are built in
  and are also served by the API and the MCP server.

### Changed

- **The MiSTer program is updated** to upstream Main_MiSTer `61378e4` (merged with odelot's RetroAchievements fork). Controllers of one adapter are numbered per device ID now, and BeBox is supported.
- **The game options** now list Start game, Achievements and Set different box art, one row above the other.

## [0.10.4] - 2026-12-20

### Added

- **An API and an MCP server** (Settings → System → API; off by default). With the token shown there, a phone, a script or an AI assistant can browse the library, start a game and return to the menu,
  edit favourites and playlists, start library jobs, read and change the GUI settings, read and change `MiSTer.ini`, install, rename and delete game files you send, check and replace BIOS files,
  back up and restore the GUI settings and update the GUI. Changing things needs "Allow control", and managing game files needs "Allow managing games"; both are off after switching the API on.
  Kiosk mode refuses every change. The contract is in [docs/openapi.yaml](docs/openapi.yaml), the rest in [docs/API.md](docs/API.md), and a small helper, `tools/mister-upload.sh`, sends files.
- **BIOS files (Settings → System).** A page lists every BIOS file the cores need, system by system, and says whether it is there and the right one. The Systems tab marks a console that lacks a required file with "BIOS missing". The page has a help text.
  L2 and R2 jump to the previous or next system. The GUI only checks; it never provides BIOS files.
- **The version you start is remembered.** If you start a specific version of a game from Game → Select → Details, the next plain start of that game uses it.

### Changed

- The hint on the first step of the button mapping now says "Start Continue" instead of showing nothing.
- If the GUI closes while box art is being prepared, the covers fetched so far are added to the library right away.

### Fixed

- The scroll bar of a table no longer draws over the rows.

## [0.10.2] - 2026-12-18

### Added

- **Start + Select together** ask "Return to MiSTer menu?" (A confirms, B closes). It does the same as Settings → System → Return to MiSTer menu. To get back, reboot from the MiSTer menu with a cold reboot (hold the confirm button).
- **Settings for one core (Settings → System → MiSTer → All settings).** You choose between console cores and arcade cores (both alphabetical, L2/R1 jump by letter), then see the settings as a table:
  setting, value, the default and a state (default, set in `MiSTer.ini`, or waiting to be saved). In a core the table also shows the global value. Arcade has two entries, all arcade games and vertical arcade games,
  because the MiSTer reads the sections `[arcade]` and `[arcade_vertical]`.
- **Left and Right page through lists** by the number of rows on screen (core lists, consoles, videos, missing covers, controllers, achievements and the other long lists).
- **Disc cores update from the newest release.** Settings → System → "Install/update Disc cores" looks up the newest release of the USB CDROM Loader on GitHub, offers "Update to vX" when it is newer than what is installed, downloads it and checks it against the checksums GitHub publishes. No version is built into the GUI any more (v0.8.0 is the first one this installs).
- **MiSTer.ini in plain words (Settings → System → MiSTer).** "Set up display" asks for Full HD or CRT and the video output (RGB SCART, VGA monitor, composite, S-Video or component, with sync on green for component), then writes the matching values. "All settings" shows the
  other keys in groups, each with an explanation. Before anything is written you see what changes ("Review and save"). A backup of `MiSTer.ini` is always made first
  (in `mister-pat/mister-ini-backups/`), the file is written in one step and read back, and the keys `main` and `gui` cannot be changed from here. After the save you can restart the MiSTer
  at once or later. After the restart a page asks for your OK within 30 seconds; without it the old file comes back and the MiSTer restarts again. See [docs/MISTER-SETTINGS.md](docs/MISTER-SETTINGS.md).

### Changed

- **The version in the footer** now reads `v0.10.1 (261218)`: the GUI version and, in brackets, the build date of the installed MiSTer program, so you can see that an update of it arrived.
- **The Systems tab has its icons ready.** They are loaded while the splash screen is shown (it stays up until they are there, at most 8 seconds longer).
- **The warning before "Set up display" and "All settings"** is orange and says what happens: the MiSTer restarts after saving, you confirm within 30 seconds, otherwise the backup comes back.
- "Return to MiSTer menu?" shows an icon.
- **The MiSTer program is updated** (odelot's RetroAchievements fork `ecb68b7`, merged with upstream Main_MiSTer `985a386`, 2026-12-18). It brings the option to remember the last used core, the HDMI audio rate from the display's EDID, a fix of the HDR signalling, the SuperSNAC and LightGun fixes, and fewer glitches on CD-based consoles while RetroAchievements are on.
- **Start tab** can be Playlists (while the Playlists tab is shown; otherwise the GUI opens on Home).
- **Settings → System is sorted into groups:** Device, MiSTer (with Return to MiSTer menu and Reboot MiSTer), Clock, Network, Screensaver and This GUI.
- **The game list in the compact display (480 and 240 lines) is a plain list.** The centred, gliding list stays in Full HD. In the compact display the list has one size for every row and the focused row is drawn like a row of Settings (fill and marker; a frame at 480 lines, none at 240).
- At 240 lines the focused row of a list is lighter and its marker wider, so it stands out on a television. In the compact layout the list takes half the width, so titles are cut less.
- `tools/screenshot.sh`: a terminal view with one line per picture, what it shows, a progress bar and the time left. The pictures are drawn with `--dry-run`, so none of them can start a game.
  The picture of a game's achievements now picks a game from the history that has some (`SHOT_ACHIEVEMENT_GAME` overrides). The README gallery shows the System settings and the display wizard.

### Fixed

- **Settings → Interface → Game view** could not be set to "Individual": A on "Sliding" changed nothing.
- **Screenshots in the game options.** A on a screenshot that was still loading did nothing until you pressed it again, and the viewer then showed only the pictures that had arrived ("1/1" with four in the strip,
  no way to go right). The viewer now opens at once with all screenshots of the strip, shows the thumbnail where the large picture has not arrived yet, and sharpens it when it does.

## [0.10.0] - 2026-12-12

**CRT support (experimental).** On a CRT, or any screen of 600 lines or less, the GUI lays itself out for it. It recognizes the screen by itself and
has every function of the Full HD layout on both. There is no CRT among the test devices: it was tried on a television through the analog output of a MiSTer, which shows
the picture in black and white. Help from the community is needed; if you run a MiSTer on a CRT, please try it and report what you see.

### Added

- **Compact layout for a CRT.** The GUI reads the height of the framebuffer when it starts; at 600 lines or less it shows the compact layout. Set the video mode in
  `MiSTer.ini` first (for example `video_mode=6` for 640×480). The tabs and the profile are icons, the clock shows the time, and the footer shows storage as name and percent.
  Box art and videos are not scaled. Grids hold four covers in a row, and the Grid, List and Sliding views are there. Home is a list of sections you open and close with A,
  the last open section stays open, and the details of the focused game fill the right side. Settings keep two columns: an icon rail for the categories that unfolds with the focus, and
  the explanation of the focused row in a bar below. Game details and the Disc tab fit the screen, with the description below the picture. More in [docs/CRT.md](docs/CRT.md).
- **240 lines at 15 kHz.** On a screen with 240 lines (composite on a CRT television) the compact layout is drawn for 480 lines and squeezed, inside a safe area so the edges that a CRT hides stay
  empty, with larger type and icons. The splash screen follows. The `MiSTer.ini` settings for it are in [docs/CRT.md](docs/CRT.md).
- A wizard, a dialog and the first start show their own keys (A, B, Start) in the bottom line also in the compact layout. While you browse, the line stays empty.
- README: a CRT section with pictures at 640×480 and at 240 lines; `tools/screenshot.sh set-crt` makes them on a MiSTer running at such a size.

### Changed

- In the compact layout the circle with the button letter, the rows with two lines of text and the footer's address have room for the larger type. A scrollbar has its own strip
  and no longer touches the tiles or the cursor frame.
- The header of a list or grid no longer names the view (Grid, List, Small grid, Sliding view); it shows the position only, for example "12 of 298". The view is visible anyway.
- In the compact layout the clock stands in the footer, at the right above the version, and the tab icons stand at the right edge of the header.
- On a screen with 240 lines the tab icons are larger, the clock is smaller, the active tab has no underline and the cursor row of a list has no frame. The tiles of a grid spread over the full width.
  The Profile gives the achievements more room, and the tiles at its left stand on a panel of their own, so their scrollbar does not look like it belongs to the achievements.

## [0.9.20] - 2026-12-12

**LaunchBox game info with a rating, and more box art found.**

### Added

- **Game info from LaunchBox, with a rating.** Settings → Game data → Game info first asks where the information should come from: libretro, LaunchBox, or both (both are checked).
  LaunchBox has the same facts for many systems libretro has no files for, PlayStation and Saturn among them, and the community rating (1 to 5 stars). The rating shows in the
  List view (a star and the number behind the facts line), in the Sliding view and in the Game options, once at least 20 people voted. The filter in the Games tab has a new Rating entry ("3 stars and up",
  "4 stars and up"). Where both sources know a game, libretro's values win and LaunchBox fills what is empty.
  The device downloads the LaunchBox database itself (about 110 MB, a few minutes), reads it in one pass and keeps a few MB on the card, one file per system in
  `game-info-launchbox/`. Descriptions, images and links in it are not kept. The download is deleted when the run ends, a result that did not change is not written again,
  and nothing runs unless you start it.

### Changed

- **Box art for names with underscores.** A file called `Sonic_4_in_1_(Natsumi)_(SHC2016)` was sent to TheGamesDB and ScreenScraper with its underscores and found nothing. The
  underscores are now taken for spaces in the search text. Games asked for in the last 30 days are not asked again by themselves: use Missing box art to try them again.
- **Missing box art: a retry is much faster.** "Try again" and "Try all again" no longer ask TheGamesDB and ScreenScraper about games they answered less than twelve hours ago (before, every retry waited through all games at ScreenScraper's pace of one request every 1.3 seconds). TheGamesDB is also left out for the rest of a run after five unanswered requests in a row, not only when its limit is reached.
- **Box art under a game's other names.** After a Game info run with LaunchBox, a ROM that libretro does not know by its title is looked up under the other names LaunchBox has for the game ("Rockman 2" for "Mega Man 2", "Journey to Silius" for "Rough World", regional titles and spelling variants). They are kept in a second small file per system, `game-info-launchbox/<System>.names.tsv`, about 0.7 MB for all systems. Run Game info with LaunchBox once more to create them.
  Missing box art shows a one-line tip to run it until those files are on the card.
- **Box art for titles the catalog writes a little differently.** When libretro has a cover under a slightly different name, a last comparison now finds it: it ignores articles,
  "and"/"&" and "in" ("Bubsy in ..." is "Bubsy - ..."), reads II, III and IV as 2, 3 and 4, knows a licence holder's name in front ("Sid Meier's Civilization", "Disney's Magical Quest") and a short label before the title
  ("P.O.W. - Prisoners of War", "Datach - ..."), and may drop a subtitle ("Spawn" for "Todd McFarlane's Spawn - The Video Game"). A spelling slip of up to two letters in a long title is overlooked when only one title is that near, and "Mega Man" and "Rockman" count as one name. It only takes a cover when exactly one title fits
  and never a special edition, so "Duel Masters 2" does not get the cover of "Duel Masters". A cover of the ROM's own region comes first; where the catalog has none, the
  same game's cover of another region is used (USA, then World, Europe, Japan) rather than none. On a real list of 710 games without a cover, 38 console games are found
  this way. Together with the other names above and the faster retry, 530 remain on that list, mostly hacks, demos, homebrew, multi-game packs and Japanese releases that have no cover
  in the sources used. Use Missing box art to ask again.
- Prepare box art shows "Covers found N" while it works instead of the two counters "Downloaded" and "prepared".
- **Missing box art no longer lists test ROMs.** Entries for the test and diagnostic ROMs that are now left out of the game lists (and for boot and BIOS files) are not shown and not
  asked again by "Try again".
- **Test and diagnostic ROMs are no longer listed as games.** The 240p Test Suite (on every system), controller and joystick testers, the NES test and service cartridges, the Atari
  2600 test pattern, the Lynx diagnostic cart and the Jaguar pad tester are left out of the game lists, as boot and BIOS files already were. They stay on the card; nothing is
  deleted, and the lists change at once, without a new scan.
- **Sliding view: a smaller box while a cover is missing.** The box shown for a game without a cover (or one still loading) was as big as the whole cover tile, so the view jumped when
  a smaller cover arrived. It is now the size of the tiles of the games that follow, in the middle of the tile.
- **Sliding view: the small cover stands in for the big one.** In a fast run through the list the big cover of the focused game was often not decoded in time and only the blue
  box showed, while the small covers behind it were there. The game's small cover is now shown at its own size until the big one arrives.
- **A crash leaves more to go on.** `logs/crash.log` now also lists the callers found on the stack, so a crash can be traced to the code that drew it.
- **The Profile page opens on "Latest".** The cursor starts on the "Latest achievements" tile, so the detail shows what you earned last. It used to start on the
  first game.

### Fixed

- **Crash after a long run through a game list.** Scrolling through hundreds of games filled the list of converted covers (400), and it was emptied while a frame was still
  being drawn, so the frame painted covers that were already gone. The GUI stopped with a segmentation fault in the image drawing. The list is now emptied between two frames.
- **A new RetroAchievements profile picture now shows up.** The picture was downloaded once and never asked for again, so a changed avatar stayed old for good. A saved
  picture older than a day is fetched again; if that fails, the old one stays.

## [0.9.18] - 2026-12-11

**Polish.** Version 0.9.17 was a development build and is included here.

### Added

- **Cheats for MSU-1 patched SNES ROMs.** MiSTer finds a game's cheats by the ROM's file name and then by its CRC, and an MSU-1 patch has neither the name nor the CRC
  of the original, so these games never had any. Starting one now puts a copy of the original game's cheat file under the MSU-1 file's name (a copy, not a link: the
  card is FAT), so the Cheats entry of the MiSTer menu is active. It never overwrites a file and does nothing when the original has no cheats. A name where MSU-1 is not
  a tag of its own ("... MSU_1 Edition") is not recognised.
- **Box art from a sibling system.** When a system's own libretro set has no cover for a game, the sibling system's set is asked before TheGamesDB and ScreenScraper: Super Nintendo
  asks NES (an MSU-1 hack of *Mega Man 4* now gets the NES cover), Mega Drive and Game Gear ask Master System, Game Boy Color asks Game Boy. The same title rules apply, and the
  sibling's list is only loaded for the first game that needs it.

### Changed

- **The List view is centered.** The game under the cursor always stays in the middle of the list in large, bold, white type, and the list moves past it as you scroll.
  The other titles are grey and get smaller and fainter towards the top and bottom. The highlight bar and the frame are gone.
- **The List view brings back the game's background picture**, very faint behind the cover in the detail panel, for games that have one (the `-BG` file next to the cover). It appears (fading in) only when the cursor rests on a game for a moment, so scrolling through the list loads and draws none.
- **The "Start game" button is redesigned.** A lower split button with the corners of the search field: the play symbol on a block in the accent color at the left, the label on
  the raised surface, the confirm button at the right end. With the cursor on it, it gets a border in the block's color. With several ROM versions it names the one it starts
  on a second line and shows the arrows for Left and Right before the confirm button. The old thin inner border stays only in high contrast.
- **Game options: Achievements is a button too.** The same split button as Start game, a little quieter: the trophy on a tint block, the label, and the earned count ("1 / 7") before the
  confirm button. It is clear at a glance that the cursor can go there. When there is nothing to open it stays a muted, plain button without the confirm button.
- **Settings: a new category "Game data".** Library had grown long. Game info, Organize game-versions, TheGamesDB (status, API key) and ScreenScraper.fr (video previews,
  account, sound, region, delay, scraped videos, storage limit) are what you set up once, so they now have their own category below Library. Nothing else changed in them.
- **The Arcade check remembers what it found.** Build game list used to read every .mra, core and ROM zip each time (about 2½ minutes on a large collection). The result per
  game is now kept in `arcade-check.tsv` next to the other state files, and a game whose files have not changed is skipped; a new or changed file, core or ROM zip is checked
  again. The first scan after the update is as slow as before. The zip directories that clones share are read once per scan.
- **Prepare box art is much faster when most covers are there.** Games whose covers exist are skipped many per frame instead of one per frame, which took minutes
  for 11,000 games even with nothing to do.
- **The cover page shows two calm lines** under the bar: "Game 15 of 50" and, below it, "System - Title". The room for both is kept from the start, so nothing jumps.
- **A smooth start bar.** The bar of the splash screen used to creep to about a third, wait, and jump to the end, because the whole start-up ran in the thread that draws it.
  The start-up runs on its own thread now and reports how far it is, and the bar moves on continuously, never back, to the end.
- **MSU-1 versions with a shorter name join their game.** *R-Type III (USA) (MSU1)* is a version of *R-Type III - The Third Lightning (USA)*: when all files of a short title are
  MSU-1 versions and exactly one other title is that name followed by " - ...", they are one game. Nothing is guessed when two games fit.

### Fixed

- **Games like "Legend of Zelda, The - A Link to the Past" found no video and no ScreenScraper cover.** libretro puts the article before the subtitle ("Legend of Zelda, The - ..."), and the
  title was only recognised when the article stood at the very end, so it never matched ScreenScraper's "The Legend of Zelda: A Link to the Past" and the answer "not found" was kept.
  The article is now moved to the front in both cases. Such games are looked up again by themselves (their old "not found" answer belongs to the old spelling). Covers that were
  reported missing for this reason are found by Settings → Library → Missing box art → Try again.
- **Game options: the hint for changing the ROM version was missing for one frame.** When the panel of a game with several versions opened, the first picture showed the hints without
  "Left / Right Change version". They are right from the first picture now.
- **Game playlists: Start keeps the icon you chose.** In the icon grid of a playlist (a new list, or Settings → Library → Game playlists → Change icon),
  **A** chooses an icon and **Start** finishes. Start used to take the icon under the cursor instead, so moving on after choosing one changed the choice.
  It now saves the icon chosen with A.
- **Contra III (MSU-1) got the Japanese cover.** libretro lists store editions of a game ("Virtual Console", "Switch Online", "Classic Mini", collections) next to the plain one,
  and one of them was picked ahead of the plain "(USA)" cover. Those editions now lose against the plain cover. A wrong cover that is already on the drive is replaced by
  deleting its files and running Prepare box art again.
- **More SNES covers are found.** *Teenage Mutant Ninja Turtles 4* finds libretro's "... IV - Turtles in Time" (a numeral and a missing subtitle), *The Legend of Zelda a Link to the Past*
  finds "Legend of Zelda, The - A Link to the Past" (a leading "The" and no dash), and the fan names *Super Star Wars A New Hope* and *Yoshi Island* use the covers of *Super Star Wars* and
  *Super Mario World 2 - Yoshi's Island*.
- **Beta covers no longer win over the plain one.** libretro lists "(Beta 1)" and "(Proto ...)" images next to the release, and only a bare "(Beta)" was recognised as such, so games like
  Alien 3, Mortal Kombat 3 or Total Carnage could get a beta cover. Covers already on the drive stay; delete their files and run Prepare box art again to replace them.
- **TheGamesDB status said "Unexpected API response" once the monthly allowance was used up.** The answer of a key with nothing left has no "extra_allowance" field, which the check required.
  It now shows "0 left" with the time until the reset, and an unknown key is reported as invalid.

## [0.9.16] - 2026-12-10

**A clearer Profile page, RetroAchievements kept on the card, box art from more places, MSU-1 patched SNES ROMs, and a game list you can update for just some systems.**
Version 0.9.15 was a development build and is included here.

### Added

- **A new Profile page.** Your recently played games are tiles now, each with its cover, how many achievements you have ("2 / 30") and a progress bar; the first
  tile, **Latest**, is the achievements you earned last across games. On the right is the **full set of achievements of the focused game**, with badges, points
  and dates, achieved first and the open ones below. It works for every system you played with RetroAchievements on, Saturn and PlayStation discs included,
  and the page lists 15 games instead of 8. The D-pad moves over the tiles, **A** goes into the set to scroll it, **B** goes back. A set is asked for only once
  the focus has rested on a game for a moment.
- **RetroAchievements are cached on the card.** The full set of each game is kept (per account, at most 120 games), so it shows at once, also after a restart and
  without the network. It is asked for again only when it is older than ten minutes, and a refresh that fails keeps what is shown instead of turning it into an
  error. The saved sets of the listed games are read into memory when the page opens, so moving the focus from game to game shows the set at once.
- **Box art from more places.** When libretro has no cover, **Prepare box art** (and the cover that comes with a disc backup) asks **TheGamesDB** (with your API
  key) and then **ScreenScraper.fr** (with your account and its switch on, Arcade by the ROM's name). A source that had nothing for a game is not asked again for
  30 days, so a second run costs no allowance; TheGamesDB's monthly allowance is watched and the run stops before it is used up. Described in
  [docs/BOXART.md](docs/BOXART.md).
- **Build game list can read just some systems.** After the drives, a new page asks **Which systems should be searched?** (**All systems** is the default). Choose
  only SNES after adding a few SNES games and only the SNES folder is read; the lists of all other systems, Arcade included, are carried over from the saved game list
  unchanged, and the Arcade check (every .mra, core and ROM zip) is skipped unless you choose Arcade. It needs the saved game list and all of its drives connected,
  and says so otherwise. Without a saved list the drives page starts the scan as before.
- **Added support for MSU-1 patched SNES ROMs.** A ROM version whose file name carries `MSU1`, `MSU-1` or `MSU 1` (the SNES MSU-1 patches, which add CD-quality audio)
  is always preferred over the plain ROM: it is preselected in the Game options and it is the one that starts when a game is started without a choice (from a list or
  a grid), before any remembered version and without asking which one. You can still step to the plain ROM on the Start button. The ROMs of a game are listed with their
  file size, so the small plain ROM and the 400 MB MSU-1 set are easy to tell apart, and opening the Game options of such a game no longer runs the device out of memory
  (see Fixed).
- **Settings → Library → Missing box art** lists the games none of the sources had a cover for. **A** tries one game again, **Start** tries all of them again
  (the same progress and result pages as Prepare box art). A game that got its cover leaves the list.

### Changed

- **Loading the library after a scan no longer groups every system again.** The saved version groups of a system were deleted at every reload, so all 23 systems were
  grouped anew (the long "screen stands still" moment). They carry a fingerprint of their system's list, so they are kept now and only a system whose list changed is
  rebuilt. **Settings → Library → Reload saved game list** still starts over.
- **The debug log tells what takes the time:** a scan logs the drive search, each system with its game count and time, the Arcade check and the saving, and a reload logs the
  library load and the version groups (`scan: SNES: 640 games in 412 ms`, `reload: library 640 ms, version groups 120 ms`).
- **ROM versions in the Game options.** The game's ROMs are listed top right, next to the facts, with a round mark on the one that starts and its file size
  (a game with one ROM shows that one row). With several versions, **Start game** names the chosen one on a second line and wears chevrons: **Left / Right** step
  through the versions while the button has the cursor, **A** starts. The hint line says **Change version**. The Start button has the same height for every game now
  (also on the Disc tab).
- **Refresh on the Profile page is Y** (it was A, which now opens the set). Y also asks for the set of the focused game again.
- **No "Loading" flashes.** The quiet refresh when the Profile tab opens is not announced; "Loading from RetroAchievements…" shows after you press Refresh, or on the
  right when a first fetch takes more than a moment. Loading, warnings and errors are large and have an icon, as on the other pages.
- The hint on the drive list of Build game list says **Select** instead of "Check or uncheck", the word the other pages use.
- **The result of Build game list and Prepare box art is structured instead of a paragraph of numbers.** Rows: *Systems*, *Games found*, *Covers downloaded* (with how many of
  them came from TheGamesDB or ScreenScraper), *Backgrounds downloaded*, *Already there* and *Not found* (with a warning mark when there are some). A scan of some systems names
  them in the headline (*SNES updated*). When games had no cover, **Y** opens Missing box art right from the result. Covers and backgrounds are counted apart now, so the
  number no longer looks twice as big as the games that got one.

### Fixed

- **Covers that libretro keeps as an alias were never downloaded.** Some of libretro's pictures are links to another one (*Axelay (USA) (Sample)* to *Axelay (USA)*); GitHub's
  raw server answers such a link with the target's name, a few bytes, which is no picture, so the download failed without a trace and the game got no cover. The box art run
  now asks for the target. Games that were counted as "not found" for this reason get their cover on the next run.
- **A game with several versions showed no cover when its first version had none.** A group is shown by its first version; adding an MSU-1 patched ROM (which sorts before the
  plain one) made *Axelay* lose its cover in Home and Favorites although the plain ROM has one. The cover search now also tries the covers of the group's other versions.
- **The GUI was killed for lack of memory when the Game options of a game with a huge zip were opened.** To find the game on RetroAchievements the GUI hashes the ROM,
  and for a ROM inside a zip it read the whole archive into memory first; an SNES set with an MSU-1 soundtrack is a zip of 400 MB, and a MiSTer has about 490 MB. It
  now reads only the zip's directory and the one ROM, and no longer copies the ROM again for the hash.
- **Achievement badges were missing until you left the game and came back.** The screen was not redrawn when a picture arrived while it was being painted; the
  request is no longer lost, and the Profile page also redraws while a badge or cover on screen is missing.

### Storage

- `/media/fat/mister-pat/retroachievements/games/<user>-<id>.json`: the achievement set of a game, one small write per fetch, at most 120 files.
- `/media/fat/mister-pat/boxart-misses.tsv`: the games without a cover and which source was asked when (`scrape-misses.txt` is still written).

## [0.9.14] - 2026-12-10

**Your own game playlists.** Collect games from any console into named lists of your own, next to the favorites, and launch them from there.
Version 0.9.13 was a development build and is included here.

### Added

- **Game playlists.** A playlist is a named list of games from any system, with an icon. **Hold X** on a game (on Home, Games, Arcade or a console's
  list) and choose **Add to…**: Favorites, one of your playlists, or **Create new playlist…**. A check mark shows the lists that already hold the
  game; choosing one takes the game out again, after asking. A new playlist has a name (typed on the on-screen keyboard or a physical one) and an
  icon from a set of 192, shown in a grid that scrolls; **Create and add this game** finishes, and **Start** takes the icon under the cursor and
  finishes at once. A game can be in any number of lists; a game with several versions is in a list as one title.
- **The Playlists tab.** Once you have made a playlist, a new tab after Favorites shows **Favorites**, **Recently played** and your playlists as
  tiles with their icon and the number of games, built-in lists first, then yours by name. A opens a list with the views, search, letter jump and
  Select of the Favorites tab; B returns to the tiles. **Recently played** is now a full list too (the 40 games you started last, newest first).
- **Settings → Library → Game playlists** makes, renames, changes the icon of and deletes your playlists. The list on the left comes with a detail
  panel on the right: the focused playlist's icon, name, number of games and its first titles. Favorites and Recently played are built in and cannot
  be renamed or deleted. Deleting a playlist leaves the games alone.
- **A playlist as the attract mode's source.** Settings → System → Attract source lists your playlists after Recently played. Games of systems the
  attract mode cannot play (computers, discs) are skipped; a playlist with nothing playable, or a deleted one, plays all games.
- **An own icon for fighting games:** a boxing glove next to the Bootstrap icons.
- Documented in [docs/PLAYLISTS.md](docs/PLAYLISTS.md); the new screenshots show the Playlists tab, the Add to list and the settings page.

### Changed

- **Hold X on a game always opens Add to…** instead of toggling the favorite, so the playlists are found even before you make one (the list then
  holds Favorites and Create new playlist…). A favorite is now Hold X, then A. Inside Favorites, Recently played and your playlists the hold still
  says what it does: remove the game from that list, after asking.
- **Settings → Interface groups the tab switches under "Tabs":** Show Favorites tab, Show Playlists tab, Show Games tab, Show Arcade tab, then Start
  tab and Tab display. The Favorites tab can be switched off now; Favorites stay available on Home, in the Playlists tab and with Hold X. A Start tab
  that is switched off falls back to Home. "Show Arcade in Consoles" stays next to Manage Consoles, and the remaining rows are under "Look and feel".
- The README's screenshots of the Profile page and the controller input test are new.

### Storage

- `/media/fat/mister-pat/playlists/` holds your playlists: per playlist an id (never shown) and two files, `<id>.title.txt` (name and icon) and
  `<id>.games.txt` (one game per line). Adding a game appends one line; removing one rewrites that playlist's file through a temporary file; renaming
  and changing the icon rewrite only the small title file. Nothing is written unless something changed. `favorites.txt` is unchanged.
  The new setting lines `showFavoritesTab` and `showPlaylistsTab` are written to `preferences.txt` only when a tab is switched off.

## [0.9.12] - 2026-12-10

**Back up your own discs.** Version 0.9.11 was a development build and is included here.

### Added

- **Backup disc.** On the Disc tab, **Select** backs up the PlayStation or Sega Saturn disc in the drive to a USB drive of your choice as cue/bin,
  into `/media/usbN/games/Saturn` or `/media/usbN/games/PSX`, one folder per disc with one `.bin` and one `.cue` (audio tracks and their pregaps
  included). The folder is named after the disc's title and region; a disc of a set gets `(Disc N of M)` when the title does not say it already.
  You see which USB drive it goes to, how long it takes (about 5 to 10 minutes) and a progress bar with the speed and the time left; **B** stops it
  and removes the unfinished copy. A disc that is already on a USB drive under the same name is not backed up again, and nothing of yours is ever
  deleted. The data track is checked sector by sector; a sector that cannot be read stops the copy and tells you which one, instead of leaving a
  flawed backup behind. RetroAchievements does not support the disc cores that play from the drive, but a backed-up game loads with the RetroAchievements-enabled cores, so you can collect achievements. When it is done the game is in your library at once (Prepare box art's lookup fetches its cover) and can be started
  without building the game list. While it runs the Disc tab's Start is locked, other tabs stay usable and the attract mode does not start a game.
- **A hint for Select.** The bottom-left hints can show the **Select** button.
- **Settings → Library groups the TheGamesDB rows under a heading**, like ScreenScraper.fr: **Status** and **API key**. The description says that
  the Game options and the Disc tab use TheGamesDB when the key works.

### Changed

- **Killer Instinct is official now.** The Killer Instinct core has joined the official Arcade cores, so the official updates bring it too.
  **Extra Cores** stays as it is, for cores the official updates do not include (yet).
- **The newest Arcade core comes first.** Where a game has versions that differ only in their core (Killer Instinct in `_Arcade` and in `_Extra`),
  the list in the game options puts the newest core first and preselects it.
- **Build game list says what A does.** On the drives page the hint reads "Check or uncheck", and the text reminds you to leave the SD card checked
  if games or Arcade MRAs are on it.

- **Build game list and Prepare box art say what they are doing at the end.** The GUI stands still for a few seconds while it loads the new
  library; a message ("Loading your library…") is shown first, and "Your library is up to date." afterwards.

### Fixed

- **Core files of the Macintosh LC are no longer listed as games:** its boot ROM (`341-0740_AppleLCTwistedPair.BIN`), the system disk (`Disk605`)
  and the BlueSCSI toolkit disk. They disappear after the next Build game list.

## [0.9.10] - 2026-12-09

**Extra Cores, keyboard support, and a closer look at what your controller sends.** Version 0.9.9 was a development build and is included here.

### Added

- **Extra Cores.** Settings → Library → **Extra Cores** lists cores and games that the official updates do not include, with a guided setup
  for each one. The first two are **Killer Instinct** and **Killer Instinct 2** (they share one core). The GUI installs the core and the game's
  MRA from the author's repository, in the exact version it was tested with and checked by size and SHA-256 before anything is placed, into a
  folder of its own, `/media/fat/_Extra` (its own `cores` folder: the official cores are never touched). The page tells you what the game still
  needs from you (its ROM zip, a matching CRC, the raw disk image) and says when everything is in place; it never provides game files. **Play**
  starts the game from the list, **Update** and **Remove** change only the files the GUI installed. On the first start of Killer Instinct,
  select the disk image once in the core's menu (F12). An installed game is in **All games** and the **Arcade** tab at once: the saved game list
  is updated for these games alone, without building the whole list again. Prepare box art adds the cover.
- **The core is shown where games have several versions.** In the Sliding view, the details of an Arcade game have a **Core** row with the core
  file's name. In the game options, **Available ROMs** names the core's release date behind each version (`v1.5d · Core 2026-11-19`), so two
  copies of the same game with different cores can be told apart.

- **Type with a keyboard.** On Home, Favorites, Games, Arcade and a console's game list, press **S**: the cursor goes to the search field and the
  on-screen keyboard opens at once. While any on-screen keyboard is open (the search, a Wi-Fi name or password, an account name, the Kiosk PIN) a
  physical keyboard types into it: letters, digits and symbols go in, **Backspace** deletes, **Enter** is Done and **Esc** cancels. The Kiosk
  PIN takes digits only. While a keyboard is open the keys F, V, Q, comma and dot type instead of acting as shortcuts. The keys are read as a
  US keyboard, so another layout types the US character of each key.
- **The input test shows what your controller sends.** Settings → Controllers → Input test now has two panels beside the pad drawing. On the
  left: the controller's **Vendor ID** and **Product ID**, and **Buttons it reports**, every run of button codes the controller says it has
  (`0x130-0x139`) with the names of its first and last button. On the right: a table of every press with the seconds since the test opened,
  the kernel's name of the button and its code (`3.6 s  BTN_WEST  0x134`), newest first. A photo of this screen is enough for a report about a
  controller whose buttons do the wrong thing; the pad's buttons are unchanged by it.
- **Enter your TheGamesDB API key in the GUI.** Settings → Library has a new row, **API key** (the **TheGamesDB** row opens it too while no key is
  set). It opens the on-screen keyboard, which a physical keyboard types into; the key is masked (the Show key reveals it) and never shown again,
  only "Not set" or "********". A new key is tested at once, and an empty entry removes the key. It is kept in
  `/media/fat/mister-pat/thegamesdb-settings.ini` as before; only its `apikey` line is written, atomically and readable by its owner only.
- **The debug log names the buttons a controller reports.** The `input: opened event…` line in `debug.log` ends with `keys=`, for example
  `keys=0x130-0x139,0x220-0x223`.

### Fixed

- **Bluetooth pads with ten gapless buttons.** An 8BitDo SN30 Pro in Xbox mode over Bluetooth acted wrongly in the GUI (Y was read as X, X as
  nothing, L as Y, R as nothing, Select as L, Start as R). Such a pad, recognised by the buttons it reports (`0x130-0x139` and nothing else),
  is now read like an Xbox pad.

### Changed

- **The input test waits 30 seconds** without any input before it leaves (it was 10), and says so from the first idle moment: "No input —
  leaving in 30s" counts down in the header and disappears with the next input. Holding **Start** for five seconds still leaves at once.

## [0.9.8] - 2026-12-06

**Attract mode and Kiosk mode, for the arcade cabinet and the living room.** Version 0.9.7 was a development build and is included here.

### Added

- **Attract mode.** Settings → System → Screensaver style → **Attract mode**: after the idle time of the Screensaver setting the MiSTer starts
  real games from your library, one after another, and keeps going for as long as nobody touches the controller. Press **Start** or **A** to
  keep the game on screen (it joins Recently played), **Select** for the next game, the **main menu button** to open the MiSTer's own menu
  with the game still running, or any other button or direction to come back to the GUI. Settings → System also offers **Attract source**
  (All games, Favorites, Recently played or one system; with all games every system is shown equally often) and **Attract game time**
  (3, 5, 10 or 20 minutes). It starts only when nothing is running that must not be cut off (a scan, a download, an update, a core
  installation, a backup), plays cartridge systems, handhelds and arcade, and stops by itself after three games in a row that do not
  start. See [docs/ATTRACT.md](docs/ATTRACT.md).
- **Kiosk mode.** Settings → System → **Kiosk mode** locks Settings behind a 4-digit PIN, for a MiSTer that others use: children, guests, an
  arcade cabinet. The Settings tab stays in the tab bar and asks for the PIN on a number pad that the D-pad or the lever and A can operate;
  a wrong PIN shows a warning and nothing more. Everything else stays usable. The PIN is kept in a plain file (`kiosk.txt` in the
  `mister-pat` folder); delete it over SSH if the PIN is forgotten. This is a child lock, not security: the MiSTer's own menu button and OSD
  are not locked. See [docs/KIOSK.md](docs/KIOSK.md).

## [0.9.6] - 2026-12-06

**Arcade cabinet support.** This release makes the GUI work with the arcade levers and encoders found in cabinets and kits
(DragonRise-style USB encoders and cheap microswitch levers). Version 0.9.5 was a development build and is included here.

### Fixed

- **A joystick or arcade lever no longer jumps around the menus.** Some arcade encoders (for example the DragonRise) report an unused
  axis that floats around its middle value. The GUI took it for an analog trigger and pressed "previous letter" about ten times a
  second, which looked like the lever sometimes moving left. Only an axis that rests at its minimum is treated as a trigger now.
- **Cheap levers are handled with more patience:** while one direction is held, other directions are ignored until the lever is let go
  once, and a different direction that appears within 80 ms of letting go is taken as contact bounce. Pushing down no longer drifts into
  left, and right no longer drifts into up or down.
- **Controllers setup works with levers.** A pad whose directions are reported as axes (the lever's X and Y) is now accepted for the
  D-pad steps, one firm push per direction. Setup no longer asks for analog sticks the pad does not have: those steps are skipped,
  which also saves the wait.
- **Hold Start in the input test** also works with the Start button you chose in the setup.

### Changed

- **A setup step that gets no input is skipped after 15 seconds** instead of 60.
- **The MiSTer program no longer has a "hold the menu button" action.** Returning from the GUI to the MiSTer menu and a cold reset
  work as in the stock MiSTer (OSD → Reboot, hold for a cold reset), which keeps the patch smaller and closer to upstream.
  `docs/INSTALL.md` describes the way back. The upstream Main_MiSTer commit is unchanged (`e23f782`); only our patch changed.

## [0.9.4] - 2026-11-30

### Added

- **Sliding view**, the fourth game view (Y cycles Grid, Boxart small, List and Sliding view; also in Settings → Interface → Game view).
  Left the game's details and the Start button, right a box art slider: the focused cover large at the bottom, the eight games that
  follow it rising behind it on a curve towards the top right. Every cover sits in a tile of a fixed size and nothing is scaled, so
  tall and wide covers never make the view jump. The preview video takes the cover's place as in the List view.
- **Game info.** Settings → Library → **Game info** downloads developer, publisher, genre, release year and number of players from the
  [libretro database](https://github.com/libretro/libretro-database), without an account, on request only. The List view, the Sliding
  view and the Game options show them.
- **Filter games.** In the Games tab, Start moves the cursor to the search field and X there opens the filter: genre, players, decade,
  developer and publisher on one page, the values of the selected filter beside it with their game counts, the number of matching games
  below, live. A sets or clears a value, Y clears all, LT/RT jump by letter. A set filter shows in the list header.
- **Confirm button.** Settings → Controllers → **Confirm button** lets the right face button confirm and the bottom one go back, for
  those who expect that layout. Only the GUI's own navigation changes; the hints and glyphs follow, and nothing is written to the
  MiSTer's controller mappings.
- **Loading box art ahead** in the List and Sliding views: the covers around the cursor are asked for before it gets there, nearest
  first. The cover cache holds 400 covers (48 MB).

### Changed

- **Start puts the cursor on the search field** in every tab with a search (A or Start there opens the keyboard, Down returns to the
  same game). It used to open the keyboard at once.
- **Arcade:** X no longer opens *Game status*; the screen is reached from Settings → Library → Arcade game status.
- **A missing cover looks the same everywhere:** the Grid view's placeholder is now also used in the List view's detail panel and in the
  Sliding view.
- **The MiSTer program waits for a settled video mode** before it starts the GUI (at least 3 s, at most 15 s, and after 2 s without a
  video mode change). The GUI can therefore appear a few seconds later at boot; the aim is to avoid a rare noisy or distorted picture
  that appeared right at power-on and only a restart removed. The upstream Main_MiSTer commit is unchanged (`e23f782`).
- **Under the hood:** the old Classic interface and its drawing code are gone; the sources are split into `src/device` (services),
  `src/host` (the process around the GUI), `src/ui-framework` and `src/app`.

### Fixed

- Slow loading of covers after jumping to another letter: queued requests were dropped on every frame. They now stay and are served
  nearest first; the console icons stay in memory.
- The GUI could hang when exiting with a sound still being played.

### Credits

[libretro-database](https://github.com/libretro/libretro-database) for the game information (CC BY-SA 4.0).

### Known limitations

- Game info comes from libretro: disc systems (PlayStation, Saturn) and Arcade have no entries, and so no filter. Coverage of the other
  systems is high but not complete; the release year is the weakest field.
- A search ignores the filter. The filter applies to the Games tab only and is cleared when the tab is left.

## [0.9.2] - 2026-11-30

### Added

- **RetroAchievements.** A new Settings category with the switch, **Account** (sign in and out), **Hardcore** (cheats and save states
  off in the cores that can enforce it), the **Web API key**, **Cores** (check and install the RetroAchievements cores, every download
  verified) and **MiSTer Main** (whether the running MiSTer program can track achievements). With the switch on, games start with the
  RetroAchievements core of their system. Details and limits: [docs/RETROACHIEVEMENTS.md](docs/RETROACHIEVEMENTS.md).
- **Profile tab** (far left, also the controller's Home button): your name and picture, points, recent games with achievements earned,
  and recent achievements with badges. It loads again by itself when the network comes up after the GUI.
- **Achievements of a game.** Game options show *Achievements x/y*; A opens the list, *Achieved* on top and *Not achieved* below, with
  badges, points and dates. A game without a set says *None for this game*. For SNES, NES, Mega Drive, Game Boy / Color, GBA, Master
  System and Game Gear (the ROM is hashed the way RetroAchievements does it).
- **Settings → System → MiSTer Main:** check and install the MiSTer program of the newest release on its own.

### Changed

- **The MiSTer program is odelot's RetroAchievements fork of Main_MiSTer**, brought up to date with upstream (`e23f782`, 2026-11-28)
  and carrying our patch. It behaves like the stock program for cores without RetroAchievements. The exact binary is pinned in the
  repository (`third_party/main/`); releases ship only that file, so a new upstream release cannot reach a release untested.
- **Every update installs the newest MiSTer program** of the newest release: the in-GUI updater, `tools/install-update.sh` (it no
  longer stops at "No newer release" when only the MiSTer program is old) and the new Settings row. The old one is kept as
  `MiSTer_gui.previous`; the new one starts working at the next core load.
- **Top bar and bottom bar.** The clock and date moved to the top right. Disk usage and the network address are two lines at the
  bottom right; the network shows its symbol and address, or *Offline*.

### Credits

[odelot](https://github.com/odelot) (Main_MiSTer fork and RetroAchievements cores), [RetroAchievements](https://retroachievements.org),
[rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT).

### Known limitations

- Hardcore and tracking depend on the cores: Mega CD, PC Engine CD and 32X are not validated by odelot; NeoGeo, Atari 2600/7800 and
  Saturn count as casual. Disc systems, N64 and Arcade have no achievements list.
- The Web API key cannot be obtained with user name and password; it is copied from retroachievements.org → Settings → Keys.
- The user name and password are stored in plain text in `/media/fat/retroachievements.cfg`, as the MiSTer program requires.

## [0.9.0] - 2026-11-25

### Added

- **A new interface on a UI framework of its own.** Every tab (Disc, Home, Favorites, Systems, Arcade, Games, Settings) and every
  Settings page is drawn with the same set of components: lists, grids, dialogs, a keyboard, one result layout. It follows the colour
  theme, text size, hint size and high-contrast settings and was checked for contrast in all 22 themes. Running text keeps a
  comfortable line length and is centred with the same padding left and right.
- **Sequences are step-by-step dialogs.** Build game list, Prepare box art, Core and MRA updates, Connect to Wi-Fi, Updates,
  Time zone, Back up GUI settings, Download missing icons, Install Disc cores, Reboot, the controller button mapping and Bluetooth
  pairing each open in one dialog that keeps its size from the first step to the result. Every ending is a result page with a
  plain headline, what changed, what to do next and, where useful, *Try again*; failures are no longer toasts or a red frame alone.
- **Build game list asks which drives to search.** The new Drives step lists every connected drive with its used and total
  size; all are checked by default.
- **Prepare box art takes several systems at once.** The system choice is a list with check marks: *All systems* is chosen by
  default, choosing a system clears it, and clearing the last system chooses it again.
- **First start (Jump Start).** A first start downloads the Space Grotesk font and the icons first, then takes a quick first look
  at your games and fetches their box art; an overview says what was found and where to go next.
- **Long waits say what is going on.** Every waiting page shows the phase, what is being worked on now, how long it has run and,
  after a quiet moment, what it is waiting for ("Reading the Arcade games takes the longest on big collections. Nothing is stuck.").
  The game scan has one bar for the whole job.
- **Disk usage for every drive** at the top right: `fat:` and `usb0:` to `usbN:` with percent used and size, lined up in columns;
  a nearly full drive is orange and marked (!).
- **The network item says how you are connected:** Wi-Fi with its symbol, Ethernet, or Offline in the warning colour.
- **Scraped videos** (Settings → Library → ScreenScraper.fr): the downloaded preview videos with their size and the total, deleting
  one or all of them.
- **Settings hints follow the row.** *Turn on / Turn off*, *Change*, *Open* or *Choose* instead of one hint for everything; a row
  that cannot be used says why ("Not available: ..."); rows that open a page show their value next to the A symbol.
- **Analog left and Analog right** are named under the sticks of the button mapping diagram and the input test.
- **Letter jump in the time zone list** (LT / RT).
- **Check for updates automatically is on for new installations.** Existing installations keep their choice.
- **The settings backup also saves the ScreenScraper login.** The file holds the password in plain text, so the backup on the USB
  drive does too.
- **Developer tools:** `tools/reset-fresh-state.sh` puts the GUI's user data back to a first start (dry run by default),
  `tools/fb-record.sh` records the screen of the MiSTer once per second over SSH, and a test suite
  (`make -C src/app test`) plus a set of reference pictures (`make -C src/app golden-check`) cover the Settings flows and the layout.

### Changed

- **Settings → Updates** now contains *Read full changelog*; the centred reading column is used for long texts.
- **B on Home does nothing** (it no longer leaves the GUI).
- **The on-screen keyboard stops at the ends of a row** instead of jumping to the other side.
- **Menu sounds are switched off** and the setting is gone for now (the tick came much too late); the Start sound is unchanged.
  See [ISSUES.md](docs/ISSUES.md).
- **Systems that hold only support files are no longer listed.** Boot ROMs (`boot*`), blank media (`Empty*`, `blank*`,
  `BlankTape-*`), core bitstreams (`*.rbf`, `NeXT_*`), helper scripts and a list of BIOS files per system no longer count as games,
  so Acorn Atom, ARCHIE, FM-7, PC-8801 and similar systems stop appearing with "1 game". Rebuild the game list to apply it.
- **Version numbers:** the last part is even for a release and odd for a development version (`0.9.0`, `0.9.1`, `0.9.2`).
- **The Settings scrollbar** has a strip of its own and no longer covers a row or its focus frame.
- **The patched main program `MiSTer_gui`** is built from upstream Main_MiSTer `ac2e102` (2026-11-25); the patch is unchanged.

### Fixed

- **The GUI answered keys slowly** with Menu sounds on: every direction key copied the whole GUI process twice. Sounds now run on
  a worker thread, and only the part of the screen that changed is redrawn and copied (a key on the keyboard repaints about
  0.5 % of the screen instead of all of it).
- **The Wi-Fi test status flickered** every half second.
- **The button mapping could not capture Start** when Start had been used to begin the mapping.
- **Return to MiSTer menu** led to the Linux console instead of the menu.
- **A broken version pin repairs itself.** If the pinned GUI library has been deleted, the pin is removed and the newest installed
  version is used instead of asking to reinstall the GUI.
- **The box art step no longer flips** between two phrases for every system.
- **Game options no longer get stuck on “Loading picture…”** when a cover is missing or unreadable. The panel now shows
  “No picture available”, including for Arcade titles without cover art.

### Known limitations

- The font and icon downloads of the first start cannot be cancelled; *Back* only leaves the step.
- At the largest text size a few Settings rows and the disk usage block at the top right are shortened.
- The first step of the button mapping has no hint on screen (Start is the button it captures).
- `MiSTer_gui`, the patched main program, is still installed only by a fresh installation; an update installs the new library only.

## [0.8.9] - 2026-11-22

### Added

- **Video previews from ScreenScraper.fr.** In the List view and the Game options panel, a game's
  box art is replaced by a short preview video after a delay (default 5 s). The video is
  scraped with your own free ScreenScraper account, downloaded, verified and cached, then played
  unscaled, three times, with optional sound. A status line under the picture says what is
  happening or why nothing plays. Results are remembered, so a game is never looked up twice.
  New **Library → ScreenScraper.fr** section: Video previews, Account, User name, Password,
  Video sound, Default region, Preview delay and Video storage limit. Arcade and computer systems
  are not scraped yet. See [SCREENSCRAPER.md](docs/SCREENSCRAPER.md).
  ([#4](https://github.com/pat-east/mister-pats-gui/issues/4))
- **Choose a system for Prepare box art.** Left/Right on the Prepare box art page pick *All systems*
  or a single system, so covers for one console can be fetched without checking every game.
- **Hold B to remove a game from Recently played.** On the Home tab, hold B for two seconds on a
  game in the Recently played row; a progress bar shows the hold. A short press still goes back.
- **Boxart collage screensaver** next to the Boxart slideshow.
- **Disk space warning in the top bar** when a volume has 5 % or less free, one line per volume.
- **Bundled FFmpeg (LGPL)** for video playback: MP4, H.264 and AAC only. See `NOTICE`.

### Changed

- **Boxart slideshow** shows undistorted covers, only for games that have one, chosen evenly across
  all games, with real fades and a slow, steady drift.
- **Library settings** are grouped under section headings, and the category title is no longer
  repeated above the options.
- **The Game options panel** has a wider picture area (744 px) so a 720 px video fits.

### Fixed

- **Saturn and other disc games in doubled folders.** A game unpacked as `Game/Game/Game.cue` was
  not found by the library scan; the scan now also looks one folder down.
- **Prepare box art took hours on large libraries.** Every game was checked with about ten
  file-system lookups, each slow on exFAT. The check now uses the in-memory file list.
- **Box art when thumbnails.libretro.com is down.** The server stopped serving its lists and images
  on 2026-11-22. The scraper now falls back to libretro's GitHub mirror, and says
  `No cover list for N systems (offline?)` instead of reporting nothing found.
- **Favourite star** is shown for titles that have several versions.

### Known limitations

- Videos with MP3 audio play without sound; only AAC is supported.
- Video previews need the developer login of this software, which is built into the release
  binary. A build from source needs its own (see [SCREENSCRAPER.md](docs/SCREENSCRAPER.md)).
- ScreenScraper has not yet confirmed that shipping the developer login this way is acceptable.

## [0.8.8] - 2026-11-15

### Fixed

- **D-pad on simple USB gamepads.** Navigation judged a pad's D-pad axes against a fixed range, so
  pads whose axes run 0..255 around 127 (such as the iBuffalo Super Famicom pad) never moved the
  cursor. The centre and trigger distance now come from each axis' own range, and the controller
  test lights the direction arrows for pads without gamepad buttons.
  ([#2](https://github.com/pat-east/mister-pats-gui/issues/2))
- **Controller screens left traces behind.** Switching between the controller list, the input
  test and the other controller views now repaints the whole screen, so nothing of the previous
  view remains visible.
- **Input test layout.** The shoulder buttons no longer touch the A button; everything from L and R
  downward moved lower.

### Added

- **Controller diagnostics.** The GUI writes one line per opened input device to `debug.log`
  (vendor and product, hat, generic-pad detection and the range of the X and Y axes). For pads
  without gamepad buttons, the input test shows the raw X and Y readings under Stick 1.

### Known limitations

- The button-mapping wizard does not yet capture a D-pad that is reported as an axis; such pads
  navigate the GUI correctly but their D-pad steps in the wizard cannot be completed.
- The 0.8.7 entry lists "Tab content fades in"; only the tab underline fades. The content does not.

## [0.8.7] - 2026-11-14

### Added

- **Game options panel.** Select opens a Disc-style view with large box art, sorted available
  ROMs, a focused **Start game** action, and up to four screenshots. Selecting a screenshot opens
  it in a larger modal; Left and Right browse available images.
- **Game screenshots.** With an API key, matching screenshots load from TheGamesDB in the
  background and are cached locally. Without a key or a match, the panel uses existing local
  artwork or loads one screenshot from Libretro. The panel remains usable when no image is
  available.
- **Color themes and Dark mode.** Settings → Interface offers 22 color themes that change the
  background, surfaces, accent and focus colors. Dark mode is on by default; turning it off uses a
  distinct light background for each theme. High contrast keeps its own highlight color.
- **Start tab.** Settings → Interface → **Start tab** chooses which tab the GUI opens on: Home
  (default), Favorites, Consoles, Games or Arcade. A tab that is turned off or has no games falls
  back to Home. (Requested in a user issue.)
- **Screensaver.** Settings → System offers idle delays from 30 seconds to 60 minutes and a Dimmed
  or Boxart style. Any controller input wakes the screen.
- **GUI settings backup.** Settings → System → **Back up GUI settings** saves favorites, history,
  hidden systems, saved views and preferences to a mounted USB drive. `restore-mister-pat.sh
  <archive>` restores a validated backup from the console.
- **Persistent box-art index.** The box-art filename index is stored in
  `/media/fat/mister-pat/boxart-index.tsv`, so later starts skip the directory scan.
  **Reload saved game list** rebuilds it.
- **Tab content fades in** when switching tabs while the navigation bars stay still.

### Changed

- The focused **Start game** button on the Disc screen is clearer across color themes.
- The fresh-card installation steps in [INSTALL.md](docs/INSTALL.md) are shorter.

### Fixed

- **Home blank after a cold start.** The GUI watches MiSTer_fb's `res_count` and redraws once when
  MiSTer reapplies the framebuffer mode. The root cause of the late mode change is still unknown;
  see [ISSUES.md](docs/ISSUES.md).
- **Simple USB gamepads.** Pads that report plain joystick buttons instead of gamepad buttons, such
  as the iBuffalo Super Famicom pad, now work for navigation and in the controller test. Buttons
  are mapped by position. ([#2](https://github.com/pat-east/mister-pats-gui/issues/2))

### Known limitations

- The screenshot lookup, Start tab, backup, screensaver and the simple-gamepad mapping have
  compiled for the MiSTer ARM target but are still to be checked on MiSTer hardware.
- In the controller test, the D-pad arrows stay dark for pads that report their D-pad as an analog
  axis; the movement shows on the stick instead.

## [0.8.4] - 2026-10-19

### Added

- **Fresh MiSTer Fusion installation.** A new `install-mister-pat.sh` path installs the latest
  published GUI, verifies release files, prepares the `[MiSTer]` startup entries and restarts
  MiSTer. It backs up an existing `MiSTer.ini`, creates a minimal one when needed, and leaves the
  stock MiSTer binary and `MiSTer_example.ini` in place. The fresh-card procedure and prerequisites
  are documented in [INSTALL.md](docs/INSTALL.md).
- **First-use onboarding wizard.** When no game database exists and onboarding is incomplete,
  the first launch introduces the dashboard, changing button hints and Settings. Skipping is
  remembered, and an existing installation with a game database is not interrupted.
- **Jump-Start choice.** The wizard offers Jump-Start or Skip. Before starting, it explains the
  sample size, Arcade checks, artwork downloads and that the full library is not read. The full
  library remains available later under Settings → Library.
- **Bounded sample scan.** Jump-Start reads up to 20 titles per available system and up to 20
  Arcade titles that pass the existing core, ROM and CRC checks. A progress screen lists systems,
  can be scrolled when the list is longer than the screen, and can be cancelled.
- **Sample box art.** After the scan, the GUI prepares existing covers and looks up matching
  artwork for the sample titles only. The progress screen reports cover work; artwork failures
  do not prevent continuing, and covers can be prepared again later.
- **Ready overview.** The completion screen confirms the sample is ready, includes a brief game
  quote, and points to reading the full library, preparing its box art and configuring the
  controller. Its only continue action is **Start using MiSTer Pat's GUI**. An empty result has
  its own message and suggests adding games and reading the library later.
- **Scan recovery.** Failed or cancelled scans explain that no game list was saved and offer a
  retry or exit. The regular full-library scan also explains which drives it will read and that
  it does not modify their contents.

### Changed

- **First-install guidance.** Document a clean 32 GB MiSTer Fusion card, internet during setup,
  a 1080p display and a connected controller. External USB storage is recommended for games and
  BIOS files, while games can also be stored on the SD card; NVMe is an option with the
  PowerStation One Dock.
- **Project introduction.** Describe the goal in personal, plain language and make the project
  premises explicit: easy to use, understand, configure and maintain.

### Known limitations

- The fresh-card installer does not download cores or install the optional Physical Disc package.
  Core updates remain available in Settings; automatic all-core preparation during onboarding is
  not included yet.
- The fresh-card procedure and installer have not yet been validated on MiSTer hardware. In
  particular, copying the script to the MiSTer Fusion card before its first boot still needs
  confirmation.

## [0.8.3] - 2026-10-14

### Added

- **Core and MRA updates** (Settings → Library) compare the official MiSTer distribution's Arcade
  cores, Console cores and Arcade MRAs with what is installed. The list is grouped by kind and
  filterable by state (Needs update, All, Up to date, Changed); files are chosen with round
  checkboxes, confirmed on a scrolling review list and verified against the official hashes before
  they replace anything. BIOS files, ROMs and system files are never touched. See
  [UPDATER.md](docs/UPDATER.md).
  - The first dialog checks that a network is available and says what to do when it is not.
  - A running check shows progress and the files being compared.
  - A check is saved for 15 minutes, also across a restart; **Y** checks again.
  - Failures are explained in plain words, state that nothing was changed, and keep the technical
    reason as a small detail.
  - Older versions of a core are not removed after an update (see Known limitations).
- **Box-art directory index.** The names in every box-art folder are read once at startup, with a
  short pause between folders, and again after a library reload. Covers are then opened without
  probing for files that do not exist, which was slow in large folders on exFAT. See
  [BOXART.md](docs/BOXART.md).
- **High contrast color.** Settings → Accessibility → High contrast color chooses White, Pink,
  Yellow, Cyan, Lime Green, Electric Blue, Orange or Lavender for the focus outline and every other
  highlight; progress bars, hints, selected values and favorite marks no longer stay blue in high
  contrast.
- **High contrast borders.** In high contrast the search bar and the Settings category and option
  rows get a white border (not with White as the highlight color).
- **Hint size.** Settings → Accessibility → Hint size makes the controller hints at the bottom
  left Standard, Larger or Largest.
- **Diagnostic logging** for a Home screen that stays blank after a cold start (framebuffer mode
  changes and kernel uptime in the log); the open investigation is in [ISSUES.md](docs/ISSUES.md).

### Changed

- **Faster browsing.** A focused cover is no longer enlarged: it keeps its size and gets a border,
  and focus moves to the next tile at once instead of fading over about half a second. Box art is
  never scaled while drawing.
- **Larger text.** Every font size is 2 px larger; the Text size setting still scales on top of it.
- **One look for controls.** Round checkboxes everywhere, dialogs without buttons (actions are in
  the controller hints at the bottom left, ordered movement → select → confirm → back), and tabs
  drawn like the main navigation.
- **Design rules** are documented in [DESIGN.md](docs/DESIGN.md): sizes and spacing, box-art sizes,
  controls, and the empty, error and success states.

### Fixed

- **Settings cursor.** Moving to another category now starts on that category's first row; the
  position of the previous category used to carry over and could land on the last entry.

### Known limitations

- The Home screen can stay blank after a cold start until a button is pressed; the cause is
  suspected but not fixed. See [ISSUES.md](docs/ISSUES.md).
- The tile caption height is fixed; with the larger fonts it needs a visual check at the largest
  text size.

## [0.8.0] - 2026-10-12

### Added

- **Physical Disc Drive support** for PlayStation and Sega Saturn discs. Detect the drive and
  media, read disc IDs, titles and regions, and launch through the matching Physical-Disc MGL.
  A bundled local title index keeps disc identification available without Wi-Fi or an API key.
- **Disc artwork and metadata lookup** through TheGamesDB, with regional variant ranking,
  locally cached metadata and images, and Libretro artwork as a fallback.
- **Manual artwork reload** on the Disc Drive tab. The top face button clears the current game's
  cached artwork and metadata, then requests them again; its displayed label follows the selected
  Xbox, PlayStation or Nintendo button style.
- **Organize game versions** to group regional, language and revision variants under one title
  and choose which ROM version to start.
- **TheGamesDB allowance status** in Settings after a successful API-key check, plus expanded
  diagnostic logging for disc artwork and fatal process signals.

### Changed

- **Disc Drive presentation** groups disc metadata, launch controls and screenshots in the
  dedicated tab; TheGamesDB settings now appear at the bottom of Settings → Library.
- **Game version grouping** can be enabled or disabled from Settings → Library without rebuilding
  the game database.
- **TheGamesDB title matching** preserves the complete disc title in the search request and
  normalizes title prefixes only when comparing results, supporting alternate-title lookups.

### Known limitations

- TheGamesDB can list a game under a different canonical name and may still fail to return it
  for a disc's alternate title; possible matching improvements are documented in
  [THEGAMEDB.md](docs/THEGAMEDB.md).
- Full hardware acceptance across media changes, unreadable discs, missing cores and network
  failures remains open; see [DISCDRIVE.md](docs/DISCDRIVE.md).

## [0.7.0] - 2026-10-11

### Added

- **Per-tab game views** — Settings → Interface → Game view offers Grid, Boxart small, List
  and Individual. Individual remembers the last view separately for Home search results,
  Favorites, console game lists and Games, including after restarting the GUI.

### Changed

- **Game view setting** — replace the single shared default view choice with a setting that can
  apply one view everywhere or remember each supported tab's last view.
- **List view presentation** — center the selected cover without loading a background image;
  show the game title when cover art is missing. Favorite rows display the system below each
  title so the platform remains clear independently of its artwork.
- **List redraws** — redraw only rows whose focus changed and refresh the selected game's detail
  panel only when its content changes.
- **Direction symbols** — render D-pad and arrow indicators with font-independent graphics so
  they remain visible with the built-in fallback font.

## [0.6.5] - 2026-10-11

### Added

- **Accessibility settings** — choose standard, larger or largest text and enable high contrast;
  focused controls have clear indicators throughout the interface.
- **Full GitHub changelog** — open the project changelog from Settings → System, with loading,
  retry and scroll indicators.
- **Fresh README screenshots** — the screenshot updater always captures a new set and includes
  dedicated Accessibility and System settings views.

### Changed

- **Settings organization** — move font controls to Accessibility; place time format, time zone
  and Changelog under System, directly below Interface in the category list.
- **Plain-language guidance** — add explanations for settings, clarify controller and search
  hints, and describe library scans, cover preparation and update progress in everyday terms.

### Fixed

- **Connect to Wi-Fi… activation** — update the Wi-Fi row's availability when the adapter state
  changes, so the action remains launchable.

## [0.6.4] - 2026-10-11

### Added

- **Toggle indicators** — round checkboxes appear beside On/Off values, with a fixed-width value
  slot so rows stay aligned.
- **Consoles tab** — rename Systems to Consoles and add **Show Arcade in Consoles**, off by default.
- **Tab display options** — show tab names, selected Bootstrap Icons or both. The six chosen icons
  are 26×26, opaque BMPs with a black background; their SVG sources, license and manifest are
  included for future additions.
- **Download Assets** in Settings → System — check and download missing console and tab icons.
  GUI updates fill in missing system icons from the pinned icon set and tab icons from the
  release's manifest.

### Changed

- **Tab underline transition** — fade the underline out and back in on tab changes instead of
  sliding it between tabs.
- **Game search** — remove the standalone Search tab and search within Home, Games, Favorites,
  system game lists and Arcade.
- **Arcade navigation** — show Arcade games directly in the configured game view, removing the
  Manufacturers and Categories entry points.

## [0.6.3] - 2026-10-11

### Added

- **Boxart fade-in animation** — the existing three-phase pixel reveal now runs on Home's
  recent and favorite covers as well as the Games grid. Focused covers remain immediate.

### Fixed

- **Repeated fallback artwork reloads** — successful fallback covers no longer trigger timed
  retries of a missing preferred image, which could replace the cached image and restart its
  reveal animation while the interface was idle.

## [0.6.2] - 2026-10-11

### Changed

- **Grid artwork reveal proof of concept** — newly loaded, unfocused covers appear in three
  fixed pixel-reveal phases; the focused cover appears immediately.
- **Cold-start framebuffer recovery** — replace recurring framebuffer polling with one Home
  repaint two seconds after startup.

## [0.6.1] - 2026-10-11

### Added

- **Face button style** — choose Xbox, PlayStation or Nintendo labels for face-button hints.

## [0.6.0] - 2026-10-11

### Added

- **Wi-Fi setup** — scan and select networks, connect to open or WPA-PSK access points, enter
  hidden network details, test the connection with rollback on failure, and save the profile to
  MiSTer's configuration. Password entry includes Show/Hide and Start-to-confirm. Setup is
  unavailable without a Wi-Fi adapter; the complete flow was tested on MiSTer hardware.
- **Wi-Fi network status** — Settings → System shows the connected SSID alongside the Wi-Fi IP
  address when the supplicant reports it.
- **Clock settings** — choose a 12-hour AM/PM or 24-hour display and set Linux's time zone
  from the MiSTer zoneinfo database.
- **Space Grotesk control** — enable or disable the interface font in Interface settings, or
  download both font weights and the SIL Open Font License when they are missing.
- **Game search** — a Search tab beside Games with a reusable controller-operated keyboard,
  dedicated numeric keypad, and matching games in the regular grid after pressing Start.
- **Per-game actions** — Select opens a modal with *Start Game* and *Load box art*. The latter
  runs the existing scraper for only the selected game and shows progress and completion.
- **Immediate artwork refresh** — after a per-game scrape writes artwork, the GUI invalidates
  that game's cached images and redraws the current screen so the new cover appears at once.
- **Reboot action** — Settings → System offers a confirmed MiSTer restart.
- **Interface sounds** — a startup sound after the splash, plus sounds for navigation, tab
  changes, and successful game launches. Settings → Interface has separate switches for the
  startup sound and all menu sounds. Both default to on; menu sounds include the game-launch
  cue.

### Changed

- **Menu sound levels** — reduced the tab-change and navigation cues. Startup and game-launch
  sounds retain their original levels.

### Fixed

- **Search empty states** — opening Search before submitting a query no longer shows a
  directory error; searches with no matches rotate through a collection of nerdy messages.
- **Fallback font punctuation** — added missing symbols used by the on-screen keyboard.

## [0.5.1] - 2026-10-10

Maintenance fix on the way to the next release; no separate GitHub release.

### Fixed

- **Blank screen after a cold start** — after a cold boot the framebuffer content could be
  overwritten with zeros shortly after the splash, leaving only the clock, title and footer
  visible until the first button press. Home now gets one full repaint two seconds after the
  GUI starts, allowing the display to settle without periodic framebuffer polling.

### Developer

- **Host tests** — `make -C tests` builds again: it generates the release header that
  `src/Version.h` includes, the removed update-check test is replaced by checks of the
  release metadata parsers, and the game database test follows the artwork candidate lists
  introduced in 0.4.0.
- **Framebuffer proof of concept** — `poc/gui-hook-test.c` is a tiny framebuffer frontend for
  checking Main_MiSTer's optional `gui=` hook by hand.

## [0.5.0] - 2026-10-10

Completes the install and update flow introduced in 0.4.6.

### Added

- **Update completion choices** — after a verified install, Settings shows a success dialog:
  A restarts MiSTer, B continues without restarting, and X removes an active version pin
  before restarting. The dialog names the version each restart choice will load.
- **Remove pinned version** — the Updates settings include a persistent action while a
  version pin exists. It selects the newest installed library and offers a restart.

### Fixed

- **Wi-Fi startup checks** — network failures during the automatic GitHub check retry quietly
  for up to 60 seconds, then show an error with a manual retry. The update worker starts only
  after its state is initialized, which fixes the check staying at "Waiting for Internet"
  in 0.4.6.

## [0.4.6] - 2026-10-10

This release exercises the new installer and versioned GUI package ahead of 0.5.0.

### Added

- **Versioned GUI update path** — a stable loader selects a versioned GUI library; Settings can check,
  confirm, download and install a verified release in the background. The SSH installer shares
  the release format and keeps rollback bundles. A separate dev deploy can restore its saved
  release. The 0.4.6-to-0.5.0 update will be validated on MiSTer hardware.

### Changed

- **Interface typeface** — replaced Akrobat with Space Grotesk. The install/update script
  downloads the font files and their SIL Open Font License; the existing font fallbacks remain.
- **Grid box-art scrolling** — artwork file checks and loading run on the image worker instead
  of the render path, keeping navigation responsive as new tiles enter view.
- **Systems tile backgrounds** — image-backed tiles use black behind their BMP icons for a
  more consistent edge and background color.

### Fixed

- **Verified HTTPS on MiSTer** — the SSH installer passes the available CA bundle explicitly
  to `curl`, matching the GUI downloader.
- **Repeated dev deploys** — a release backup left by `--restore-release` can be reused after
  its link target and all active files have been checked against the saved hashes.
- **Wi-Fi startup checks** — the automatic GitHub check waits for a network address, DNS and a
  successful HTTPS response before showing "Checking GitHub"; network failures retry quietly
  until the connection returns or the check is switched off. A published release older than the
  selected GUI reports no newer version instead of an asset error.
- **Library updates** — routine updates publish only a verified versioned `.so`. The loader
  selects the newest installed version unless an optional symlink pins another one; Settings
  shows the running and selected versions. With a pin, update checks compare against its
  selected version even when a higher library remains installed.

## [0.4.0] - 2026-10-09

### Added

- **Show box art setting** — hides game covers and background artwork across Home, Games,
  Favorites and Arcade, making it possible to compare menu responsiveness without artwork
  loading and drawing.
- **View-sized BMP box art** — *Prepare box art* creates uncompressed variants for Home
  (178 px), Arcade (148 px), Grid (245 px), Boxart small (128 px), and List detail (up to
  689×624 px). The GUI loads the matching variant without resizing it during loading; JPEGs
  remain as fallbacks. The variants preserve each cover's aspect ratio. At the largest bounds
  they can add up to about 1.7 MB per cover.
- **Artwork loading worker** — a single bounded worker decodes requested covers while the
  interface continues to handle input. Its queue holds at most 32 requests; the cache is
  limited to 120 entries and 32 MiB. When a BMP variant is absent, existing JPEG/PNG
  artwork remains available as a fallback.
- **System icon download** — Settings can fetch missing BMP icons from the public repository;
  existing PNG icons remain usable until their BMP counterparts are present.
- **Install/update script** — downloads the latest release and missing system icons, creates
  application directories, and prints needed `MiSTer.ini` changes without editing the file.
- **Crash screen and log** — fatal GUI errors pause automatic relaunch and display a restart
  instruction; details are appended to `logs/crash.log` when available.

### Changed

- **Game presentations** — removed Boxart large and Compact. List, Grid, and Boxart small
  remain; saved defaults for removed presentations fall back to Grid.
- **Splash duration and icon loading** — reduced the initial wait from two seconds to one.
  The progress bar advances toward 25% during that second, then advances as system icons are
  loaded sequentially; the splash remains until loading is complete.
- **System icons** — loaded from opaque BMP files, avoiding PNG decompression and per-pixel
  source-alpha blending. The repository assets are 163×163 for the normal 1080p tile;
  PNGs remain the fallback when a BMP is absent.
- **Box-art ETA** — uses elapsed time since the scrape began and the displayed
  processed/total game counts to project a completion clock time in the MiSTer's time zone.
  Different amounts of work per game can still move the estimate during a run.
- **Development deploy** — stops the GUI launcher before replacing binaries, then reboots,
  intended to resolve the earlier two-attempt handoff. Its complete run is not yet verified;
  the latest attempt was interrupted when the device was powered off.

### Fixed

- **Home screen could start without its games drawn** — the initial contents are now painted
  explicitly after startup or refresh, without requiring a controller action to trigger a
  screen update.
- **Static-thread startup crash** — the build now explicitly links the pthread condition
  functions needed by libstdc++'s static-initialization guard.

### Performance findings

- **Box art disabled:** the user reports that browsing feels very snappy, with good to very
  good response.
- **Menu responsiveness:** Home and warm Systems were already fluid earlier in development;
  the user now reports that the current menus look and feel very good overall and considers
  smoother, faster menu control complete for 0.4.0.
- **Earlier PNG/BMP icon benchmark:** with 300×300 PNGs and 160×160 BMPs, warm decode plus
  scaling was 12.4–12.8% faster for BMP. Canvas drawing differed by only 0.6–0.7%, within
  measurement noise; the first uncached pass showed no consistent gain. The newer 163×163
  native-size path has not yet been benchmarked.

### Device observations

- **Box-art preparation on MiSTer:** the 11,502-entry run completed. The user reports that
  browsing feels better and has approved the current version for commit.
- **ETA update:** built locally and manually deployed after that run. Its accuracy during a
  subsequent full scrape has not yet been observed.

## [0.3.0] - 2026-10-07

### Added

- **Networking details in Settings** — shows the current Ethernet and Wi-Fi IPv4 addresses.
- **A box art miss audit tool** — compares missed titles with the Libretro thumbnail index.

### Changed

- **Arcade group browsing** — manufacturer and category previews are alphabetical and use
  simple text entries with game counts instead of game-style tiles.
- **Box art matching** — recognizes more regional, subtitle, series-name, and catalogue-title
  variations while leaving ambiguous matches unresolved; Arcade titles retain revision-aware
  exact matching.
- **Favorites** — adding or removing a favorite now requires holding X for two seconds, with a
  progress indicator and cancellation if the selection changes.
- **Font fallback sizing** — the built-in bitmap typeface uses smaller, proportional sizing;
  game labels and details adapt when the external TrueType fonts are unavailable.
- **Status-bar spacing** — separates the date from the clock and the IP address from the
  network label.
- **Console output** — removes routine startup and shutdown messages while retaining the
  persistent debug log and error output.

### Fixed

- **System files mistaken for games** — known boot media, BIOS entries, and MiSTer utilities
  are excluded from game listings, favorites, and scraping.
- **Controller diagrams** — corrects the displayed physical positions of the X and Y buttons.

### Verified

- **Font fallback on MiSTer** — tested with external font files absent; the interface remains
  usable with the built-in typeface. The installed font files were restored after the test.
- **Updated box art scraper on MiSTer** — a scrape was completed; see [BOXART.md](docs/BOXART.md)
  for the available audit data and its limits.

## [0.2.0] - 2026-09-30

Arcade. Until now this GUI only knew systems that have one directory of games and one core;
MiSTer's arcade library has neither, and needed its own treatment all the way from the scan to
the box art. Design, measurements and the real-hardware case study behind it are in
[ARCADE.md](docs/ARCADE.md).

### Added

- **Arcade as a system** — `Systems -> Arcade`, with favourites, history, the Games tab and all
  five presentations like any other. A game is launched by handing its `.mra` straight to
  `load_core`; MiSTer's own arcade loader does the rest.
- **A library of the games that actually work.** The game database records an Arcade game only
  when its core is installed, its ROM zip is found and every part's CRC matches — the check
  MiSTer itself effectively makes, using MiSTer's own search order (every USB drive first, the
  SD card last) rather than a guessed one. Each game is listed once, however many drives hold a
  copy. A full copy on the card and another on a drive is normal, and so is a library where
  most of the catalogue has no ROMs behind it.
- **An Arcade tab** with three rows — Games, Manufacturers, Categories. The cursor starts on a
  row's title, and confirming it opens the whole list; Right steps onto the tiles, where a game
  starts and a manufacturer or category opens just its games. Back from a tile returns to the
  title first. Settings -> *Show Arcade menu item* turns the tab off; it only appears when the
  library has Arcade games in the first place.
- **Manufacturer and category lists** in the game database, written by the same scan: more
  files in the row format a system's own list already uses, so a group opens in the ordinary
  game list with nothing Arcade-specific in it. Spellings that differ only in case or spacing
  ("Beat 'Em Up", "Beat 'em Up") are one group. A game with no manufacturer or category is
  filed under "(Unknown)" / "(Uncategorized)", not left out.
- **Box art for Arcade**, from the `MAME` set on the libretro thumbnail server, matched by the
  whole title — brackets included — so each ROM revision gets its own cover. Saved in each
  drive's own `_Arcade/media`, next to the games on that drive. Box art only for now; whether
  MAME's gameplay screenshots make a pleasant background has not been looked at.
- **Settings -> Manage Arcade -> Arcade Games**, a diagnostic table of every `.mra` on every
  drive: whether its core is installed, its ROM zip found and its CRCs correct, and which zip
  it asks for. Confirming a row launches the game. This is the screen that explains why a
  game is *missing* from the library above.
- **A distinct Mega CD icon.** It used to be the same gamepad as Mega Drive, because the icon
  set it came from ships the same picture under both names; Mega CD now has the pad with a disc.
- **`--press`**, a command-line option that feeds button presses to the interface before
  anything else (`--press down,confirm,wait:30`), so a screen several presses deep — the
  controller input test, say — can be captured with `--dump` without holding a controller.
  A capture no longer takes the console from a GUI that is already running.
- **Host-side tests** for the new parts: zip central-directory reading, `.mra` parsing and
  both lookups, the Arcade scan end to end against scratch volumes with real zip fixtures, and
  the thumbnail matching against the server's real names.

### Changed

- The game database format is now version 4. The first start after updating asks for a
  rebuild; until then the GUI falls back to whatever Console Mode left behind, as it always
  did without a database.
- A machine holding only arcade games can now be scanned; the scan used to stop at "no game
  directories found next to an installed core".

### Fixed

- The opt-in update check announced "v0.1.8 available" to someone already running a later
  version: it compared the release tags for being different, not for being newer. It now
  compares them number by number.
- Arcade cores were only found when named `Arcade-<name>`, which almost none are — MiSTer also
  accepts the bare `<name>`, followed by `.` or `_`. Every core outside the one the case study
  began with therefore showed up as not installed.

## [0.1.8] - 2026-09-27

### Added

- **Controller management, in Settings → Controllers** — this project's largest feature to
  date, and its first that writes files outside its own `mister-pat/` directory. Fully
  controller-first, no keyboard required anywhere in it:
  - **List** connected controllers, showing the vendor/product MiSTer itself reports (not
    `lsusb`'s), whether a mapping/deadzone is already set, and whether two pads currently
    share one mapping.
  - **Input test** — every button, D-pad direction, trigger and stick shown live, drawn as a
    schematic pad rather than a bare word list. Read-only: nothing here writes anything, and
    no button does anything but light up. Leaves after holding Start 5 seconds, or on its own
    after 10 seconds with no input at all — for a sub-device (a DualShock's own "Motion
    Sensors" or "Touchpad" node, say) that has no Start to hold at all.
  - **Deadzone** — reads and writes MiSTer's own `deadzone=` line in `MiSTer.ini`. Every write
    is preceded by a timestamped backup into `/media/fat/mister-pat/mister-ini-backups/`
    (capped at 30), then an atomic replace — this file must never be allowed to end up broken.
  - **Button mapping wizard** — writes MiSTer's own binary `input_<vid>_<pid>_v3.map` file.
    Start is captured first and doubles as the wizard's own safety net for the rest of the
    run (hold 5s: abort; press once: skip a button that mis-fired; 1 minute idle: skip a
    button this pad does not have, with a visible countdown). Each step draws a schematic pad
    diagram highlighting the one relevant button, direction or stick, rather than a bare
    letter whose physical position depends on which pad convention you grew up with.
  - **Bluetooth pairing** — only offered where an adapter is present; reuses stock MiSTer's
    own `btpair` helper rather than reimplementing pairing, and offers the button-mapping
    wizard right away for a newly paired, still-unmapped pad.
  - See [CONTROLLER.md](docs/CONTROLLER.md) for the full design and, further down, the trail of
    real hardware findings below that shaped it along the way.

### Fixed

Every one of these was found by actually running the wizard against real pads, not by reading
source alone — see CONTROLLER.md for the full trace on each:

- **MiSTer's own A/B/X/Y `.map` slots follow SNES-style positions** (right=A, bottom=B, top=X,
  left=Y), not the Xbox letters most modern pads are physically labelled with. Writing
  straight into the same-named slot silently swapped X and Y (and A and B) on a real PS4 pad.
- **The OSD "confirm" slot and the OSD "open from inside a game" combo are unrelated slots.**
  An earlier assumption fed one captured button into both, which overrode a pad's correct A
  button mapping with an unrelated one — "confirm with A" stopped working, only the actual
  Menu button did. Now three separate, correctly-scoped prompts, matching stock MiSTer.
- **A D-pad-only pad (a Retro-Bit Saturn-style pad) reports its D-pad as a hat axis, not as
  keys** — the wizard's capture never saw it at all. Now reproduces the synthetic code
  MiSTer's own `input.cpp` builds for exactly this case.
- **Button/axis capture was level-triggered, not edge-triggered** — a button held a moment too
  long (including the very button used to confirm the previous step) could silently answer
  several steps in one stampede. Every capture is now edge-triggered, locked from answering a
  second step once it has answered one, and Start's own trailing release is specifically
  guarded against being misread as a tap-to-skip on the step right after it.
- **Stick-axis capture was far too sensitive**, and measured against the wrong thing (a stick's
  full span, which a resting stick can only ever travel half of). Now requires 75% of the
  axis's own half-range, measured from wherever it sat when the step began.
- **The input test's 10-second idle timeout never fired** for a trigger or a motion-sensor
  axis — first because "distance from centre" reads a trigger (which rests at one end, not
  the middle) as permanently deflected, then, after that fix, because a live sensor keeps
  drifting even lying still, which eventually outran a one-time rest snapshot anyway. Fixed
  with a rest baseline that continuously chases the current reading while nothing is
  happening, and freezes the moment something is.

### Verified

- **PS4 controller (DualShock 4)** — wired and over Bluetooth; pairing survives a reboot with
  no re-pairing needed.
- **Retro-Bit Sega Saturn pad** — works well once switched to X-Input mode.

## [0.1.7] - 2026-09-26

### Fixed

- **A pad's D-pad could move the selection twice per press.** Some controllers — an Xbox 360
  pad through a wireless receiver, among them — report the D-pad both as a hat (`ABS_HAT0X`/
  `ABS_HAT0Y`) and as separate `BTN_DPAD_*` key events for the same physical press; acting on
  both moved the cursor twice. Each device is now probed for a hat once, at connect time, and
  `BTN_DPAD_*` is ignored on any device that has one.

### Added

- **Settings → "Start MiSTer Core"** exits this GUI and hands the screen back to MiSTer's own
  stock menu — the place a controller actually gets configured (`Define joystick buttons`),
  and otherwise not reachable from here at all if the usual way in (a keyboard's F12, or a
  case's own hardware OSD button) does not work for a given setup. A matching change to the
  patched main binary stops it from relaunching the GUI a few seconds later; a reboot is what
  brings it back.

### Verified

- **Xbox 360 Wireless Receiver for Windows, with two Xbox 360 controllers paired to it** — now
  tested and working, including the D-pad fix above. A drifting stick on this pad is a Stock
  MiSTer `deadzone=` setting, not something this GUI touches; match it against the vendor/product
  MiSTer itself reports for the pad (`cat /proc/bus/input/devices`), which can differ from what
  `lsusb` shows for the receiver.

## [0.1.6] - 2026-09-24

### Fixed

- **A rescan from the interactive wizard could hang forever at "Writing the catalogue …".**
  `LibraryScan` only kept stepping itself while its own `running()` said so, and that check
  did not count the Writing state — so the moment scanning finished and state moved to
  Writing, nothing ever drove it forward again, and the catalogue write it exists to run
  never happened. Likely never caught before because every earlier scan this project's own
  testing did went through the `--scan` command-line path instead, which drives its own loop
  and was never affected. Writing the catalogue is also no longer one large blocking call:
  it happens one system's line at a time, the same paced way scanning itself already did,
  with the progress bar now showing real numbers instead of just the moving dot.
- **A second rescan could fail outright** with "cannot move the previous database aside".
  The box art scraper's index cache lived inside `gamesdb/`, the exact directory `GameDatabase`
  treats as one disposable, atomically swapped unit — so it rode along into `gamesdb.old` on
  the first rebuild, and cleanup only knew about the `.tsv` files that actually belong there.
  Left behind, it meant `gamesdb.old` could never truly be emptied, and every rebuild after
  the first failed the same way. The cache now lives next to `gamesdb/`, not inside it, and
  cleanup no longer stops at files it does not recognise.
- **Disc-based systems could report games that do not exist.** A CD system's BIOS commonly
  sits in region folders right next to the actual games — `MegaCD/Europe`, `/Japan`, `/USA`,
  each holding nothing but `cd_bios.rom` — and a scan counted every folder under a disc-based
  system as a game without looking inside it, so these were catalogued as three MegaCD "games"
  on a library that has none. A folder now has to actually contain a disc image to count.
- Favourites on Home were listed in whatever order they happened to be added in, rather than
  alphabetically — the order itself carries no information the way Recently played's does, so
  finding one on a list that has grown got harder for no reason as it grew.

### Added

- **An opt-in check for a newer release**, Settings → *Check for updates on GitHub* (off by
  default — the only network access in this project that is not something already asked for
  in the moment, like the scraper is). Runs once, briefly, a few seconds after starting; a
  newer version found shows next to the version number in the corner rather than as a
  separate notification.

## [0.1.5] - 2026-09-24

### Added

- **Several external drives are now supported properly**, end to end. A system's directory
  used to be baked into the database as an absolute path at scan time; a drive moving to a
  different `/media/usbN` after a reboot — which MiSTer does not promise will not happen —
  left it stale even though every individual game's own path re-resolved correctly around it,
  so box art (and, for anything not itself re-resolved live, launching) silently broke for
  that drive alone. A system's directory is now stored and resolved exactly the way a game's
  path already was: root id plus what is relative to it, re-resolved at load time rather than
  trusted as a fixed string. Verified on hardware against a real two-drive setup, including
  unmounting and remounting both volumes swapped with no reboot in between.
- **The ConsoleMode cache index is also multi-drive-safe now.** It previously resolved every
  cached path against `/media/usb0` unconditionally, so a second attached volume's games would
  get paths pointing at the first one and fail to launch. Each cache file is ConsoleMode's own
  record of one specific volume, named after that volume's filesystem serial or USB signature
  — nothing about the name says which mount point it belongs to, and trusting it would repeat
  the exact mistake the drive-resolution fix above exists to avoid. Each file is instead
  matched to a mount point by checking that a spread sample of the paths it records are
  actually there, the same principle applied twice.
- **A reusable error modal** — a centred, dismissible dialog for a failure the user needs to
  actually notice, as opposed to a passing status line in the bottom bar. Wired up first for a
  game that fails to start (drive not responding, disc image missing, no core for the system);
  meant to be reached for again the next time something needs the same treatment.
- **A default presentation, settable from Settings** — Grid, List, Boxart large, Boxart small
  or Compact, applied to Systems, Games and Favorites immediately and remembered afterwards.

### Fixed

- A root's fallback search (see 0.1.4) checked which mount points existed only once, at
  process construction — before a slower second drive had necessarily finished enumerating.
  It now re-scans immediately before that search runs, rather than trusting a snapshot that
  could be older than the drive it was looking for.

### Changed

- The database format bumped to account for the above (a system's directory is no longer an
  absolute path on disk). An existing database is detected as outdated and rebuilt rather than
  misread — expect one rescan after updating.

## [0.1.4] - 2026-09-23

### Fixed

- **Box art (and occasionally whole games) could silently point at the wrong drive for an
  entire session**, most visible as every tile under Systems and the Games tab showing no
  artwork at all while Home and Favorites looked fine. Root cause: `GameDatabase` remembers
  which mount point each drive was on by recording one game directory as a "probe" and
  checking it is still there. Right after boot, a USB drive that has not finished mounting
  yet looks exactly like a drive that is not there at all — and the fallback search this
  triggered would go looking for that same probe directory on *every* mount point, including
  `/media/fat`, where a not-yet-installed system's own empty scaffolding folder (created by
  Console Mode for every known core, whether or not anything lives there) could satisfy the
  same directory-exists check. A whole drive's worth of games would then silently, permanently
  resolve against `/media/fat` instead — right paths in the catalogue, wrong prefix put in
  front of them, for the rest of the session. Fixed two ways: the original recorded location
  now gets real time to finish mounting (up to ~12 s, paid only once, only by a root that
  genuinely is not ready yet) before anything looks elsewhere for it, and the fallback search
  itself now requires a candidate to actually have a handful of files in it, not just exist.
- `Image::scaledTo()` had no same-size fast path — asking for the size an image already is
  still ran the full per-pixel bilinear resample, measured on-device at ~34 ms for nothing.
  Getting the same pixels back now costs a copy instead.

### Added

- **A persistent, leveled log** at `/media/fat/mister-pat/logs/debug.log` (INFO / WARN /
  ERROR, timestamped, rotates itself at 512 KB) — startup info, library and database load
  results, root-drive resolution problems, scan and scraper progress and failures. Lives on
  the SD card rather than in `/tmp`, specifically so it survives the reboot that a boot-time
  bug is likely to be followed by. Nothing personally identifying is ever written to it —
  local file paths under your own game/artwork directories, nothing else — so a report can
  come with a copy of this file attached.
- **A startup splash** — briefly shows this project's own logo (embedded in the binary, not a
  loose asset file) with a progress bar, before anything touches a game drive. While it is up,
  every attached USB slot (`usb0`–`usb5`) gets a cheap, spaced-out directory read, which gives
  a slow-to-enumerate drive a head start on being ready by the time the real work begins.
- **A second, smaller artwork variant** (`<name>-sm.jpg`, longest edge 300px) written by the
  scraper alongside the existing full-size copy, generated from the same single download.
  Every presentation except Boxart large and the List view's detail panel — which is most of
  the time a tile is actually on screen — decodes a third of the pixels for it. Already-scraped
  libraries get the small copy filled in locally, from the full-size file already on disk, no
  network access needed.

### Changed

- **Opening a system or the Games tab no longer resolves artwork for anything but what is
  about to be drawn.** Every entry starts as a stub — path and display name, no `stat()` calls
  — built for the whole 10,500-game library in one go, in a handful of milliseconds. The
  expensive part (finding the actual box art and background files, up to four `stat()` calls
  each) now happens per tile, the moment it is about to be rendered, with a small time budget
  per frame so a letter jump across a library that has never scrolled there before still
  cannot turn into a hitch.



### Added

- A shared `LoadingIndicator` — title, progress bar, status/count line, a moving dot so a big
  directory never looks stuck — now used everywhere a wait is unavoidable: the database scan,
  the box art scraper, opening a large system, and the "Games" tab. One look instead of a
  different ad-hoc message per screen.

### Changed

- **Opening a system or the "Games" tab no longer blocks.** Resolving a game's artwork paths
  costs real `stat()` calls — thousands of them for a big system, tens of thousands for the
  whole library at once — and doing all of it before the first frame could render is what made
  opening NES (2,882 games) or Mega Drive (976) look like a hang. It now happens a slice at a
  time across frames, the same way image decoding already did.
- **"Games" reveals entries as they resolve, already in the right order**, rather than showing
  a loading screen until every system has been merged and sorted. The display name a path will
  get costs no I/O — see `Library::nameFor` — so the whole list can be put in its final order
  up front, cheaply, before any of the expensive work starts. The header's count reflects the
  final total immediately too, instead of climbing as more of the list resolves.

### Fixed

- The loading indicator's moving dot was pinned to the bottom of its drawing area, which
  collided with the count line whenever a screen (Systems, Games) didn't also have a status
  line above it. It is now placed a fixed distance below whatever text was drawn last.
- `SystemsScreen`'s new loading panel never cleared the canvas before drawing over it — each
  frame's text and dot painted on top of the last instead of replacing it, smearing into an
  unreadable mess while a scan was in progress.

## [0.1.2] - 2026-09-23

### Fixed

- **CD-based systems could not load a disc at all** — PlayStation, Saturn, Mega CD,
  TurboGrafx-16 CD and Neo Geo CD. The table that picks the MGL disk-slot type for these
  systems was compared against the system name case-sensitively (`"PLAYSTATION"` against the
  actual `"PlayStation"`), so it silently never matched; every one of them fell back to the
  generic ROM file slot instead. The core would start and even boot its BIOS, but never
  received the disc as a mount event, so nothing loaded. The comparison is case-insensitive
  now, and `"Sega CD"` was corrected to this project's own `"Mega CD"` naming while in there.
- Returning from a detail view (or any other full redraw) could leave the Systems or Home tab
  blank, or showing only a partial, stale set of tiles. Both screens skip their own repaint
  when nothing they track has changed, as an optimisation — but neither knew the app had
  already wiped the canvas out from under them for a reason of its own. They are told now.
- A failed artwork decode was cached as failed forever. A drive that had not finished
  settling right after boot could turn real, readable box art into a permanent blank for the
  rest of the session; failures are retried after a few seconds instead.
- Launching a disc-based game could silently hand the core a folder instead of the actual
  disc image if the drive briefly did not respond at the exact moment of launch — most likely
  right after opening a large system's list, itself a burst of reads. It now retries for a
  few seconds and fails with a visible message rather than starting a core with nothing
  behind it.

## [0.1.1] - 2026-09-23

### Changed

- Console Mode is no longer required for anything. The typeface was a one-time manual download
  under its original license restrictions; see the installation instructions. The built-in
  fallback typeface is used until the external font files are installed.
- Removed a font fallback path that pointed at a desktop-Linux location never actually present
  on the MiSTer. The one guaranteed fallback is now clearly the built-in bitmap typeface,
  which needs no file at all.
- `docs/INSTALL.md` and `README.md` brought back in line with the above, and with the box art
  scraper being the GUI's own rather than Console Mode's.

## [0.1.0] - 2026-09-22

### Added

- Initial public release: a tiled, box-art-first frontend for the MiSTer FPGA, written in
  plain C++ for the device's own Linux side.
- Its own game database — a scan builds a catalogue of systems and a per-system game index,
  so opening a console afterwards reads one small file and nothing else.
- Its own box art scraper, from Settings, pulling from the libretro thumbnail server.
- Five presentations per system (list, large/small box art, grid, compact), with letter-jump
  navigation on the shoulder buttons.
- A Home screen with recently played and favourites.
- *Manage systems*, in Settings — hide the systems you do not use, or hide the Games tab
  entirely for a library large enough that browsing it flat stops being useful.
- Console icons for systems without their own art.
- Boots straight into the GUI via a small patch to the MiSTer main binary, which also teaches
  it to recognise a DVI-only display even when the video mode is pinned in the INI.
