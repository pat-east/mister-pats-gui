# CRT support: the compact display

The GUI has two layouts. The Full HD layout is designed for 1920×1080. The compact layout is for a CRT and any other screen of
600 lines or less; on a 240 line screen it is squeezed to fit. It has every function of the Full HD one; it only shows less at once. Nothing is switched on by hand: the GUI
reads the height of the framebuffer when it starts and picks the layout.

## Status

CRT support is experimental and needs the community, CRT 480p as much as CRT 240p. The author has no CRT. It was tried at 640×480 over HDMI and on a television
through the analog output at 240 lines, where MiSTer shows the picture in black and white. Safe area, type size and the
`video_mode` for 15 kHz come from that one television and may need other values on yours. Reports and pictures from a real CRT are welcome.

## Setting up a MiSTer for a CRT

Set the video mode in `MiSTer.ini` and restart. Connection, cable and the timing of the mode are MiSTer's business; the GUI sees the
framebuffer MiSTer gives it.

- **640×480 (HDMI, VGA):** `video_mode=6`.
- **15 kHz with 240 lines (composite):** the framebuffer reaches the analog output only through the scaler, with a 15 kHz mode:

  ```
  video_mode=640,16,64,80,240,4,3,15,12587
  vga_scaler=1
  composite_sync=1
  vga_mode=cvbs
  ```

  Without `vga_scaler=1` MiSTer shows its own menu background and the GUI runs unseen. `video_mode` here is the NTSC line timing of
  a 240p picture (800 pixels per line, 262 lines).

## The three displays

| Display | Chosen when the framebuffer has | Layout |
| --- | --- | --- |
| Full HD | more than 600 lines | the Full HD layout |
| CRT 480p | 301 to 600 lines | the compact layout, square pixels |
| CRT 240p | 300 lines or fewer | the compact layout, drawn for 480 lines and squeezed to 240, inside a safe area (24 px at the sides, 28 lines at the top and 8 at the bottom of the 480), with larger type (190 %) and icons |

A fourth display for a handheld is planned for the day the Retro Remake handheld ships. Nothing is built for it yet.

## What the compact layout does

- **Frame.** The tabs are icons, the profile is an icon, the clock shows the time only. The footer shows storage as name and
  percent, without the bars. The bottom line has no key hints while you browse. A wizard, a dialog or the first start shows its own
  keys (A, B, Start). The 240 line screen has no bottom bar at all: no storage, network, version or key hints, and the content takes
  the room. Only a waiting update shows, as "Update available" with a warning symbol over the content at the bottom right.
- **Type.** One factor for the whole display: every text is 1.6 times the Full HD size at the same screen height (`Theme::kCompactFontFactor`),
  because a 480 line screen shows little of the design size.
- **Covers.** Box art and video are never scaled while drawing. A grid holds four covers of 128 px in a row; the cell is the cover plus 8 px.
  Systems and Playlists are grids as well. A scrollbar has its own strip next to the tiles.
- **Views.** Grid, List and Sliding. The list is a plain one, drawn as in Settings; its details stand on the right. The small grid does not exist here.
- **Home.** The sections are a list with headers. A on a header opens or closes it, the last open section stays open, the details of
  the focused game fill the right side. A closed section shows only its header.
- **Settings.** Two columns: a rail of icons for the categories, which unfolds with the focus, and the rows beside it. The explanation
  of the focused row is a bar below.
- **Details.** The picture is narrower. The description is not shown; the screenshots are a low strip (Game options and the Disc tab alike).
- **Profile.** The played games are tiles, three in a row and three rows, the first one "Latest". A opens the achievements of the focused tile in a window, B closes it.

## Rules for changes

- A change to a screen has to work in both layouts. Ask `Theme::compact()` where the layouts differ.
- Sizes in design pixels (`Theme::px()`) shrink with the screen. What has to stay readable (text, icons, row frames of two lines, the button
  circle) is sized from the text or in real pixels in the compact layout.
- Nothing may be left out because the screen is small. Show it in another way.

## Looking at it

- Host renderer: `make -C src/app run`, or `src/app/build/app-render --display compact --tab games` (640×480 by default).
- On the device: `tools/screenshot.sh crt480` and `tools/screenshot.sh crt240` write the pictures of the README (`screenshots/crt-*.png` at 640×480,
  `crt240-*.png` at 240 lines with every line written twice, the proportions the television shows). Each sets the video mode in `MiSTer.ini`, restarts the
  MiSTer, takes the pictures and puts the original file back. `set-crt` takes the pictures of a MiSTer that already runs such a mode.
