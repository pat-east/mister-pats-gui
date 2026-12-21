---
title: Updates
summary: Check for a newer version of the GUI, install it with a verified download, restart to use it, and what to do when an update fails.
github: docs/INSTALL.md
---

# Updates

**Settings → Updates** keeps the GUI itself current. It asks GitHub for the newest release, downloads it, checks the download and installs it next to the version you run now. The new version starts after a restart of the MiSTer. The release also brings the MiSTer program of that version (`MiSTer_gui`).

## What you need

1. **Internet on the MiSTer.** If it is offline, set up the connection first in Settings → System → Connect to Wi-Fi.
2. **Time.** The download depends on your connection. Nothing is stuck while it runs.
3. **Power.** Do not switch the MiSTer off while the update installs.

## Check and install

1. Open **Settings → Updates**. The rows **Version running now** and **Version used on next start** show where you are.
2. Choose **Check for updates now**. The status reads "Checking GitHub for a newer version…" and then either "New version available: v..." or "You are using the newest release".
3. When a newer version exists, a row **Install v... update** appears. Choose it. The page "Install v...?" shows the release notes. Scroll with up and down, press **A** to install or **B** to cancel. If the page says "The game list needs rebuilding after restart.", plan to run **Settings → Library → Build game list** after the restart.
4. A progress page follows. Press **B** to stop while it downloads or checks. Once it installs, it cannot be stopped.
5. When the page says "v... installed", choose **Restart now**. The MiSTer reboots and starts the new version. Choose **Later** to keep using the current version; **Restart options** in Settings → Updates opens the choice again.

To have the GUI look by itself, turn on **Check for updates automatically**. It checks GitHub after startup once Internet is available. **Read full changelog** shows the complete change history.

## What the phases mean

| You see | Meaning and what to do |
| --- | --- |
| Waiting for an Internet connection… | The automatic check waits for the network, up to about a minute. If it gives up, use Check for updates now once Wi-Fi is connected. |
| Checking GitHub for a newer version… | The check is running. |
| You are using the newest release | Nothing to install. |
| New version available | Choose Install v... update. |
| Downloading the update | The files come from GitHub. B stops it, nothing is changed. |
| Checking the downloaded files | The download is compared with its published checksum before anything is installed. B stops it. |
| Installing the update | The files are written to the SD card. Keep the MiSTer powered on. |
| v... installed | Done. Restart now, or Later. |
| Restart MiSTer to load v... | A newer version is installed and the one running is older. Restart to use it. |
| The update could not be installed | Nothing was changed, the installed version stays. A Details line gives the reason. |

## Safety checks

- The release files are checked against checksums from the release before anything is installed. A file that does not match is not used.
- The new version is added beside the old one. The old one is not replaced while it runs, so a failed update leaves your working GUI in place.
- The GUI checks for enough free space first and runs only one update at a time.
- Before checking, it confirms that its own files and the startup files are complete. If they are not, Updates names the files and says to reinstall the GUI.

## When it fails

- **"The update could not be installed":** check the Internet connection, then choose Check for updates now again. The page says nothing was changed.
- **"MiSTer could not restart":** nothing was changed. Choose Try again, or Later and restart from Settings → Updates when you are ready.
- **A row with a file name under Updates, or a message "Reinstall the GUI":** the GUI files are damaged or missing. Run the install script from docs/INSTALL.md again (the section "Install or update the GUI files").
- **Check fails right after startup:** the network was not ready. Wait for Wi-Fi to connect, then choose Check for updates now.

## Good to know

- **Pinned version.** If an older version is pinned, **Version used on next start** says "Pinned v...". The restart choice then offers **Use newest version and restart**, and **Use newest installed version** in Settings → Updates removes the pin.
- **Kiosk mode** locks Settings, so Updates is locked with it.
- An assistant connected through the API can run the same update when **Allow control** is on. See the guide "api-and-assistants".
- Core and arcade updates are separate: **Settings → Library → Core and MRA updates**. Full technical notes on those: `docs/UPDATER.md` in the repository.
