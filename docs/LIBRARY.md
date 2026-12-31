# How the game library is read

This page says which folder layouts the game scan understands. It is the reference for
Settings → Library → Build game list. The code is in `src/device/LibraryScan.cpp` (the scan),
`src/device/SystemCatalog.cpp` (which folders are systems) and `src/device/DiscFolders.h`
(which folders of a disc system are games). Arcade is read from the `.mra` files and is not
covered here (see [ARCADE.md](ARCADE.md)).

## Where systems are looked for

On every drive (the SD card and USB), the scan opens `<drive>/games/` and `<drive>/` and takes
every folder there as a system, when a core for that name is known. Names are matched without
regard to case or punctuation, so `PSX`, `psx` and `PlayStation` find the same core. A folder
that starts with `.`, `_` or `$` is no system. If the same system exists twice (for example a
stray empty folder on the SD card and the real one on a USB drive), the one with more entries
wins (more games, not more files). Two folder names are read as another system: `Genesis` is the
Mega Drive, and the `Amiga` folder belongs to the Minimig core, whose name does not match.

Everything below describes what happens inside one system folder, `<drive>/games/<System>/`.

## What is never a game

- Folders named `media`, `artwork`, `boxart`, `images`, `covers`, `screenshots`, `video`,
  `videos`, `manuals`, `saves`, `savestates`, `cheats`, `config`, `palettes` and `docs`, and
  the system folders of Windows (`System Volume Information`, `$RECYCLE.BIN`, `FOUND.000`).
  They are skipped at every level.
- Files and folders that start with a dot.
- BIOS, boot and test files that the cores keep beside the games (a list per system in
  `SystemCatalog.cpp`, for example `cd_bios`, `boot` and `uni-bios`), and files whose extension
  is not one of the system's game extensions.
- A `.zip` is a game on every system.

## Cartridge and computer systems

A game is a file with one of the system's extensions. The scan reads the system folder and the
folders directly inside it, **one level**:

| Layout | Result |
| --- | --- |
| `SNES/Game.sfc` | one game |
| `SNES/A/Game.sfc` (sorted by letter, region, genre ...) | one game |
| `SNES/NTSC/Game.sfc`, `SNES/PAL/Game.sfc` | two games |
| `SNES/NTSC/A/Game.sfc` | not found |

