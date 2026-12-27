---
title: API and assistants
summary: Switch on the HTTP API and MCP server, choose what other programs may do, and connect an AI assistant to your own game collection.
github: docs/API.md
---

# API and assistants

The GUI can answer other programs on your home network over HTTP. A script, a phone page or an AI assistant can then read your game list, favorites and playlists, and, if you allow it, start games or change settings. The MCP server on the same port is the part an AI assistant connects to. Both are off until you switch them on.

## What you need

1. **The MiSTer and the computer with the assistant on the same network.** The API uses plain HTTP for the home network. Do not forward it to the Internet.
2. **A client that speaks MCP over HTTP**, for example Claude Code, or a program that sends the requests in the OpenAPI file.

## Switch it on

1. Open **Settings → System** and find the group **API**.
2. Turn on **Enable API**. Each time you turn it on it makes a new **Access token**, and **Allow control** and **Allow managing games** start as Off.
3. Read three rows: **Address** (where programs reach the MiSTer; "No network" means no connection), **Access token** (eight characters in two groups of four) and **Status** ("Running").
4. **Port** is 8080 by default. Choose it and enter a number from 1024 to 65535 only if another program uses 8080.
5. **MCP for AI assistants** is On by default. Leave it On for an assistant.

What the switches allow:

| Row | Off | On |
| --- | --- | --- |
| Allow control | Programs can only look: browse, search, status. | They can also start games, return to the menu, change playlists and settings, run the GUI update. |
| Allow managing games | No file changes. | Programs can install, rename and delete game and BIOS files on your storage. Deleting is final. |

Turn on only what you need. An assistant that may start a game can end the game that is running.

## Connect an assistant

Replace the placeholders with the Address and token from the page. With Claude Code, run on your computer:

```
claude mcp add --transport http mister http://<address>:8080/mcp --header "Authorization: Bearer <token>"
```

Use the port from the Port row if it is not 8080. Another MCP client needs the same URL and the same `Authorization: Bearer <token>` header; a client that only speaks stdio can use a bridge such as `mcp-remote` with them. The token can be written without the space and in lower case.

The token changes every time the API is switched on. After that, remove the old connection (`claude mcp remove mister`) and add it again with the new token.

## What an assistant can do

- **Look at your collection** (always): list systems and games, search, show a game with its year, genre, players, rating, its ROMs or discs and the links to its box art and screenshots, show favorites, recent games, playlists, the disc drive state and the BIOS check, and say what is running.
- **Make suggestions** from what you own, for example "What Saturn games do I have for two players?"
- **With Allow control:** start a game, return to the menu, create and edit playlists, change GUI settings (tabs, look, accessibility, video previews, RetroAchievements, controller buttons and more) and MiSTer settings, show your RetroAchievements profile, check for and install a GUI update, restart the MiSTer, rebuild the game list, fetch box art and game info, back up the GUI settings, and press keys on a virtual keyboard or buttons on a connected controller (for example Space to skip a button while you map a controller in a core, when no keyboard is connected).
- **With Allow managing games:** rename and delete games and BIOS files, and open an upload for a file you send from your computer.
- **Help with setup:** the assistant can read the guides that ship with the GUI (the tools `list_help_topics` and `get_help`) and lead you through them.

No game file, BIOS file or save file is ever sent out, and no path on the card is shown. What the assistant reads goes to the provider your client talks to: titles, favorites and play history. Keys and the token are not part of it.

## What the messages mean

| You see | Meaning and what to do |
| --- | --- |
| Status: Running | The API answers. |
| Status: Stopped: ... | The service ended; the reason follows. Turn Enable API off and on to start it again. |
| The API could not start | Another program uses the port. The API stays off. Close the other program, or choose another number in **Port**, then try again. |
| Address: No network | The MiSTer has no connection. Connect it (Settings → System → Connect to Wi-Fi), then read the address again. |
| Error 401 from a client | The token is missing or wrong. Read it from the page again. |
| Error 403 "forbidden_read_only" | The action needs **Allow control**. |
| Error 403 "kiosk_locked" | Kiosk mode is on. See Good to know. |
| Error 429 | Too many wrong tokens from one address (5 in a minute). That address waits 5 minutes. |

## Good to know

- **Where the contract is.** The OpenAPI file of your installed version is at `http://<address>:8080/api/v1/openapi.yaml` and needs no token. The same file is `docs/openapi.yaml` in the repository.
- **Kiosk mode** locks Settings, so you cannot change this page. The API keeps working and follows Allow control. Actions that equal a Settings action (restart, library scan, disc backup, GUI update, settings and keys) are refused while Kiosk mode is on. Starting games stays allowed.
- Anyone on your network who has the token can use the API. To stop it, turn Enable API off.
- Full technical notes: `docs/API.md` in the repository.
