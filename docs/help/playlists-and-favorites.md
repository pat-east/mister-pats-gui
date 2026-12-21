---
title: Playlists and favorites
summary: Mark favorites, find recently played games, and make your own playlists of games from any system.
github: docs/PLAYLISTS.md
---

# Playlists and favorites

The GUI keeps lists of games for you. A playlist only remembers where a game is. Your games are not moved, copied or changed, and one game can be in any number of lists.

## The lists

- **Favorites** is built in. Use it for the games you play most.
- **Recently played** is built in and fills itself with the games you start, newest first (the last 40).
- **Your playlists** are lists you make yourself, with a name and an icon. They can hold games from any system.

Favorites and Recently played always come first, and cannot be renamed, deleted or given another icon. Your playlists are sorted by name.

## Where to find them

- **Home** shows your recently played games and your favorites.
- **Favorites tab** lists your favorites.
- **Playlists tab** shows Favorites, Recently played and your playlists as tiles. Press **A** on a tile to open it as a game list, **B** to go back to the tiles. The list has the same views, search and letter jump as the other game tabs. The tab appears once you have made a playlist.
- **Settings → Library → Game playlists** manages your playlists.

The two tabs can be hidden under **Settings → Interface → Tabs** (**Show Favorites tab**, **Show Playlists tab**). The lists and their games stay.

## Add a game to a list

1. Focus a game and **hold X for 2 seconds**. The hint reads **Add to...**.
2. A list opens with Favorites, your playlists and **Create new playlist...**. For a favorite, the cursor starts on Favorites, so choose it with **A**.
3. The game is added and a short message says so, in the form "(game) added to (list)".

A check mark next to a list means the game is already in it. Choosing a list with a check mark takes the game out again, after a question.

## Make a playlist

1. Hold X on a game and choose **Create new playlist...**, or open **Settings → Library → Game playlists → New playlist...**.
2. Enter a name: 1 to 32 characters. It cannot be "Favorites" or "Recently played", and each name can be used once (upper and lower case count as the same).
3. Choose an icon. The grid has 192 icons and scrolls.
4. Confirm with **Create and add this game** (from a game) or **Create** (from Settings).

## Remove, rename and delete

- **Remove a game from a list:** open the list, focus the game and hold X (hint **Remove from list**). The GUI asks "Remove from ...?" and the game stays in your library and your other lists.
- **Remove a game from Recently played:** on Home or in the list, hold B (hint **Remove**) and confirm. The game only leaves that list.
- **Rename, change icon, delete a playlist:** open **Settings → Library → Game playlists**, press **A** on the playlist and choose **Rename**, **Change icon** or **Delete**. Deleting asks first. The games stay in your library and in other lists.

The panel on the right in Game playlists shows the icon, the name, the number of games and the first eight titles of the focused list.

## When it does not work

| You see | What to do |
| --- | --- |
| A playlist with this name already exists. Choose another name. | Pick a name that is not used yet. |
| That name is already used by a built-in list. | Do not use "Favorites" or "Recently played". |
| Use at most 32 characters. | Shorten the name. |
| Give the playlist a name. | The name field is empty. |
| Nothing was changed: the playlist could not be saved. | Check that the SD card is not full or write-protected, then try again. |
| No favorites yet / This playlist is empty | Hold X on a game and choose the list. |
| No Playlists tab | It appears once you have made a playlist and **Show Playlists tab** is on. |

## Good to know

- Games inside a playlist or Favorites are shown sorted by name. Recently played is sorted by time. The order cannot be changed by hand.
- Settings → System → Attract source can be one of your playlists. Games of systems the attract mode cannot play are skipped.
- Full technical notes: `docs/PLAYLISTS.md` in the repository.
