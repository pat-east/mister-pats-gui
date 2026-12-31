# API and MCP: test plan on the device

What the host tests cannot show. Every step names the call, what it must answer, and what to look at on the screen. Run them with the token in
`$MISTER_TOKEN` and the address in `$MISTER` (for example `192.168.1.20:8080`); never paste the token into a chat or a log.
Steps that change something say so. Run those on a card you can afford to touch, with "Allow control" and "Allow managing games" on.

## Read-only checks

| # | Call | Expect |
| --- | --- | --- |
| 1 | `GET /systems/arcade/games?works=working` before the Arcade check ran | `409 arcade_check_missing` |
| 2 | Run the check on the Arcade tab, then the same call, then `works=broken` | `200`, `total` matches the check's counts on screen; a game the check did not see is in neither |
| 3 | `GET /systems/playstation/games?works=working` | `400` (not an arcade system) |
| 4 | `GET /games/random?players=2%2B` (a few times) | only games that list two or more players |
| 5 | `GET /games/random?playlist=<id>` (a few times, a list with 2 to 3 games) | only games of that list; an unknown id: `404` |
| 6 | MCP `list_system_games` with `works`, MCP `random_game` with `players` and `playlist` | the same answers as the HTTP calls |
| 7 | `GET /bios` | 146 entries; the states match Settings → System → BIOS files |
| 8 | `GET /events` for a minute while a scan runs | `scan` events, a keep-alive comment about every 15 seconds; a third stream is refused |

Changes something (small, undo each one).

| # | Call | Expect |
| --- | --- | --- |
| 9 | `POST /uploads` of a small ROM, `PATCH` in two parts, then `GET /uploads/{id}` | offset follows; the game shows in the library without a scan |
| 10 | Break the upload off after the first part, switch the API off and on in Settings → System → API, then `GET /uploads/{id}` | the upload is still open with its offset; the rest can be sent |
| 11 | `POST /uploads` while the GUI downloads an update (Settings → Updates) | `409 busy`, "The GUI is updating itself" |
| 12 | `PATCH /games/{system}/{game}` with a new name, `DELETE` with `confirm=true` | the file is renamed or gone; Recently played drops a renamed entry; favorites keep it under the new name |
| 13 | `POST /bios/check`, `GET /bios/check` until done | `done`; the BIOS page shows the same time "just now" |
| 14 | A BIOS upload with `replace: true`, `DELETE /bios/{id}` | the old file is saved in `mister-pat/bios-backup/` first |
| 15 | MCP `prepare_upload` | the commands use `$MISTER_TOKEN`; the answer holds no token |

## MiSTer.ini and the settings

Use a spare change you can undo, for example `video_info`. Have the screen in view: the keep-or-undo shows there.

| # | Call | Expect |
| --- | --- | --- |
| 16 | `GET /mister/ini` | the file you know, a 64-digit `sha256`, `pending` is `none` |
| 17 | `GET /mister/settings` and `?section=SNES` | the GUI's names and explanations; values match Settings → System → MiSTer → All settings; "default" where the file has no line |
| 18 | `PATCH /mister/settings` with `video_info` = `3`, then `GET /mister/ini` | only that line changed (or switched on from a commented one); `restartRequired: true`, `pending` is `savedNotRestarted`; a backup file is new in `mister-pat/mister-ini-backups/` |
| 19 | `PATCH` with `video_info` = `99`, with `main`, with an unknown key | `400` each, the file untouched |
| 20 | `PUT /mister/ini` with the text from 16 and `expectedSha256` from before step 18 | `409 conflict`; with the new hash `200` |
| 21 | `PUT` a text with another `main` or without `[MiSTer]` | `409 refused`, the file untouched |
| 22 | restart the MiSTer at the device, then watch the screen | after the restart the keep-or-undo page names the changed key with a countdown; A keeps it; a second try with B (or no key) brings the old file back |
| 22b | Change `video_info`, then change it back (API or GUI) before any restart | `pending` is `none` again; no countdown after the next restart |
| 23 | MCP `get_mister_settings`, `update_mister_settings`, `get_mister_ini`, `set_mister_ini` | the same answers as the HTTP calls |

## Settings backup and refresh

Use a spare change you can undo. Have the GUI on the screen.

