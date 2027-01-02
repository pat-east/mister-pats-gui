# Box Art Scraping

## Status

This analysis is based on **1,538 entries** from the earlier MiSTer file
`scrape-misses.txt`, dated September 30, 2026. Each ROM revision counts as a separate
entry. It analyzes the missing matches from that run; it is not a success rate for the
entire game library.

| Stage | Matches in the Libretro box art index | Excluded system files | Still unmatched |
| --- | ---: | ---: | ---: |
| Round 1 | 93 | 51 | 1,394 |
| Round 10 | 493 | 51 | 994 |
| Round 11 | 521 | 51 | 966 |
| Round 12 | 530 | 51 | 957 |
| Round 13 | **541** | **51** | **946** |

The last three rounds added **48 matches**. Of the total, 451 matches are for Game Boy
Advance and four are for Arcade. The largest remaining groups are Game Boy Advance
(376), Arcade (238), and NES (82).

## How the scraper works

For each supported system, the scraper downloads the `Named_Boxarts` directory index
from `thumbnails.libretro.com` and keeps the names in the cache database on the MiSTer
(`mister-pat/db/cache.db`, [DATABASE.md](DATABASE.md), section 3). It matches local game titles against the image
names listed in that index. Arcade titles are first checked for an exact match,
including their revision.

Among other things, the matching rules account for regional titles, trailing articles
such as `Legend of Zelda, The`, unambiguous subtitles, GBA Video episodes, Famicom
Mini volume numbers, and variations in series names. The last three rounds added
handling for omitted `Disney's` in GBA titles, long subtitles that can be matched
unambiguously, and series names between a main title and subtitle. Ambiguous matches
such as `Pirates of the Caribbean` are deliberately left unresolved.

In 0.4.0, **Settings → Prepare box art** also prepares existing local covers. A matched
download is decoded once and stored beside the game as `<Title>.jpg`, `<Title>-sm.jpg`,
and five view-sized BMPs. Existing JPEG or PNG covers can be converted to the same BMPs
without downloading them again. Each BMP keeps the cover's aspect ratio within these
1080p bounds:

| View | Filename suffix | Maximum size |
| --- | --- | ---: |
| Home | `-home.bmp` | 178×178 px |
| Games Grid | `-grid.bmp` | 245×245 px |
| Games Boxart small | `-small.bmp` | 128×128 px |
| Games List detail | `-detail.bmp` | 689×624 px |
| Arcade | `-arcade.bmp` | 148×148 px |

The GUI prefers the matching BMP and falls back to an existing JPEG or PNG if that BMP is
absent. The uncompressed variants can use up to about 1.7 MB per cover; keeping the JPEGs
supports older installations and covers without prepared variants. Background images remain
JPEG/PNG. Arcade still fetches covers only, without background screenshots.

## GitHub fallback

`thumbnails.libretro.com` stopped listing and serving its files on 2026-11-22 (404 for every
platform path). libretro keeps the same sets as GitHub repositories (`libretro-thumbnails/<platform>`,
spaces as `_`). When the thumbnail server cannot give a platform's list, the scraper fetches the
repository's file list with one GitHub API call, keeps the names in the cache database, and downloads the covers from `raw.githubusercontent.com`. After the first
failure in a run, the remaining systems skip the thumbnail server. Without a GitHub login the API
allows 60 calls an hour; one per platform, cached, is well within that. A repository too large for
one API answer would give a partial list. When no source can be reached for a system, the result
line says `No cover list for N systems (offline?)` instead of reporting nothing found.

## When libretro has no cover (0.9.15)

libretro does not have every cover. Examples checked on 2026-12-10 against its public index: *Einhander* (PlayStation) is not there at all, and for the
Saturn there are only *Gokujou Parodius Da!* and *Jikkyou Oshaberi Parodius*, not *Parodius - Non-Sense Fantasy*; many Arcade titles are missing too. So
**Prepare box art** (and the box art that comes with a disc backup) goes on to other sources, in this order, each only when it is set up:

