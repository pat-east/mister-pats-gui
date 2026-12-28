# Milestones: database, registry and curation

**Status:** milestone 1 is done (2026-12-27); the power cut test was closed by the owner after 1 of the planned 20 cuts. The owner defines the milestones; this page records them and their progress. The design is in [DATABASE.md](DATABASE.md),
[CURATION.md](CURATION.md) and [DB-MEASUREMENTS.md](DB-MEASUREMENTS.md). There are no dates: the owner sets those.

**Status words:** `planned` (not started), `active` (work is going on), `blocked` (waits for a decision, a measurement or the owner), `done`.
The status of a feature is updated in the commit that changes it.

## Overview

| MS | Milestone | Status | Comment |
|---|---|---|---|
| 1 | From flat file to database | done | Library, lists, tabs, game options, search and filters |
| 2 | Settings and profile | active | Settings and the RetroAchievements login and profile |
| 3 | Game registry: rebuild milestone 1 on the model of CURATION.md | planned | Games with a fixed id, their files and regions; lists and version choice by game |

## Milestone 1: from flat file to database

Done when every feature below is `done`. They are worked through in this order.

| ID | Feature | Status | Comment |
|---|---|---|---|
| 1.0 | Interfaces and the switch | done | |
| 1.1 | Database schema | done | SQLite 3.55.0, schema version, lint (the schema was written anew in 3.2). Backups and repair (DATABASE.md, section 9): daily copy seen on the device (2026-12-27), repair tested on the host only. Identity tables and write queue: not needed by milestone 1, moved below |
| 1.2 | Build game list writes into the database | done | Checked on the device by the owner (2026-12-27) |
| 1.3 | Run-time tests | done | Load, scan, import, lists and WAL with two processes measured. Power cut: 1 of 20 planned cuts, passed; the owner closed it there (2026-12-27), `tools/powercut-test.sh` can add more |
| 1.4 | Migration wizard, basic flow | done | With its pages; run by the owner on the device (2026-12-27) |
| 1.5 | Home tab | done | Recently played and favorites from the database; checked by the owner |
| 1.6 | Favorites tab | done | From the database; checked by the owner |
| 1.7 | Playlists | done | From the database; checked by the owner |
| 1.8 | Systems tab | done | Game list from the database; checked by the owner |
| 1.9 | Arcade tab | done | Game list and groups from the database; checked by the owner |
| 1.10 | All games tab | done | Game list from the database; checked by the owner |
| 1.11 | Game options | done | The version choice is in the database; checked by the owner |
| 1.12 | Search and filters | done | Work on the lists read from the database; checked by the owner |

