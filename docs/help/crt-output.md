---
title: CRT output
summary: Use the GUI on a CRT at 480 or 240 lines, set the display up with the wizard, and what the compact layout changes.
github: docs/CRT.md
---

# CRT output

The GUI has two layouts: the Full HD layout and a compact layout for a CRT. It picks the layout itself when it starts, from the height of the picture MiSTer gives it. The compact layout has every function of the Full HD one and shows less at once.

## The three displays

| Display | Used when the picture has | Layout |
| --- | --- | --- |
| Full HD | more than 600 lines | Full HD layout |
| CRT 480p | 301 to 600 lines (640x480) | compact layout |
| CRT 240p | 300 lines or fewer | compact layout, squeezed to 240 lines inside a safe area, with larger type and icons |

You do not choose the layout in the GUI. You choose the screen for the MiSTer, and the layout follows.

## Set it up

1. Open **Settings → System → MiSTer → Set up display**. A warning says these settings change `MiSTer.ini`. Press **A** to go on, **B** to cancel.
2. Under "What is the MiSTer connected to?" choose **CRT, 480 lines** (640x480, for a monitor or a television through a converter) or **CRT, 240 lines** (15 kHz on the analog output). Press **A**.
3. For 240 lines the wizard asks "Which connection does your CRT use?": RGB (SCART), VGA monitor (RGB, separate sync), Composite, S-Video or Component (YPbPr). Composite and S-Video then ask for the color standard (NTSC, PAL-60, PAL-M). Component asks how the television gets its sync: on the green wire, or separate. For 480 lines there are no more questions.
4. The page "Check the changes" lists every change. Nothing is saved yet. Press **A** (Save). A backup of `MiSTer.ini` is made first.
5. Choose **Restart now**, or **Later**. After the restart you have 30 seconds to look at the picture. Press **A** to keep the changes. If you do nothing, the old settings come back.

The 480 line choice sets `video_mode=6`. The 240 line choice sets a 15 kHz `video_mode` and `vga_scaler=1`, plus the output you picked.

## What the messages mean

| You see | Meaning and what to do |
| --- | --- |
| Nothing to change | The answers match what is set now. |
| Saved, "Restart the MiSTer to use them." | The file is written. Restart to use it. |
| Settings undone | You did not keep the changes in time. `MiSTer.ini` is back as it was. |
| Could not restart MiSTer | The settings are saved. Try again or restart from MiSTer's own menu. |

## What the compact layout changes

- Tabs and the profile are icons. The clock shows the time only. Storage shows name and percent without bars.
- The bottom line shows no key hints while you browse. A wizard or a dialog shows its own keys. On the 240 line screen there is no bottom line at all, so the content has more room; only "Update available" shows at the bottom right while an update waits.
- Type is larger.
- Covers are not scaled. A grid holds four covers per row.
- Views are Grid, List and Sliding. The small grid does not exist.
- Home lists its sections with headers. **A** on a header opens or closes it.
- Settings has a rail of category icons and the rows beside it. The explanation of the focused row is a bar below.
- Details show a narrower picture with the description below it.

## If it fails

- Black screen or no picture after the restart: do not press anything. After 30 seconds the old `MiSTer.ini` is restored and the MiSTer restarts.
- Composite can be black and white on some televisions.
- The GUI is too large or too small: it follows the picture height. A 301 to 600 line picture is CRT 480p, 300 lines or fewer is CRT 240p.

## Good to know

- Wrong values can leave the screen black until the old file is back. This is why the 30 second check exists.
- Everything in Full HD also works on both CRT displays.
- Full technical notes: `docs/CRT.md` in the repository.
