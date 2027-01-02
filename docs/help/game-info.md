---
title: Game info
summary: Fetch genre, players, release year, developer, publisher and rating for your games, see them in the game views and filter the Games tab with them.
github: docs/GUI.md
---

# Game info

Game info adds facts to the games in your library: developer, publisher, genre, release year, number of players and, from LaunchBox, a community rating. The GUI shows them in the List and Sliding views and in the Game options, and the Games tab can filter by them. Your game files are not changed.

## What you need

1. **A game list.** Run **Settings → Library → Build game list** first.
2. **An Internet connection.**
3. **No account and no key.** Both sources are free.
4. For LaunchBox, about 200 MB of free space on the card for a moment. The download (about 110 MB) is deleted when the run ends.

## Where the facts come from

| Source | What it gives | Time |
| --- | --- | --- |
| Libretro | Developer, publisher, genre, year and players, system by system | About a minute |
| LaunchBox | The same facts and the community rating | A few minutes |

Games are matched by their title, never by file content. Where both sources know a game, libretro's values are used and LaunchBox fills in what is empty. A rating shows once a game has at least 20 votes.

## Description and facts from the scrapers

Opening a game's options also asks TheGamesDB and, with your ScreenScraper.fr login, ScreenScraper.fr for the game. What they know (description, developer, publisher, genre, year, players, rating) is stored once per game in `/media/fat/mister-pat/game-info/` and not asked again. ScreenScraper's values come first, TheGamesDB fills the gaps, and the facts of the two downloads below stay for what neither has.

The description shows under the picture only with **Settings → Interface → Look and feel → Descriptions in game options** (off by default). A long text ends with **Read more…**; **Y** opens it in full. On the CRT displays the description is always off.

## Fetch the facts

1. Open **Settings → Game data → Game info**.
2. Both sources are checked. **A** checks or unchecks a row; at least one must stay checked.
3. Press **Start**. The page "Getting game information" shows a bar and the current system. **B** stops it; what was saved stays.
4. The result page "Game information ready" shows a row per source with the number of systems, and under **Rated** the number of games with a rating. Run it again later to update; the page then asks "Update the game info from".

## See the facts

- **List view:** the detail panel shows the facts line and the rating as a star and number, for example "★ 4.7". **Y** cycles the views.
- **Sliding view:** a panel with Genre, Developer, Publisher, Year, Rating and Players.
- **Game options:** the rows Genre, Developer, Publisher, Year, Players and Rating. The rating reads like "4.7 of 5, 120 votes".
- Before any game info exists, the Sliding view shows "No game information yet" with the hint to open Settings, Game data, Game info.

## Filter the Games tab

1. Open the **Games** tab, all games or one system.
2. Press **Start** to move the cursor to the search field, then **X** (**Filter**).
3. **Filter games** shows six filters on the left: **Genre**, **Players**, **Decade**, **Developer**, **Publisher** and **Rating**. The values of the selected filter are on the right, each with its game count. Left and Right switch between the two columns.
4. **A** sets or clears a value and the list follows at once. **Y** clears every filter. **LT/RT** jump by letter in long lists. **B** closes.
5. A set filter shows in the list header, for example "Filter: Action".

| Filter | Values |
| --- | --- |
| Players | One player, Two or more players, Three or more players, Four or more players |
| Decade | The decade of the release year, for example 1990s |
| Rating | 3 stars and up, 4 stars and up (needs LaunchBox) |
| Genre, Developer, Publisher | The names found in your library |

"No values yet" means no game has that fact. "No games match" means no game has all the chosen values; press **X** on the search field to change the filter.

## Coverage

Not every game has every fact. Libretro and LaunchBox list the games they know by title, so unusual names, translations and homebrew often stay empty, and only some games reach the 20 votes a rating needs. Systems a source does not cover are skipped, and the disc systems have no libretro data. Games without a fact do not appear under a filter value for it. A connected assistant can read the coverage (how many games have a cover, facts and a rating) from the library overview of the API.

## If it fails

| You see | What to do |
| --- | --- |
| Could not get game information. Nothing was saved. | Check the Internet connection and try again. |
| Failed on one source row, with a reason | The other source's result stands. Read the reason below the rows and run again. |
| Not enough free space on the card | Free about 200 MB and run LaunchBox again. |
| Could not download the LaunchBox database | Check the connection and run again. |
| The LaunchBox download was not readable / was damaged | Run it again. |
| None of your systems has game information at libretro | Your systems are not covered by that source. Try LaunchBox. |
| None of your systems is in the LaunchBox database | Your systems are not covered by that source. Try libretro. |
| Stopped | You stopped it. Start it again to get the rest. |
| No filter hint on the Games tab | Game info has not been fetched yet, or you are on the Arcade tab, which has no filter. |

## Data sources

Settings, Game data, **Data sources** says which source is asked first for titles, box art, screenshots, videos, descriptions, facts and ratings.

- The table shows for each kind which source is asked first, second and so on. A opens a kind.
- There A grabs a source, up and down move it, A drops it. X switches it off for that kind (**Used: No**), Y restores the default.
- **General** writes one order to every kind.
- TheGamesDB and ScreenScraper.fr are listed once they are set up. Their place is kept while they are switched off.
- Titles come from the file name by default. Move a source above **File name** to use its titles. A source gives a title only for games it knows,
  and TheGamesDB and ScreenScraper.fr only for games looked up since this setting exists.

## Good to know

- The libretro download runs first, so a stopped LaunchBox run keeps the libretro facts.
- The filter belongs to the Games tab. It is cleared when you leave the tab, and a search ignores it.
- Game info with LaunchBox also stores other names of each game, which the box art run uses to find covers (see the Box art guide).
- Technical notes: `docs/GUI.md` in the repository.
