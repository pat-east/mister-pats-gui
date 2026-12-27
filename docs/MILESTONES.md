# Milestones: database, registry and curation

**Status:** plan, owner review pending (2026-12-27). Nothing is started. This page turns the design of [DATABASE.md](DATABASE.md), [CURATION.md](CURATION.md) and
[DB-MEASUREMENTS.md](DB-MEASUREMENTS.md) into steps whose progress can be seen. It has no dates: the owner sets those. Effort is given as relative weights and corrected when the first
milestones show what a unit really costs.

## How progress is measured

- **The board** below has one row per milestone: status, weight, and the share of its deliverables that are ticked. **Overall progress is the weight of the finished milestones plus the
  ticked share of the running one, divided by the total weight.** A milestone is finished only when every line of its "Done when" holds.
- **Deliverables** are checkboxes under each milestone (`- [ ]`). Ticking one is part of the commit that finishes it, so the page is never behind the code.
- **Status words:** `planned` (not started), `active` (work is going on), `blocked` (waits for a decision, a measurement or the owner), `done`.
- **Gates** are decisions that need numbers or the owner's yes. Work behind a gate does not start before it. A gate that comes out "no" changes the plan on this page, in the same commit.
- **Releases** are marked in the board. Every release follows the existing rules (version bump, changelog, the pinned Main binary, golden images in the three display modes).
- Weights are relative: 1 is a small, well-understood task of about a day, and a milestone of 8 is several weeks. They are guesses until MS3 is done and give a first real number.
- Optional mirror: the same milestones as GitHub milestones with Issue #12 linking to them. Not created without the owner's word, because it is public.

### Definition of done (applies to every milestone)

- [ ] Code and unit tests in `make check`; the lint tests (no SQL outside the ORM, no `BLOB`, migration rules) are green.
- [ ] New or changed screens are done and have golden images in **Full HD, CRT 480p and CRT 240p**; no function dropped in a smaller mode.
- [ ] API and MCP: `docs/API.md`, `docs/openapi.yaml`, the help guide and the tests of the new calls.
- [ ] Docs updated: this page, the feature pages, `README.md`; `CHANGELOG.md` at release.
- [ ] Budgets hold (binary size, resident memory of GUI and API service, the write budget of DATABASE.md section 8).
- [ ] Tried on the device by the owner, with his library, before the release milestone is closed.

## The board

| MS | Milestone | Gate or release | Depends on | Weight | Status | Deliverables done |
|---|---|---|---|---|---|---|
| MS0 | Plan agreed: decisions closed, mockups, schema draft reviewed | **G0** | | 1 | active | 0 / 6 |
| MS1 | Measure on the host | | MS0 | 3 | planned | 0 / 6 |
| MS2 | Measure on the device | **G1** | MS1 | 3 | planned | 0 / 5 |
| MS3 | Foundation I: SQLite, ORM core, options, migrations | | G1 | 8 | planned | 0 / 8 |
| MS4 | Foundation II: write queue, backups, index job, status | | MS3 | 5 | planned | 0 / 6 |
| MS5 | Registry I: title rule, scan into the database, first read | **G2** (schema freeze) | MS4 | 8 | planned | 0 / 8 |
| MS6 | Registry II: hashes, reconcile, works and names, duplicates, search over all names | **Release R1** | MS5 | 8 | planned | 0 / 8 |
| MS7 | Overrides: resolver, edits and undo, chosen cover, curation API, MCP tools | **Release R2** | MS6 | 8 | planned | 0 / 8 |
| MS8 | Wizard: options, secrets, lists, source data out of flat files | **Release R3** | MS7 | 8 | planned | 0 / 8 |
| MS9 | Refresh one game, references, identify, attention list | **Release R4** | MS7 | 5 | planned | 0 / 5 |
| MS10 | Source order, data sets as source rows | **Release R5** | MS8 | 5 | planned | 0 / 4 |
| MS11 | ScreenScraper for whole systems | **Release R6** | MS9, MS10 | 5 | planned | 0 / 5 |
| MS12 | Fuzzy search inside SQLite | **G3** (needs M5) | MS6 | 3 | planned | 0 / 4 |
| | **Total** | | | **70** | | **0 %** |

Side tracks, not counted: the reply to Issue #12 (after G0, posted only when the owner says so) and the web UI proof of concept (out of scope here).

**Gates**

