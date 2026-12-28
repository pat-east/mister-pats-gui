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
| 3 | To be defined | | Defined after milestone 2 |

## Milestone 1: from flat file to database

Done when every feature below is `done`. They are worked through in this order.

| ID | Feature | Status | Comment |
|---|---|---|---|
| 1.0 | Interfaces and the switch | done | |
| 1.1 | Database schema | done | SQLite 3.55.0, migrations 1 to 3, schema version, lint. Backups and repair (DATABASE.md, section 9): daily copy seen on the device (2026-12-27), repair tested on the host only. Identity tables and write queue: not needed by milestone 1, moved below |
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
| 2.1 | Settings: migration | active | Built: preferences, hidden systems and core choices are taken over once, also into a database that already holds the lists; keys and accounts by their stores (DATABASE.md, section 10) |
| 2.2 | Settings: reading | active | Built: from the database |
| 2.3 | Settings: writing | active | Built: to the database |
| 2.4 | Settings: fallback | active | Built: a database that cannot be opened, read or written leaves the flat file in charge; a restored settings backup is taken over |
| 2.5 | RetroAchievements login | active | Built: login, account and Web API key from the database; `retroachievements.cfg` is still written for the RA Main, an edit by hand is taken over |
| 2.6 | Profile view | active | Built: the saved profile is in the database. The saved achievements per game stay files (a cache that would bloat every backup). `GET /profile` follows |

All of milestone 2 is tested on the development machine only. It becomes `done` when the owner has checked it on the device.

`api.txt`, `api-port.txt`, `kiosk.txt` and `systems.conf` are in the database too (owner, 2026-12-28). `developer-mode` and `use-sqlite` stay files: they are read before there is a database.

## Milestone 3: to be defined

## Not assigned to a milestone yet

Planned in the design pages, to be placed when milestone 3 and later are defined.

| Topic | Design |
|---|---|
| Recognizing renamed and moved files (hashes, reconcile) | CURATION.md, 3.2 and 3.8 |
| Works, names, duplicates, search over all names | CURATION.md, 3.2 |
| Manual corrections, curation API and MCP tools (Issue #12) | CURATION.md, parts 4 to 6 |
| Refresh one game, references, identify, attention list | CURATION.md, part 4 |
| Source order, data sets as source rows | CURATION.md, part 4 |
| ScreenScraper for whole systems | CURATION.md, part 7 |
| Fuzzy search | CURATION.md, 3.2 |
| Game identity tables | CURATION.md, 3.4: nothing in milestone 1 reads them, lists address files by system and path |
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
