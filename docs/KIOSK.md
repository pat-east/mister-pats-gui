# Kiosk mode

Kiosk mode locks **Settings** behind a 4-digit PIN, for a MiSTer that others use: children, guests, an arcade cabinet. Everything else
stays usable (browsing, starting games, favorites, the attract mode). It is a child lock, not security.

## Turning it on and off

Settings → System → **Kiosk mode**:

- **Off → on:** A opens the number pad. Enter a new 4-digit PIN and press **Start** (or the **Done** key), then enter the same PIN again.
  If the two entries differ the page says so and keeps what was typed; B goes back to the first entry. When the PIN is saved, Kiosk
  mode is on. You stay in Settings for this visit.
- **On → off:** A asks "Turn off kiosk mode?"; A turns it off, B cancels. (You are already in Settings, so the PIN has been entered.)

## What it looks like

With Kiosk mode on, the **Settings tab stays in the tab bar**. Opening it shows only the title and the number pad ("Settings are
locked"). Move with the D-pad or the lever, press **A** (or the fire button) on a digit, **X** deletes. The fourth digit checks the PIN; so
does Start. **B** or **LB/RB** leave to another tab as always.

- A wrong PIN shows a warning and a clean pad. There is no lock-out and no delay.
- The PIN is asked for **each time the Settings tab is shown**. Leaving the tab locks it again.
- Turning Kiosk mode on inside Settings does not lock that visit.

## Where the PIN is kept

In the database (`/media/fat/mister-pat/db/pats.db`). The file `kiosk.txt` in the `mister-pat` folder, one line `pin=1234`, still works: a file that is created,
edited or removed by hand is taken over. Before the library update has run, the PIN is kept in that file only (written to a temporary file and renamed, readable by root only).

The PIN file is not part of the GUI settings backup (Settings → System → Back up GUI settings).

**Forgot the PIN?** Over SSH: `echo > /media/fat/mister-pat/kiosk.txt`. The GUI notices within a few seconds. This works whether or not the file was there. A file that does not
hold a valid PIN is treated as "off", so a broken file never locks the owner out.

## What it does not lock

Kiosk mode is a child lock. Anyone who has the MiSTer's own **menu button** can open the OSD of the MiSTer program, which holds *Reboot* and the
cores' menus, and the GUI cannot lock that. Anyone with SSH or the SD card can read the PIN. Use it to keep children and guests out of the
settings, not to protect anything.

## For an arcade cabinet

Pair it with the [attract mode](ATTRACT.md): Screensaver 30 seconds to a few minutes, style **Attract mode**, and Kiosk mode on. The cabinet
then starts playing games by itself after power-on, a push on a button or the lever brings the GUI back, and Settings stay shut. The number
pad works with the lever and the fire button (confirm); nothing needs a keyboard.

Source: `src/device/KioskLock.*` (the file), `src/app/settings/system/KioskFlow.cpp` (turning it on and off), the gate in `src/app/SettingsTab.cpp`,
the number pad in `src/ui-framework/kit/Input.cpp` (`Keyboard::setNumeric`); tests `tests/kiosk_lock_test.cpp`, `src/app/tests/SystemTests.cpp`.
