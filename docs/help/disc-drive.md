---
title: Disc drive
summary: Play real PlayStation and Sega Saturn discs from a USB disc drive, set up the disc cores, and back a disc up to USB.
github: docs/DISCDRIVE.md
---

# Disc drive

The Disc tab plays the PlayStation and Sega Saturn discs you own straight from a USB disc drive (for example the one in a SuperStation dock).
Nothing is copied unless you ask for a backup. Other disc systems are not supported yet.

## What you need

1. **A disc drive** that Linux on the MiSTer can see. The GUI looks for it every few seconds.
2. **The Disc cores package.** The normal MiSTer Main cannot read a drive. The package adds a special Main (`MiSTer-disc`) and two launch files for PlayStation and Saturn. It only applies to the disc sessions: the global `main=` setting in `MiSTer.ini` is not changed.
3. **The PlayStation and Saturn cores** (the `.rbf` files) and the BIOS files they need. The GUI only checks that the cores are there; it never installs or changes them. Update them the way you always do (for example with Update All).

## Set it up

1. Connect the drive and wait a few seconds.
2. Open **Settings → Cores → Disc drive status**. The rows show the drive, the disc, the Physical-Disc Main, the two launch files (MGL) and the two cores (RBF). The row is greyed out with "No optical drive is connected" when no drive is found.
3. Open **Settings → Cores → Install/update Disc cores** and confirm. The MiSTer needs internet for this. It downloads the newest package from GitHub, checks the two SHA-256 sums that GitHub publishes for it, saves the files it replaces, and then writes only `MiSTer-disc`, the two launch files and the `[CD-*]` lines of `MiSTer.ini`. You can cancel while it downloads and checks.
4. Insert a disc. The **Disc** tab appears at the far left once a drive and the package are there. Choose **Play** when the status says "Disc ready".

## What the words mean

| You see | Meaning and what to do |
| --- | --- |
| No drive detected | Linux sees no drive. Check the cable and the power (some drives need their own supply), wait a few seconds. |
| Please insert disc | Drive found, tray empty. |
| Checking disc | The drive is being read. Play is locked until this ends. |
| Disc ready | A PlayStation or Saturn disc was recognised. |
| No supported game detected | Not a PlayStation or Saturn game disc (audio CDs and other systems are not supported). |
| Disc could not be read | Dirty or scratched disc, or the drive could not spin it up. Try again or clean the disc. |
| Missing (Physical-Disc Main, MGL) | The package is not installed. Run **Install/update Disc cores**. |
| Present, unverified / Compatible, unverified | The files look right but are not the ones the GUI installed last, so it does not start them. Run **Install/update Disc cores** to repair. |
| Incompatible | The package does not fit. Update it with **Install/update Disc cores**. |
| PlayStation RBF or Saturn RBF missing | The FPGA core is not on the card. Install it with Update All. |

## Black screen or reboot when the tray closes

This points to too little power. The drive draws the most when the tray closes and the disc spins up. Give the console its own power supply that meets [its requirements](https://retroremake.co/pages/firmware-setup) and do not share it with another device. If it still happens, unplug other USB devices from the dock. One user's SuperStation One was fixed this way: it had shared a 24 W non-PD supply with a video scaler, and worked with a USB-C PD charger of its own.

## Back a disc up (play it without the disc)

On the Disc tab press **Select** (Backup disc). It copies the disc to a USB drive you choose as `cue` and `bin`, checks the data track, adds the game to your library and fetches its cover. It takes about 4 to 8 minutes for one disc. Nothing is deleted or overwritten, and a disc that is already backed up is refused. The SD card is never the target. Backed-up games load with the normal cores, which also support RetroAchievements; the cores that play from the drive do not.

## Good to know

- The GUI closes when a game starts, as with every game.
- Audio tracks cannot be verified during a backup; the dialog says so.
- Full technical notes: `docs/DISCDRIVE.md` in the repository.