1. **libretro** (as before; no account).
2. **TheGamesDB**, when an API key is saved (Settings -> Game data -> TheGamesDB -> API key). The front cover of the entry whose title, or alternate
   title, is the game's on the system's own platform, compared without case, punctuation or accents (`Parodius - Non-Sense Fantasy` finds
   `Parodius: Non-Sense Fantasy`); a similar title is never taken. A `(USA)`, `(Europe)` or `(Japan)` in the name prefers an entry of that region. Two API calls per title
   (one search, one image list) plus one per system and session for the platform id; the picture itself comes from TheGamesDB's CDN and costs no call.
   The allowance TheGamesDB reports is watched: with fewer than 50 calls left the run stops asking and says so in the log.
3. **ScreenScraper.fr**, when its switch is on and your account and the developer login are set up (the same as for the video previews). The `box-2D` picture
   of the game, the region of Settings -> Game data -> ScreenScraper.fr -> Default region first, then world, then any. Found by title and system; for
   **Arcade** by the ROM's zip name from the .mra (`jeuInfos` with the system "Arcade", id 75), because an .mra's name is not a game title. It goes through
   the same service as the videos, so the same rules hold: one request at a time, 1.3 s apart, no automatic retries, a pause after 429 / 430 / 431 / 401 /
   423, and the run leaves ScreenScraper out for the rest of the job after any failure.

A numbered title that libretro writes in Roman numerals and with a subtitle (*Teenage Mutant Ninja Turtles 4* -> *... IV - Turtles in Time*) is found when only one title
continues it, and *The Legend of Zelda a Link to the Past* finds *Legend of Zelda, The - A Link to the Past*. Beta covers (`(Beta 1)`, `(Proto ...)`) never win over the plain release.

**The loose match (0.9.20).** After the exact ways, `LibretroIndex::matchLoose` compares titles by a looser key: articles, "and", "in" and the brackets are left out, II, III and IV
are 2, 3 and 4. A catalog title is also known without the licence holder in front ("Sid Meier's Civilization", "Disney's ..."), without its subtitle ("Spawn" for
"Todd McFarlane's Spawn - The Video Game") and without a short label before the first " - " ("P.O.W. - ..."); a ROM tagged "(Datach)" is also tried as "Datach - ...". A cover is taken
only when exactly one title of the ROM's region has the key and it is no special edition; when the catalog has none in that region, the best region of the titles that are one game
wins. A spelling slip of up to two letters in a title of 20 letters or more is overlooked when a single key is that near and the numbers are the same. "Mega Man" and "Rockman" count as
one name. Arcade is excluded, except for that last rule: its names carry the ROM revision, see ARCADE.md.

**Other names from LaunchBox (0.9.20).** Game info with LaunchBox also writes `game-info-launchbox/<System>.names.tsv`, one line per game with its other Latin-script names. When a ROM
title finds nothing in libretro, each other name of the game (with the ROM's own brackets, so the region still counts) is looked up in the same list before TheGamesDB and ScreenScraper
are asked. Missing box art shows a tip to run Game info while these files are missing.

**Retry.** "Try again" asks TheGamesDB and ScreenScraper again only about games they answered more than twelve hours ago (`MediaScraper::kRetryAfterSeconds`); otherwise a repeated
retry would wait through every game at ScreenScraper's pace. TheGamesDB is left out for the rest of a run after its limit or after five unanswered requests in a row.

When a system's own set has no cover for a game, the lookup asks a **sibling system's** set before the other sources: Super Nintendo -> NES, Mega Drive -> Master System,
Game Gear -> Master System, Game Boy Color -> Game Boy (`LibretroIndex::fallbackPlatformFor`). The same title rules apply; the list is opened only for the first game that needs it.

Built-in exceptions (Super Nintendo): *Super Star Wars A New Hope* uses *Super Star Wars*, *Yoshi Island* uses *Super Mario World 2 - Yoshi's Island*.

One title has a built-in exception: *Parodius - Non-Sense Fantasy* (Super Nintendo) is filed by libretro as *Parodius (Europe)*, so the lookup maps it there.

libretro keeps some pictures as **aliases** (a symlink on its GitHub mirror, e.g. *Axelay (USA) (Sample)* to *Axelay (USA)*). The raw server answers a link with the text of its
target, not a picture; the scraper recognises that and asks for the target, so such a game gets its cover. A game that shows as a group in Home and Favorites uses the covers of
its other versions when the first version has none.

Nothing is asked in the background and nothing when a game's options open: only in a box art run the user started (or the one a disc backup starts for
its game), and when a game is tried again from the list below. A source that had nothing for a game is **not asked again for 30 days** (so a second
run costs no allowance), unless the game is tried again from the list.