| # | Call | Expect |
| --- | --- | --- |
| 24 | `GET /gui/backup > backup.tar.gz`, then `tar -tzf backup.tar.gz` | only backup files (favorites, history, preferences, hidden consoles, system overrides); no key file |
| 25 | `GET /gui/backup?includeKeys=true` | the key files are in as well; refused without Allow control |
| 26 | `POST /gui/backup` with one USB drive connected | `200` and a path under `mister-pat-backups/`; the file lists with `tar -tzf`; no drive: `409 backup_failed` with the reason |
| 27 | Add a favorite, `POST /gui/restore?confirm=true` with the archive from 24 | the favorite is gone from the Favorites list without a restart; `restartRequired` is `true` when preferences were in the archive |
| 28 | `POST /gui/restore` without `confirm`, with a text file, with an archive that holds another file name | `400` each, nothing changed |
| 29 | Have the GUI on the Favorites list and add a favorite through the API (or MCP) | the list shows it within a second, no key press |
| 30 | `PUT /mister/ini` with a changed text, with the GUI on the MiSTer settings page | the GUI keeps showing the right state after the refresh |

## The GUI side that goes with it

- **Version memory:** start a game with several versions through Game → Select → Details and pick the second version. Leave the game, start it again from the list
  without opening Details: the same version starts. Pick the first one the same way; the next plain start follows. `POST …/launch` without a `versionId` starts the
  remembered one as well (it answers `needs_version` only for a game with no choice yet).
- **BIOS tile mark:** open the Systems tab; after a few seconds the systems that lack a required file say "BIOS missing" (second line), and a system without a core
  says "No core". Check Full HD, 480p and 240p.
- **BIOS page:** one list, alphabetical by system; Left/Right page, L2/R2 jump to the previous or next system; the scrollbar sits beside the rows, not over them.

## Games by uid

Read-only. Use a game that has a cover and screenshots and one that has none.

| # | Call | Expect |
| --- | --- | --- |
| 31 | `GET /games?q=<title>`, take a `uid` | every game carries `uid`, `systemId` and `gameId` |
| 32 | `GET /games/{uid}` | facts, `system`, every ROM or disc under `versions` with `format` and `sizeBytes`, `artworks` with links, `screenshotCount`; no path anywhere |
| 33 | Open each link of `artworks`; `GET /games/{uid}/artworks/boxart?size=small` | the pictures; a game without them says `null` and an empty list, and the picture routes answer `404` |
| 34 | `GET /games/{uid}/artworks/screenshots/1` to `4`, then `0` and `5` | the pictures that exist in order; `404` for a number without a picture; `400` for 0 and 5 |
| 35 | `GET /games/{unknown}` and `GET /games/{uid}` with a wrong token | `404`, `401` |
| 36 | MCP `get_game_by_uid` | the same answer as step 32 |

## Controllers and key presses

Have a game or a core running and a controller connected. Allow control on; the key presses change what runs.

| # | Call | Expect |
| --- | --- | --- |
| 37 | `GET /controller` | `keyboard` and every connected pad with name, vendor and product, and no "MiSTer virtual input" |
| 38 | `GET /controller/keyboard`, `GET /controller/{pad-id}` | key names, aliases and limits; the pad's `buttons` match what it has |
| 39 | In a core, start "Define joystick buttons" on the MiSTer menu, then `POST /controller/keyboard/press` with `{"keys":["skip"]}` | the mapping skips the button; no extra keyboard is left in `/proc/bus/input/devices` afterwards |
| 40 | `{"keys":["menu"]}` with a core running, then `{"keys":["back"]}` | the MiSTer menu opens and closes |
| 41 | `POST /controller/{pad-id}/press` with `{"buttons":["a"]}` in a core that has the pad mapped | the core sees the button as the pad's own; the players keep their slots; no extra device is left afterwards |
| 42 | The same with `up`, `a+start` and a raw code such as `0x132` | the direction goes through the hat, the D-pad keys or the stick, whichever the pad has |
| 43 | A button the pad does not have; keys over the limits; Allow control off; Kiosk mode on | `400`, `400`, `403`, `403` and nothing is pressed |
| 44 | MCP `list_controllers`, `get_controller`, `press_keys`, `press_buttons` | the same answers as the HTTP calls |