By default the scan follows folders one level deep, because a recursive walk over a large
drive is the access pattern the scan avoids. A collection sorted into folders within folders
(category, then letter range) needs more: the last step of **Settings -> Library -> Build the game list**
asks how deep to search (1, 2, 3, 5, 8 or 13 folder levels below a system's folder, the cursor on 3).
The walk happens only during that scan, never while browsing. The disc systems always read at least
three levels. A scan started any other way (the API, the first-run guide) reads one level.

On the computer systems the disks of one game are one game when their names differ only in the trailing
tags: "Game (USA) (Disk 1).d64", "Game (USA) (Disk 2).d64" and "Game (Europe) (Side A).d64" are grouped like
the regions of a ROM (switch: Organize game-versions). Game options list them as **Floppies**
("USA, Disk 1", "USA, Disk 2, Data"), in numeric order, and the one you pick is inserted into the first
drive. The C64 core shows the DolphinDOS prompt after the start and loads nothing by itself; the switch **Load and run automatically** (Settings -> Cores -> Core - Commodore 64, Off by default) types `LOAD"*",8,1` and `RUN` about 7 seconds after the
start, on the virtual keyboard of the API (`mister-gui --type-keys`, a helper process). TOSEC names (`Game (1985)(Publisher)(Disk 1 of 3 Side A)[cr Group].d64`) are read the same way: year,
publisher and dump tags are left out, `[save disk ...]` becomes the version "Save disk". The floppy to start is
preselected, and a plain start takes it: a disk named "Boot", else disk 1 (or file 1), else side A; a save disk
never. A folder below the system's folder that holds several disk, tape or program files (`.d64`, `.adf`, `.dsk`, `.tap`, `.p` ...) of
one title is one game named like the folder, so the folder says which files belong together and the names can be anything; the
title test is the one above (tags, year, publisher and disk left out). A folder of different titles only sorts, and its files stay
games of their own. This follows the Organize game-versions switch. Names without a disk, side or save marker (a `_a` suffix)
outside such a folder stay separate games.

### DOS games (PC (486))

A DOS game is a launcher, not a file in `games/AO486`. The DOS collections of [0mhz.net](https://0mhz.net) ship each game as
a zip with this layout, which is unpacked into the root of the SD card:

```
_DOS Games/Super Cars International.mgl
config/AO486.CFG
games/ao486/media/super cars international/super cars international.vhd
```

The scan reads every `.mgl` in the menu folders of every drive (`_DOS Games`, and any other folder whose name starts with `_`, such as
`_Win 3.1 Games`, except `_Arcade`, `_Computer`, `_Console` and `_Utility`) and up to two folders below them. It keeps the ones whose
`<rbf>` is the ao486 core and that name at least one file. Each is
one game of **PC (486)**, named like the file. It is started as it is: MiSTer loads the `.mgl`, which names the core, the hard
disk image and the reset. Other `.mgl` files in the folder and the drivers in `games/AO486/drv` are no games.

## Disc systems

PlayStation, Saturn, Mega CD, PC Engine CD, 3DO, CD-i, Neo Geo CD and every other system whose
games are `.cue`, `.chd` or `.iso`. A game is a folder holding a disc image, or a single image file. The rules
(from `DiscFolders.h`) apply to every folder directly inside the system folder and follow
folders down to **three levels**:

1. A folder with disc images of **one title** is that game. A title may have several discs:
   `Game (Disc 1).cue` and `Game (Disc 2).cue` are one title. The same image in two formats
   (`Game.cue` and `Game.chd`) is one title, too.
2. A folder with disc images of **several titles** only sorts. Each image is a game. Folders
   inside it are read the same way.
3. A folder without images but with **folders named like discs** (`Disc 1`, `CD2`, `Game (Disc 2)`)
   is one game, the multi-disc set.
4. A folder without images and with **exactly one** folder below it that holds a game is that
   game. This is a download unpacked into a folder of the same name.
5. A folder without images and with several folders that do not look like discs only sorts.
   Each folder below it is read the same way.
6. A folder that holds nothing of this, such as a BIOS folder, is no game.

A disc marker is `Disc`, `Disk` or `CD` followed by a number, with an optional `of N`, in
brackets, parentheses or after a dash. A name that merely ends in those letters and a number
(`Abcd 2`) is not a disc.

### Layouts

| # | Layout | Result |
| --- | --- | --- |
| 1 | `<System>/<game>.<ext>` | one game |
| 2 | `<System>/<game>/<something>.<ext>` | one game, named after the folder |
| 3 | `<System>/<game>/<something>.cue` with `.bin` files | one game, named after the folder |
| 4 | `<System>/<game>/<game> (Disc 1).cue`, `(Disc 2).cue` | one game |
| 5 | `<System>/<game>/Disc 1/x.cue`, `Disc 2/y.cue` | one game |
| 6 | `<System>/<game> (CD 1)/x.cue`, `<game> (CD 2)/y.cue` side by side | one game, each disc a choice, when Organize game-versions is on |
| 7 | `<System>/<region>/<game>/x.cue` (`PAL`, `NTSC`, `NTSC-J`, `NTSC-US`) | one game per `<game>` folder |
| 8 | `<System>/<game>/<region>/x.cue` | one game named after `<game>`, the regions are its versions |
| 9 | `<System>/<region>/<game>.<ext>` (loose images) | one game per image |
| 10 | `<System>/<letter>/<region>/<game>/x.cue` | one game per `<game>` folder |
| 11 | `<System>/<game>/<game>/<game>.cue` (unpacked download) | one game, the inner folder |
| 12 | `<System>/<game>/<game>.cue` and `<game> (Rev 1).cue` | two games (two titles) |

### Known limits

- **Layout 6, discs as sibling folders.** `Game (CD 1)` and `Game (CD 2)` are grouped by the
  trailing tag in parentheses, like any other version ([GAME-VERSIONS.md](GAME-VERSIONS.md)), and
  the game's details list them as discs. Without parentheses (`Game CD1`, `Game - Disc 2`) or with
  Organize game-versions off they are separate games.
- **A multi-disc game whose disc folders have unusual names** (`Disc A`, `Bonus`) is split into
  several games, because the folders do not look like discs.
- **`.m3u` playlists** are not read. They would say that several images belong together.
- **Regions in file names** (`Game (USA).chd`, `Game (Europe).chd`) are separate files and
  separate entries; whether they are grouped as versions is up to Organize game-versions
  ([GAME-VERSIONS.md](GAME-VERSIONS.md)).
- Depth: a disc game below more than three levels is not found, unless the scan was started with a deeper search (see above).

## Regions as versions

A folder named after a region (`PAL`, `NTSC`, `NTSC-U`, `NTSC-US`, `NTSC-J`, `NTSC-JP`, `NTSC-C`,
`NTSC-K`, `USA`, `US`, `Europe`, `EU`, `Japan`, `JP`, `World`, `Korea`, `Asia`, `Australia`,
`Brazil`) directly inside a game folder of a disc system is named `<game> (<region>)`. The grouping
of versions then makes one game of them, and a start asks which region to play
([GAME-VERSIONS.md](GAME-VERSIONS.md)). A game with only one region folder is one entry without a
choice. A region folder straight in the system folder (`PSX/PAL/`) is a place to sort games and
keeps its own name when it is the game itself. Cartridge systems are not renamed.

## Names

The name of a game is the name of its folder, or the name of its file without the extension. A
dot in a folder name belongs to the name (`Capcom vs. SNK`). Entries are sorted by name without
regard to case. Two games with the same name in different folders are both listed.

## Checks

`tests/disc_folders_test.cpp` builds the folder layouts above in a temporary directory and checks
which entries the rules return: `make -C tests run`.
