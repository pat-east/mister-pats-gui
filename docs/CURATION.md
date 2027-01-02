# Game curation: corrections that stay (Issue #12)

**Status:** rename, merge and split are built (API and MCP, 0.10.21); the rest is plan ([checklist](#curation-checklist)). Owner decisions 2026-12-27:

- **The database is the primary source.** Every game of the library has a row; the scan keeps the inventory in the database, and the flat files go away ([DATABASE.md](DATABASE.md)).
- **Curation is API first**, with the MCP server as the main way to use it. The controller GUI only shows the result.
  The graphical way is the [companion app](https://github.com/pat-east/mister-pats-gui-companion), a client of the same API (part 5).
- **No blobs in the database.** Pictures, artwork and videos stay files; the database holds text, numbers and paths.
- **No SQL in the application.** All access goes through the ORM layer (DATABASE.md, rule 12).

The feedback on Issue #12 (2026-12-28) is worked into this page; [part 10](#10-feedback-on-issue-12) says point by point what became of it.

What is built and what is open is in the [curation checklist](#curation-checklist). This page has six parts:

1. [Outline of the requirements](#1-outline-of-the-requirements)
2. [Technical basis](#2-technical-basis)
3. [Data model and database schema](#3-data-model-and-database-schema)
4. [Requirements in detail](#4-requirements-in-detail)
5. [Operation](#5-operation)
6. [MCP use cases](#6-mcp-use-cases)

The milestones and their progress are in [MILESTONES.md](MILESTONES.md). Then the [stages](#7-stages), the [checklist against the issue](#8-checklist-against-the-issue) and the [open decisions](#9-open-decisions).

---

## Curation checklist

State on 2026-12-31: GUI 0.11.0, companion 1.0.0 (not released yet). ✅ built, ◐ partly built, ☐ open, – nothing to do. API first: the API (with its tests and `openapi.yaml`) is built here, the MCP tool is a face on it, the screens belong to the companion app, which gets written instructions per use case. The GUI only shows the result. Tick a cell when it is built; a use case is done when its row has no ☐. The `H` numbers are the pitfalls below the table.

**Basis, needed by the announced cases**

| Use case | GUI | API | MCP | Companion | Hints |
|---|---|---|---|---|---|
| B1: lists, search and ids follow the database entry, not the file name (MILESTONES 3.4) | ✅ | ✅ | – | – | H1, H2; screensaver and attract mode still take names from the files |
| B2: read one entry with its files, names and `rev` | – | ✅ `GET /library/curation/{entryId}`; `entryId` in game lists and details | ✅ `get_game_curation` | ✅ Title, versions and game info | H2, H3 |
| B3: log of changes, undo | – | ✅ `…/edits`, `…/edits/{batchId}/undo` | ✅ `list_edits`, `undo_changes` | ✅ history and undo | H4 |

**Announced**

| Use case | GUI | API | MCP | Companion | Hints |
|---|---|---|---|---|---|
| U8: **rename** a game (its title, not its file) | ✅ | ✅ `PATCH /library/curation/{entryId}` `{"name"}`, `null` resets; no bulk call | ✅ `set_game_fields` (name) | ✅ change title, use the original | H5, H6, H7, H14 |
| U11, U19: **split** an entry into two games (*Centipede* and its ROM hack) | ✅ | ✅ `POST …/{entryId}/split` `{"fileIds", "name", "dryRun"}` | ✅ `split_game` | ✅ pick the files, preview | H3, H8, H10, H11, H13, H14, H15 |
| U11: **merge** two games into one (*SimCity* and *Sim City*; test with SNES, ROM and MSU-1 pack) | ✅ | ✅ `POST …/{baseId}/merge` `{"add", "dryRun"}` | ✅ `merge_games` | ✅ add another game, preview | H3, H8, H9, H11, H12, H14, H15 |

**Further**

| Use case | GUI | API | MCP | Companion | Hints |
|---|---|---|---|---|---|
| U3: lost files, `locate` | – | ✅ | ✅ `list_lost_games`, `list_locate_targets`, `locate_game` | ✅ Lost games | |
| U17, part of U9: the right entry of **ScreenScraper** by platform and game number | ✅ preview, box art run and picker use it | ✅ `PUT`/`DELETE …/{entryId}/refs/screenscraper` | ✅ `set_game_reference`, `remove_game_reference` | ✅ paste the page's address; change, remove | 0.11.0; fetched when the game is next looked at; an existing cover stays |
| R3, U16: **fetch one game's data now**, ScreenScraper (request of the companion, 2026-12-31) | ✅ | ✅ `POST`/`GET …/{entryId}/refresh` | ✅ `refresh_game`, `get_game_refresh` | ✅ Fetch now, replace the cover | 0.11.0; `_vnext/companion-refresh.md`; not tried on a device |
| U9, U17 rest: search a source, name the right game, "not there" (ScreenScraper, TheGamesDB) | ✅ preview, box art and screenshots use the reference | ✅ `POST`/`GET …/{entryId}/matches`, `…/refs/{source}`; `…/refresh` asks ScreenScraper only | ✅ `identify_game`, `get_game_matches`, `set_game_reference` | ☐ | 0.11.1, not tried on a device; LaunchBox and libretro have no reference; a cover on the card stays |
| U10: the version that starts | ✅ region order and the version picker | ✅ `PATCH …/{entryId}` `{"preferredFile"}`, `null` takes it away | ✅ `set_preferred_version` | ✅ Start by default, No preference | the last explicit choice wins, on the MiSTer or over the API; MSU-1 first; `_vnext/companion-preferred-version.md` |
| U12: export and import of the corrections | – | ☐ `…/export`, `…/import` | ☐ `export_curation`, `import_curation` | ☐ | H11 |
| U13: order of the sources | ✅ Settings, Game data, Data sources | ✅ `GET /library/sources`, `PUT …/sources/order` | ✅ `list_sources`, `set_source_order` | ☐ | 12.3; 0.11.1, not tried on a device |
| U14: region and language | ✅ Settings, Game data | ✅ `regionOrder`, `descriptionLanguage`, `picturesFollow` in `/gui/settings` | ✅ through `update_gui_settings` | ◐ Default region only | 12.4; changes the whole library |
| U15: system names of the region | ✅ | ✅ `name` and `names` of `GET /systems`, `systemName` everywhere | ✅ `list_systems` | ☐ | `sys_key` and folders stay |
| U16: fetch one kind of data for one game | – | ✅ `…/refresh` with `data` | ✅ `refresh_game` | ◐ Fetch now takes all four kinds | ScreenScraper only |
| U18: files shown as what they are (disc, character disk) | ☐ labels in the version list | ☐ `PATCH …/files/{fileId}` | ☐ `set_game_file` | ☐ | two packs with one ROM need labels |
| U20: another cover or screenshot | ◐ box art picker | ◐ box art upload; no candidates, no screenshots | ◐ `set_game_boxart` | ◐ covers | a chosen picture is never replaced by a run |
| U21: not a game, hidden | ◐ the scan leaves out save memory | ☐ `kind`, `hidden` | ☐ `set_game_visibility` | ☐ | the file is never touched |
| U22: blacklist of folders, per system (Issue #20) | ✅ lists, counts, search, random, box art leave them out; no choice of its own for now | ✅ `GET /library/hidden-folders`, `GET/PUT …/{systemId}` | ✅ `list_hidden_folders`, `list_system_folders`, `set_hidden_folders` | ☐ | 12.2; 0.11.1, not tried on a device; nothing on the card changes |
| U23: playlists of a system, import (Issue #19) | ☐ | ☐ | ☐ | ☐ | 12.2; agreed with the requester, not designed |
| U24: box art again after a change of region (owner) | ✅ "Pictures follow" as a choice, the question in Prepare box art, origin of covers (box art) | ✅ `POST /library/artwork` `reload` | ✅ `start_library_job` `reload` | – | 12.8; specified 2027-01-01 |
| S9: the same game on several systems (link, no merge) | – | ☐ `PUT/DELETE …/{entryId}/work` | ☐ `link_games` | ☐ | never linked by name alone (3.2, W4) |
| S10: duplicates, reported only | – | ☐ `GET /library/duplicates` | ☐ `list_games_needing_attention` | ☐ | H9; nothing is deleted |
| Suggestions for merging and splitting (dismissible) | – | ✅ `GET /library/curation/suggestions`, `POST …/{suggestionId}/dismiss` | ✅ `list_suggestions`, `dismiss_suggestion` | ✅ list, merge, split, dismiss, bring back | from titles and file names only; same content (H9) is still S10; `src/device/db/Suggestions.cpp` |

U1, U2 and U4 to U7 are the switch to the database, not curation (12.2). Order: B1 and B2, then U8, then merge and split together with B3 (a split is how a wrong merge is put right).

**Pitfalls**

| # | Pitfall | Rule |
|---|---|---|
| H1 | A list grouped by file names would not show a rename or merge | the lists put the entries on top of the name rule (`applyEntries`, B1) |
| H2 | The `gameId` of the library calls is made from the entry; `entryId` is the same without the `g` today | clients take ids from answers and never build or parse them; no schema change was needed |
| H3 | A merge removes an id that a client may hold or cache; a split makes a new one | the old id answers with the entry it went to (`merged_into`); every write answers with the affected ids; the client reads them again |
| H4 | Two writers (companion, assistant) overwrite each other | writes carry `rev`, a stale one gets `409` |
| H5 | "Rename" exists already: `rename_game` renames the **file** and needs "Allow managing games" | U8 changes the title only; a client words the two clearly apart |
| H6 | The title is used in many places: lists cached in `cache.db`, the names kept in list entries, search, sort order | one place resolves the name; caches are refreshed after a write; search still finds the file name and the old title |
| H7 | The term "work": a `tbl_work` (the same game on several systems) has no name of its own | U8 renames the entry of one system; version labels such as "(USA)" stay |
| H8 | A later scan must not regroup what the user sorted | each known file keeps its entry; a new file joins the merged game its group is in, and none of two split entries |
| H9 | Entries that look alike are not always one game: *R-Type III* and *R-Type 3* are two MSU-1 packs with one ROM and different music | merge only on the user's word; keep both files; label them (U18) |
| H10 | A split of multi-disc, disk set or MSU-1 files can tear apart what only works together | `dryRun` shows what goes where; warning `split_folder` |
| H11 | Merges and names live only in the database. A database built anew (lost card, or a schema change before 0.10.22) has none of them | no rebuild while testing; U12 is the way to carry them |
| H12 | Both entries may have values of their own: name, chosen version, cover, favorite, playlist places | the base wins; `dryRun` lists the dropped name and version; a list holding both keeps one entry |
| H13 | After a split both games can carry the same title (*Centipede* twice) and look alike in the list | split takes an optional title for the new game, and the client asks for it |
| H14 | Screenshots and stored game information are found by a key computed from system and title (`gameScreenshotKey`) | an entry keeps the name they are stored under (`media_name`), so a rename or merge does not move them; a split game starts without |
| H15 | A chosen version is looked up by system and title | a rename and its undo move the stored title with them |

**Merge: direction and preferred version** (owner, 2026-12-30; built in 0.10.21)

`POST /api/v1/library/curation/{baseId}/merge` `{"add": "<entryId>", "dryRun": true}`

> Merge A into B means adding A to the base B. If B already has a preferred version, it keeps it. If B has none, B's version becomes the preferred one.

- B stays: its `entryId`, title and cover. A's files become versions of B, and A's id leads to B.
- "Preferred" is the version that starts (`preferredFile`). It is not the Favorites list, and the API does not call it "favorite". A game that was in Favorites or a playlist through A or B is there once.
- A preferred version of A is dropped.
- Where B has no choice, the file of B that the list offers first (region order, release before beta, higher revision) becomes the preferred one.
- An MSU-1 version still starts before a preferred one.
- A file a scan finds after the merge stays with B when the merge is undone.

---

## 1. Outline of the requirements

The request (Issue #12) comes from a user who wants to keep his collection for years. When the automatic identification of a game is
wrong, he wants to correct it once, and the correction has to survive library rebuilds, scrapes, updates, renames and moves.

| # | Requirement | Short form |
|---|---|---|
| R1 | Persistent game identity | A game keeps its identity and its user data when its file is renamed or moved |
| R2 | External references | The ID of a game in ScreenScraper, TheGamesDB, LaunchBox, Libretro is stored and used from then on |
| R3 | Scrape one game | One game, chosen sources, chosen kinds of data |
| R4 | Name as metadata | `aof2.zip` shows as "Art of Fighting 2" without renaming the file |
| R5 | Several sources, with an order | Sources are kept side by side; the user decides which one wins per kind of data |
| R6 | Manual overrides | A value set by the user always wins and can be removed again |
| R7 | API and MCP | All of it is reachable by an assistant, so a collection can be reviewed and improved without touching internal files |

What the owner added:

- **R8 Operation by interface, not by controller.** Curating means looking at hundreds of games and typing names and text. That is not a controller job (part 5).
- **R9 The library stays usable without curation.** A game nobody touched shows what it shows today.
- **R10 The database is the one truth** for the library inventory, user data, source data and options. No second copy in flat files.
- **R11 No blobs in the database.**
- **R12 The same game on several systems** is derived from the database structure (the work, 3.2), not typed in.
- **R13 The same game under different names** (regional titles: *Beyond Oasis* and *Story of Thor*) is derived the same way, and **search finds a game under any of its names**.

Not part of this work: the screens of the companion app (its own repository, part 5), and any change to what the GUI looks like beyond showing the corrected values.

---

### 1.1 What can be wrong with a library

Owner, 2026-12-29: the question every curation feature answers. Sources in the table: TheGamesDB, ScreenScraper.fr, LaunchBox and libretro.
"Today" is what a user can do now; the use cases (U8 to U12) are in MILESTONES.md; all of them with a proposal in 12.2.

| # | What is wrong | Example | Found by | Repair | Today |
|---|---|---|---|---|---|
| **Name** | | | | | |
| P1 | Wrong or cryptic title | `aof2.zip` instead of *Art of Fighting 2* | title equals a set name; a source names it otherwise | manual name, name from a source or catalog (U8) | rename the file |
| P2 | Title sorts or reads oddly | *Legend of Zelda, The*; tags left in the title | title rules | manual name | rename the file |
| **Match with the sources** | | | | | |
| P3 | Matched to the wrong entry of a source | the information of another game | the user sees it; sources disagree on year or developer | assign the right ID, fetch again (U9) | none |
| P4 | Not matched at all | no information, no cover | no reference and no source data | search and pick, or enter the ID (U9) | run the job again |
| **Grouping** | | | | | |
| P5 | One game, two entries: regional titles | *The Story of Thor* and *Beyond Oasis*; *The Minish Cap* and *Zelda no Densetsu* | shared external ID; alternate names of a source | merge (U11) | none |
| P6 | One game, several entries: discs, disks, naming | disc 2 as its own game | same title without the disc tag, same folder, same ID | merge (U11) | rename or move the files |
| P7 | Two games, one entry | two different *Tetris*; a hack filed under the original | different IDs or contents in one entry | split, move a file (U11) | none |
| P8 | The same file twice | a copy in a second folder | fingerprints | report only; the user deletes outside | none |
| P9 | The wrong version starts | the US ROM instead of the European one | n/a | region order, chosen version (U10) | pick the version per game |
| **Pictures and media** | | | | | |
| P10 | Wrong box art | another game's cover | the user sees it | choose another, or an own picture | "Set different box art", API upload |
| P11 | Box art of another region | the US box of a European game | region of picture and file differ | region order, choose | choose by hand |
| P12 | Missing box art | | no picture file | fetch, choose, upload | box art job, missing box art page |
| P13 | Missing or wrong screenshots | | no picture file; the user sees it | fetch per game, upload | job for a system, no per-game choice |
| P14 | Missing or wrong video | | no video file | fetch, replace | none |
| P15 | Broken or poor picture | cut off, tiny, unreadable file | size and decode check | choose another | choose by hand |
| **Facts and text** | | | | | |
| P16 | Wrong year, genre, developer, publisher, players, rating | | sources disagree; the user sees it | manual value, source order | none |
| P17 | Missing facts or description | | empty fields | fetch per game, manual value | job for a system |
| P18 | Description in the wrong language | | language of the text | preferred language | none |
| **The files** | | | | | |
| P19 | File moved, renamed or gone | | the scan's reconcile | follows by itself, else `locate` | built (3.3, 3.7) |
| P20 | Listed but does not start | core, BIOS or ROM set missing, broken image | Arcade and core checks, BIOS check | the user fixes the files | checks report it |
| P21 | Something listed that is no game | BIOS, sample, demo disc, text file | names, BIOS catalog | hide the entry | only whole systems can be hidden |
| P22 | File under the wrong system | a Game Gear ROM in the Master System folder | extension, header | move the file | move by hand |
| **Collection** | | | | | |
| P23 | Hacks, translations, betas and homebrew mixed in | | tags of the name | mark the kind, filter or hide | none |
| P24 | Games that belong together are not linked | the ports of one game, a series | shared ID, names | works and links (R12) | none |

Every repair above is a user value: it survives scans, fetches and updates (principle of section 2), can be undone, and travels with the export (U12).
A list of what needs attention (`list_games_needing_attention`, part 6) reports the problems of the "Found by" column that a program can see.

## 2. Technical basis

### What exists today

Three different keys name a "game" in different places. That is the root of the problem.

| Data | Keyed by | What breaks it |
|---|---|---|
| Descriptions and facts (`game-info/<key>.txt`), screenshots (`game-screenshots/<key>/`) | `gameScreenshotKey(system, title)`, a hash of the system and the displayed title | A new title (file renamed, version grouping changed) is a new key; the old data is orphaned |
| Favorites, playlists, history, version choice | The file path (`system<TAB>path<TAB>name`) | Rename or move of the ROM or MRA |
| Box art | A file named after the ROM in the system's `media` folder | Rename of the ROM; an "overwrite" run of Prepare box art replaces a hand-picked cover |
| API `uid` | System id plus a hash of the path | Documented: it changes when the file is renamed |
| Game list | `gamesdb/<system>.tsv`, rebuilt by every scan | Nothing is kept per game; it is a pure inventory with no identity |

Already right:

- `GameInfoStore` keeps ScreenScraper and TheGamesDB apart, one `source.field=value` line each. One source never overwrites the other.
- The display order is a pure function (`merged()`, then Libretro and LaunchBox below them in `AppLibraryAdapter::detail()`). Changing it would not touch stored data.
- The box art picker and `PUT /games/{uid}/artworks/boxart` already are a manual override for the cover.
- The API and MCP server exist, with a token, "Allow control" for writes, Kiosk refusal, long jobs with events, and help guides for the assistant.

Missing: a game identity, a manual value for a name or a fact, a stored external ID, a scrape of one game for chosen sources, and a user-chosen order of sources.

### Principles

1. **The database is primary, and every game is in it.** A scan puts each game it finds into the database; nothing is "looked up from files" at run time any more. A game has an id from the moment it is first seen.
2. **Identity is separate from location.** The id names the game; its files (path, size, hashes) are attributes that may change. A scan reconciles the files it finds with the games it knows before it creates anything new.
3. **Layers are never mixed.** Scan data (what is on the card), source data (one part per source), user data (overrides, references, chosen media, lists), and the resolver that reads all three and writes nothing. A scan writes only the first, a scrape only its own source's part, the user only the third.
4. **The user always wins.** Per field: override, then the source order, then the other sources, then the scan's own facts and the file name.
5. **Nothing is guessed silently.** An uncertain match is a proposal. A game never moves to another file on a weak match, and a file that two games could claim goes to neither.
6. **A scan writes only differences.** An unchanged library causes no write at all. Hashing is paced in the background (idle, one file at a time, a bounded rate) and resumes after a restart.
7. **Offline is not missing.** A USB drive that is not plugged in must not cost anyone a game.
8. **Files stay files.** Pictures, artwork, videos and archives are never stored in the database, only their paths. The feature writes under `mister-pat/` and the cover files it wrote itself. It never renames or deletes a ROM, MRA or disc.
9. **Every screen works in Full HD, CRT 480p and CRT 240p.** The compact modes show less at once and drop no function.

The database, its rules, the ORM, batching, backups and the migration wizard are in [DATABASE.md](DATABASE.md), which has to be read first. This page defines the game data that lives in it.

---

## 3. Data model and database schema

This is the part to get right. Migrations only add (DATABASE.md, rule 5): a table or column that goes into the first release stays forever. So the schema is designed here, reviewed against the checklist in 3.13, and only then written as a migration.
Names follow DATABASE.md, section 4: tables `tbl_<name>`, columns `<table code>_<name>` (`sys_key`), `snake_case`, singular, everything nullable except primary keys, values as strings, and the **column test**: a column exists only for a key, a lookup, a join or a sort; everything else is a `tbl_prop` row.

### 3.1 What a game is

| # | Decision | Reason |
|---|---|---|
| D1 | A **game** is what a user calls one game on one system. It owns one or more **files** (ROMs, discs, MRAs: regions, revisions, disc sets). The same title on two systems is two games; games that are the same game are linked by a **work** (D12) | The collection is per system, the cores are per system, the sources identify per platform |
| D2 | A game is **created when a scan first finds a file** that belongs to no game. There is no "curated or not": every game has a row. User data is attached to the row | The owner decision to go all-in; identity from the first sight |
| D3 | Which files make one game is decided **when the file is first seen**, by the grouping rules of `GAME-VERSIONS.md` (same system, same normalized title), and is then **stored** (`tbl_game_file.gfl_gam_id`). The setting "Organize game-versions" only decides how entries are shown: grouped, or one entry per file | The setting can be switched without changing identity. Later improvements of the grouping rules apply to new files, not silently to existing games; a deliberate "regroup" action (dry run first) is possible later |
| D4 | A new file whose group matches **exactly one** existing game joins it (a new region ROM next to an old one), unless that game already has a file with the same label (3.2). Two candidates: a new game, listed for review | Never merge on a guess |
| D5 | **Id is not the path.** A move changes `tbl_game_file.gfl_path`, not the game. The old path goes to a history, so lists, covers and old API ids can be followed | R1 |
| D6 | Same path, different size: the same game, the file's hashes are dropped and taken again. A game **with user data** whose new `fp1` differs is additionally set to `replaced` and listed for review; its data stays where it is until the user moves it | Usually a better dump of the same game, but it can be another game under the old name |
| D7 | Two files with the same content (a copy): both are listed as candidates for a move, so none is chosen; the one that stays at its old path simply stays | Copies are not moves |
| D8 | A root that is not mounted marks its files `offline`. They are not missing | USB drives |
| D9 | A game with **user data** (an override, a reference, a chosen medium, a list entry) is **never purged**, only by the user's "forget". A game without user data whose files are all missing, with the root present, may be purged after a delay (open decision) | Rows do not pile up forever; user data is never at risk |
| D10 | The displayed name is **not** identity: it is the game's `scan` title (a row of `tbl_game_title`) unless an override says otherwise | R4 |
| D11 | **Merge, split and move of a file** are operations of a later stage (7, stage 8). The first stages offer none, and nothing they do may prevent it: the grouping is stored per file and applies to new files only, so a correction by the user is never undone by a scan. None of the three discards user data; where two games carry different values, the user chooses | Grouping will be wrong sometimes, and a correction must not cost curation work |
| D12 | A **work** is "the same game" as a person says it: the ports of a title on other systems, and the regional titles of one game (*Beyond Oasis* on the Mega Drive in Europe, *Story of Thor* in the US). It is an equivalence class of games: every game belongs to exactly one work, a game with no relative is alone in its own. A work is a **link**, not a merge: each game keeps its own files, user data and sources | Same game on other systems and under other names must be derivable from the structure, without touching the games |
| D13 | A game has **several names** (`tbl_game_title`): the one from the scan, the user's, the regional and alternate names that sources list. Search and matching look at all of them | Search finds *Beyond Oasis* when the user types *Story of Thor* |

### 3.2 Identifying a game: the cases

This section says what "one game" is, how a game is recognized again, how duplicates are found, and how titles are compared. It is the base of the schema: the tables of 3.4 follow from it.

#### The unit: a game is an entry, a file is its evidence

**A game is one entry per system and title. ROMs, discs, floppies, tapes and MRAs are its files.** Metadata, covers, favorites, overrides and references belong to the game (one description for "Sonic" whatever the region); the choice of what to start (a region, a disc, a floppy) belongs to the file.
A per-file identity would be simpler for the scan, but it would split one favorite, one description and one chosen cover over every region of a game, and the sources (ScreenScraper, TheGamesDB) answer per game. So both ids exist: `tbl_game.gam_id` (what the user means) and `tbl_game_file.gfl_id` (what is on the card). User data hangs on the first, launch settings on the second.

| Case on the card | Games | Files (`tbl_game_file`) |
|---|---|---|
| One cartridge ROM | 1 | 1 |
| The same title as USA, Europe and Japan ROMs | 1 | 3, each with a `label` |
| Revisions and versions of a title (`Rev A`, `v1.1`) | 1 | one per revision, with a `label` |
| A ROM hack, translation or homebrew sequel | its own game, unless its tags are known version tags (`GAME-VERSIONS.md` decides, and stays the one place that does) | 1 |
| A PlayStation game with disc 1 and disc 2 | 1 | 2, with `disc` 1 and 2, `disc_of` 2 |
| A disc as `.cue` with its `.bin` tracks | 1 | 1: the `.cue` (the file that starts); the tracks are not rows, the folder is hashed (`dir1`) |
| The same disc as `.cue` and as `.chd` | 1 | 2, with `format` |
| A multi-disc set with an `.m3u` playlist | 1 | the `.m3u` and the discs it names (`role` `playlist`); the discs of a set carry the same `label`, which keeps a set apart from another version |
| A Commodore 64 or Amiga game on several floppies | 1 | one per floppy, with `disc`, `side`, `role` (`boot`, `data`, `save`) |
| A folder of several disks of one title | 1, named like the folder | the files inside |
| An Arcade MRA, and its copies in `_alternatives` | 1 for the MRAs of one `setname`, grouped by the rules of `ARCADE.md` | one per MRA |
| A DOS game started by an `.mgl` | 1 | 1: the `.mgl` |
| A Neo Geo `aof2.zip` | 1, titled from the catalog when there is one | 1 |
| The same title on two systems | 2, one **work** | 1 each |
| The same game under two regional titles on one system (*Beyond Oasis*, *Story of Thor*) | 2 entries, one **work** (they may be shown as versions of each other) | 1 each |
| The same game as `Mega Man 2` and `Rockman 2` | 2, one **work** | 1 each |

#### What is unique

- **The ROM id is what a file is** (owner, 2026-12-30): taken from its content, never its name or folder (`src/device/RomId.cpp`). It is kept in `tbl_file_hash` (`fhs_algo` `rom`). Four forms: size and CRC32 of the whole content for a file up to 4 MB and for everything in a zip (a loose file and the same ROM inside a zip match); for a CHD the disc size and SHA1 of its header; for a larger file or disc image the size and a CRC32 over 4 blocks of 64 KiB spread over it (a disc folder: the first track of its first disc); for an `.mra` its core and set name. Only the first two say that two files are the same: only those are listed once or settle a move between several candidates. An MSU-1 pack is never listed once, whatever its id: two packs can hold the same ROM and different music. The limit is 4 MB since 2026-12-30: reading everything up to 64 MB made the first run of the owner's library take about ten minutes. A sampled or arcade id moves with a file when one candidate has it. The wizard and the scan write a collision check to the log (`rom id check`): how often sampling would have given differing files the same id, tried on every file that was read through, and which sampled ids are shared.
- **`tbl_game.gam_id` is the identity of a game.** It is derived, never random: a hash of the system (without how the folder is written) and the smallest ROM id of the files the game starts with; without a ROM id, of the system and the title. It is given once and then kept, also when ROMs are added, merged or split off. One exception (owner, 2026-12-30): a game none of whose files could be read has an id made of its title; the first scan that reads one gives it the id of the content, and its titles, files, lists and properties move along. Two devices with the same files get the same ids; a game of another library is matched by the ROM ids of its files. Nothing else is unique:
  - the **title** is not (two different games can have the same name on a system, "Tetris" on the NES);
  - the **path** is not stable (renames, moves, a drive that returns at another mount point);
  - the Arcade **`setname`** comes closest (a MAME set name names one set), together with the `rbf`, and is the natural key for Arcade.
- **At any moment** a file has exactly one place, `(gfl_rot_id, gfl_path)`; the code and a lookup index keep it unique (no `UNIQUE` constraint, DATABASE.md rule 3).
- **`(gam_sys_key, gtt_title_key)` of a game's `scan` title is the grouping key**, not an identity: it decides which game a *new* file joins (below) and never moves an existing game.

#### How a file is recognized: the evidence ladder

When the scan finds a file it asks the questions in this order. The first answer that is certain decides; a weaker answer never overrides a stronger one, and the weak ones never act alone.

| # | Evidence | Strength | Used for | Never used for |
|---|---|---|---|---|
| 1 | Same `(gfl_rot_id, gfl_path)` as a known file | certain | "this is that file"; new content under the old path is D6 | |
| 2 | Arcade `arc1` (`rbf`, `setname`) equal, one candidate | strong | a move | |
| 3 | `crc32` equal and the same size, one candidate | strong | a move of a game with user data | |
| 4 | `fp1` equal and the same size, one candidate | strong | a move of a game without user data; a game with user data needs 3 as well, else a proposal | |
| 5 | Same size and file name, no hash yet | weak | a proposal in the review list | a move |
| 6 | Same `gtt_title_key` in the same system | by name | which game a **new** file joins (D4) | a move |
| 7 | A similar title (the suggestion matcher, below) | a guess | "possibly the same" in review lists | any change |
| 8 | Two games with the same external reference | a hint | "possibly duplicates" | any change |

**A new file** is looked at in two steps: first, does it explain a **vanished** file (rows 2 to 5: a move), and only if not, which **game** does it belong to (row 6: join or create). The two never mix: a file is not joined to a game because its title is like a vanished file's.

Joining refinement of D4: a new file with the same `gtt_title_key` as exactly one game G, in the same system, joins G unless G already has a file with **the same label**. With the same label there are two cases: the same content (`fp1` equal: a copy, joined and flagged `same_file`) or different content (a second dump, or a different game of the same name: a new game, flagged `same_title`). Hash of such a file is taken at once, one file.

**As built (2026-12-30, revision 9):** the database groups with the game list's own rule (`GameGrouping.cpp`: versions, a folder of disks, MSU-1, Arcade alternatives). The order of evidence for a move is the ROM id first, then `arc1`, then `fp1` with `crc32`. The same ROM twice in a system is one game and listed once, except MSU-1 packs. A zip with several ROMs lists each as `<zip>.zip/<name in the zip>`, a ROM being a file with one of the system's extensions; `__MACOSX/` and `._` files are not. A zip with one ROM, and one that holds the disks of one game, stay one entry.

#### Duplicates

Nothing in this section changes or deletes anything by itself, and the project never deletes a user's game file. Duplicates are **reported**; the user decides outside the GUI (or leaves them).

| Kind | How it is found | Reported as |
|---|---|---|
| `same_file` | equal `fp1` (and `crc32` where both exist) and size, two paths, one game or two | the group with its paths |
| `same_content_other_name` | the same, but the files belong to two games (`pacman.zip` and `puckman.zip`) | the group; suggests that the games are one |
| `same_version_twice` | one game has two files with the same label and different content | the game and both files |
| `same_title` | two games with the same `gtt_title_key` in one system | both games |
| `similar_title` | the suggestion matcher, within one system | both games, with the reason |
| `same_reference` | two games with the same `tbl_game_ref` for a source | both games |

- Detection is a query on the `tbl_file_hash(fhs_algo, fhs_value)` index (groups with more than one file) plus the title keys. It is only complete when the hash job is: the answer says `hashed: n of N`.
- A reported group can be marked "intended" (`tbl_prop` `dup.ok`), so it does not come back. The report is `GET /library/duplicates` (filters `system`, `kind`), an MCP tool, and a use case of part 6.
- Merging two games is not part of the first version (D11). If it is wanted, it is one operation on `tbl_game_file.gfl_gam_id`, with the overrides of both listed and the edit log; open question 9 in 3.14.

#### Shared ids and split entries: cases from the owner's library (2026-12-30)

Measured on 17453 games. The owner's assessment: what is left is manageable, and partly a wanted effect (revisions and mods of one release belong to one game anyway). Nothing more is done against it.

**Files that share an id that does not prove sameness.** They stay separate files and versions; none is hidden or taken for another. 89 ids were shared, 7 sampled ones and the rest `.mra`:

| Id | Files | What they are |
|---|---|---|
| sampled | *Pier Solar and the Great Architects* (Mega Drive): four pairs of a reprint and a revision, 8 MB each | byte-identical (`cmp`) |
| sampled | Disc folders: *Battle Arena Toshinden 4* and *Toshinden 4* (PSX); *Panzer Dragoon II Zwei* and *Sega Rally Championship* (Saturn), each a second time in a folder ending in `(1)` | by their names copies, not compared |
| `.mra` | *Super Puzzle Fighter II* and its colorblind sets; *Narc* and *Narc (15kHz)* | the same set, set up differently |
| `.mra` | *Street Fighter II' Hyper Fighting* and its *Stage Select Event Mode*; *Mars Matrix* and its *Trap15 Improvement*; *Street Fighter Zero 3* training editions; *Vampire Savior* unlocked and aesthetic mods | mods on the same core and set name |
| `.mra` | *Puzzli 2* World and TW; *Sasuke* and *Sasuke Vs. Commander*; *Pac-Man Plus* twice | the same core and set name under other names |

**What sampling can miss.** The log tries the sample on every file that is read whole: 20 ids out of 2721 files would have stood for differing content. All were files of 0.3 to 3 MB, nearly all revisions, re-releases and alternate dumps of one game: *Mega Man 4* V1.0 and its Legacy Collection dump, *Final Fantasy III* (J) and its Virtual Console dumps, the *Teenage Mutant Ninja Turtles* games and their Cowabunga Collection dumps, *The Lion King* and its Steam version. So above 4 MB two revisions can get one sampled id.

**One game, two entries, because the names differ.** Grouping goes by name, as before the database. These are cases for merging by hand (below, D11; not built):

| Entries | System | Why |
|---|---|---|
| *SimCity* and *Sim City*; *Mega Man X* and *Megaman X*; *The Simpsons* and *Simpsons, The*; *Kirby's* and *Kirbys* | SNES, plain ROM and MSU-1 pack | spelling |
| *Final Fantasy III* and *Final Fantasy VI* | SNES | another number per region |
| *R-Type III* and *R-Type 3*, two MSU-1 packs with a byte-identical ROM and different music; likewise *Wolfenstein 3-D* and *3D* | SNES | spelling; both stay listed |

#### The same game on other systems and under other names: the work

Three levels, each a table, each answering one question:

```
work        the same game, as a person says it            "Beyond Oasis", "Sonic the Hedgehog"
 └ game     that work on one system, under one title      Beyond Oasis (Mega Drive, EU) / Story of Thor (Mega Drive, US)
    └ file  a ROM, disc, floppy or MRA                    one per region, disc or floppy
```

- `tbl_work(wrk_id)` and the column `tbl_game.gam_wrk_id` (every game has one; a game with no relative has a work of its own). A work is an equivalence class and carries no user data of its own except what `tbl_prop` scope `work` adds later (a series, a cross-platform reference).
- **The structure answers the questions without further code:**
  - On which systems is this game? `SELECT gam_sys_key FROM tbl_game WHERE gam_wrk_id = (the game's gam_wrk_id)`.
  - Under which names is it known? `SELECT gtt_title, gtt_source FROM tbl_game_title WHERE gtt_gam_id IN (the work's games)`.
  - Which games of my library are the same game as this one? The games of its work.
- **A link, not a merge.** *Beyond Oasis* and *Story of Thor* stay two games with their own files, labels and user data; the work says they are the same. A screen may show them as versions of one entry later (a display decision, not a data one); a wrong link is undone by unlinking, and nothing else has changed.
- **Making one game of two** (owner, 2026-12-28). Two regional titles start as two games, and the user merges them by hand through the API (`POST .../games/{uid}/merge`); no source and no scan does it. After the merge the one game holds both files, each with its region, and both names, each with its region, so the region order picks the file, the name and the picture. Use case: *Beyond Oasis* (USA) and *The Story of Thor* (PAL).

**How games are linked** (the evidence ladder for works; the first certain answer wins, the user's choice is never overridden):

| # | Evidence | Strength | Result |
|---|---|---|---|
| W1 | The user linked or separated the games | certain | `prop('game', id, 'work.source')` = `user`; automatic rules never touch it |
| W2 | Both games have the same external id from one source (`tbl_source_part.spt_ref` equal, same source). ScreenScraper lists the regional titles of one game under one id, so *Beyond Oasis* and *Story of Thor* meet here | strong | linked, `work.source` = `ref` |
| W3 | A cross-platform id equal (`prop('work', id, 'ref.<source>')`), once a source gives one | strong | linked, `ref` |
| W4 | One game's name (any `tbl_game_title`) has the same `gtt_title_key` as another game's name, on another system | medium | **a suggestion only** (`same_name`), linked when the user confirms (owner, 2026-12-28): *Aladdin* on the Mega Drive and on the SNES are two different games |
| W5 | A similar title (the suggestion matcher) | a guess | listed in the review (`similar_title`), never linked |

- **When it runs.** Whenever a source part is stored (W2, W3). A game is moved to another work only when its `work.source` is not `user`. Suggestions (W4, W5) are computed when asked for and change nothing.
- **Auto-linking is visible and reversible.** `GET /games/{uid}` lists `alsoOn` with the link source of each relative; `ref` links are as reliable as the source. Unlinking gives the game a work of its own with `work.source` = `user`, so the rule does not link it again.
- **Not a duplicate.** The same game on two systems or under two names is not reported as a duplicate; duplicates are the same thing twice on one system (above).
- **Where the names come from** (`tbl_game_title.gtt_source`): `scan` (the file or folder name, always), `user` (an override of the name), `catalog` (Neo Geo `romsets.xml`), and the alternate and regional names that the sources list: ScreenScraper (a name per region for the game), LaunchBox (its alternate-names table), TheGamesDB (alternates). The import of the LaunchBox data set has to keep the alternate names, which gives the aliases of the whole library at once, without a network (to check
  what each import keeps). A refresh replaces only the rows of its own source.

#### Names, matching and search: three jobs, three rules

All three are in one small module of the device layer (`TitleKey`). They have different tasks and different tolerance, and they are kept apart on purpose.

| Job | Rule | Tolerance | Result |
|---|---|---|---|
| **Grouping key** (`tbl_game_title.gtt_title_key`) | normalize the title with the steps below | exact after normalization; **never fuzzy** | decides which game a new file joins |
| **Match key** for sources and data sets | the same key, plus the exact variants `LibretroIndex` already has | exact; no similarity | finds a cover, a description, a reference candidate |
| **Search** (what the user types) | a query matches a title when every query word is the beginning of a word of the title, or when the query without spaces is the beginning of the title's key, taken from the start or from any word start | prefix, punctuation-insensitive; no typo tolerance | the lists |
| **Fuzzy search and suggestions** (a typo, another word order, review lists, Identify) | RapidFuzz scorers (`token_set_ratio`, `WRatio`, `partial_ratio`) registered as SQL functions inside SQLite and applied to the normalized keys with a score cutoff, only after the exact search | similarity above a threshold (about 85, to be tuned on the corpus); a guess shown to a human | "Did you mean" results, `similar_title`, Identify candidates |

**Normalization steps** (in this order; the existing rules of `GAME-VERSIONS.md` and `LibretroIndex::normalise` stay the base, the module extends and names them):

1. Start from the `scan` title: version tags, year, publisher and dump tags are already removed (`GAME-VERSIONS.md`, `LIBRARY.md`).
2. Fold case and accents: `Pokémon` is `pokemon`, full-width letters become normal ones.
3. `&` and `+` between words become `and`; apostrophes vanish (`Don't` is `dont`); every other punctuation mark is a word break.
4. An article at the start (`the`, `a`, `an`) or at the end after a comma (`Legend of Zelda, The`) is dropped. Articles of other languages only at the start (`der`, `die`, `das`, `le`, `la`, `les`, `el`, `los`).
5. Roman numerals from `II` to `XX` become digits (`Street Fighter II` is `street fighter 2`); a lone `I`, `V` or `X` stays (it can be a word or a letter of a name: `Mega Man X`).
6. The words are joined without spaces.

| Titles | Key | Same game? |
|---|---|---|
| `Pac Man`, `Pac-Man`, `PacMan`, `PAC-MAN` | `pacman` | yes |
| `Ms. Pac-Man` | `mspacman` | different from the above, correctly |
| `Street Fighter II`, `Street Fighter 2` | `streetfighter2` | yes |
| `Sonic & Knuckles`, `Sonic and Knuckles` | `sonicandknuckles` | yes |
| `Legend of Zelda, The`, `The Legend of Zelda` | `legendofzelda` | yes |
| `Pokémon Red`, `Pokemon Red` | `pokemonred` | yes |
| `Zelda II: The Adventure of Link`, `Zelda 2` | different keys | no; a `similar_title` suggestion |
| `Mega Man 2`, `Rockman 2` | different keys | no; only a catalog or a reference can say so |
| `Bubble Bobble`, `Bubble Bobble Part 2` | different keys | no, correctly |
| `Beyond Oasis`, `Story of Thor` | different keys | the same game: not by the key but by the work (W2: one ScreenScraper id, or W4: one is an alias of the other); search finds both |

**Search finds every name of a game.** The search index holds the keys of all `tbl_game_title` rows, not only the scan title, and a hit on an alias shows the game with the matched name next to it ("Beyond Oasis, also known as Story of Thor"). So typing `story of thor` finds *Beyond Oasis*, and `rockman 2` finds *Mega Man 2*, even when the file is named differently. The aliases exist as soon as a source has listed them (a refresh, or the LaunchBox import).

**Search examples** (the lists and the API use the same function): `pacman` finds `Pac-Man` and `Ms. Pac-Man` (the key from the word start `pac`); `pac man` finds `Pac-Man` by words and `Pacman` by the glued form; `street fighter 2` finds `Street Fighter II` because the query is normalized like a title; `zel` finds every title with a word that starts with it.
Search runs on an in-memory index of the normalized titles (as today, `SearchState`, bounded results); the database is not asked per keystroke, and no full-text extension is needed for 50,000 games.

**Fuzzy search: inside SQLite.** The identity rules above are never fuzzy. Typo-tolerant search and the suggestions are a separate layer, and the owner's wish is that it runs in the database, with no separate search index to build. That is possible with two parts, in this order of need:

| Part | What it is | Needs |
|---|---|---|
| **1. RapidFuzz as SQL functions** | The ORM registers scalar functions on every connection when it opens it: `fuzzy_ratio`, `fuzzy_partial`, `fuzzy_token_set`, `fuzzy_wratio` (each takes two strings and returns 0 to 100). They call `rapidfuzz-cpp` (header-only C++11, MIT, no dependencies; `token_set_ratio`, `partial_ratio`, `WRatio`, edit distances; a score cutoff that ends a comparison early). It is compiled into our binary and registered with `sqlite3_create_function`: **no loadable extension, no dynamic loading, no table, no schema change**. The query string is a constant argument, so the function keeps its prepared scorer between rows (`sqlite3_set_auxdata`) | the pin `third_party/rapidfuzz/` (`rapidfuzz.pin`) |
| **2. FTS5 trigram table as a candidate filter** (only if part 1 alone is too slow) | A virtual table over the normalized title words with the built-in `trigram` tokenizer. A query matches the rows that share trigrams with the misspelled text (`MATCH 'son OR oni OR nik'`, ranked by `bm25`); part 1 then scores only those. The index lives in the database, is maintained by SQLite with every insert, is shared by the GUI and the API service, and needs **no in-memory structure and no build at start** | `SQLITE_ENABLE_FTS5` (about 150 KB), a migration with a deferred index build (DATABASE.md section 7), a decision on derived structures (DATABASE.md open decision 13) |

**Part 1 alone is the first step**, because it needs nothing in the schema. One named ORM query, `similarTitles(query, system?, cutoff, limit)`, scans `tbl_game_title` (restricted to one system when the screen has one), scores every key with the function and returns the rows above the cutoff. The application never sees SQL; it calls `Titles::similar(...)`.

| Option | Verdict |
|---|---|
| **RapidFuzz as registered SQL functions** | **Chosen**, step 1. Token-aware (word order, extra words), cutoff makes most rows cheap, fits `gnu++14`, GPL-3.0 compatible, scoring happens in the one place that already holds the keys |
| **FTS5 trigram table** | **Step 2, if measured necessary.** Substring and trigram overlap, not typos on its own; at least three characters; a shadow table of about the text size times three or four that is derived and can be rebuilt |
| **`spellfix1`, `editdist3`** | Not chosen. Not part of the amalgamation, a virtual table with its own copy of the vocabulary, whole words only |
| **sqlean `fuzzy`** | Not chosen. ASCII only, no index use, and it brings a second set of functions for what RapidFuzz does better |
| **An in-memory trigram index in C++** | Not chosen any more: it would be an extra index to build at start and to keep in step with the database, once per process |

**How it runs.** Three stages, so a keystroke never pays for the expensive one:

1. **Exact** (the rule above: word prefixes and the glued prefix, over every name): in memory over the titles the lists hold anyway (no new structure), instant, the normal results.
2. **Similar:** only when stage 1 gives fewer than about ten hits, or when the client asks (`fuzzy=true`), and after a short pause in typing, on a worker, through `similarTitles`.
3. **Narrow with FTS5** (step 2 of the table) only if stage 2 is too slow without it.

The results come after the exact ones as "Similar titles", each with the name that matched, never mixed into the exact hits.

- **Used for:** typos (`Sonik`), another word order (`Hedgehog Sonic`), missing or extra words (`zelda link past`), the suggestions of the review lists and of Identify (`similar_title`), the check of an alias against a title.
- **Never used for:** deciding that two files are the same file, that a new file joins a game, or that a game moves to another work. Those stay exact.
- **Not a second truth:** the functions only read `tbl_game_title.gtt_title_key`; nothing is stored for them. The API service gets the same results from the same query without holding an index (its memory limit stays what it is).
- **Non-Latin titles** are compared as sequences of code points after the same folding as the keys; very long strings are cut.
- **Budget to measure on the device** (spike S1): one query over 150,000 keys (50,000 games with their aliases), all systems, on a worker. Target about 150 ms; **the honest expectation on the two 800 MHz cores is half a second or more for the full scan**, which is acceptable for a "Similar titles" block that appears after a pause and for the API, and not for typing. One system (about 5,000 to 20,000 keys) is a tenth of that. If the all-systems case is too slow, step 2 (FTS5 as the candidate filter) brings it to a few hundred rows to score. The spike measures both.
- **Tests:** a corpus of query and expected title pairs (typos, orders, aliases, the cases of the table above) with a minimum hit rate; a test that the functions give the same score as RapidFuzz called directly; a speed test on 150,000 keys against its budget on the host.

**Changing the rule.** `gtt_title_key` is derived data. Its rule has a version (`tbl_meta` row `normalize.version`); when a release raises it, a deferred job recomputes the keys of all games (DATABASE.md section 7), and nothing else changes: **identity is the stored id, so a new rule never regroups existing games**, it only affects how new files are joined.

**Tested on real titles.** A corpus of titles from real libraries (the owner's, via a read-only export of the game list) with the expected equivalence classes, run like the measurement in `LibretroIndex` ("91 % of 1,734 games find a cover"): the percentage of games that group correctly, and a list of the groups that went wrong, before the rule is frozen.

#### What happens when

| Event on the card | Result |
|---|---|
| A file is renamed in its folder | a move (evidence 2 to 4); path updated; the `scan` title and its key (`tbl_game_title`) follow the file's new name unless an override exists; `gam_media_key` and the id stay |
| A file is moved to another folder or another drive | a move; the root may change; list entries, covers and the API id follow |
| A file is copied | the old one stays at its path; the copy is `same_file` (joined to the same game and flagged) |
| A file is replaced by a different dump under the same name | same game, size and hashes taken again (D6) |
| A new region of a known title appears | joins the game as a new version (D4) |
| A file disappears and nothing explains it | `missing`; the game and its user data stay |
| A drive is not plugged in | `offline`, nothing else |
| A deleted file returns at its old path | the same file again; the game was never purged if it had user data |
| A drive is reformatted and the games copied back | a new root; the games move by their fingerprints |
| A title is `aof2.zip` and later `Art of Fighting 2.zip` | a move by `fp1`; the game is the same; its name override, if any, stays |

### 3.3 The layers in the database

```
scan      tbl_system, tbl_root, tbl_game, tbl_game_file, tbl_file_hash, tbl_file_path_history, tbl_game_candidate,
          tbl_source_field(sfl_source='scan')   -- what the scan itself learned: arcade manufacturer and category, the MRA's name and year
source    tbl_source_part, tbl_source_field     -- one part per source: screenscraper, thegamesdb, launchbox, libretro
user      tbl_game_field (overrides), tbl_game_ref (references), tbl_game_media (artwork files; the chosen ones are user data), tbl_game_edit (log),
          tbl_list, tbl_list_entry (favorites, playlists, recently played)
generic   tbl_gui_option, tbl_gui_secret, tbl_prop, tbl_job_item, tbl_meta, tbl_migration   (DATABASE.md)
```

The resolver reads `tbl_game_field`, then `tbl_source_field` in the user's order, and returns a value with its source. It writes nothing. Its result for the whole library is held in memory (built in the background at start from two queries, refreshed when a part changes);
there is no second, "resolved" table, so nothing can drift apart.

### 3.4 The tables

The model at a glance, as built in revision 9 (`src/device/db/Migrations.cpp`, steps `0007_registry` to `0009_sampled_ids`). `tbl_prop` and `tbl_gui_option` are shown where curation uses them; the other generic tables and the arcade group lists (`tbl_group`, `tbl_group_file`) are in DATABASE.md, section 4.
The region is a column of the file, of a name, of a source's value and of a picture, never of the game. Of what part 12 adds, one table is new (`tbl_source_priority`, there since revision 7, nothing writes it yet); the rest is rows in `tbl_prop` and `tbl_gui_option`.

```mermaid
erDiagram
    tbl_system ||--o{ tbl_game : "gam_sys_key"
    tbl_work ||--o{ tbl_game : "gam_wrk_id"
    tbl_game ||--o{ tbl_game_title : "gtt_gam_id"
    tbl_game ||--o{ tbl_game_file : "gfl_gam_id"
    tbl_root ||--o{ tbl_game_file : "gfl_rot_id"
    tbl_game_file ||--o{ tbl_file_hash : "fhs_gfl_id"
    tbl_game_file ||--o{ tbl_file_path_history : "fph_gfl_id"
    tbl_game_file ||--o{ tbl_game_candidate : "gcd_gfl_id"
    tbl_game ||--o{ tbl_source_part : "spt_gam_id"
    tbl_game ||--o{ tbl_source_field : "sfl_gam_id"
    tbl_game ||--o{ tbl_game_media : "gmd_gam_id"
    tbl_game ||--o{ tbl_game_field : "gfd_gam_id"
    tbl_game ||--o{ tbl_game_ref : "grf_gam_id"
    tbl_game ||--o{ tbl_game_edit : "ged_gam_id"
    tbl_list ||--o{ tbl_list_entry : "lse_lst_id"
    tbl_game |o--o{ tbl_list_entry : "lse_gam_id"
    tbl_game ||--o{ tbl_prop : "scope game"
    tbl_game_file ||--o{ tbl_prop : "scope file (planned)"
    tbl_system ||--o{ tbl_prop : "scope system"
    tbl_prop {
        TEXT prp_scope PK
        TEXT prp_owner PK
        TEXT prp_name PK
        TEXT prp_value
    }
    tbl_source_priority {
        TEXT spr_kind PK "planned"
        TEXT spr_source PK
        INTEGER spr_priority
        INTEGER spr_enabled
    }
    tbl_gui_option {
        INTEGER opt_id PK
        TEXT opt_name
        TEXT opt_text_value
        TEXT opt_json_value
    }
    tbl_root {
        TEXT rot_id PK
        TEXT rot_probe
    }
    tbl_system {
        TEXT sys_key PK
        TEXT sys_name
        TEXT sys_group
    }
    tbl_work {
        TEXT wrk_id PK
        INTEGER wrk_created_at
    }
    tbl_game {
        TEXT gam_id PK
        TEXT gam_sys_key FK
        TEXT gam_wrk_id FK
        TEXT gam_media_key
        INTEGER gam_created_at
    }
    tbl_game_title {
        TEXT gtt_gam_id PK, FK
        INTEGER gtt_seq PK
        TEXT gtt_source
        TEXT gtt_region
        TEXT gtt_title
        TEXT gtt_title_key
    }
    tbl_game_file {
        INTEGER gfl_id PK
        TEXT gfl_gam_id FK
        TEXT gfl_rot_id FK
        TEXT gfl_path
        TEXT gfl_region
        INTEGER gfl_sort
        INTEGER gfl_size_bytes
        TEXT gfl_state
    }
    tbl_file_hash {
        INTEGER fhs_gfl_id PK, FK
        TEXT fhs_algo PK
        TEXT fhs_value
    }
    tbl_file_path_history {
        INTEGER fph_id PK
        INTEGER fph_gfl_id FK
        TEXT fph_rot_id
        TEXT fph_path
        INTEGER fph_until_at
    }
    tbl_game_candidate {
        INTEGER gcd_id PK
        INTEGER gcd_gfl_id FK
        TEXT gcd_rot_id
        TEXT gcd_path
        TEXT gcd_reason
        INTEGER gcd_found_at
    }
    tbl_game_field {
        TEXT gfd_gam_id PK, FK
        TEXT gfd_field PK
        TEXT gfd_value
    }
    tbl_game_ref {
        TEXT grf_gam_id PK, FK
        TEXT grf_source PK
        TEXT grf_ref
    }
    tbl_game_media {
        TEXT gmd_gam_id PK, FK
        TEXT gmd_kind PK
        INTEGER gmd_seq PK
        TEXT gmd_source
        TEXT gmd_region
        TEXT gmd_source_url
        TEXT gmd_path
        INTEGER gmd_chosen
    }
    tbl_game_edit {
        INTEGER ged_id PK
        TEXT ged_gam_id FK
        TEXT ged_field
        TEXT ged_old_value
        TEXT ged_new_value
        TEXT ged_actor
        TEXT ged_batch_id
        INTEGER ged_changed_at
    }
    tbl_source_part {
        TEXT spt_gam_id PK, FK
        TEXT spt_source PK
        TEXT spt_status
        INTEGER spt_fetched_at
        TEXT spt_ref
    }
    tbl_source_field {
        TEXT sfl_gam_id PK, FK
        TEXT sfl_field PK
        INTEGER sfl_seq PK
        TEXT sfl_source
        TEXT sfl_region
        TEXT sfl_value
    }
    tbl_list {
        TEXT lst_id PK
        TEXT lst_kind
        TEXT lst_name
    }
    tbl_list_entry {
        INTEGER lse_id PK
        TEXT lse_lst_id FK
        TEXT lse_gam_id FK
        TEXT lse_sys_key
        TEXT lse_rot_id
        TEXT lse_path
        TEXT lse_name
    }
```

The statements, grouped by purpose (the headings `0002` to `0004` are from the design; the code creates everything in one step, `0006_registry`). The library:

```sql
-- A mounted place that holds games: the SD card or one USB drive, identified by a probe file, as in the old gamesdb/roots.tsv.
CREATE TABLE IF NOT EXISTS tbl_root (
    rot_id    TEXT PRIMARY KEY,
    rot_probe TEXT                      -- a path under the root that identifies the drive
);

CREATE TABLE IF NOT EXISTS tbl_system (
    sys_key   TEXT PRIMARY KEY,         -- the system's database key ('SNES', 'NEOGEO')
    sys_name  TEXT,
    sys_group TEXT                      -- 'Consoles', 'Computers', ... ; core, folder, disc-based and so on are prop rows
);

-- The same game as a person says it: its ports and its regional titles. A link between games, not a merge.
CREATE TABLE IF NOT EXISTS tbl_work (
    wrk_id         TEXT PRIMARY KEY,    -- 16 hex digits, one per game, never shown
    wrk_created_at INTEGER
);

CREATE TABLE IF NOT EXISTS tbl_game (
    gam_id         TEXT PRIMARY KEY,    -- 16 hex digits, derived from the system and a ROM id (3.2)
    gam_sys_key    TEXT,                -- -> tbl_system.sys_key
    gam_wrk_id     TEXT,                -- -> tbl_work.wrk_id; every game has one; a game with no relative has a work of its own
    gam_media_key  TEXT,                -- the folder name for this game's cached pictures under mister-pat/ (the old gameScreenshotKey for imported games)
    gam_created_at INTEGER
);

-- Every name of a game. Rows of source 'scan' are the title the scan derived (version tags removed), one per region the game's files name; the others are the user's name,
-- the catalog's and the alternate and regional names that sources list (each with its region: a game is called differently from region to region).
CREATE TABLE IF NOT EXISTS tbl_game_title (
    gtt_gam_id    TEXT,
    gtt_seq       INTEGER,              -- running number within the game
    gtt_source    TEXT,                 -- 'scan', 'user', 'catalog', 'screenscraper', 'launchbox', 'thegamesdb'
    gtt_region    TEXT,                 -- the codes as in gfl_region ('eu', 'us,eu', ...); empty: not regional
    gtt_title     TEXT,
    gtt_title_key TEXT,                 -- the normalized key of the title (3.2); derived, recomputed when the rule's version changes
    PRIMARY KEY (gtt_gam_id, gtt_seq)
);

CREATE TABLE IF NOT EXISTS tbl_game_file (
    gfl_id         INTEGER PRIMARY KEY,
    gfl_gam_id     TEXT,
    gfl_rot_id     TEXT,
    gfl_path       TEXT,                -- relative to the root
    gfl_region     TEXT,                -- from the file name: 'eu', 'us', 'jp', 'wor', ...; several as 'us,eu', the first counts; NULL when unknown
    gfl_release    TEXT,                -- from the file name: 'beta', 'proto', 'demo', 'sample'; NULL: a release
    gfl_revision   INTEGER,             -- from the file name (Rev 2: 2, v1.2: 1002); NULL: none
    gfl_sort       INTEGER,             -- the file's place in the system's list
    gfl_size_bytes INTEGER,
    gfl_state      TEXT                 -- 'ok', 'offline', 'missing', 'ambiguous', 'proposal', 'unlisted'
);

-- Hashes of a file. fhs_algo is a string, so new kinds need no migration: 'rom', 'fp1', 'crc32', 'arc1', 'dir1', later 'md5', 'sha1'.
CREATE TABLE IF NOT EXISTS tbl_file_hash (
    fhs_gfl_id INTEGER,
    fhs_algo   TEXT,
    fhs_value  TEXT,
    PRIMARY KEY (fhs_gfl_id, fhs_algo)
) WITHOUT ROWID;

-- Where a file used to be. Written by a confirmed move.
CREATE TABLE IF NOT EXISTS tbl_file_path_history (
    fph_id       INTEGER PRIMARY KEY,
    fph_gfl_id   INTEGER,
    fph_rot_id   TEXT,
    fph_path     TEXT,
    fph_until_at INTEGER
);

-- What the last reconcile could not decide: files that might be the new place of a missing file.
CREATE TABLE IF NOT EXISTS tbl_game_candidate (
    gcd_id       INTEGER PRIMARY KEY,
    gcd_gfl_id   INTEGER,               -- the missing file
    gcd_rot_id   TEXT,                  -- the candidate
    gcd_path     TEXT,
    gcd_reason   TEXT,                  -- 'same_hash', 'same_size_and_name', 'same_title'
    gcd_found_at INTEGER
);
```

User data and sources (design heading `0003_curation`):

```sql
-- What the user set. gfd_field is a string ('name', 'overview', 'year', ...), see 3.5.
CREATE TABLE IF NOT EXISTS tbl_game_field (
    gfd_gam_id TEXT,
    gfd_field  TEXT,
    gfd_value  TEXT,
    PRIMARY KEY (gfd_gam_id, gfd_field)
);

-- References to external databases, set or confirmed by the user. grf_ref is an id, a name, or 'none' (this source has no such game).
CREATE TABLE IF NOT EXISTS tbl_game_ref (
    grf_gam_id TEXT,
    grf_source TEXT,
    grf_ref    TEXT,
    PRIMARY KEY (grf_gam_id, grf_source)
);

-- The artwork files of a game and where each came from. One row per file; the file itself is on disk, never in the database.
CREATE TABLE IF NOT EXISTS tbl_game_media (
    gmd_gam_id     TEXT,
    gmd_kind       TEXT,                -- 'boxart', 'screenshot', 'video', 'background'
    gmd_seq        INTEGER,             -- 0, 1, ... per game and kind; tells the rows apart and orders several screenshots
    gmd_source     TEXT,                -- 'libretro', 'thegamesdb', 'screenscraper', 'user', 'unknown' (on the card before this table)
    gmd_region     TEXT,                -- as sfl_region; NULL when the picture holds for no particular region
    gmd_source_url TEXT,                -- where it was fetched, without keys, tokens or passwords; NULL for an upload or an unknown origin
    gmd_path       TEXT,                -- 'app:<path under mister-pat>' or 'root:<root id>:<path under the root>'
    gmd_chosen     INTEGER,             -- 1: picked by the user; otherwise automatic
    PRIMARY KEY (gmd_gam_id, gmd_kind, gmd_seq)
);

-- Every change the user, the API or an assistant made. ged_batch_id groups one bulk call, so it can be undone as one.
CREATE TABLE IF NOT EXISTS tbl_game_edit (
    ged_id         INTEGER PRIMARY KEY,
    ged_gam_id     TEXT,
    ged_field      TEXT,
    ged_old_value  TEXT,
    ged_new_value  TEXT,
    ged_actor      TEXT,                -- 'gui', 'api', 'mcp'
    ged_batch_id   TEXT,
    ged_changed_at INTEGER
);

-- That a source was asked for a game, and how it went. A row with no field rows means "asked, nothing known".
CREATE TABLE IF NOT EXISTS tbl_source_part (
    spt_gam_id     TEXT,
    spt_source     TEXT,
    spt_status     TEXT,                -- 'found', 'none', 'error'
    spt_fetched_at INTEGER,
    spt_ref        TEXT,                -- the id the source answered with for this game; looked up to find the same game (work links) and duplicates
    PRIMARY KEY (spt_gam_id, spt_source)
);

-- What the sources say about a game: one row per value, so a source can answer once per region.
CREATE TABLE IF NOT EXISTS tbl_source_field (
    sfl_gam_id TEXT,
    sfl_field  TEXT,
    sfl_seq    INTEGER,                 -- 0, 1, ... per game and field; only tells the rows apart, carries no order of preference
    sfl_source TEXT,                    -- 'scan', 'screenscraper', 'thegamesdb', 'launchbox', 'libretro'
    sfl_region TEXT,                    -- 'eu', 'us', 'jp', 'wor', ...; NULL when the value holds for no particular region
    sfl_value  TEXT,
    PRIMARY KEY (sfl_gam_id, sfl_field, sfl_seq)
);
```

Lists (design heading `0004_lists`; they replace `favorites.txt`, `playlists/*`, `history.txt`):

```sql
CREATE TABLE IF NOT EXISTS tbl_list (
    lst_id   TEXT PRIMARY KEY,          -- 'favorites', 'recent', or 8 hex digits for a playlist
    lst_kind TEXT,                      -- 'favorites', 'recent', 'playlist'
    lst_name TEXT                       -- the icon is a prop row
);

CREATE TABLE IF NOT EXISTS tbl_list_entry (
    lse_id     INTEGER PRIMARY KEY,     -- the order of insertion is the order of the list
    lse_lst_id TEXT,
    lse_gam_id TEXT,                    -- NULL for an entry whose file the scan has not found yet
    lse_sys_key TEXT,
    lse_rot_id TEXT,
    lse_path   TEXT,                    -- used until lse_gam_id is known, and shown nowhere else
    lse_name   TEXT
);
```

Indexes are created with the table in its own migration (the table is empty then). An index that a later migration adds to a filled table is deferred and built by the background index job (DATABASE.md, section 7, "Long-running steps and indexes"); the first library read fills the tables first and builds the registered indexes afterwards, as a row on its progress page. Indexes (each for a query that is named): `tbl_game_title(gtt_title_key)` (group lookup, work links, search), `tbl_game(gam_wrk_id)`, `tbl_source_part(spt_source, spt_ref)` (the same external game), `tbl_game_file(gfl_gam_id)`, `tbl_game_file(gfl_rot_id, gfl_path)` (the scan's diff), `tbl_file_hash(fhs_algo, fhs_value)` (candidate search),
`tbl_source_field(sfl_source, sfl_field, sfl_value)` (Arcade manufacturer and category lists, filters), `tbl_game_edit(ged_gam_id)`, `tbl_game_edit(ged_batch_id)`, `tbl_list_entry(lse_lst_id)`, `tbl_list_entry(lse_gam_id)`, `tbl_game_candidate(gcd_gfl_id)`.

### 3.5 Properties and vocabularies

Strings, open sets. The code knows the names it uses; it keeps and ignores the rest.

| Where | Names |
|---|---|
| **Fields** (`tbl_game_field.gfd_field`, `tbl_source_field.sfl_field`) | `name`, `overview`, `developer`, `publisher`, `genre`, `year`, `players`, `rating`; from the scan: `manufacturer`, `category`, `mra_name`. New fields are new strings |
| **Name sources** (`tbl_game_title.gtt_source`) | `scan`, `user`, `catalog`, `screenscraper`, `launchbox`, `thegamesdb` |
| **Sources** (`source`) | `scan`, `override` (only in API answers, the user's layer), `screenscraper`, `thegamesdb`, `launchbox`, `libretro`, `catalog` (Neo Geo `romsets.xml`) |
| **File state** | `ok`, `offline`, `missing`, `ambiguous`, `proposal`, `unlisted` |
| **Hash algorithms** | `fp1`, `crc32`, `arc1`, `dir1` |
| **Actors** | `gui`, `api`, `mcp`, `import` |
| `tbl_prop` scope `game` | `uid_seed` (what the API uid was built from), `created_by` (`scan`, `import`), `preferred_file` (the file that starts, replacing `version-choice.txt`), `work.source` (`user`, `ref`: why the game is in its work), `rev` (raised by every user change), `media.written.<kind>` (a file the GUI wrote itself), `note`, `tag.<name>` |
| `tbl_prop` scope `work` | `ref.<source>` (a cross-platform id), `series` |
| `tbl_prop` scope `file` | `kind` (`rom`, `disc`, `mra`, `folder`), `label` (the version label, "USA"), `disc`, `disc_of` (a disc or floppy number), `side`, `role` (`boot`, `data`, `save`; planned: `program`, `character`, `part`), `format` (`cue`, `chd`, `iso`), `missing_since`. Not written by the code yet (part 12) |
| `tbl_meta` | `normalize.version` (the version of the title-key rule that wrote `tbl_game_title.gtt_title_key`) |
| `tbl_prop` scope `system` | `core`, `dir`, `disc_based`, `icon` |
| `tbl_prop` scope `list` | `icon` |
| `tbl_prop` scope `part` (owner `<game id>/<source>`) | `match` (`exact`, `normalized`, `fuzzy`), `variant` (the region or language asked for), `last_try_at`, `last_error`; planned: `platform` (the platform the source files the entry under) |
| `tbl_gui_option`, planned (part 12) | `region_order`, `language`, `art.region_from` (`file`, `preference`) |

### 3.6 How the code reads

- **At start (background):** `tbl_system`, `tbl_game` and `tbl_game_file` into the structures the Library uses today (`GameSystem`, `Game`), the name overrides (`tbl_game_field` where `gfd_field='name'`), the resolved facts (two queries). Lists and the first screens read from memory, as now. The API service reads
  per system and per search with the indexes above, not everything.
- **One game's detail:**
  ```sql
  SELECT gfd_field, gfd_value FROM tbl_game_field WHERE gfd_gam_id = ?;                    -- overrides
  SELECT sfl_source, sfl_field, sfl_value FROM tbl_source_field WHERE sfl_gam_id = ?;      -- scan and sources
```
  The resolver picks per field: override, then the sources in the user's order, then `scan`, then the title (the name has the order of part 4, R5). The result carries the winning source.
- **A system's list:** `SELECT gam_id, gtt_region, gtt_title FROM tbl_game JOIN tbl_game_title ON gtt_gam_id = gam_id AND gtt_source = 'scan' WHERE gam_sys_key = ?` (one name per game is chosen by the region order), joined in memory with the resolved names (overrides and sure source names), sorted by display name.
- **Arcade by manufacturer:** `SELECT sfl_gam_id FROM tbl_source_field WHERE sfl_source='scan' AND sfl_field='manufacturer' AND sfl_value = ?`.
- **Same game elsewhere:** `SELECT gam_id, gam_sys_key FROM tbl_game WHERE gam_wrk_id = ?` (the work of the game); its names: `tbl_game_title` of those games.
- **Entry to game:** a shown entry is a game (versions grouped) or one file of a game (not grouped); either way its game id is a column of its first file.

### 3.7 Who writes what

| Writer | Writes | Never writes |
|---|---|---|
| Scan (with reconcile) | `tbl_root`, `tbl_system`, `tbl_game`, `tbl_game_file`, `tbl_file_path_history`, `tbl_game_candidate`, `tbl_source_field` with source `scan`, `tbl_game_title` (source `scan`), `tbl_work` and `tbl_game.gam_wrk_id` (a work of its own for a new game), `tbl_prop` of scope `file` and `tbl_system` | user data, other sources |
| Hash job (background, idle) | `tbl_file_hash` | everything else |
| Scraper or refresh | `tbl_source_part`, `tbl_source_field` and `tbl_game_title` rows with its own source, the `tbl_game_media` rows of the files it fetched (never `gmd_chosen`), automatic work links (W2, W3) | `scan`, user data, other sources |
| User, API, assistant | `tbl_game_field`, `tbl_game_ref`, `tbl_game_media` (`gmd_chosen`, and rows of uploads with source `user`), `tbl_game_edit`, `tbl_list`, `tbl_list_entry`, `tbl_game_title` (source `user`), `tbl_game.gam_wrk_id` (link and unlink, with `work.source` = `user`), `tbl_prop` scope `game` | scan data, source data |
| The import (wizard) | every table once, with `actor='import'` | |

All through the write queue, kinds as in DATABASE.md section 8: user edits `user`; scan results and hashes `bulk`; lists `soon`.

### 3.8 Fingerprints

The ROM id (above) is taken at the scan and at the wizard's import, so it is there before a file can go missing: a zip says size and CRC32 in its directory, a loose file is read once (cached by path, size and time in the cache database, DATABASE.md, section 3). The fingerprints below remain for what has no ROM id.

A move can only be recognized if the file's fingerprint was taken **before** it disappeared, so the hash job works through the whole library in the background, and its progress is shown (`GET /gui`: hashed n of N).

| Algo | What | Cost | Used for |
|---|---|---|---|
| `fp1` | file size plus CRC32 over up to eight 32 KiB blocks spread evenly over the file (the whole file when it is 256 KiB or smaller) | at most 256 KiB per file | every file; finds moves |
| `crc32` | CRC32 of the whole file, up to 64 MiB | one read of the file | files of games with user data (taken once the game gets some), and ScreenScraper lookups in stage 7 |
| `arc1` | `rbf` and `setname` read from the MRA text | the MRA is a few KB | Arcade; MRAs change content in updates, the set stays |
| `dir1` | the sorted file names and sizes of a disc folder, hashed | one directory listing | disc games |

The job reads one file at a time, only when the GUI has been idle for about ten seconds, at a bounded rate (about 5 MB/s on average), and resumes after a restart (a file without `fp1` is simply the next one). For 20,000 files at most 5 GB are read in all, about a quarter of an hour of reading, spread over idle time.

Until a file has its hash, a move can only be proposed (same size and name), never applied by itself. The sampled `fp1` can miss a small patch in a large file; therefore a game with user data is auto-moved only when `fp1` and `crc32` both match, and every move is reversible from `tbl_file_path_history`.

### 3.9 The scan and the schema

A scan builds the list of what is on the mounted roots and compares it with `tbl_game_file`. **Only a completed reading says that something is gone:** a scan that was stopped, or a directory or drive that could not be read, marks nothing `missing`.

1. Found at a known (root, path): nothing to write (a changed size updates the row and deletes its hashes).
2. Found, unknown: **new**. Vanished: known path, root mounted, file gone. Known path on a root that is not mounted: `offline`, nothing else.
3. New against vanished: Arcade `arc1`; then `fp1` (computed now for the few new files that share a size with a vanished one); then, where the vanished file has no hash yet, same size and file name as a proposal only. Exactly one match: **moved** (the row is updated, the old path goes to `tbl_file_path_history`, list entries and covers follow, see 4). Several: **ambiguous**, rows in `tbl_game_candidate`.
4. New files left: grouped by the rules of D3 and D4; they join the one game of their group or create a game with a new id and `gam_media_key`, its `scan` title row, and a work of its own.
5. Vanished files left: `missing` (`prop missing_since`).
6. List entries with `gam_id` NULL whose (root, path) is now known get their game id.

The first scan on an empty database is the same algorithm with everything new: it populates the registry. An unchanged library writes nothing (a test asserts it).

### 3.10 Extension without a schema change

| Wish | How |
|---|---|
| A tag or note on a game | `prop('game', id, 'tag.completed', '1')`, `'note'` |
| Per-game core or launch setting | `prop('file', file_id, 'launch.core', ...)` |
| A new source (MobyGames) | rows with source `mobygames` in `tbl_source_part`, `tbl_source_field`, `tbl_game_ref` |
| A new field (series, language) | rows with that `field` |
| A new medium (marquee) | `tbl_game_media.gmd_kind='marquee'` |
| A new hash | `tbl_file_hash.fhs_algo='sha1'` |
| Playing time | `prop('game', id, 'played_seconds', ...)` |
| A series, a sequel or a remake link | `prop('work', id, 'series', ...)`, later a table of links between works |
| A cross-platform database as a source | `prop('work', id, 'ref.igdb', ...)`, and W3 links by it |
| A new kind of list (a smart list) | `tbl_list.lst_kind='smart'` and a `tbl_prop` with its rule |

What does need a migration (always additive): a new column for something that has become a lookup or a sort key; a new table for a new kind of thing.

### 3.11 Requirements to tables

| Requirement | Tables |
|---|---|
| R1 identity | `tbl_game`, `tbl_game_file`, `tbl_file_hash`, `tbl_file_path_history`, `tbl_game_candidate`, `tbl_list_entry.lse_gam_id` |
| R2 references | `tbl_game_ref`, `tbl_source_part` and `tbl_prop` scope `part` (what the source answered) |
| R3 refresh one game | `tbl_source_part`, `tbl_source_field` |
| R12, R13 same game, other systems and names | `tbl_work`, `tbl_game.gam_wrk_id`, `tbl_game_title`, `tbl_source_part.spt_ref` |
| R4 name | `tbl_game_title`, `tbl_game_field(gfd_field='name')` |
| R5 sources and order | `tbl_source_field`, `tbl_source_part`, `tbl_gui_option` (the order) |
| R6 overrides | `tbl_game_field`, `tbl_game_media`, `tbl_game_edit` |
| R7 API and MCP | all of the above, through the resolver |
| R10 one truth | `tbl_system`, `tbl_root`, `tbl_game`, `tbl_game_file` replace `gamesdb/`; `tbl_list`, `tbl_list_entry`, `tbl_source_*`, `tbl_gui_option`, `tbl_gui_secret` replace the other files |
| R11 no blobs | `tbl_game_media.gmd_path` and covers on disk; no `BLOB` column exists (a lint test enforces it) |

### 3.12 Size

For a library of 50,000 games, 60,000 files, 5,000 of them with scraped data and 2,000 with overrides: `tbl_game` and `tbl_game_file` 110,000 rows (about 10 MB with indexes), `tbl_file_hash` 60,000 to 90,000 rows (6 MB), `tbl_source_field`
about 50,000 rows with descriptions (8 MB, more if all games are scraped: 50,000 games with eight fields and a 1 KB description are about 70 MB, the size of today's `game-info/` folder), user tables a few hundred KB. The in-memory structures of the GUI are of the order of today's. The write
amplification is bounded by the batching rules; the first scan of a large library is one long `bulk` write in chunks and says so on its page.

### 3.13 Review checklist before `0002` is written

Every item is answered in this document, then again in the review of the migration, because it cannot be undone.

- Does every table have a primary key, and every column pass the column test (key, lookup, join, sort)? Is every other property a `tbl_prop` row?
- Is every column nullable and typed `INTEGER` or `TEXT`? Is there no `BLOB`, `CHECK`, `REFERENCES`, `NOT NULL`, `UNIQUE` outside primary keys?
- Is every indexed or primary-key column a short identifier (id, hash, source name, relative path), and is `WITHOUT ROWID` used only for narrow tables (`tbl_file_hash`, `tbl_job_item`)? (DATABASE.md, "Keys and indexes".)
- Is every state, kind and source a string that can grow? Does the code tolerate unknown values?
- Can the structure answer, with one query each: on which systems is this game, under which names is it known, which games share an external id, which files are copies? 
- Is each index created with its table, or marked deferred? Does the code work, slower, while a deferred index is still `pending`? Can the table be loaded first and indexed afterwards?
- Is there an index for every query of 3.6 and 3.9, and none that nothing uses? Does the ORM descriptor of the table name every column?
- Could a field one wants in a year (a language, a second region, a rating per source) be added as a row or a column without touching existing rows?
- What does the table do when the library has 50,000 games? When the user has no games? When a drive is missing?
- Which writer owns each table (3.7), and does one writer never overwrite another's rows?
- Is there a test that migrates a database made by this schema to the next one and compares every row (the fixture of DATABASE.md section 7)?

### 3.14 Open questions of the schema

1. **The `scan` title for ungrouped display.** With versions not grouped, an entry shows the game's title plus the file's `label`. Check against the cases of `GAME-VERSIONS.md` (the mixed ones: Arcade alternatives, PSX disc sets) before the first migration.
2. **Root ids.** The old `roots.tsv` ids must be stable across scans and across reboots for `rot_id` to hold; verify in `GameDatabase`. If they are not, `tbl_root.rot_probe` is the key and the id is assigned by the first scan.
3. **System keys.** `tbl_system.sys_key` is the database key today; a system that is renamed in the database would need a mapping (a `tbl_prop` row). Verify how often keys changed in the past.
4. **`gam_media_key` for imported games.** The old key is a hash of system and title under the setting at the time; the import tries the group title and each file's own name and keeps the one that has a folder (3.1, D3, and DATABASE.md section 11).
5. **Edit log retention.** At most 20 rows per game and field, replaced in place (DATABASE.md open decision 7). Batches are kept whole.
6. **Datasets of Libretro and LaunchBox.** Today read at run time and matched by title. Materializing the match as `tbl_source_field` rows (sources `libretro`, `launchbox`) would make filters, the source order and the resolver pure queries; the cost is 300,000 rows for a large library, written once by the "Game info" job in batches. Recommendation: yes, but in its own stage after the registry (stage 6), so the first release keeps the run-time read.
7. **Purge of games without user data** whose files are gone (D9): after 90 days missing with the root present, by the scan, in a batch. Recommendation: yes.
8. **Root recognition.** A root is recognized by its probe path, "the first game directory found on it" (`GameDatabase`). Two drives with the same layout have the same probe. Check whether the MiSTer's Linux offers a volume id (`/dev/disk/by-uuid`, the FAT volume serial) and use it as the first key, with the probe as the fallback.
9. **Merging games.** Decided (owner, 2026-12-28): merged by hand through the API, never automatically (3.2). It moves the files and names of one game to the other and records the change in the edit log; where both games have a value of the user's, the user chooses. Open: whether it comes before stage 8 of the plan.
10. **Same label, different content (3.2).** A second file with the same label and different content becomes a new game flagged `same_title`. Alternative: a second file of the same game flagged `same_version_twice`. Recommendation: the new game, because identical labels say that two things claim to be the same version, and the user sees both in the review list.
11. ~~**Auto-linking by name across systems (W4).**~~ Decided (owner, 2026-12-28): suggestions only; only a shared external id links by itself.
12. **Where the aliases come from.** Check what the LaunchBox import and the ScreenScraper answers keep (alternate names, regional names with their regions), and whether TheGamesDB lists alternates. Recommendation: LaunchBox first (local, whole library at once).
13. **Showing a work as one entry.** Grouping the entries of one work on one system as versions (*Beyond Oasis* with *Story of Thor* as a US version) is a display setting for later; the data allows it now.
14. **Fuzzy search threshold and scope.** RapidFuzz as SQL functions inside SQLite, as chosen above (step 1 without schema change, step 2 FTS5 only if measured); the threshold (about 85) and the three-stage limits are tuned on the real corpus and on the device (spike S1). Recommendation: exact search and aliases in stage 1; "Similar titles" in the GUI search and `fuzzy=true` in the API one stage later, `similar_title` suggestions with stage 1.

---

## 4. Requirements in detail

### R6 and R4: overrides, the name

- **Fields.** Name, description, developer, publisher, genre, year, players. The rating is a community value and has no override. Short texts have at most 120 characters, the description at most 1200 (the length the reading panel shows). Year is four digits, players is "1" or "1-2". Anything else is refused with the reason.
- **Reset.** One field back to the automatic value (`null`), or the whole game's overrides (the rows are removed; the game stays).
- **Name from the sources** (owner, 2026-12-28). Without an override, the name comes from a match that is sure: a reference the user confirmed, or a part whose `match` is `exact` or `normalized`, then the Neo Geo catalog, else the file. A `fuzzy` match never renames. A setting switches source names off (`names.from_sources`).
- **Region order** (owner, 2026-12-28). One setting with six presets says which region comes first, second and third: `us,eu,jp` (default, owner 2026-12-30: most of those interested are American), `us,jp,eu`, `eu,us,jp`, `eu,jp,us`, `jp,us,eu`, `jp,eu,us`. The screen shows them as "US, PAL, JP" and so on; `wor` always comes right after the first region. PAL is `eu` with the European country codes and `au`. It decides which name, picture and value are shown and which file of a game is preferred: without a version the user chose, the file whose `gfl_region` comes first in the order is started (a chosen version always wins). For artwork and values within a source the first region wins, then `wor`, then a row without a region, then the second and third region, then any other. Pictures follow the region order by default (owner, 2026-12-30, instead of the file's region as decided on 2026-12-28); `art.region_from` `file` makes them follow the file that would be started. A picture the user chose (`gmd_chosen`) comes before both. It replaces the single ScreenScraper region (`screenScraperRegion`, API `videoRegion`), whose value becomes the first region of the order; the API field stays and keeps meaning that. All regional values are kept (`sfl_region`, `gmd_region`). The setting works in all three display modes.
- **Language.** One preferred language for descriptions, with fallbacks when a source has none. One representation per game, not one per region. A field a preferred source lacks comes from the next one.
- **Name.** The override replaces the title part of the displayed name everywhere: tiles, lists, detail panel, search, letter jump, sort order, Favorites and playlists, Home, screensaver, API. Version labels stay, so with "Organize game-versions" off the entries read
  "Art of Fighting 2 (USA)". Search also finds the file name and the original title. The sort order follows the displayed name.
- **Lookups use the corrected name.** A scrape, the box art picker and the reference search use the override name. This is how `aof2.zip` becomes findable: set the name once, then refresh.
- **System catalog.** The Neo Geo core's `romsets.xml` (set name to title), read from the card when it is there, becomes the source `catalog` and fills the name below all other sources. Nothing is downloaded.
- **Cover.** A cover picked by the user (picker or `PUT .../boxart`) sets `gmd_chosen` on its `tbl_game_media` row. Prepare box art with "overwrite" on does not replace a game that has one. Without a chosen one, the picture is picked like a value: source order, then the preferred region, then a picture without a region (`gmd_region`). Only a single-game action that says so replaces it.
- **Whose file is it.** The GUI replaces or deletes by itself only files it wrote (`media.written.<kind>`). A picture that lies in the games' folders from the user or another program is never overwritten by an automatic run. Managed media sit under `mister-pat/`, keyed by `gam_media_key`, so they follow a rename.
- **Scans never touch user data.** Kiosk mode and "Allow control" apply as for every write of the API.

### R2: references

- Per source one reference, set by id, by a search result, or `none`. From then on every scrape of the game, single or library-wide, asks that source by the stored id and never searches by title.
- A reference the source no longer knows is reported as "unknown to the source"; the stored data stays.
- **A sure match of its own is reused** (`spt_ref` with `match` `exact` or `normalized`): a later refresh asks by that id and does not search again. It stays apart from a confirmed reference. Searching again is its own, explicit call (identify).
- What a scrape matched on its own is kept in `tbl_source_part.spt_ref` and the `part` property `match`. It is shown, and it lets the API list the games whose identification is doubtful (`match=fuzzy`). It is not authoritative: only `tbl_game_ref` is.
- LaunchBox: the import has to keep the DatabaseID (old imports work without it and say so).

### R3: refresh one game

- Sources: ScreenScraper (if switched on), TheGamesDB (if a key is set). LaunchBox and Libretro are local data sets and need no refresh.
- Kinds of data: description and facts, video, cover, screenshots. An existing cover is only replaced when the call says `replaceCover`.
- Built (2026-12-31, ScreenScraper only): the result per kind is in the answer of `GET …/refresh`; screenshots are replaced when ScreenScraper has some.
- **A refresh only adds and replaces.** A failed request, a used-up allowance, an unavailable service or "not found" leaves the part's status, reference, fields and pictures as they are and notes only `last_try_at` and `last_error`. A field the source no longer returns keeps its value. Old fields of a source go only when the user changes its reference or resets the data.
- It uses what exists (`GameInfoJob`, `ScreenScraperService`, `MediaScraper::storeCover`) with their pauses and rate limits. It writes only the part of the chosen source. Overrides stay. The result is one line per source and kind (found, no match, refused, allowance used up). The cost is stated before it is spent.

### R5: sources and their order

The user orders the sources per kind of data; kinds, default order, screen and table are in [12.3](#123-u13-the-sources-and-their-order).

- Changing the order changes no stored data.
- The resolver is one function in the device layer (`GameInfoResolver`, no network, no threads), used by panel, list and API, so they cannot disagree.

### R1: identity, renames and moves

3.1 to 3.9 are the design. In short:

- Every game has an id from its first sight. The scan reconciles before it creates.
- A move is recognized by `arc1`, by `fp1` (and `crc32` for games with user data), and only when exactly one candidate matches. Otherwise the game is `ambiguous` or has a `proposal`, and the API lists the candidates.
- A confirmed move updates `tbl_game_file`, keeps the old path in `tbl_file_path_history`, and the following **follow without a rewrite of any list**: list entries find the game through `gam_id`; the API `uid` stays because it is built from `uid_seed`; the cover is copied to the new file name when the old name had one and the new has none (the old file stays).
- A file that the new list leaves out but that is still where it was is `unlisted`, not lost: it is no game, lies deeper than the scan reads, or the list is a jump start's (Issue #12, 2026-12-31). A case-only rename is still a move.
- A known path that holds another ROM, while the ROM it held is at a new path, is two events: the known file moved, and the old path holds a new file. The ROM id cache takes a file of the same size and time for unchanged, so a known file is read again when a new path holds its ROM (Issue #12, 2026-12-31). Not handled: two files that only swap their names; the entries stay with the paths.
- States as the API reports them for a file: `ok`, `offline`, `missing`, `ambiguous`, `proposal`, `unlisted`; and for a move that just happened, `moved` until acknowledged (a `tbl_prop` row).
- The user resolves `ambiguous` and `proposal` with `locate` (choose a candidate), `missing` by leaving it, restoring the file, locating it elsewhere or forgetting the entry (`POST …/forget`). A restored file is found when the lost games are read, without a scan (2026-12-31). The missing games are one list (`GET /library/curation?state=missing`).
- **Present is not the same as startable.** A game can be there while its core or a ROM set it needs is not (after `update_all`). That comes from the Arcade and core checks, is shown as its own state in the API, and never marks a file `missing` or touches user data. Hidden by the user is a third, separate thing.
- **The first read.** The first release with the database has no inventory in it. At the first start the GUI reads the library once, with the progress page (part 7, stage 1; as long as "Build game list" takes today). Existing favorites, playlists and source data keep their old files until the wizard release, and
  find their games by path and key.

### R12 and R13: other systems, other names

- 3.2 is the design: a work links games; `tbl_game_title` holds every name; the evidence ladder W1 to W5 decides links; the user's choice wins.
- Search matches every name. The list shows the game under its own name and says which other name matched.
- The API shows `alsoOn` and `names`; linking and unlinking are user writes in the edit log (`tbl_game_edit`, field `tbl_work`, old and new work id).
- Sources are asked per game, not per work: each game keeps its own refs and data. A screen that wants the "best" description of a work picks it from its games by the source order.

### R9, R10, R11 and the non-functional requirements

- A game nobody touched shows what it shows today: the scan's title and facts, the sources in today's order. The one change: a sure match gives the game its proper name (R4).
- The database is the only store for the inventory and the user data after the migration releases; no flat file is written next to it (DATABASE.md rule 9).
- No `BLOB` anywhere. Covers, screenshots, videos and downloads remain files; the database holds their paths.
- No database read in the render path. Names and resolved facts are in memory; the rest is loaded when a panel or an API call needs it.
- Backup: the database is part of the GUI settings backup as a consistent snapshot, and has its own automatic backups (DATABASE.md section 9). A restore on another card works because paths are relative to a root and the scan reconciles by fingerprint.
- Privacy and rights: fingerprints stay on the device. No game data is fetched or served. A reference is a public database ID.
- Tests: schema and migration tests of DATABASE.md; resolver (each layer wins in turn); the scan table of 3.9 case by case (new, unchanged, moved, ambiguous, copied, replaced, offline, missing, joined to a group); an unchanged library writes nothing; the hash job's pacing and resume; name in sort order and search;
  a chosen cover survives an overwrite run; one test per row of the checklist in part 8; API tests like the existing ones.

---

## 5. Operation

### Delimitation

Curating is not done on the device with a controller. Looking through a collection, typing a name, a year and a description, searching an external database and choosing among results is a keyboard and screen job, and often a bulk job. A controller would make it unusable, so
**no editing screens are built into the GUI** (decision 2026-12-27).
The feedback asks for simple corrections in the GUI; the owner keeps it API only for now (2026-12-28), and the management is built in the companion app. GUI and clients use the same curation calls of the device layer, so screens can be added later without a second way into the data.

### API first, MCP as the main client

- Every function of part 4 is an API call first. The MCP tool is a thin face on the call (as for the rest of the server), with the same checks.
- **A PC is required.** The assistant or a script talks to the MiSTer over the local network, with the token the GUI already issues.
- **An LLM is the natural interactive tool for it.** It reads the user's wish ("these Neo Geo names are cryptic"), reads the library through the API, proposes changes, and applies them after confirmation. It knows game titles; the library knows what is on the card. The use cases are in part 6.
- The calls for scripts and other tools are the same ones, so nothing is MCP-only.

### What the GUI does

- It shows the corrected values wherever the game appears. No new screen is needed for that.
- The pages the database itself needs: the progress page of the first library read, the migration wizard (DATABASE.md section 11), and in Settings the database state (backups, size, "Delete the old files"). Each works in Full HD, 480p and 240p.
- Settings has the source order (a small list of the sources per kind of data), because settings are reachable there and by `/gui/settings`.
- Optional and small: a read-only **Library, Curated games** table (game, system, state) so the owner can see what a run did without a PC. Actions stay in the API.
- The existing "Set different box art" picker stays. It now also records the file, its source and the choice in `tbl_game_media`.

### API surface

| Stage | Call | Purpose |
|---|---|---|
| 1 | `GET /library/curation` | Games with a state other than `ok`, or with user data; filters `system`, `gfl_state`, `curated`, `q`; paged |
| 1 | `GET /games/{uid}` | Shows the resolved values, `curated`, the file states, `names` (all titles with their source) and `alsoOn` (the games of the same work, with the link source) |
| 1 | `GET /games?q=` | Searches every name of every game; a hit on an alias says which name matched |
| 1 | `GET /library/duplicates` | Duplicate groups by kind (`hashed: n of N` says how complete) |
| 1 | `POST /library/curation/{gameId}/locate` | Choose the file for an ambiguous or missing game |
| 1 | `POST /library/curation/check` | Run the reconcile on the current inventory without a scan |
| 1 | `GET /gui` | Adds the database state, the hash job's progress, the backups |
| 2 | `GET /games/{uid}/curation` | Every field with value, source and `overridden`; references; chosen media; file states |
| 2 | `PATCH /games/{uid}/curation` | `{"name": "...", "year": "1994", "genre": null}`; a string sets, `null` resets |
| 2 | `POST /library/curation/batch` | Up to 50 games per call, each `{uid, set, reset}`; `dryRun=true` returns what would change; one result per game; one `ged_batch_id` |
| 2 | `GET /library/curation/edits` and `POST .../edits/{batchId}/undo` | The log, and undoing one batch |
| 2 | `PUT /games/{uid}/work` | `{"sameAs": "<uid>"}` links the game into the work of another one (`work.source` = `user`); `DELETE` separates it |
| 2 | `DELETE /games/{uid}/curation` | Remove the game's user overrides |
| 4 | `POST /games/{uid}/refresh` | `{"sources": [...], "data": [...]}`, `202` and a job; event `refresh` |
| 5 | `GET /games/{uid}/identify?source=&q=` | Search results of one source (title, year, platform, id) |
| 5 | `PUT/DELETE /games/{uid}/refs/{source}` | `{"id": "1234"}` or `{"none": true}` |
| 8 | `POST /library/curation/files/{fileId}/move`, `POST .../games/{uid}/split`, `POST .../games/{uid}/merge` | Regroup with `dryRun`; conflicting values are listed and the user chooses |
| 9 | `GET /library/curation/export`, `POST .../import` | Curated data as a versioned JSON file |
| 5 | `GET /library/curation/attention?system=` | Games with no cover, no info, only a fuzzy match, or a file state other than `ok` |
| 6 | `GET/PATCH /gui/settings` | Keys for the source order |

Rules for all of them: the token is needed, writes need "Allow control" and are refused in Kiosk mode (`403 kiosk_locked`), long jobs return `202`, text from the client is checked (length, characters, format) and never run. Every write answers with the new resolved value and the old one. Batch calls are applied game by
game and report per game, so one bad entry does not discard the rest. Every answer carries the game's `rev`; a write may name the `rev` it was based on and is refused (`409`) when the game has changed since, so a bulk run does not overwrite a newer correction. While the library is being read for the first time, the calls that need the registry answer `503 library_reading`.

### The companion app

[MiSTer Pat's GUI Companion](https://github.com/pat-east/mister-pats-gui-companion) is the desktop app of the project (Electron, plain HTML and JavaScript, developed on macOS, also runs on Windows 11 and Linux; status 2026-12-31, version 1.0.0 not released yet). It settles the earlier question of which graphical tool to start with: no web page served by the MiSTer and no second proof of concept.

- **A client of the public API only.** No SSH, no FTP, no library of its own. What the API does not offer, the app does not show.
- **Curation it offers today:** favorites, playlists (icon, many games from a list of titles), covers, rename and delete of game files, lost games. For one game (**Title, versions and game info**): change the title, add another game to it, split files off, choose the version that starts, name the ScreenScraper game, fetch its data at once, history and undo. Merge and split suggestions by kind and system, with dismiss. It keeps "Change title" (metadata) apart from "Rename file".
- **What is still missing there** follows the checklist above: it has screens for everything the API offers for curation, except the choice of single kinds of data for a fetch.
- **Order:** a stage is done with its API, MCP tools, guide and tests in this repository. The matching screens follow in the companion's repository and do not hold up a stage or a release.
- **Versions:** the app has to cope with a GUI that does not have a call yet, so it shows curation only where the API answers.

The API contract in `docs/openapi.yaml` is what the companion and any other client build against, so each stage must keep it complete.

---

## 6. MCP use cases

Each case names the user's wish, the tools involved and the safeguards. The tool names are the proposal; each is a face on the call in part 5.

New prompt: **`curate-collection`** (argument: what the user wants). It tells the model the order of work: read the guide `curating-your-collection`, look at the state (`list_systems`, `list_games_needing_attention`), propose changes as a table, ask before writing more than one game, use `dryRun`, write in batches, report what changed.
The guide ships with the GUI like the other help guides (`docs/help/curating-your-collection.md`).

**Safeguards for all cases**

- Writes are refused without "Allow control" and in Kiosk mode.
- Bulk edits start with a **backup** (made by the start of a batch call, DATABASE.md section 9) and a `dryRun`. The assistant shows the proposed table and waits for a yes.
- At most 50 games per call. Every write answers with the old and the new value, and the edit log can undo a whole batch.
- Texts that the model produces are data: they are length-checked and never executed. Names and descriptions come from the user or from a source: if a value is not known, the assistant leaves the field alone.

| # | Use case | What the user says | Tools |
|---|---|---|---|
| U1 | Correct one game | "aof2 is Art of Fighting 2, fix it and get its data." | `resolve_games`, `set_game_fields` (name), `refresh_game` |
| U2 | Audit a system | "What is wrong in my Neo Geo list?" | `list_games_needing_attention`, `get_game_curation` |
| U3 | Fix cryptic names in bulk | "Give all Neo Geo sets their real titles." | `list_games` (system), `batch_set_game_fields` with `dryRun`, then the real call |
| U4 | Link to the right database entry | "It found the wrong game on ScreenScraper." | `identify_game`, user picks, `set_game_reference`, `refresh_game` |
| U5 | Fill gaps | "Fetch missing descriptions and covers, ScreenScraper only." | `list_games_needing_attention`, `refresh_game` per game (paced by the service) |
| U6 | Own picture as cover | "Use this scan as the cover." | `prepare_boxart_upload` (exists), `set_game_boxart` (exists, records the choice) |
| U7 | After reorganizing files | "I moved my ROMs into region folders on the PC." | `start_library_scan`, `list_curated_games` (state `ambiguous`, `proposal`), `locate_curated_game` |
| U8 | Review what was curated | "Show me everything I changed." | `list_curated_games`, `get_game_curation`, `list_edits` |
| U9 | Undo | "Put Street Fighter II back as it was." | `reset_game_fields`, `undo_batch` |
| U10 | Prefer another source | "I want LaunchBox ratings and ScreenScraper descriptions." | `get_gui_settings`, `update_gui_settings` (source order) |
| U13 | Fix a wrong grouping (stage 8) | "These two entries are one game." / "This disk belongs elsewhere." | `list_duplicates`, `merge_games`, `split_game`, `move_game_file` |
| U14 | Take the curation along (stage 9) | "Save my corrections." | `export_curation`, `import_curation` |
| U12 | Link the same game | "Beyond Oasis and Story of Thor are the same game." / "Which of my games are on other systems too?" | `get_game_by_uid` (`alsoOn`, `names`), `link_games`, `unlink_game`, `list_duplicates` |
| U11 | Safe before a big edit | "Back up first." | `create_gui_backup` |

### U1: correct one game
The assistant finds the game by file name (`resolve_games`), sets the name, then refreshes with the corrected name. It reports what came back per source. If the source found nothing, it goes on to U4.

### U2: audit a system
`list_games_needing_attention` returns games with no cover, no info, only a `fuzzy` match, or a file state other than `ok`, with the reason per game. The assistant groups them (abbreviated names, other regional titles, ambiguous matches) and proposes an action for each group, not one per game.

### U3: cryptic names in bulk
The assistant reads the games of a system (title, file name, catalog name if there is one). It proposes titles it is sure of, as a table (file name, current name, proposed name, how it knows). Titles it is not sure of are listed apart and left alone. After the user's yes it writes in batches of 50, and then refreshes the games whose
name changed, so the sources are asked with the right title.

### U4: link to the right entry
`identify_game` returns the results of one source for a search text. The assistant shows them (title, year, platform, id) and the user chooses. Setting the reference refreshes that source for the game at once. `none` is available when the source simply does not have the game.

### U5: fill gaps
Refresh is slow by design (1.3 s per request for ScreenScraper, an allowance for TheGamesDB). The assistant tells the user the number and the time first, runs the calls one after the other, and stops when the service says the allowance is used up.

### U6: own picture
The existing upload flow. The choice is recorded, so no later run replaces the cover.

### U7: after reorganizing files
After a scan, the reconcile result lists moved, ambiguous, proposed and missing files. Moved ones need no action. For ambiguous and proposed ones the assistant lists the candidates with their relative paths and sizes and asks. Missing files stay until the user decides. A drive that was unplugged shows as `offline`, and
the assistant says so rather than treating it as missing. It also says how far the hash job is: a file that was not hashed before it moved can only be proposed.

### U8 and U9: review and undo
Every game's user data can be read and shown as a table. The edit log lists changes by game, field, time and actor, and an undo takes back a whole batch.

### U12: the same game elsewhere
The assistant reads `alsoOn` and `names` of a game and shows where else it is and under which names. It can propose games with the same or a similar name on other systems (`same_name`, `similar_title`), and link or unlink after the user's yes. It never links on a guess alone.

### U10 and U11: settings and backup
The source order is a setting like others. A backup before a large run is a normal step of the guide, and the batch call takes one itself.

### What the assistant is not for
It does not download or find game files, does not rename or delete files on the card, and does not invent metadata. Those limits are the same as the rest of the project and are repeated in the guide.

---

## 7. Stages

Each stage is releasable alone and ships its API, its MCP tools, its guide text and its tests. The database is the owner's primary source from stage 1 on, and the flat files of options, lists and source data go with the wizard in stage 3.

| # | Stage | Requirements | Depends on |
|---|---|---|---|
| 0 | **Foundation**: SQLite pinned, access layer, migrations, write queue, backups, spike S0 on the device (DATABASE.md, phase 1) | R10, R11 | none |
| 1 | **Registry**: the inventory in the database (`tbl_root`, `tbl_system`, `tbl_game`, `tbl_game_file`, scan facts), the scan writes only differences, `Library` reads from it, a first library read with a progress page, the hash job, reconcile (moves, offline, missing, ambiguous), `uid_seed`, the state API, **works and names** (`tbl_work`, `tbl_game_title`, automatic links, search over all names) | R1, R10 | 0 |
| 2 | **Overrides**: `tbl_game_field`, `tbl_game_media`, `tbl_game_edit`, the resolver, name and facts, the chosen cover, `curation` API with batch and `dryRun`, undo, MCP tools, guide and prompt | R4, R6, R7 | 1 |
| 3 | **Migration wizard**: options, secrets, favorites, playlists, history, version choice, misses and source data move into the database; the old stores leave the code (DATABASE.md, phase 3) | R10 | 2 |
| 4 | **Refresh one game** | R3 | 2 |
| 5 | **References and identify**, the attention list | R2 | 2, 4 |
| 6 | **Source order**, and the Libretro and LaunchBox matches as `tbl_source_field` rows (3.14, question 6) | R5 | 3 |
| 7 | **ScreenScraper for whole systems**, computer systems | R5 | 5, 6 |
| 8 | **Merge, split, move a file** | R6 | 2 |
| 9 | **Export and import** of curated data | R6 | 2, 5 |
| beside | Curation screens in the companion app (its own repository) | R8 | the API of the stage they show |

Stage 7 in short: ScreenScraper becomes a source of a library-wide run. It is announced with the number of games and the estimated time, can be paused and resumed, survives a restart (the list of done games is `tbl_job_item`), and stops at the account's allowance. The pace follows what ScreenScraper reports for the configured account (requests per day and per minute, parallel requests), within its API rules and our own limits; the careful values are the fallback. Lookup order per game: stored reference, then ROM name and size, then title. What the API accepts
without hashing the file is checked first (`docs/SCREENSCRAPER.md`), so large files are never read in full; `crc32` is only used where the user switches it on.

Display modes: the GUI gets no new editing screen. What it shows (corrected values in lists, tiles, panels, Home, the screensaver; the progress page of the first read; the wizard; the database settings; the source-order setting; the optional read-only table) is checked in Full HD, 480p and 240p, with golden images, as every other screen. Mockups for the three modes come before the code of each stage.

Docs to update as each stage is built: `docs/API.md`, `docs/openapi.yaml`, `docs/help/` (the guide), `docs/LIBRARY.md` (the scan writes the database), `docs/DESIGN.md` (only if a table is added), `README.md`, `CHANGELOG.md` at release.

---

## 8. Checklist against the issue

| Expected behavior in the issue | Stage | How |
|---|---|---|
| A manually assigned external reference survives a library rebuild | 5 | `tbl_game_ref` is user data; the scan never writes it |
| A corrected name survives later scrapes | 2 | `tbl_game_field` is above every source |
| One provider's update does not overwrite another's | exists, 3 | One `tbl_source_part` and its `tbl_source_field` rows per source |
| Changing source priorities does not modify stored data | 6 | The order is an option read by the resolver |
| Chosen artwork stays unless the user replaces it | 2 | `tbl_game_media.gmd_chosen`; runs skip such games |
| Rename or move keeps metadata, favorites, playlists | 1 | The game id and `tbl_file_path_history`; lists hang on `gam_id` |
| Ambiguous identities are not merged or reassigned | 1 | Ambiguous means nobody gets the file; the user decides by `locate` |
| Existing libraries migrate without losing data | 1, 3 | A first read for the registry; the wizard with a full copy of every old file |
| The same game on other systems and under other names is derivable; search finds every name | 1, 2 | `tbl_work`, `tbl_game.gam_wrk_id`, `tbl_game_title`; links by shared external id, by name after confirmation, user links win |
| The library is usable without curation | all | Defaults in the schema's absence of rows; today's order and titles |
| An assistant can find and fix wrong games through the API | 1 to 5 | Parts 5 and 6 |

---

## 9. Open decisions

Recommendation first. The schema questions are in 3.14. **Nothing is frozen before the measurements of [DB-MEASUREMENTS.md](DB-MEASUREMENTS.md) are in** (owner, 2026-12-27: what does not work, does not get built).

1. **Read-only "Curated games" table in Settings?** Yes, small, so the owner sees the result of a run without a PC.
2. **Source order in Settings as well as by API?** Yes; it is an option and options live there.
3. **How long may the first library read take?** It takes as long as "Build game list" does today; the progress page says so. The alternative, filling the registry from the old `gamesdb/*.tsv` without touching the card, needs a second code path for the same result. Recommendation: read again.
4. **Hash job: idle only, about 5 MB/s?** Yes. Visible progress in `GET /gui`, and a switch to pause it.
5. **Is `fp1` (up to 256 KiB per file) enough?** For finding moves, yes; a tie is never resolved by itself, and games with user data need `crc32` too.
6. **Sort by the displayed name?** Yes. The list cache applies the names while it is built.
7. **Name override with versions not grouped:** applies to the whole game, labels stay; no per-file names.
8. **Neo Geo catalog:** read the core's `romsets.xml` from the card if there. To check on the owner's device, read only: where it is and whether it covers the user's sets.
9. ~~**Proof-of-concept web page.**~~ Decided: the companion app exists, in its own repository (part 5).
10. **Reply to Issue #12:** after this plan is agreed. The direction fits, curation comes through the API and MCP on top of a database that identifies every game, the graphical tool is the companion app; editing in the GUI is not planned for now. Posted only when the owner says so.

---

## 10. Feedback on Issue #12

The requester's review of this plan and of [DATABASE.md](DATABASE.md) (2026-12-28), point by point. His priorities: identity independent of file layout, curated data preserved, lasting and correctable references, robust with regular MiSTer updates, basic curation in the frontend, the rest by API or MCP.

| # | Point | Outcome | Where |
|---|---|---|---|
| 1 | Neither path nor hash alone identifies a file or a game | Covered by the evidence ladder; added: another file under the old path (`replaced`) | D6, 3.2 |
| 2 | Disc and disk sets are not alternative versions; `.m3u`, `.mgl`, `.cue` | Covered by `disc`, `side`, `role`, `label`; added `.m3u` | 3.2 |
| 3 | Merge and split without losing curation | Taken over, stage 8 | D11 |
| 4 | No automatic links across systems by name | Taken over: suggestions only | 3.2, W4 |
| 5 | References last; automatic ones are reused, identifying is not refreshing | Taken over | R2 |
| 6 | A failed or thinner scrape removes nothing | Taken over | R3 |
| 7 | Resolved names everywhere; preferred region and language, fallbacks | Taken over | R4, R5 |
| 8 | ScreenScraper pace follows the account | Taken over, stage 7 | part 7 |
| 9 | Missing is not deleted, not startable is not missing, no harm from a broken scan | Taken over | 3.9, R1 |
| 10 | Basic corrections in the GUI | **Not for now** (owner): API only, screens in the companion app | part 5 |
| 11 | Versioned export and import of curated data | Taken over, stage 9 | part 5 |
| 12 | Own media apart from the user's files | Taken over | R4 and R6 |
| 13 | Integrity and concurrent edits | Taken over: `rev`, consistency check | part 5, DATABASE.md 8 and 9 |
| 14 | `synchronous=NORMAL` can lose the last user edits | Taken over: user changes are written durably | DATABASE.md 3 and 8 |
| 15 | Additive is not the same as compatible for older releases | Taken over: a lowest writing version in the file | DATABASE.md 7 |
| 16 | Documented places, backup and restore procedure | Taken over | DATABASE.md 9 |

The export of point 11 names each game by its id **and** by what finds it again on another card (system, file paths, sizes, hashes, references), and carries overrides, references, chosen media, work links, groupings, favorites and playlists, with a format version. An import matches like a scan does, writes nothing on a doubtful match and reports it.

---

## 11. Solutions per problem (2026-12-29)

One solution per group of problems of 1.1, checked against the schema as built (`Migrations.cpp`, revision 6), then the operations,
first as API calls, then as MCP tools. "New" means not built. Where this differs from parts 5 and 6, this part decides.

`entryId` is the database's id of a game (`gam_id`). It stays when files move and is what curation calls take; `GET /games/{uid}`
would carry it too (new).

### 11.1 Two things to settle first

1. **The GUI still shows games by file name.** Lists, grouping of versions and titles come from the names of the files, not from
   `tbl_game` and `tbl_game_title`. A manual name (S1) or a merge (S4) would be stored and not be visible. MILESTONES 3.4 (screens
   by game id) comes before them.
2. **One reference and one source part per game and source.** `tbl_game_ref` and `tbl_source_part` have the key (game, source).
   After merging *The Minish Cap* with *Zelda no Densetsu*, a source that keeps one entry per region (TheGamesDB does) has two
   entries for one game, and only one can be stored. **This is the one gap of the schema.** Choices: a region in both keys (a key
   cannot be changed by an additive step, so this has to happen before the database is released), or one leading reference per
   source, with the other entry's regional name and cover kept in `tbl_game_title` and `tbl_game_media`, which have a region.
   **Answered (Issue #12, 2026-12-29):** one leading reference per source is enough when regional names and artwork can be chosen on their own. The key stays (game, source).

### 11.2 Solutions and the data model

| # | Solves | Solution | Where it is stored | Schema |
|---|---|---|---|---|
| S1 Names | P1, P2 | A manual name above the names of the sources, the catalog and the file; search finds all of them | `tbl_game_field` (`name`) is what counts; `tbl_game_title` (`user`) for search | fits |
| S2 Match | P3, P4 | Search a source, choose the entry or enter its ID, then fetch that game again. "This source has no such game" is an answer | `tbl_game_ref`, `tbl_source_part`, `tbl_source_field` | fits, see 11.1 |
| S3 Facts and text | P16 to P18 | Manual value per field, else the sources in the user's order; a description per language | `tbl_game_field`, `tbl_source_field`; language in the field name (`overview:de`) | fits |
| S4 Merge | P5, P6 | The files and names of one entry go to the other; values the user set in both are chosen by the user | `tbl_game_file.gfl_gam_id`, `tbl_game_title`, `tbl_list_entry.lse_gam_id`; the old id in `tbl_prop` (`merged_into`); `tbl_game_edit` for undo | fits, see 11.1 |
| S5 Split | P7 | Chosen files become an entry of their own | as S4, new rows in `tbl_game` and `tbl_work` | fits |
| S6 Versions | P9, P11 | A region order for the library, a chosen file per game; a wrong region of a file can be corrected | option `region_order`, `tbl_prop` `preferred_file`, `tbl_prop` file `region` | fits |
| S7 Media | P10 to P15 | Per game and kind: fetch from a source, choose among candidates or upload; a chosen one is never replaced by a run | `tbl_game_media` (kind `boxart`, `screenshot`, `video`), files on the card | fits |
| S8 Hide and kind | P21, P23 | Hide one entry; mark it as hack, translation, beta, homebrew or "no game" | `tbl_prop` game `hidden`, `kind` | fits |
| S9 Links | P24 | Say that two entries are the same work or a series; no merge | `tbl_work`, `tbl_game.gam_wrk_id`, `tbl_prop` work `series` | fits |
| S10 Files | P8, P19, P20, P22 | Moves follow by fingerprint, else `locate`; duplicates, broken and misplaced files are reported, the user fixes the files | `tbl_file_hash`, `tbl_game_candidate`, `dup.ok` in `tbl_prop` | fits, moves built |

For all of them: every change is logged in `tbl_game_edit` (undo), raises `rev` in `tbl_prop` (no silent overwrite), and is in the
export (U12, `GET /library/curation/export`).

### 11.3 Operations: API

| Operation | Call | For | State |
|---|---|---|---|
| What needs attention | `GET /library/curation/attention?system=&problem=` | all | new |
| Everything about one entry: values with their source, references, media, files | `GET /library/curation/{entryId}` | all | new |
| Set or reset fields | `PATCH /library/curation/{entryId}` `{"name": "…", "genre": null}` | S1, S3 | new |
| The same for up to 50 entries | `POST /library/curation/batch` with `dryRun` | S1, S3, S8 | new |
| Search a source | `GET /library/curation/{entryId}/matches?source=&q=` | S2 | new |
| Set, remove or deny a reference | `PUT/DELETE /library/curation/{entryId}/refs/{source}` | S2 | new |
| Fetch one game again | `POST /library/curation/{entryId}/refresh` `{"sources": [], "data": []}`, a job | S2, S3, S7 | new |
| Candidate pictures of a kind | `GET /library/curation/{entryId}/media?kind=` | S7 | new |
| Choose a candidate | `PUT /library/curation/{entryId}/media/{kind}` | S7 | new |
| Upload an own picture | `PUT /games/{uid}/artworks/boxart` | S7 | built for box art; screenshots and video new |
| Merge | `POST /library/curation/{baseId}/merge` `{"add": "…", "dryRun": true}` | S4 | new |
| Split | `POST /library/curation/{entryId}/split` `{"fileIds": [], "dryRun": true}` | S5 | new |
| Preferred file, region of a file | `PATCH /library/curation/{entryId}` `{"preferredFile": …}`; `PATCH …/files/{fileId}` `{"region": "eu"}` | S6 | new |
| Region order, source order | `PATCH /gui/settings` | S3, S6 | new keys |
| Hide, mark the kind | `PATCH /library/curation/{entryId}` `{"hidden": true, "kind": "hack"}` | S8 | new |
| Link and unlink | `PUT/DELETE /library/curation/{entryId}/work` | S9 | new |
| Lost games, their targets, assign | `GET /library/curation`, `GET …/targets`, `POST …/locate` | S10 | **built** |
| Duplicates | `GET /library/duplicates` | S4, S10 | new |
| History and undo | `GET /library/curation/edits`, `POST …/edits/{batchId}/undo` | all | new |

Rules as in part 5: writes need "Allow control" and are refused in Kiosk mode, `dryRun` before anything that touches more than one
value, long runs answer `202` with a job.

### 11.4 Operations: MCP

An assistant works in the order: find the problem, look, propose, ask, write, report. One tool per intent, not one per call.

| Tool | Calls | Writes | What the assistant must do |
|---|---|---|---|
| `list_games_needing_attention` | attention, duplicates | no | say how complete the answer is (fingerprints, sources asked) |
| `get_game_curation` | one entry | no | **built**; read it before proposing a change |
| `set_game_fields` | `PATCH`, batch | yes | **built** for the name, one game per call; never invent a value; `dryRun` and a table for more than one game |
| `identify_game` | matches | no | show title, year, platform and ID; let the user pick when more than one fits |
| `set_game_reference` | refs | yes | |
| `refresh_game` | refresh | yes | state the cost against the source's allowance first |
| `list_game_media`, `choose_game_media` | media | yes | show which picture is meant |
| `prepare_boxart_upload`, `set_game_boxart` | upload | yes | built |
| `merge_games`, `split_game` | merge, split | yes | **built**; `dryRun`, show which values collide, ask |
| `set_game_visibility` | `hidden`, `kind` | yes | |
| `link_games` | work | yes | only on the user's word, not by similar titles alone |
| `list_lost_games`, `list_locate_targets`, `locate_game` | curation | `locate` | **built**; `dryRun` first |
| `list_edits`, `undo_changes` | edits | undo | **built** |

The prompt `curate-collection` and the guide `curating-your-collection` (part 6) tell the model this order.

### 11.5 Suggested order

S1 with 3.4 (names visible), then S2 with fetching one game, S7, S4 and S5, S3 and S6, S8 and S9. S2 comes early because wrong
matches spoil names, facts and pictures at once.

---

## 12. All use cases with a proposal (2026-12-30)

U1 to U12 are in MILESTONES.md, U13 to U20 come from the second round of Issue #12 (2026-12-29; the MCP cases of part 6 have their own numbers); U21 is the owner's (2026-12-30), U22 comes from Issue #20 and U23 from Issue #19 (2026-12-31). The owner's notes of 2026-12-30 on U13, U14, U15 and U19 are taken in. Where this part differs from parts 4 to 6 and 11, this part decides.

### 12.1 What the requester confirmed

- The approach, API and MCP first, the companion app as the graphical tool. Basic corrections in the GUI are still wished for later.
- One entry per system, a preferred name and cover, shared information, the versions to choose from.
- One leading reference per source, if regional names and artwork can be chosen on their own.
- Identical titles alone do not make one game. Games are grouped only when they belong together.
- No grouping across systems. A link between games is welcome (`tbl_work`).
- Priorities: wrong or missing identification, artwork, names, grouping, facts, and keeping curated data when files move.

Not part of the project: contributing corrections to the external databases. A refresh picks up a correction made there, and the user's own values stay on top.

### 12.2 Use cases and proposals

**Switching to the database** (on for every device since 0.10.21, owner 2026-12-30)

| # | The user | Proposal | State | Open |
|---|---|---|---|---|
| U1 | updates with a grown library | the wizard takes over lists, favorites, playlists and settings; the old files stay | built | wizard not repeated on a device; a test database that was switched off again is used stale |
| U2 | starts the GUI for the first time | the first library read creates the database, no wizard | built | not tried on a device |
| U3 | moves or renames ROMs | fingerprints find the files again; what cannot be decided waits for `locate` | built, tried on a device | none |
| U4 | starts without the USB drive | the drive's games are offline, nothing is deleted | built | drive not unplugged on a device |
| U5 | sets a favorite and switches off | user changes are written durably | built | plug not pulled on a device |
| U6 | restores a backup | favorites, playlists, version choice and settings come back | built, tried on a device | none |
| U7 | installs the previous release | a lowest writing version keeps an older program from writing | built | tried on the host only |

**Curation**

| # | The user wants | Example | Proposal | State | Open |
|---|---|---|---|---|---|
| U8 | a right name | `aof2.zip`, QS Defenda | a manual name wins over the sources, the catalog and the file; screens go by game id (MILESTONES 3.4) so it shows everywhere | designed | none |
| U9 | the right entry of a source | a wrong description | search the source, choose or enter the ID, fetch that game again; "not in this source" is an answer | designed | none |
| U10 | the preferred version to start | the European ROM | the region order of 12.4; a version chosen by hand wins | designed | which revision starts within a region |
| U11 | to merge or split entries | *Beyond Oasis* and *The Story of Thor*, *Trials of Mana*, *Congo Bongo* and *Tip Top* | merge and split move files between entries; where both have own values the user chooses; undo | designed | none |
| U12 | to take the corrections along | a new card | export and import of curated data, matched like a scan | designed | none |
| U13 | an own order of the sources | ScreenScraper, then LaunchBox for a missing description | a table with a priority per kind of data and source (12.3) | built (0.11.1) | not tried on a device |
| U14 | region and language on screen | European Mega Drive box art with the US ROM | region order with six presets, a language, and a choice whether pictures follow the ROM (12.4) | designed, partly new | the choice for pictures; the languages |
| U15 | systems named as in the region | Genesis or Mega Drive | the display name follows the first region of the order (12.4) | designed now | names of single systems; change for existing users |
| U16 | one kind of data for one game | only the cover | refresh with `data` (info, box art, screenshot, video) | designed | none |
| U17 | an ID from another platform | Batman (Arcade) is under Atari Classics at ScreenScraper | a manually set ID is accepted for any platform, with a note that it differs; search with `platform=any` | designed now | does ScreenScraper answer a request by ID without the matching platform? |
| U18 | files shown as what they are | Decathlon Day 1 and 2, eight programs of Black Crystal, the character disk of Bard's Tale II | the entries are merged (U11); each file gets a label and a role (`boot`, `data`, `save`, `program`, `character`, `part`) that a scan never changes | designed now | how the version list shows parts |
| U19 | games with the same title apart | Donkey Kong and a Crazy Kong bootleg | by hand with split (owner, 2026-12-30). The split stays: files keep their entry, and a new file joins neither when two entries carry its title | covered by U11 | the second half of the rule is not built |
| U20 | another cover or screenshot | the screenshot of QS Defenda | choose among the candidates of the sources or upload an own picture; a chosen one is never replaced by a run | designed | screenshot upload is new |
| U21 | "Not a game" out of the lists | `MacLC.nvr` (the save memory of a Mac core), `hp715.eep`, a script, a BIOS dump | what an entry is (game, hack, demo, not a game) is game metadata like the genre: the field `kind`, which the scan may fill from the name and the user's value overrides. `not_a_game` leaves lists, counts, search, random and attract mode; the file stays untouched, the user's value can be taken back and a scan keeps it. A game the user only does not want to see is `hidden`, not `not_a_game`. Files that are never a game are left out by the scan itself (`SystemCatalog`), so nobody has to mark them | designed; the scan's list exists and leaves out save memory (`.nvr`, `.eep`; owner, 2026-12-30) | where a hidden entry is shown again; a system left without entries |
| U22 | chosen folders left out of the GUI, per system | other-region releases, `.nsf` music (`6 NSF-Music` under NES), betas, translations | a blacklist of folders per system, over the API first (owner, 2026-12-31; below) | built (API, MCP) | none |
| U23 | many curated lists per system, at hand where the system is | Racketboy, Retro-Sanctuary Top 100 | playlists assigned to a system, import from files (below) | agreed, not designed | see below |

**U22, requirements** (Issue #20, davidonabus, 2026-12-31, on v0.10.16):

1. The user chooses, per system, folders whose games do not appear in the GUI. The scan depth cannot do this: it cannot tell "US - A-F" from "Europe" at the same level.
2. Nothing on the card is changed: the files stay and the stock MiSTer menu still shows them. Renaming with a leading dot is therefore no way.
3. The choice is remembered for later scans.
4. Prepare box art leaves these folders out too, which saves many cover lookups in a large library.

Ways the request names, any of them would do: a step in Build game list after the choice of systems, with the system's top folders as checkboxes; a text file such as `mister-pat/skip-folders.txt` (system, tab, folder); a marker file `.mister-pat-skip` in the folder. It sees U22 as a simple first step towards P23.

**Decided** (owner, 2026-12-31): the user can put folders on a blacklist. It is built over the API first; the MCP tool and the companion app come on top, as for curation. A step in Build game list is not part of this.

**Built** (0.11.1):

- A rule is a folder below a system's games folder, at any depth, with everything under it; upper and lower case do not matter. It is kept in `tbl_prop` (scope `skip_folder`), holds for every drive with that system's folder and covers files added later.
- The rule hides, the scan still lists the files (they would otherwise count as lost). `src/device/SkippedFolders.h` matches, `DbGameDatabase` filters what is shown and counted; Prepare box art skips the files.
- A game with a version outside the folder stays. Favorites, playlists and Recently played keep what the user put there.
- A system whose files are all hidden does not show.

Open: a choice in the GUI itself (then in all display modes).

The specification is now [ISSUE-19-playlists-in-systems.md](issues/ISSUE-19-playlists-in-systems.md).

**U23, requirements** (Issue #19, davidonabus, 2026-12-31, on v0.10.16):

1. Playlists of one system are reachable from that system, not only on the Playlists tab: dozens of lists across 30 and more systems crowd one flat tab.
2. Several playlists can be assigned to one system (a couple dozen ranked lists for NES, for example).

The order of a list (a ranked "Top 100" against the alphabetical sort) is not part of curation (owner, 2026-12-31): it is "Order by" in the backlog of the README.

Proposed way (owner, 2026-12-31; the requester agreed, nothing to be built so far):

- **Assign playlists to a system.** They are shown up front on Systems tab, then the system.
- **Import playlists** from `.lpl`, `.xml` or `.mgl` files. Every game of the file is looked up in the library: is it there, and under which title? The lookup goes by the game, not the exact file name: an MGL naming `../../SNES/Super Metroid (Europe).sfc` also finds `Super Metroid (USA).sfc`. The import keeps the order of the file, so that "Order by" can use it.

Open: where on the system's page the lists appear (in all display modes); whether an assigned list stays on the Playlists tab; which `.xml` format; an `.mgl` usually names one game, so what makes up a list of them; what happens to games that are not found; where the import runs (API first, as for curation).

### 12.3 U13: the sources and their order

Beside the user's own values, the user gives the sources a priority, one order per kind of data (owner, 2027-01-01).

**The sources as they are in the code (2026-12-30).** There is no common class or interface: each is used directly, and the orders are fixed in the code.

| Source (`key`) | Classes | Delivers | Needs | How it answers |
|---|---|---|---|---|
| libretro (`libretro`) | `LibretroIndex`, `LibretroMetadata` | box art, screenshots, facts | nothing | local index and data set |
| LaunchBox (`launchbox`) | `LaunchBoxMetadata` | facts, rating, alternate names | nothing | local import |
| ScreenScraper.fr (`screenscraper`) | `ScreenScraperService`, `ScreenScraperCache`, `ScreenScraperNames` | box art, screenshots (refresh), video, description, facts, rating, regional names | developer and user account; a request pause | network |
| TheGamesDB (`thegamesdb`) | `TheGamesDBClient`, `TheGamesDbBoxart`, `TheGamesDbPlatforms` | box art, description, year, players | the user's API key; an allowance | network |
| Neo Geo catalog (`catalog`) | none | name | the core's `romsets.xml` | not built |

**Kinds and default.** The default order is libretro, LaunchBox, ScreenScraper, TheGamesDB for every kind. A list holds only the sources that deliver the kind.

| Kind (`key`) | Default order | Order today, fixed in the code |
|---|---|---|
| Title (`title`) | **File name**, LaunchBox, ScreenScraper, TheGamesDB | the file name |
| Box art (`boxart`) | libretro, ScreenScraper, TheGamesDB | libretro, TheGamesDB, ScreenScraper (`MediaScraper`) |
| Screenshots (`screenshot`) | libretro, TheGamesDB | TheGamesDB, then libretro (`GameScreenshotService`) |
| Video (`video`) | ScreenScraper | ScreenScraper |
| Description (`description`) | ScreenScraper, TheGamesDB | the same (`GameInfoStore::merged`) |
| Facts (`facts`) | libretro, LaunchBox, ScreenScraper, TheGamesDB | ScreenScraper, libretro, LaunchBox, TheGamesDB (`AppLibraryAdapter::detail`, `gamefacts::merge`) |
| Rating (`rating`) | LaunchBox, ScreenScraper | LaunchBox first |

- **File name** (`file`) is an entry of the title list and on top by default, so no title changes with an update. A source moved above it gives its title where it has one; the file name stays the last fallback.
- libretro is no title source: its names are the file names. LaunchBox gives a title to games it knows under several names; ScreenScraper and TheGamesDB keep theirs with the game's stored information, for games looked up since 0.11.1.
- ScreenScraper's screenshots come only with a fetch the user asks for (`…/refresh`), so it is no screenshot source of the order.
- A manual value is always first and is no entry of a list.
- A missing value comes from the next source; the fields of one game can come from several sources.
- Description, facts, rating and title act on the stored data at once. Box art, screenshots and videos act on what is fetched from then on; a picture that is there, and a chosen one, stay.
- Visible with the default: facts of libretro and LaunchBox now win over ScreenScraper's, ScreenScraper is asked for box art before TheGamesDB, and a game without screenshots gets libretro's one before TheGamesDB's four.
- The switches "use as box art source" (TheGamesDB) and ScreenScraper on or off stay the general switches. Off in a list is per kind.

**Screen: Settings, Game data, Data sources** (its own page)

```
Data sources
  Data          1.              2.              3.              4.
  General       Mixed
  Title         File name       LaunchBox       ScreenScraper   TheGamesDB
  Box art       libretro        ScreenScraper   TheGamesDB
  Screenshots   libretro        TheGamesDB
```

- A table: one row per kind, one column per place. A switched-off source takes no place.
- **General** orders the four sources and writes that order to every kind; in the title list File name keeps its place. It shows "Mixed" when the kinds differ.
- A row opens the kind's own table: No., Source, Used (Yes or No). **A** grabs the focused source, up and down move it, **A** drops it. While grabbed, **B** puts it back; otherwise **B** goes back.
- **X** switches a source off and on for the kind, **Y** restores the default order.
- No icons or flag glyphs in either table: they are unreadable on a CRT. On compact displays ScreenScraper and TheGamesDB are shortened in the overview; on 240 lines it shows the first two places and how many follow.
- All display modes: 480p and 240p scroll the page and keep every function. The layout check renders the page in all three.

```
Box art
  1  libretro
  2  ScreenScraper     (grabbed)
  3  TheGamesDB

  A Grab   X Off   Y Default   B Back
```

**Code.** `src/device/SourceOrder.{h,cpp}` holds the kinds, what delivers them and the user's order; the services stay as they are and ask it. A common `GameSource` interface around them is not built (it comes with U9 if that needs it).

**Table** (part of the released schema; no schema change):

```sql
CREATE TABLE IF NOT EXISTS tbl_source_priority (
    spr_kind     TEXT,      -- 'title', 'boxart', 'screenshot', 'video', 'description', 'facts', 'rating'
    spr_source   TEXT,      -- 'file', 'libretro', 'launchbox', 'screenscraper', 'thegamesdb', 'catalog'
    spr_priority INTEGER,   -- 1 is asked first
    spr_enabled  INTEGER,   -- 0: not asked for this kind
    PRIMARY KEY (spr_kind, spr_source)
) WITHOUT ROWID;
```

- **The kind is in the key** because each kind has its own order.
- **No rows means the default order.** A new source appears behind the user's ones without a migration.

### 12.4 U14 and U15: region and language

**Region order** (R4, owner 2026-12-28 and 2026-12-30). One setting, six presets, which are all orders of three regions: PAL, NTSC/U, NTSC/J. `NTSC/U → PAL → NTSC/J` is the default, then `NTSC/U → NTSC/J → PAL`, `PAL → NTSC/U → NTSC/J`, `PAL → NTSC/J → NTSC/U`, `NTSC/J → NTSC/U → PAL`, `NTSC/J → PAL → NTSC/U`.
**World** is not part of the presets. It comes right after the first region, then a file or value without a region, then the second and third region, then any other. PAL includes the European countries and Australia.

| What the setting decides | Covered |
|---|---|
| name, texts and pictures of a source | yes |
| which file starts, without a version chosen by hand | yes; files without a region rank like pictures without one (new, above) |
| a file with several regions, "(USA, Europe)" | yes, it counts for each |
| Korea, Brazil, China, Asia | not selectable; they count as "any other" |

**Built (2026-12-30).** Settings, Game data: **Region order**, **Pictures follow** (the order, the default, or the game file) and **Description language** (English, Deutsch, Français, Español, Italiano, Português; ScreenScraper texts fetched from then on). The order decides the system names, the ScreenScraper region, which libretro and TheGamesDB cover is taken, which cover of a group is shown, and the order in which versions are offered (region, then a release before a beta or prototype, then the higher revision). A game with several versions and no choice still asks; the preferred version is first in the list. Not built: the country of the language within PAL.

**System names (U15).** The display name follows the first region of the order. No setting of its own, no database change: the names belong to the system catalog in the code, and `sys_key`, folders and cores stay.

| `sys_key` | PAL | NTSC/U | NTSC/J |
|---|---|---|---|
| `MegaDrive` | Mega Drive | Genesis | Mega Drive |
| `MegaCD` | Mega-CD | Sega CD | Mega-CD |
| `S32X` | Mega Drive 32X | Genesis 32X | Super 32X |
| `TGFX16` | PC Engine | TurboGrafx-16 | PC Engine |
| `TGFX16-CD` | PC Engine CD | TurboGrafx-CD | PC Engine CD |
| `NES` | NES | NES | Famicom |
| `SNES` | SNES | SNES | Super Famicom |
| `ODYSSEY2` | Videopac G7000 | Odyssey 2 | Odyssey 2 |

The catalog's names stay as they are (lists, settings, the API); only what is drawn follows the region, and the lists are sorted by it. With the default order NTSC/U first, existing users see "Genesis" where it said "Mega Drive", and "Sega CD" for "Mega CD".

### 12.5 Data model

| Use case | Stored as | Change |
|---|---|---|
| U13 | `tbl_source_priority` | in the released schema |
| U14 | options `region_order`, `language`, `art.region_from`; names in `gtt_region`, pictures in `gmd_region` | new options |
| U15 | the region order; names in the system catalog | none |
| U16, U20 | `tbl_source_part`, `tbl_source_field`, `tbl_game_media` | none |
| U17 | `tbl_game_ref.grf_ref`; the platform as a `part` property | new property |
| U18 | `tbl_prop` scope `file`: `role`, `label`, `disc`, `side`; removed with the file, because its number can be used again | new values |
| U19 | `tbl_game_file.gfl_gam_id` as split sets it; the scan joins a new file only when exactly one entry has its title | behavior of the scan |
| U21 | `tbl_game_field` `kind` (the scan's in `tbl_source_field`); `tbl_prop` scope `game` `hidden` | new field |

The overview with the ER model is in DATABASE.md, section 4.

### 12.6 API and MCP

Additions to 11.3 and 11.4. All new.

| Call | Addition | Use case |
|---|---|---|
| `GET /library/sources` | the sources with their kinds, needs, state and priority | U13 |
| `PUT /library/sources/order` | `{"kind": "facts", "order": [...], "disabled": []}`; without `kind`: every kind; `null` restores the default | U13 |
| `GET /library/curation/{entryId}/matches` | `platform=any` or a platform of the source; each result names its platform and whether it matches the system | U17 |
| `PUT /library/curation/{entryId}/refs/{source}` | an ID of any platform is accepted; the answer warns with `platformMismatch` | U17 |
| `POST /library/curation/{entryId}/refresh` | built: `data` is any of `info`, `video`, `cover`, `screenshots`; `replaceCover`; `dryRun`; `GET` for the state | R3, U16 |
| `PATCH /library/curation/{entryId}/files/{fileId}` | `region`, `role`, `label`, `disc`, `side`; `null` gives the value back to the scan | U18 |
| `PATCH /library/curation/{entryId}` | `kind` (`not_a_game`) like every other field, `hidden`; `null` gives the value back to the scan | U21 |
| `GET /library/curation/{entryId}` | files with their role and label; every value with source and region | U14, U18 |
| `GET /library/curation/{entryId}/media?kind=` | candidates with source and region | U14, U20 |
| `PUT /games/{uid}/artworks/screenshot` | upload, as for box art | U20 |
| `GET /systems` | built: `name` and every `systemName` follow the region order, `names` lists the regional names (`eu`, `us`, `jp`); `id` stays | U15 |
| `PATCH /gui/settings` | built: `regionOrder`, `descriptionLanguage`, `picturesFollow` | U14 |

| MCP tool | Addition | The assistant must |
|---|---|---|
| `list_sources`, `set_source_order` (new) | the source calls | show the order before and after |
| `identify_game` | `platform` | say when a result is filed under another platform and ask |
| `refresh_game` | `data` | fetch only what was asked for |
| `set_game_file` (new) | the file call above | show the files before and after |
| `update_gui_settings` | the new keys | say that they change the whole library |

### 12.7 Decided (owner, 2026-12-30)

1. U14: pictures follow the region order by default, not the ROM.
2. U14: the languages are those ScreenScraper delivers, default English.
3. U10: which file starts without a choice by hand: release before beta and prototype, then the higher revision. It is computed from `gfl_release` and `gfl_revision`; a chosen file is `preferred_file`. No priority flag per file.
4. U15: the order PAL first names the system "PC Engine" instead of "TurboGrafx-16", and so on; one rule for all.
5. Ratings: the rating of the sources stays, on a scale of 0 to 10 (a 0 to 100 value is divided by 10). A user's own rating is a field of its own (`tbl_game_field`, `user_rating`) and wins when set.
6. The database groups like the game list (built, revision 7).
7. Region, language and system names (U14, U15) come before the other use cases.
8. Identity: ROM id and derived game id (3.2; built, revision 9).

9. Disc games, loose files over 4 MB and arcade sets get a fingerprint id (3.2; built).

Open: the same disc as another image format (cue/bin and CHD) is two ids; a ROM over 4 MB has another id loose than zipped; whether ScreenScraper answers a request by game ID without the matching platform (docs/SCREENSCRAPER.md); a restore of a database backup from USB in the GUI.

### 12.8 U24: box art again after a change of region

**Case** (owner, 2027-01-01): covers fetched before the region order existed are all American. With PAL chosen, Prepare box art for Saturn finds nothing new.

**Why:** the run only fills gaps. A game with a cover file is skipped, and nothing records where a cover came from.

**Which region a picture has** ("Pictures follow", Game data; built, 0.11.1):

| Choice | Meaning |
|---|---|
| Region order (default) | the order wins: with PAL first, a USA file gets the PAL cover |
| Game file | the region in the file name wins; without one, the order |

Without a picture in that region: the first region, World, none, the second, the third. All three cover sources follow it (ScreenScraper since 0.11.1).

**Decided** (owner, 2027-01-01): Prepare box art asks what to do with covers that are there:

| Choice | Effect |
|---|---|
| Keep existing box art (recommended) | fills gaps only, as today |
| Reload for your region | takes longer; fetches by region order and "Pictures follow" |

"Reload" follows these rules:

- A cover the user chose stays, as far as the GUI knows (from the build that records it).
- A cover is replaced only when a new one was found and downloaded.
- The replaced cover is kept, so the user's own pictures from before are safe too.
- The region is the setting; the flow shows it ("Region: PAL") and does not ask for another.

**Built** (0.11.1):

- Source, region and "chosen" per game file in `tbl_game_media` (`gmd_seq` is the file's id), written by the box art run, the picker, uploads and refresh.
- Not asked again: a chosen cover, a recorded region that fits (the region or World), and for 30 days a file no source had the region for.
- The old `.jpg`/`.png` is copied to `media/.previous/<region or unknown>/` before it is written over; an earlier copy is never overwritten. The small copies are made anew.
- TheGamesDB gives the region of its entry, ScreenScraper of the picture, libretro by the file name. With TheGamesDB by the user's own reference the region counts as fitting.
- The choice is asked in Settings → Prepare box art, not after Build game list or in the first start.

**Not built:** screenshots and descriptions, and a changed source order. Box art only.

**Open:** a way back to the kept covers; how long they are kept.
