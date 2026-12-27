---
title: RetroAchievements
summary: Sign in to RetroAchievements, install its cores, choose hardcore or softcore, and see the achievements of your games in the GUI.
github: docs/RETROACHIEVEMENTS.md
---

# RetroAchievements

RetroAchievements (retroachievements.org) is a free service that adds achievements to classic games. The GUI starts a game with the RetroAchievements core of its system, keeps your account and the cores, and shows your profile and the achievements of a game. The MiSTer program that ships with the GUI tracks the achievements while you play and shows the popups.

## What you need

1. **A RetroAchievements account.** Create one for free on retroachievements.org.
2. **The MiSTer Main of this release.** Settings → RetroAchievements → **MiSTer Main** must say "Ready". "Needs an update" means an older program is running: open the row and install the update. "Restart to use it" means the update is installed and starts working at the next core load.
3. **The RetroAchievements cores.** These are special builds of the normal cores. The GUI installs them for you (below). The MiSTer needs internet for this.
4. **A Web API key** (only for the Profile tab and the achievements list). It is not your password.

## Set it up

1. Open **Settings → RetroAchievements**.
2. Open **Account**, enter your RetroAchievements user name and password with the on-screen keyboard. The GUI says "Signing in", then "Signed in". The account row now shows your user name.
3. Open **Cores**. The GUI looks for the newest cores, lists how many it will install and how big the download is, and asks you to confirm with **Install**. You can stop it while it downloads; cores that are already installed stay. The row then reads "x of y installed".
4. Turn on the **RetroAchievements** switch. Games now start with the RetroAchievements core of their system when there is one.
5. To see your profile and the achievements of a game, open **Web API key** and enter your key. Find it on retroachievements.org in your Control Panel, under Web API Key. The GUI checks the key right after you save it and says "Key accepted" or "The key was not accepted". An empty entry removes the key.

Games that are already running are not affected. Start the game again after a change.

## Hardcore or softcore

The **Hardcore mode** switch in the same menu sets how achievements count. It applies from the next game start.

| Setting | What it means |
| --- | --- |
| Off (softcore) | Cheats, save states and rewind stay allowed. Achievements count as softcore points. |
| On (hardcore) | Cheats and save states are switched off in the cores that can enforce it (NES, SNES, Mega Drive, N64, PlayStation, Master System, Game Boy, GBA, Virtual Boy). Achievements count as hardcore points. |

## Which systems

RetroAchievements cores exist for NES, SNES, Mega Drive, Game Boy, GBA, Master System, N64, PlayStation, Mega CD, Neo Geo, TurboGrafx-16 (including its CD), 32X, Atari 7800, Saturn and Virtual Boy. A system that is not in this list starts with its normal core.

## See your achievements

**Profile tab.** It is the far-left tab and appears while the RetroAchievements switch is on and you are signed in. It shows your points (hardcore and softcore). On the left are your recently played games as tiles, with the number of achievements and a progress bar. The first tile, **Latest**, shows the achievements you earned last across all games. On the right is the list of the focused game: **Achieved** on top, **Not achieved** below, with badges, points and dates. Press **A** to scroll the list, **B** to go back, **Y** to refresh. This needs the Web API key. Without it the tab says "Add your Web API key to see more".

**API and assistants.** With the API on, `GET /profile` (the MCP tool `get_profile`) tells who is signed in and returns what the Profile tab shows. It works while the menu is on screen.

**Game options.** Focus a game and press **Select**. For games RetroAchievements knows, an **Achievements** row shows the count, for example "2 / 30". Press **A** on it to open the list.

## Why a game shows no achievements

| You see | Meaning and what to do |
| --- | --- |
| No Achievements row | The game is still being looked up, or its system is not looked up by the GUI. The row appears for SNES, NES, Mega Drive, Game Boy and Game Boy Color, GBA, Master System and Game Gear. Disc systems, N64 and Arcade have no row. Playing still earns achievements where a core exists. |
| Achievements: None for this game | RetroAchievements has no set for this version of the game. |
| Achievements: Could not check | The lookup failed, usually without internet. It is asked again later. |
| Profile: "No achievements for this game" | RetroAchievements has no set for it. |
| Profile: "RetroAchievements could not be reached" | Check the network connection. What is shown is from the last time. |
| Profile: "Play a game with RetroAchievements on. It shows up here." | You have not played a game with the switch on yet. |
| Sign-in not accepted | The user name or password is wrong. Check both and try again. |
| RetroAchievements could not be reached (sign-in) | Check the internet connection and try again. |
| Could not save the sign-in | Check that the SD card is not full or write-protected. |
| The key was not accepted | Open Web API key again and check every letter and digit. Capital and small letters count. **Show** reveals what you typed. |

## Sign out

**Settings → RetroAchievements → Sign out** removes your user name and password from the MiSTer after you confirm. Your achievements stay on RetroAchievements.

## Good to know

- The password is saved on the SD card as plain text, because the MiSTer program reads it from there. Use a password you use nowhere else and keep the file out of backups you share.
- The Web API key is saved on the SD card as plain text.
- Turning the **RetroAchievements** switch off starts games with the normal cores again. Your account and cores stay.
- Full technical notes: `docs/RETROACHIEVEMENTS.md` in the repository.