| Gate | Question | Decided by | If no |
|---|---|---|---|
| G0 | Are the plan pages agreed (decisions of DATABASE.md 14 and CURATION.md 9 and 3.14 closed, or each assigned to a gate)? | the owner | back to planning |
| G1 | Do the measurements M1, M2, M3, M4 and M6 meet their criteria? Journal mode, `page_size`, batch limits, process model, title rule | numbers on DB-MEASUREMENTS.md | the fallbacks of DB-MEASUREMENTS.md, then a corrected plan |
| G2 | Schema freeze: the review of CURATION.md 3.13 passed on a prototype with real data (MS5) | the owner, with the review | no release before it passes; the migration may still change until R1 |
| G3 | Does fuzzy search meet M5 (speed and size, with or without FTS5), and is the exemption for derived structures agreed? | numbers, then the owner | exact search over all names only; MS12 is dropped |

## The milestones

### MS0: Plan agreed (weight 1, active)

Goal: nothing is left that blocks starting with measurements.

- [ ] Owner has read DATABASE.md, CURATION.md, DB-MEASUREMENTS.md and this page, and the open decisions are answered or assigned to a gate.
- [ ] Mockups of the pages the GUI needs, in the three modes: the first library read, the wizard (three pages), Settings database state, the optional read-only "Curated games" table.
- [ ] The title rule's steps and the evidence ladders (CURATION.md 3.2) read through with an eye on the cases the owner knows.
- [ ] The list of MCP tools and API calls with parameters and error codes (the source of `openapi.yaml` and the guide).
- [ ] The measurement order and the device rules of DB-MEASUREMENTS.md accepted.
- [ ] The reply to Issue #12 written as a draft (not posted).

Done when: all six ticked, G0 passed.

### MS1: Measure on the host (weight 3)

Goal: answers that do not need the device, and the harness for the device runs.

- [ ] M0: `tools/bench/` builds on the host and with the ARM toolchain; the pinned SQLite and RapidFuzz are in `third_party/` with their pins.
- [ ] A generator for synthetic libraries of 5,000, 20,000 and 50,000 games with files, aliases and versions.
- [ ] M6: the title rule on the owner's exported lists; hit rate, wrong groups, collisions, alias coverage of the LaunchBox import.
- [ ] Host baselines of M2 (commits, batch sizes, `page_size`), M4 (load and lookups), M8 (first load, diff scan).
- [ ] M5 on the host: `fuzzy_*` over 20,000 and 150,000 keys, with and without FTS5.
- [ ] Results written into DB-MEASUREMENTS.md.

Done when: all results are in and the title rule reaches its target or its steps are changed until it does.

### MS2: Measure on the device (weight 3)

Goal: the numbers that only the MiSTer gives. Every run announced, limited and approved by the owner.

- [ ] M10 and M11: read-only look at volumes, mount options and the real sizes.
- [ ] M2, M4, M8 on the device with the benchmark program.
- [ ] M3, M7: index build and fingerprint reads next to a render-like loop.
- [ ] M5 and M9: fuzzy search and the memory and size of the pieces.
- [ ] M1: two processes on the card and the power-cut test, with the owner at the device.

Done when: G1 is decided and the plan pages carry the results and any corrected fallback.

### MS3: Foundation I (weight 8)

Goal: a database layer the rest can stand on, with no feature using it yet.

- [ ] `third_party/sqlite/` and `third_party/rapidfuzz/` with pins; builds on host and ARM; the compile options of DATABASE.md section 2.
- [ ] Connection layer: open, pragmas, statement cache, error values, `data_version`.
- [ ] Table descriptors and generic operations (`get`, `find`, `upsert`, `upsertMany`, `remove`, `count`, `stream`).
- [ ] Reader and Writer scopes; the repository pattern with the first repositories (`Options`, `Secrets`, `Jobs`).
- [ ] The options registry (names, types, defaults, areas) and typed access with the text or JSON either-or rule.
- [ ] The migration runner, `0001_initial`, the lint test and the fixture test; the released-hash list.
- [ ] The lint tests of rule 11 (no `BLOB`) and rule 12 (no SQL outside `src/device/db/`).
- [ ] ORM tests, the hostile-strings tests, the descriptor-against-schema test.

Done when: the layer passes its tests on host and device, the size and memory of M9 hold, and nothing outside `db/` includes `sqlite3.h`.

### MS4: Foundation II (weight 5)

Goal: safe and gentle writing, backups, long steps that never freeze the GUI.

