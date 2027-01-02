# Game playlists

Your own lists of games from any console, next to the favorites. A game can be in any number of lists. Nothing about your games changes: a playlist
only remembers where a game is.

## Lists

- **Favorites** and **Recently played** are built in. They are always the first two, cannot be renamed, deleted or given another icon, and
  Recently played fills itself (the 40 games you started last, newest first).
- **Your playlists** have a name (1 to 32 characters, not "Favorites" or "Recently played", each name once, upper and lower case count as the same) and an icon,
  chosen from 192 icons (the grid scrolls). The default icon is the pictures icon. Lists are sorted by name; the built-in ones come first.

## Adding a game

- **Hold X** on a game for 2 seconds. The hint reads **Hold X Add to...** and a list opens: Favorites, your playlists, **Create new playlist...**. This is also how you
  make a favorite: the cursor starts on Favorites, so hold X, then A. A check mark says the game is already in a list; choosing that list takes
  it out again, after asking. Without any playlist the list holds just Favorites and **Create new playlist...**, so the feature shows itself.
- **Create new playlist...** asks for a name (on-screen keyboard or a physical one), an icon, and then **Create and add this game**.
- Inside a playlist (or Favorites, or Recently played) the hold takes the game out of that list, after asking.

## The Playlists tab

Shown once you have made a playlist (Settings → Interface → Tabs → Show Playlists tab turns it off). Favorites, Recently played and your playlists are tiles; A opens
one as a game list with the same views, search, letter jump and Select as the Favorites tab, B goes back to the tiles. The Favorites tab can be switched off too; Favorites stays
reachable here, on Home and with Hold X.

## Settings → Library → Game playlists

A list on the left and a detail panel on the right: for the focused row its icon, name, number of games and its first eight titles, so you see what is in a playlist without leaving Settings.

**New playlist...**, and for each of your playlists **Rename**, **Change icon** and **Delete** (A, or the **Edit (A)** button at the top right of its detail panel) (the games stay in your library and in other lists). Favorites and
Recently played say they are built in.

## Attract mode

Settings → System → Attract source can be one of your playlists. Games of systems the attract mode cannot play (computers, discs) are skipped; a playlist with nothing playable, or a deleted one, plays all games.

## Planned

Playlists in a system, import, and playlists from folders are specified in
[ISSUE-19-playlists-in-systems.md](issues/ISSUE-19-playlists-in-systems.md) (draft, not built).

## Files

`/media/fat/mister-pat/favorites.txt` is unchanged. Each playlist has an id (8 hex characters, never shown) and two files in `/media/fat/mister-pat/playlists/`:

| File | Content |
| --- | --- |
| `<id>.title.txt` | line 1 the name, line 2 the icon. Without it the playlist does not exist. |
| `<id>.games.txt` | one game per line: `system`, TAB, `path`, TAB, `name` |

Adding a game appends one line; removing one rewrites that playlist's file through a temporary file and a rename; renaming and changing the icon rewrite only the title file. Nothing is
written unless something changed. A playlist with 5000 games loads in a few milliseconds and is looked up through a hash set; the tests (`tests/playlists_test.cpp`) check the budget.
