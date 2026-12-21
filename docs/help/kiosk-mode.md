---
title: Kiosk mode
summary: Lock Settings behind a 4-digit PIN for a MiSTer that children, guests or an arcade cabinet use, and what to do when the PIN is forgotten.
github: docs/KIOSK.md
---

# Kiosk mode

Kiosk mode locks the **Settings** tab behind a 4-digit PIN. Browsing, starting games, favorites and the attract mode keep working. It is a child lock, not security.

## What you need

1. A 4-digit PIN you choose (digits only).
2. An SD card that can be written to. The PIN is kept in the file `kiosk.txt` in the `mister-pat` folder. The file is the switch: it exists, Kiosk mode is on.

## Turn it on

1. Open **Settings → System → Kiosk mode**. The row shows **Off**.
2. Press **A**. The number pad opens with the note "Choose a 4-digit PIN. Settings will ask for it."
3. Enter four digits with the D-pad and **A**, **X** deletes. Press **Start** (or the **Done** key).
4. Enter the same PIN again and confirm the same way.
5. The toast says "Kiosk mode is on. Settings now ask for the PIN." The row shows **On**. You stay in Settings for this visit.

## Turn it off

1. Open the Settings tab and enter the PIN.
2. Open **Settings → System → Kiosk mode** and press **A**. The page asks "Turn off kiosk mode?"
3. Press **A** (Turn off). **B** cancels. The toast says "Kiosk mode is off."

## What the messages mean

| You see | Meaning and what to do |
| --- | --- |
| Settings are locked | Kiosk mode is on. Enter the PIN on the number pad. **B** or **LB/RB** leave to another tab. |
| That PIN is not right. Try again. | Wrong PIN. The pad is cleared. There is no lock-out and no delay. |
| A PIN has four digits. | Fewer than four digits were entered. |
| The two PINs are not the same. Enter the PIN again, or go back. | The second entry differs. What you typed stays; **B** goes back to the first entry. |
| Could not turn on kiosk mode | Nothing was changed. Check that the card can be written to, then try again. |
| Could not turn off kiosk mode | Kiosk mode is still on. Check that the card can be written to, then try again. |

## Forgot the PIN?

Delete the file over SSH: `rm /media/fat/mister-pat/kiosk.txt`. The GUI notices within a few seconds and Settings open without a PIN. A file that holds no valid 4-digit PIN counts as off, so a broken file never locks you out.

## Good to know

- The PIN is asked each time the Settings tab is shown. Leaving the tab locks it again.
- The API and MCP refuse actions that change things (for example deleting or renaming games, installing an update, backing up GUI settings) while Kiosk mode is on. They answer "Kiosk mode is on".
- The PIN file is not part of Back up GUI settings.
- It does not lock the MiSTer's own OSD (menu button), SSH or the SD card.
- For an arcade cabinet, combine it with the attract mode: the cabinet plays games by itself and Settings stay shut. The number pad works with the lever and the fire button.
- Full technical notes: `docs/KIOSK.md` in the repository.
