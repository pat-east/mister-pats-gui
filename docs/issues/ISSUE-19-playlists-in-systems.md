# Playlists in a system, import, playlists from folders (Issue #19)

**Status:** draft

[Issue #19](https://github.com/pat-east/mister-pats-gui/issues/19), U23 in [CURATION.md](../CURATION.md). It also answers the need behind pull
request 22. Playlists as they are today: [PLAYLISTS.md](../PLAYLISTS.md).

## Need

- Playlists of one system should be reachable from that system. Dozens of lists across many systems crowd one Playlists tab.
- A system needs several lists (a couple dozen ranked lists for NES, for example).
- Many people sort their games into folders, which is natural with MiSTer's own menu, a file browser. This GUI shows games, not folders. What a
  folder expresses (a series, a region, a best-of selection) is carried over as a playlist, so there is one way to group games.

## Behaviour

The steps build on each other.

1. **Assign a playlist to a system.** A system can have several.
2. **Show them in the system.** Opening the system on the Systems tab shows its playlists in one flat, horizontal row above the games, much like
   Recently played on Home. The row stays narrow, so the games remain quick to reach. A system without playlists looks as it does today.
3. **Import playlists** from other frontends and portals (`.lpl`, `.xml`, `.mgl`). Each entry is looked up in the library by game, not by exact
   file name: an MGL naming `../../SNES/Super Metroid (Europe).sfc` also finds `Super Metroid (USA).sfc`. The order of the file is kept.
4. **Create a playlist from a folder**, first over the API in the companion app and later in the GUI:
   - the systems of the game folders are listed, and choosing one fixes the system of the playlist;
   - its folders are listed, and one is chosen;
   - only the name is left, filled in with the folder's name.

## Display modes and controls

The row works in Full HD, CRT 480p and CRT 240p, with a controller. How it looks in each, how it gets the focus and how a list is assigned in
the GUI are not designed yet. Step 4 starts in the API and the companion app.

## Technical notes

- `GET /library/hidden-folders/{systemId}` already lists the folders of a system with their file counts and can be the starting point of step 4.
- The row is a UI framework component; look at what Home uses for Recently played before adding one.

## Out of scope

"Order by" (a ranked list against the alphabetical sort) is its own item in the README backlog (owner, 2026-12-31).

## Open questions

- Can a playlist with games of several systems be assigned to a system, and what does the row show then?
- Does an assigned playlist stay on the Playlists tab?
- Does a folder playlist take subfolders with it?
- Is it a copy made once, or does it follow the folder when games are added or removed?
- Which `.xml` formats are read?
- An `.mgl` usually names one game: what makes up a list of them?
- What happens to imported entries that are not found?
- Where does the import run?

## Tests

To be written with the design.
