#!/bin/sh
# Builds screenshots/video-preview.gif (the README animation: the preview video playing in the List view of
# Nintendo 64, Super Mario 64). The GIF is a real screenshot of the running GUI with the video's frames laid
# over the video area, so the list, the background and the text lines are exactly what the GUI draws.
#
# How to make it (last done 2026-12-12 for 0.9.18; the Classic-style key walk to the game is not needed):
#
#   1. On the MiSTer, open Nintendo 64 in the List view, Super Mario 64 selected (244 of 298), and leave it.
#      Developer mode should be off for a picture that is published (tools/dev/screenshot.sh only warns; remove
#      /media/fat/mister-pat/developer-mode and restart the GUI yourself, never script that).
#   2. Wait until the video plays (the status line "Video plays in: 5 s" is gone), then take the picture of the
#      running GUI. Read only, nothing is started on the device:
#          DEVICE=root@192.168.64.191 tools/dev/screenshot.sh live mario-play      -> build/shots/mario-play.png
#      Do NOT use "screenshot.sh one" for this: it starts a second GUI with key presses and cannot show a playing
#      video, and the new GUI ignores --tab/--system/--view.
#   3. Copy the video from the device (read only). Super Mario 64 is id 5396 in screenscraper/results/N64.tsv:
#          scp root@192.168.64.191:/media/fat/mister-pat/screenscraper/videos/5396-video-normalized.mp4 mario.mp4
#   4. tools/dev/video-preview-gif.sh build/shots/mario-play.png mario.mp4 [START_SECONDS]
#
# Facts the numbers come from:
#   - The GUI draws the video at its own size (640x480, not scaled) in the middle of the cover slot of the detail
#     panel: at 1920x1080 its top left corner is x=1090, y=300. If the List view's layout changes, take the
#     live picture with the video playing and read the rectangle off it.
#   - The video fades in from black for about 1.1 s: start at 2 s or later (README GIF: 2).
#   - Output: 1280x720, 10 fps, 5 s = 50 frames, about 3.5 MB (the old GIF was 3.1 MB, 1280x720).
#
# The script only writes the GIF (default screenshots/video-preview.gif, or the 4th argument).
set -e

BASE=$1
VIDEO=$2
START=${3:-2}
OUT=${4:-$(cd "$(dirname "$0")/../.." && pwd)/screenshots/video-preview.gif}
X=${VIDEO_X:-1090}
Y=${VIDEO_Y:-300}

[ -f "$BASE" ] && [ -f "$VIDEO" ] || { echo "usage: tools/dev/video-preview-gif.sh <live-picture.png> <video.mp4> [start-seconds] [out.gif]"; exit 1; }
command -v ffmpeg >/dev/null || { echo "ffmpeg is needed"; exit 1; }

ffmpeg -v error -y -loop 1 -framerate 10 -t 5 -i "$BASE" -ss "$START" -t 5 -i "$VIDEO" -filter_complex \
    "[1:v]fps=10[v];[0:v][v]overlay=$X:$Y:shortest=1,scale=1280:720:flags=lanczos,split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=5:diff_mode=rectangle" \
    -loop 0 "$OUT"
ls -l "$OUT"