The **result** of a box art run is a short list of rows: covers downloaded (and how many of them came from TheGamesDB or ScreenScraper), backgrounds downloaded, already there, not found.
**Y** on it opens the list below.

**Missing box art** (Settings -> Library) lists the games none of the sources had a cover for, with their system. **A** tries one game again, **Start**
tries all of them again; that is the box art job over just those games (the same progress and result pages), and it asks the other sources again even
inside the 30 days. A game that got its cover leaves the list. The list is kept in the cache database (system, title, path, and
when each source was asked); `logs/scrape-misses.txt` lists those of the last run.

Not checked against the live services (they need your own key and account): the ScreenScraper system id of Arcade (75) and the `box-2D` /
`mediaJeu.php` request. The TheGamesDB answers are read as in the disc and screenshot lookups, and the parts that need no network are tested
(`tests/boxart_fallback_test.cpp`).

## Choosing a different box art (0.10.6)

The detail panel of a game (Select) has a row **Set different box art**, the topmost of the rows above Play (Achievements sits between it and Play). It is shown when at least one source can
be asked for the game's system: libretro has a cover set for it, or TheGamesDB has a key and a platform for it, or the ScreenScraper.fr switch is on with an
account. A opens the picker in place of the panel: a spinner and the names of the sources while they answer, then the covers side by side, each with its
source and what tells it apart (the region, the revision, the entry's title). Left / Right / Up / Down move, A saves the focused cover, B goes back and
changes nothing. When a source answers with nothing or with an error, its line says so under the covers ("TheGamesDB refused the request ..."); with no cover at all the picker lists every source's answer and A offers **Try again**. While the chosen cover is downloaded the spinner turns again; then the picker closes and the panel shows the new cover.

What is asked, and only now (never in the background, nothing when the options open; the 30-day list of titles without a cover is not touched, except that a game
with a cover of its own is taken off it):

- **libretro:** every entry of the system's `Named_Boxarts` list that is the same title (`LibretroIndex::matchAll`: the exact match, the usual match, then every entry with
  the same normalised title, USA first), up to 10, from the cover list already on the card (downloaded once per system, as for the box art run). When the system's
  own list has none, the sibling system's list is used. Each picture is downloaded in full and kept in `/tmp` until the picker closes.
- **TheGamesDB** (API key): the same search as the box art run, but every front cover of the matching entries (up to 8), their thumbnails for the grid; the original is
  fetched only for the chosen one. Two API calls, counted against the monthly allowance as always.
- **ScreenScraper** (switch on, account set up): one request finds the game and lists the regions that have a front cover (`box-2D`); then up to four regions
  (the Default region first, then world, USA, Europe, Japan) are downloaded one request at a time, at the service's own pace (1.3 s apart, no retries, a pause after
  429 / 430 / 431 / 401 / 423). Covers appear as they arrive. Arcade games are found by the ROM's zip name, as in the run.

Saving writes exactly what the box art run writes, over the old cover: `<Name>.jpg`, `<Name>-sm.jpg` and the five view BMPs (`MediaScraper::storeCover`), next to the game
in its `media` folder, or on the SD card when **Save covers on the SD card** is on. A later run of **Prepare box art** with "overwrite" off keeps it, as it keeps every cover that is there. LaunchBox is not a source yet: the Game
info import keeps no image names from its archive.

**From a picture of your own (API).** `PUT /api/v1/games/{uid}/artworks/boxart` with a PNG or JPEG (4 MB at most) as the raw body replaces a game's box art with it: the service
stages the bytes in its state directory and asks the GUI (`boxart.set`), which decodes, shrinks and writes the same files as above
(`BoxartChooser::storeFile`) and refreshes the screens. Needs Allow control, refused in Kiosk mode. The MCP tool `prepare_boxart_upload` checks the game and returns
the `curl` command, since file bytes do not pass through a conversation.

## Directory index