- [ ] The write queue with the three kinds, flush points, back-off, the budget counters and the budget test.
- [ ] Backups: `VACUUM INTO` snapshots, integrity check, rotation, the pre-migration copy, repair from the newest good copy.
- [ ] The index job: deferred class, progress handler, stop request, resume, space check, `503 database_busy` in the API.
- [ ] Two-process behavior (the mode chosen at G1) with the tests of DATABASE.md section 13.
- [ ] `GET /gui`: database state, backups, indexing; Settings, System, Database (read-only state, backup switch, USB copy switch).
- [ ] The slow-step test: the frame loop keeps its rate during a deliberately slow migration and index.

Done when: all tests pass, the write budget is met by a simulated scan, and the owner has seen the Database page in the three modes.

### MS5: Registry I (weight 8)

Goal: the library lives in the database, and the first read fills it.

- [ ] Prototype of migrations `0002` and `0003` with the owner's exported library (sizes, queries, grouping) and the review of CURATION.md 3.13 (**G2**).
- [ ] The `TitleKey` module with the corpus test; `meta.normalize.version` and the recompute job.
- [ ] Migration `0002_registry` (`tbl_root`, `tbl_system`, `tbl_game`, `tbl_game_title`, `tbl_game_file`, `tbl_work`, `tbl_file_hash`, `tbl_file_path_history`, `tbl_game_candidate`) with its repositories.
- [ ] The scan writes differences only (the table of 3.9, steps 1 to 4 and 6); an unchanged library writes nothing (test).
- [ ] `Library` and the lists read from the database at start; the API service reads per system.
- [ ] The first-read page (progress per system, "Preparing lookups", the time said) in the three modes; the old `gamesdb/` moved to `db/legacy/`.
- [ ] Root recognition as decided by M10.
- [ ] The scan tests case by case (new, unchanged, copied, replaced, offline), and the measured budgets of M4 and M8.

Done when: the owner's library is read into the database, the lists look as before, the start-up time is within the budget, and G2 has passed.

### MS6: Registry II (weight 8, Release R1)

Goal: identity: moves, versions of the same game, other systems and other names, duplicates.

- [ ] The hash job (`fp1`, `arc1`, `dir1`, `crc32` for games with user data): idle rule, rate, resume, progress.
- [ ] Reconcile: moved, ambiguous, proposal, offline, missing; the follow-up of lists, covers and `uid_seed`; the review states in the API (`GET /library/curation`, `locate`, `check`).
- [ ] Works and links (W1 to W4), `tbl_game_title` with the scan title, alias rows from the sources that already give them.
- [ ] Search over every name (exact stage) in the lists and in `GET /games?q=`, with the matched alias shown.
- [ ] `GET /library/duplicates` (the kinds of 3.2) and `alsoOn`, `names` in `GET /games/{uid}`.
- [ ] Read-only MCP tools for all of it and the first part of the guide.
- [ ] Tests: one per row of the evidence ladder and of "What happens when".
- [ ] Release notes (the first library read, the database, the legacy folder) and the owner's try-out on the device.

Done when: R1 is released and renaming or moving a file on the owner's card keeps its favorites, covers and API id.

### MS7: Overrides (weight 8, Release R2)

Goal: the user's corrections, through the API and the MCP server.

- [ ] Migration `0003_curation`; the resolver (override, sources in order, scan, title); the resolved facts in memory.
- [ ] `tbl_game_field`, `tbl_game_edit` with batches, the retention rule, undo of a batch.
- [ ] The name override everywhere (lists, sort, letter jump, Home, screensaver, API) and the lookups with the corrected name.
- [ ] `tbl_game_media` and "chosen" covers; the overwrite run skips them.
- [ ] `GET/PATCH/DELETE /games/{uid}/curation`, the batch call with `dryRun`, edits and undo, `PUT/DELETE /games/{uid}/work`; the backup that a batch makes.
- [ ] MCP tools, the prompt `curate-collection`, the guide `curating-your-collection`.
- [ ] Goldens for the corrected values in lists and panels in the three modes.
- [ ] The Neo Geo catalog source if M11 finds the file; the owner's try-out with a real cleaning of a system.

Done when: the owner corrects the names of a whole system by assistant, and they survive a rescan, a refresh and a rename.

### MS8: Wizard (weight 8, Release R3)

Goal: the flat files are gone; the database is the one truth.