With the switch on, "Back up GUI settings" (and the API's backup) puts favorites and recently played into the archive as the database has them, in the same file form, and a restore takes them over again. Playlists are not part of the backup, as before. The backup script run by hand from a terminal archives the flat files.

### Two ways behind one switch

No development branch: the old and the new way live side by side in `main`, so a release can be made at any time during the work.

| Class | Role |
|---|---|
| `BaseGameLibrary` | Abstract interface |
| `LegacyGameLibrary : BaseGameLibrary` | Today's way, flat files |
| `DbGameLibrary : BaseGameLibrary` | SQLite, through the ORM (DATABASE.md, section 6) |
| `GameLibrary : BaseGameLibrary` | The adapter everything else uses. Decides which of the two it draws from |

- **Switch:** Settings, Developer, "Use SQLite database". Off by default, takes effect at the next start of the GUI. It is a file (`mister-pat/use-sqlite`), because it has to be read when there is no database. Not named in the changelog or release notes.
- **Either-or:** one side is in use, for reading and for writing. Nothing is written to both. With the switch off, the database is never opened.
- **Existing (legacy) users** get the migration step: the wizard takes their flat files into the database. **New users** have no migration step; their database is created at the first start (once the database is the default).
- **Switching back and forth** is for development only: users cannot set the switch. Each side keeps its own state, which is accepted. The wizard runs while the database has not taken the flat files over; "Skip" leaves the GUI on the flat files and it asks again at the next start.
- **Place:** `src/device/`, because the GUI (`AppLibraryAdapter`) and the API service (`DeviceLibrary`) both read the library from there. Today's `Library` becomes the legacy side. `patsgui::Library` and `api::LibrarySource` stay as they are.
- **Other stores** (favorites, history, playlists, later the settings) follow the same pattern when their feature is worked on, where no interface exists yet.

### While the switch exists

These two rules replace what DATABASE.md says (sections 7 and 11) until the database is the default.

- **The wizard leaves the flat files where they are.** It reads them and does not move or delete anything. So the import can be repeated any number of times (delete the database, start again), and the legacy side keeps working.
- **The schema is not frozen.** Only a developer can have a database, so a migration may still be changed, also after a release that contains it; the database is then deleted and built again. Migrations are frozen with the release that makes the database the default.

## Milestone 2: settings and profile

| ID | Feature | Status | Comment |
|---|---|---|---|
| 2.1 | Settings: migration | done | Built: preferences, hidden systems and core choices are taken over once, also into a database that already holds the lists; keys and accounts by their stores (DATABASE.md, section 10). Checked on the device (2026-12-28): database and files identical |
| 2.2 | Settings: reading | done | Built: from the database. Checked on the device by the owner (2026-12-28): theme and dark mode kept over a restart |
| 2.3 | Settings: writing | done | Built: to the database. Checked on the device (2026-12-28): 30 settings and the hidden systems through the API, theme and dark mode by the owner on the Settings page |
| 2.4 | Settings: fallback | active | Built: a database that cannot be opened, read or written leaves the flat file in charge; a restored settings backup is taken over. Device test (2026-12-28) with a database that cannot be opened: the settings came from the files; the game list stayed empty, so the GUI showed the sample data, and the log got an error every 2 seconds. Fixed the same day (3.1): a database that cannot be opened leaves the whole GUI on the flat files, says so once on the screen and once in the log. Tested on the host; to be repeated on the device |
| 2.5 | RetroAchievements login | active | Built: login, account and Web API key from the database; `retroachievements.cfg` is still written for the RA Main, an edit by hand is taken over |
| 2.6 | Profile view | done | Built: the saved profile is in the database. The saved achievements per game stay files (a cache that would bloat every backup). `GET /profile` follows. Checked on the device by the owner (2026-12-28). |

2.4 and 2.5 are tested on the development machine only. Milestone 2 becomes `done` when the owner has checked them on the device.

`api.txt`, `api-port.txt`, `kiosk.txt` and `systems.conf` are in the database too (owner, 2026-12-28). `developer-mode` and `use-sqlite` stay files: they are read before there is a database.

## Milestone 3: game registry (planned)

Owner, 2026-12-28: nothing with the database is released, so the schema may be written anew instead of extended (DATABASE.md, rule 5 counts from the first release with the database). Model: CURATION.md, 3.4.

| Step | What |
|---|---|
| 3.1 | Fallback found in 2.4: a database that cannot be opened leaves the flat files in charge (GUI and API), with a notice on the screen and one log line; `database: loaded` is logged only when the numbers change. Built 2026-12-28; not yet on the device. The sample data still shows where there is no game list at all (a new user before the first scan) |
| 3.2 | New schema (`tbl_game`, `tbl_work`, `tbl_game_title`, `tbl_game_file` with `gfl_region`), changed directly, with a higher database revision. No migration: a database of an older revision is set aside and a new one is built from the files on the card. Built 2026-12-28 and checked on the host, also with a copy of the device's lists (43 systems, 14713 files, 10748 games, every list file identical after export); on the device 2026-12-28: library update run by the owner, every system list, arcade group, favorites, recently played and all playlists identical to the files, API read and write tests passed, games start |
| 3.3 | The scan writes differences only and finds moved files again (hash job, reconcile) |
| 3.4 | Tabs, search, lists and version choice by game id |
| 3.5 | Setting "region order" (six presets): preferred file and picture; the picture follows the region of the started file first |
| 3.6 | Test on the device, compared before and after |

Not part of it: texts and artwork of the sources (`tbl_source_field`, `tbl_game_media`), the stage after.

Open: what becomes of `tbl_group` (arcade groups), which the model does not have. 2.5 of milestone 2 (login edited by hand) is not tested on the device yet.

## Before the database becomes the default

From the feedback on Issue #12 (2026-12-28, CURATION.md part 10); nothing of this is built.

| Topic | Design |
|---|---|
| User changes are written durably (`synchronous=FULL` for them) | DATABASE.md, 3 and 8 |
| Lowest writing version in the file, obeyed by every release from the first one | DATABASE.md, 7 |
| Page for users: places of the data, backup and restore | DATABASE.md, 9 |

## Not assigned to a milestone yet

Planned in the design pages, to be placed when later milestones are defined.

| Topic | Design |
|---|---|
| Works, names, duplicates, search over all names | CURATION.md, 3.2 |
| Manual corrections, curation API and MCP tools (Issue #12) | CURATION.md, parts 4 to 6 |
| Refresh one game, references, identify, attention list | CURATION.md, part 4 |
| Source order, data sets as source rows | CURATION.md, part 4 |
| ScreenScraper for whole systems | CURATION.md, part 7 |
| Fuzzy search | CURATION.md, 3.2 |
| Merge, split, move a file; export and import of curated data | CURATION.md, part 7, stages 8 and 9 |
| Sure source names, preferred language; refresh that removes nothing | CURATION.md, part 4 |
| Write queue | DATABASE.md, section 8: each action is already one transaction of what differs (commit of one row 6 ms). Needed once something writes often (hashes, scrape results) |
| Backup on the USB drive, database in the settings backup, database state in `GET /gui` | DATABASE.md, section 9 |
| Index job | DATABASE.md, section 7 |

The stages of CURATION.md (part 7) and the roadmap of DATABASE.md (section 12) describe an earlier order. **Where they differ, this page decides.**

## Definition of done (applies to every feature)

- Code and unit tests in `tools/check.sh`; the lint tests (no SQL outside the ORM, no `BLOB`, migration rules) are green.
- New or changed screens pass the layout check in **Full HD, CRT 480p and CRT 240p** (`tools/check.sh layout`); no function is dropped in a smaller mode.
- API and MCP, where touched: `docs/API.md`, `docs/openapi.yaml`, the help guide and tests.
- Docs updated; `CHANGELOG.md` at release.
- Budgets hold (binary size, resident memory of GUI and API service, the write budget of DATABASE.md section 8).
- Tried on the device by the owner, with his library.