exFAT finds a file by scanning its directory entry by entry, so a lookup costs time in proportion
to the folder's size. On a MiSTer, looking up one name that does not exist took about 79 ms in a
Game Boy Advance `media` folder (about 17,000 files) and about 17 ms in the Nintendo 64 folder
(about 2,000 files). The image loader tries several names per cover (`-home.bmp`, `-sm.jpg`,
`.jpg`, `.png`), so a cover without a prepared BMP cost several of those scans.

To avoid it, the GUI reads the file names of every system's box-art folders into memory once
(`ArtworkIndex`) and asks that list before it touches the file system. A versioned copy is also
kept in the cache database:

- **At startup:** the GUI reads the saved index. If it is missing, malformed, too large, or from
  an unsupported format, the GUI uses the existing directory scan while the splash screen is up
  and saves the resulting index for the next launch.
- **After a library reload:** **Settings → Reload saved game list** rebuilds the index in the
  background and saves it for the next launch. This reloads the saved game database;
  it does not search drives for games. Run it after adding or removing box-art files outside the
  GUI, or after preparing artwork, to refresh the saved index.
- **Gentle on storage:** a rebuild reads directories one after another with a 50 ms pause after
  each; only names are read, not image contents. The index is written once after the rebuild
  completes, in one transaction, so an interrupted write leaves the previous index intact. Playing or browsing causes no further directory scans for names the index answers.
- **How it is used:** a name that is in the list is opened directly; a name that is not is
  skipped without asking the file system. A folder that is not in the list, or a name with
  non-ASCII characters, is asked the old way, so nothing becomes unavailable because of the
  index.
- **Case:** exFAT ignores case, so names are compared in lower case.
- **Bounds:** at most 300,000 names (a few tens of MB at the very most; a library with 100,000
  covers needs a fraction of that). Folders beyond the limit stay unindexed.
- **Freshness:** the scraper and **Prepare box art** add the files they write to the current
  in-memory index. The persistent copy is refreshed after the next library reload. Files copied to
  the drive by other means also appear after that reload.
- The log shows the cost: `artwork index: directories=… names=… elapsed-ms=…`.

## Boxart fade-in and cache

Newly loaded covers in Home's recent/favorite rows and the Games grid use the existing three-phase
pixel reveal. Unfocused covers show a fixed 50% pixel pattern first, wait 20 ms, reveal another
25%, wait 20 ms, then reveal the final 25%. The patterns are predefined; runtime random pixel
selection is not used. A focused cover appears immediately. This display effect does not change
the stored image or artwork preparation formats.

The image cache treats a successfully loaded fallback (for example, JPEG/PNG when the preferred
view-sized BMP is missing) as a successful result. It does not periodically decode that fallback
again while waiting for the preferred file to appear. Explicit artwork invalidation, such as
after scraping new art for a game, still allows the image to be loaded again. This avoids
replacing an already displayed image and restarting its reveal while the screen is idle.

**Settings → Prepare box art** offers a choice of system before it starts: *All systems* or one
system that has games and a cover set online (Left/Right, sorted by name). With one system chosen,
only its games are checked, which is what makes a targeted run for a single console quick.

The scraper processes one game per frame. Stopping it leaves completed artwork in place;
another run fills gaps. System files and BIOS entries are excluded. Unmatched titles are
written to `/media/fat/mister-pat/logs/scrape-misses.txt`.

Its ETA is an approximate completion **clock time**: elapsed time since the run began,
multiplied by `(total games - processed games) / processed games`. It includes download,
conversion, index preparation and frame pacing. It can move when later systems require
different amounts of work. The displayed time uses the MiSTer's system time zone.

## Results and device verification

An **index match** means only that the server lists a matching image name. The analysis
did not download or decode the image files. A 0.4.0 preparation run over 11,502 entries
has since completed on the MiSTer. Its fetched/prepared/skipped/missing totals were not
recorded here, so the table above still describes only the older audit snapshot. The
revised ETA was deployed after that run and has not been checked against a later full run.
For titles with
multiple regional versions, the current index often prefers a US cover even when the
ROM is from another region.

The local audit tool is at [tools/dev/scrape_misses_audit.cpp](../tools/dev/scrape_misses_audit.cpp).
It reads a `scrape-misses.txt` file from the MiSTer and writes its detailed results to a
local report directory, which is excluded from version control.