- [ ] The parsers of every file of DATABASE.md section 10, taken from the old loaders, with the fixture directory of real files.
- [ ] Options and secrets in `tbl_gui_option` and `tbl_gui_secret`; every settings screen and the API read the options registry.
- [ ] Migration `0004_lists`; favorites, playlists, history, version choice, misses in the database; entries find their game by path.
- [ ] Source data (`game-info`, the ScreenScraper cache) into `tbl_source_part` and `tbl_source_field`.
- [ ] The wizard flow (overview, working, done) and its tasks, the full copy first, verify, swap, move to `db/legacy/`; power-cut tests at every step.
- [ ] `POST /gui/database/migrate` and the `503 migration_pending` behavior of the service.
- [ ] The old stores removed from the code (`Preferences`, `Favorites`, `History`, `Playlists`, ... keep their interfaces, the inside changes); `tools/restore-flatfiles.sh`.
- [ ] Run on a copy of the owner's real `mister-pat/` first, then on the device.

Done when: a device with a release-before-R3 `mister-pat/` comes up on R3 with every setting, list and description as before, and no flat file is written any more.

### MS9: Refresh and references (weight 5, Release R4)

- [ ] `POST /games/{uid}/refresh` with sources and kinds of data; the job, the event, the cost said before it is spent; `replaceChosenCover`.
- [ ] Identify: search per source, `PUT/DELETE /games/{uid}/refs/{source}`; scrapes use the stored id from then on.
- [ ] Aliases and regional names stored from ScreenScraper, TheGamesDB and the LaunchBox import; automatic work links by `tbl_source_part.spt_ref` (W2).
- [ ] The attention list and the match quality (`match`), the MCP tools and the guide's cases U1, U2, U4, U5.
- [ ] The owner's try-out: a wrong identification found, corrected and kept through a library rebuild.

### MS10: Source order and data sets (weight 5, Release R5)

- [ ] The source order per kind of data as options (JSON), in Settings and in `/gui/settings`.
- [ ] The Libretro and LaunchBox matches stored as `tbl_source_field` rows by the Game info job; the resolver no longer reads them at run time.
- [ ] Filters and the genre, year and player lists answered from the database.
- [ ] Tests that a changed order changes no stored data; goldens for the setting.

### MS11: ScreenScraper for whole systems (weight 5, Release R6)

- [ ] What the API accepts without hashing the file, checked against the service's documentation.
- [ ] The run: announced with number and time, paused, resumed, survives a restart (`tbl_job_item`), stops at the allowance.
- [ ] Lookup by stored reference, then ROM name and size, then title; computer systems.
- [ ] Optional `crc32` sending behind its own switch.
- [ ] The owner's try-out on one large system.

### MS12: Fuzzy search inside SQLite (weight 3, gate G3)

- [ ] The functions `fuzzy_ratio`, `fuzzy_partial`, `fuzzy_token_set`, `fuzzy_wratio` registered by the ORM; the equality test against RapidFuzz called directly.
- [ ] `Titles::similar(...)`, the "Similar titles" block in the search, `fuzzy=true` in the API, `similar_title` in the review lists.
- [ ] If M5 demands it and G3 allows it: the FTS5 trigram table as a candidate filter with its deferred build.
- [ ] The corpus hit rate and the speed test on 150,000 keys.

## Critical path and risks

The path is MS0, MS1, MS2, MS3, MS4, MS5, MS6, MS7, then MS8. MS9, MS10 and MS12 run beside later work once their dependencies are done; MS11 closes.

| Risk | Where it shows | Handled by |
|---|---|---|
| WAL is not safe on the card | MS2 (M1) | the fallbacks of DB-MEASUREMENTS.md; MS3 and MS4 are written against the ORM, so only the opening code differs |
| The first library read is too slow or the registry too large | MS1, MS2, MS5 | M4 and M8 budgets, chunked inserts, per-system loading |
| The title rule groups too little or too much | MS1 (M6) | the rule changes before the freeze; identity never depends on it |
| The ORM costs more than planned | MS3 | its weight is the first real number; later weights are corrected then |
| Scope: MS8 touches every store at once | MS8 | each store keeps its interface; the fixtures and the copy of the real `mister-pat/` are the safety net |
| Memory budget of the API service | MS3, MS6, MS12 | M9, per-request reading, no index in the service |
| Fuzzy search too slow | MS2, MS12 | G3 and the fallback of exact search over all names |

## Tracking

- When a deliverable is finished, tick it, update "Deliverables done" and the status of the milestone, and recompute the total: finished weights plus the ticked share of the active milestone, over 70.
- A change of scope (a milestone moves, a deliverable is added) is made on this page in the same commit as the decision it comes from, with the weight adjusted and the reason in the commit message.
- After each release milestone, one line is added to the changelog section of `_vnext/vnext.md` and the owner's try-out result is written under the milestone.
