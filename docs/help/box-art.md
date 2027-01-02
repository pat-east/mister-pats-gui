---
title: Box art
summary: Download missing game covers, prepare them for every view, add TheGamesDB and ScreenScraper as extra sources, and retry the games that still have none.
github: docs/BOXART.md
---

# Box art

Covers appear in Home, the Games grid, the list detail panel and the Game options. A cover is looked up by game title and system, never by file content. **Prepare box art** downloads the covers you are missing and makes a copy of every cover (also those already on your drives) in the sizes the views need. Nothing in your game files is changed.

## What you need

1. **A game list.** Run **Settings → Library → Build game list** first if the Games tab is empty.
2. **An Internet connection** for missing covers. Without it only the covers already on your drives are prepared.
3. **Nothing else for the first source.** libretro needs no account. Two more sources are optional and are asked only when they are set up:
   - **TheGamesDB** needs a free API key from thegamesdb.net.
   - **ScreenScraper.fr** needs a free account at screenscraper.fr. The developer login the site requires is part of the program, so you only enter your own user name and password.

## Fetch the covers

1. Open **Settings → Library → Prepare box art**.
2. Pick the systems. **All systems** is checked by default. Choosing a system takes **All systems** off; **A** checks or unchecks a row. The line under the list says how many games are checked.
3. Press **Start** (the hint reads **Continue**). **B** skips.
4. Say what happens with box art you already have (see below), then press **A**.
5. Wait while "Downloading and preparing covers" runs. The page shows the current game and the number of covers found. **B** stops the run; what arrived stays, and the next run fills the rest.
6. The result page lists the rows **Covers downloaded**, **Backgrounds downloaded**, **Already there** and **Not found**. Covers that came from the extra sources are counted as "N from TheGamesDB or ScreenScraper". When some games have no cover, press **Y** (**Show missing box art**).

The sources are asked in this order, and the next one only when the previous had no cover for that game: libretro, then TheGamesDB, then ScreenScraper.fr. The disc backup on the Disc tab runs the same lookup for its game.

## Add TheGamesDB (optional)

1. Create a free account at thegamesdb.net and request an API key there.
2. Open **Settings → Game data → TheGamesDB → API key**, type the key with the on-screen or a physical keyboard, and confirm. The key is masked while you type and never shown again; the row shows `********`. An empty entry removes the key.
3. The key is tested at once. The **Status** row shows the result; selecting **Status** tests it again.

| Status row | Meaning and what to do |
| --- | --- |
| Not configured | No key saved. Enter it under **API key**. |
| Configured | A key is saved and has not been tested in this session. Select **Status**. |
| Checking API key… | The test is running. |
| API key works (or the remaining allowance) | The key is accepted. |
| Key invalid or allowance reached | Check the key for typing errors. If it is right, the monthly allowance is used up; wait for the next month. |
| Network/HTTP error; try again | No connection or the site did not answer. Try again later. |
| Unexpected API response | The site answered with something the GUI cannot read. Try again later. |

A key may not contain spaces, quotes or backslashes; the GUI says "Check your key" if it does.

## Add ScreenScraper.fr (optional)

1. Open **Settings → Game data → ScreenScraper.fr**.
2. Set **Video previews** to On. Off means nothing is requested from ScreenScraper, covers included.
3. Enter **User name** and **Password**. Select **Account** to check the login.
4. **Settings → Game data → Region order** decides which regional cover is taken first.

| Account row | Meaning and what to do |
| --- | --- |
| Not checked / Checking... | Select **Account** to check. |
| Logged in (level N) | The login works. |
| Enter your ScreenScraper user name and password | One of the two is missing. |
| ScreenScraper did not accept your user name or password | Correct them and select **Account** again. |
| Could not reach ScreenScraper | No connection or the site is down. Try again later. |
| Developer login missing in the settings file / ScreenScraper did not accept the developer login | The program's own login is not usable. Update the GUI; if it stays, report it. |

## Save covers on the SD card (optional)

**Settings → Library → Save covers on the SD card** is off by default: covers are saved in a `media` folder next to the games. Turn it on when your game folders should stay as they are, for example on a network share.

- New covers and backgrounds go to `mister-pat/media/<system>` on the SD card. Nothing is written to your game folders.
- Covers that are already next to the games still show. **Prepare box art** does not download them again; when a cover of yours has no copies in the sizes the views need, they are made on the SD card.
- When you turn it off, new covers go next to the games again and the ones on the SD card still show.
- Nothing is moved or deleted when you switch. Removing the `mister-pat` folder removes the covers in it.
- **Prepare box art** stops when less than 512 MB is free on the SD card.

## Missing box art

**Settings → Library → Missing box art** lists the games none of the sources had a cover for, with their system. The header shows the count.

- **A** tries the selected game again.
- **Start** (**Try all again**) tries all of them again.
- Both run the box art job over just those games, with the same progress and result pages, and ask TheGamesDB and ScreenScraper again. A game that gets its cover leaves the list.
- With no game missing the page says "No covers missing".
- A tip line "Game info with LaunchBox finds more covers" appears while that data is missing. Run **Settings → Game data → Game info** with LaunchBox to add other names of the games.

## If it fails

| You see | What to do |
| --- | --- |
| No box art could be added | Check the Internet connection and run again. |
| Box art could not be finished | Covers found so far are kept. Check the connection and run again. |
| Box art stopped | You stopped it. Run **Prepare box art** again to continue. |
| Many games under Not found | The sources do not have every cover. Add the TheGamesDB key or the ScreenScraper account, then use **Missing box art**. |

## Box art you already have

| Choice | What happens |
| --- | --- |
| **Keep existing box art** (recommended) | Only games without a cover get one. |
| **Reload for your region** | Covers of another region are replaced when a source has one of yours. |

The region is the one under **Settings → Game data → Region order**, or the one in each game's file name when **Pictures follow** is set to the game file.

- A cover you picked yourself (**Set different box art**, or a picture sent over the API) stays. The GUI knows this from version 0.11.1 on.
- A cover is only replaced when a new one was found and downloaded. The old file goes to `media/.previous/<region>/` next to your games (`unknown` for covers from before 0.11.1), so nothing is lost. With **Save covers on the SD card** on, the new cover goes to the SD card and the one next to your game is not touched.
- The first reload asks a source about every game, so it takes longer and counts towards the request limits of TheGamesDB and ScreenScraper. Games that are already right are skipped the next time.

## Good to know

- Covers are stored next to the games, in a `media` folder. See "Save covers on the SD card" to keep them out of your game folders.
- Covers you already have as JPEG or PNG are kept and also converted into the sizes the views use, without being downloaded again.
- Nothing is fetched in the background. Only a run you start, the retry from **Missing box art** and a disc backup ask the sources.
- A source that had nothing for a game is not asked about it again for 30 days, except when you retry that game from **Missing box art**.
- If you add or remove cover files outside the GUI, run **Settings → Reload saved game list** so the GUI sees them.
- Technical notes: `docs/BOXART.md`, `docs/THEGAMEDB.md` and `docs/SCREENSCRAPER.md` in the repository.
