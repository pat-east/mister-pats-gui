// GENERATED ONCE from mister-tools/mister_ini.sh (build_catalog) and the owner's decisions of 2026-12-13, then maintained by hand.
// The options of MiSTer.ini that Settings -> MiSTer offers: plain name, help, kind, default, range, choices, risk. See _vnext/mister-settings-inventory.md.
#include "app/settings/mister/IniCatalog.h"

namespace patsgui {
namespace mister {
namespace {

const Choice kChoices_vga_mode[] = {{"rgb", "Direct VGA monitor (RGB)"}, {"ypbpr", "YPbPr component video"}, {"svideo", "S-Video"}, {"cvbs", "Composite video"}, {"subcarrier", "External RGB/SCART converter"}};
const Choice kChoices_ntsc_mode[] = {{"0", "Normal NTSC"}, {"1", "PAL-60"}, {"2", "PAL-M"}};
const Choice kChoices_direct_video[] = {{"0", "Off (normal HDMI scaling)"}, {"1", "Core-native timing over HDMI (for VGA converters)"}, {"2", "Auto-mode for HDMI DACs reporting 1024x768"}};
const Choice kChoices_vscale_mode[] = {{"0", "Fit to screen height"}, {"1", "Integer scale only (sharpest)"}, {"2", "0.5 scale steps"}, {"3", "0.25 scale steps"}, {"4", "Integer resolution scaling, core aspect ratio"}, {"5", "Integer resolution scaling, display aspect ratio"}};
const Choice kChoices_fb_size[] = {{"0", "Automatic"}, {"1", "Full size"}, {"2", "Half resolution"}, {"4", "Quarter resolution"}};
const Choice kChoices_hdmi_limited[] = {{"0", "Full range (0-255)"}, {"1", "Limited range (16-235)"}, {"2", "Limited range (16-255), for VGA converters"}};
const Choice kChoices_video_mode[] = {{"0", "1280x720 at 60 Hz"}, {"1", "1024x768 at 60 Hz"}, {"2", "720x480 at 60 Hz"}, {"3", "720x576 at 50 Hz"}, {"4", "1280x1024 at 60 Hz"}, {"5", "800x600 at 60 Hz"}, {"6", "640x480 at 60 Hz"}, {"7", "1280x720 at 50 Hz"}, {"8", "1920x1080 at 60 Hz"}, {"9", "1920x1080 at 50 Hz"}, {"10", "1366x768 at 60 Hz"}, {"11", "1024x600 at 60 Hz"}, {"12", "1920x1440 at 60 Hz"}, {"13", "2048x1536 at 60 Hz"}, {"14", "2560x1440 at 60 Hz"}};
const Choice kChoices_video_mode_pal[] = {{"0", "1280x720 at 60 Hz"}, {"1", "1024x768 at 60 Hz"}, {"2", "720x480 at 60 Hz"}, {"3", "720x576 at 50 Hz"}, {"4", "1280x1024 at 60 Hz"}, {"5", "800x600 at 60 Hz"}, {"6", "640x480 at 60 Hz"}, {"7", "1280x720 at 50 Hz"}, {"8", "1920x1080 at 60 Hz"}, {"9", "1920x1080 at 50 Hz"}, {"10", "1366x768 at 60 Hz"}, {"11", "1024x600 at 60 Hz"}, {"12", "1920x1440 at 60 Hz"}, {"13", "2048x1536 at 60 Hz"}, {"14", "2560x1440 at 60 Hz"}};
const Choice kChoices_video_mode_ntsc[] = {{"0", "1280x720 at 60 Hz"}, {"1", "1024x768 at 60 Hz"}, {"2", "720x480 at 60 Hz"}, {"3", "720x576 at 50 Hz"}, {"4", "1280x1024 at 60 Hz"}, {"5", "800x600 at 60 Hz"}, {"6", "640x480 at 60 Hz"}, {"7", "1280x720 at 50 Hz"}, {"8", "1920x1080 at 60 Hz"}, {"9", "1920x1080 at 50 Hz"}, {"10", "1366x768 at 60 Hz"}, {"11", "1024x600 at 60 Hz"}, {"12", "1920x1440 at 60 Hz"}, {"13", "2048x1536 at 60 Hz"}, {"14", "2560x1440 at 60 Hz"}};
const Choice kChoices_vsync_adjust[] = {{"0", "Off"}, {"1", "Auto VSync rate adjust (smooth)"}, {"2", "Low-latency single-buffer mode"}};
const Choice kChoices_vrr_mode[] = {{"0", "Off"}, {"1", "Auto-detect from EDID"}, {"2", "Force FreeSync"}, {"3", "Force VESA VRR"}, {"4", "Force MiSTer VRR (needs vsync_adjust=0)"}};
const Choice kChoices_hdr[] = {{"0", "Disabled"}, {"1", "HLG (recommended)"}, {"2", "DCI-P3 color space"}};
const Choice kChoices_shmask_mode_default[] = {{"0", "None"}, {"1", "1x"}, {"2", "2x"}, {"3", "1x rotated"}, {"4", "2x rotated"}};
const Choice kChoices_bootscreen[] = {{"0", "Hidden"}, {"1", "Shown"}};
const Choice kChoices_osd_rotate[] = {{"0", "No rotation"}, {"1", "Rotate right (+90°)"}, {"2", "Rotate left (-90°)"}};
const Choice kChoices_reset_combo[] = {{"0", "lctrl+lalt+ralt"}, {"1", "lctrl+lgui+rgui"}, {"2", "lctrl+lalt+del"}, {"3", "Same as 0, for Keyrah"}};
const Choice kChoices_gamepad_defaults[] = {{"0", "By button name"}, {"1", "By physical position"}};
const Choice kChoices_sniper_mode[] = {{"0", "Normal default (faster in non-sniper mode)"}, {"1", "Swapped speeds"}};
const Choice kChoices_spinner_axis[] = {{"0", "X axis"}, {"1", "Y axis"}, {"2", "Wheel"}};
const Choice kChoices_debug[] = {{"0", "Off"}, {"1", "Log"}, {"2", "Log and also write /tmp/debug.txt"}};

const Option kOptions[] = {
    {"vga_mode", Group::Video, "Analog signal type", "VGA output signal type: rgb, ypbpr, svideo, cvbs, or subcarrier (for external RGB converters).", "rgb for a direct VGA monitor; subcarrier only behind an external RGB/SCART converter.", Kind::Choice, "Direct VGA monitor (RGB)", 0, 99999, kChoices_vga_mode, 5, true, nullptr, ""},
    {"ypbpr", Group::Video, "YPbPr output (old)", "Legacy YPbPr toggle for VGA output. Obsolete, superseded by vga_mode.", "Leave unset; use vga_mode instead.", Kind::Switch, "off", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"ntsc_mode", Group::Video, "Color standard (S-Video, composite)", "For S-Video/CVBS output only: 0 normal NTSC, 1 PAL-60, 2 PAL-M.", "0 unless your display specifically needs PAL-60/PAL-M.", Kind::Choice, "Normal NTSC", 0, 99999, kChoices_ntsc_mode, 3, true, nullptr, ""},
    {"composite_sync", Group::Video, "Composite sync", "Puts composite sync on the VGA output's HSync line.", "Depends on your VGA/SCART cable wiring; commonly 1 for RGB SCART setups.", Kind::Switch, "off", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"vga_scaler", Group::Video, "Analog output through the scaler", "Routes VGA output through the scaler.", "0 unless you use the analog I/O board's scaled VGA output.", Kind::Switch, "off", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"vga_sog", Group::Video, "Sync on green", "Enables Sync-on-Green on VGA output (needs analog I/O board v6.0+).", "Only enable if your analog I/O board and monitor support SOG wiring.", Kind::Switch, "off", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"forced_scandoubler", Group::Video, "Force the scandoubler", "Forces the scandoubler on VGA output regardless of core.", "0 unless your VGA display can't sync to 15kHz and needs forced doubling.", Kind::Switch, "off", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"direct_video", Group::Video, "Direct video over HDMI", "1 sends core-native video timing directly over HDMI; 2 is an auto-mode for HDMI DACs reporting 1024x768 (for VGA converters/scalers).", "0 unless you use an external scaler/VGA converter that needs raw core timing.", Kind::Choice, "Off (normal HDMI scaling)", 0, 99999, kChoices_direct_video, 3, true, nullptr, ""},
    {"vscale_mode", Group::Video, "Scaling", "Vertical scaling method: 0 fit height, 1 integer scale, 2 half-integer steps, 3 quarter-integer steps, 4/5 integer-resolution variants.", "1 (integer scale) gives the sharpest, pixel-perfect image on most displays.", Kind::Choice, "Fit to screen height", 0, 99999, kChoices_vscale_mode, 6, true, nullptr, ""},
    {"vscale_border", Group::Video, "Vertical border", "Vertical border (1-399) added for TVs that overscan and cut off the top/bottom of the image.", "0 unless your display crops the image; increase only as needed.", Kind::Number, "0", 0, 399, nullptr, 0, true, nullptr, "lines"},
    {"fb_size", Group::Video, "GUI picture size", "Framebuffer size: 0 automatic, 1 full, 2 half, 4 quarter resolution.", "0 (automatic) for most setups.", Kind::Choice, "Automatic", 0, 99999, kChoices_fb_size, 4, true, "This sets the size of the picture this GUI is drawn on. A smaller size gives a coarser picture.", ""},
    {"fb_terminal", Group::Video, "Linux terminal on screen", "Enables the Linux framebuffer terminal.", "1 (enabled) unless you have a specific reason to disable it.", Kind::Switch, "on", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_limited", Group::Hdmi, "Limited color range", "1 uses limited (16-235) color range on HDMI; 2 uses limited (16-255), meant for VGA converters.", "0 unless your display/converter shows crushed or washed-out blacks.", Kind::Choice, "Full range (0-255)", 0, 99999, kChoices_hdmi_limited, 3, true, nullptr, ""},
    {"hdmi_cec", Group::Hdmi, "HDMI-CEC control", "Enables HDMI-CEC control via the ADV7513 chip.", "Enable (1) only if you want your TV remote/CEC bus to control MiSTer.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_cec_input_mode", Group::Hdmi, "CEC remote keys", "0 ignores CEC remote input, 1 accepts mapped CEC keys.", "1 if hdmi_cec is enabled and you want remote control support.", Kind::Switch, "on", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_cec_power_on", Group::Hdmi, "CEC: take over the input at start", "Tries once to become the active HDMI input on power-on, once EDID provides a CEC address.", "1 if you rely on CEC to auto-switch your TV's input.", Kind::Switch, "on", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_cec_sleep", Group::Hdmi, "CEC: standby when idle", "Sends a CEC STANDBY command after video_off minutes of inactivity (requires video_off>0).", "Enable only alongside a configured video_off timeout.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_cec_wake", Group::Hdmi, "CEC: wake on input", "Sends a CEC wake command on input after the idle period.", "Enable only if you also use hdmi_cec_sleep.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_cec_clock", Group::Hdmi, "CEC clock", "CEC clock: 0 auto-detects 12/50MHz, or set a specific 3.0-100.0 MHz value.", "0 (auto) unless you have a specific CEC timing issue.", Kind::Text, "0", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"hdmi_game_mode", Group::Hdmi, "TV game mode signal", "Enables HDMI 'game mode' signaling, which some displays use to reduce processing lag.", "Try 1 if your display supports it and you want lower input lag; revert if picture quality suffers.", Kind::Switch, "off", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"hdmi_off", Group::Hdmi, "Turn HDMI off when idle", "Minutes of no input activity after which HDMI is turned off entirely, across all cores (unlike video_off, which only applies to the Menu core).", "0 (disabled) unless you want the display to auto power-down when idle.", Kind::Number, "0", 0, 1440, nullptr, 0, false, nullptr, "minutes"},
    {"spd_quirk", Group::Hdmi, "Reduce HDMI info traffic", "Reduces HDMI SPD-packet traffic for boards with i2c/HDMI-chip lag issues.", "Leave at 0 unless you notice OSD/core lag and don't rely on Direct Video with an SPD-aware scaler.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"video_mode", Group::Hdmi, "Resolution", "Output video mode/resolution: a preset index, or a custom/calculated timing string.", "Match your display's native/best-supported resolution and refresh rate. When unset, MiSTer auto-detects from EDID, which is a good starting point.", Kind::Choice, "automatic", 0, 99999, kChoices_video_mode, 15, true, nullptr, ""},
    {"video_mode_pal", Group::Hdmi, "Resolution for PAL cores", "Base video mode used by vsync_adjust when a PAL-timed core is running.", "Pick a mode your display handles well at 50Hz-derived rates.", Kind::Choice, "same as Resolution", 0, 99999, kChoices_video_mode_pal, 15, true, nullptr, ""},
    {"video_mode_ntsc", Group::Hdmi, "Resolution for NTSC cores", "Base video mode used by vsync_adjust when an NTSC-timed core is running.", "Set alongside video_mode_pal if you want vsync_adjust to switch base modes between PAL/NTSC cores.", Kind::Choice, "same as Resolution", 0, 99999, kChoices_video_mode_ntsc, 15, true, nullptr, ""},
    {"video_info", Group::Hdmi, "Show video info", "Seconds to show a video-mode info overlay on startup/mode change (0 disables it).", "A few seconds is useful while tuning your display; 0 once your setup is finalized.", Kind::Number, "0", 0, 10, nullptr, 0, false, nullptr, "seconds"},
    {"vsync_adjust", Group::Hdmi, "Screen clock", "Adjusts the HDMI VSync rate to match a core's original refresh rate for smooth motion; 2 is a low-latency single-buffer mode.", "1 for the smoothest video on most displays; 2 if you prioritize latency and your display copes well.", Kind::Choice, "Off", 0, 99999, kChoices_vsync_adjust, 3, true, nullptr, ""},
    {"vrr_mode", Group::Hdmi, "Variable refresh rate", "Variable Refresh Rate: 0 off, 1 auto-detect from EDID, 2 force FreeSync, 3 force VESA VRR, 4 force MiSTer VRR (needs vsync_adjust=0).", "1 (auto) if your display supports VRR; 0 if it doesn't.", Kind::Choice, "Off", 0, 99999, kChoices_vrr_mode, 5, true, nullptr, ""},
    {"vrr_vesa_framerate", Group::Hdmi, "VESA VRR base frame rate", "Base framerate for VESA VRR.", "Leave at 0 (current mode's framerate) unless you know you need a different base.", Kind::Number, "0", 0, 1000, nullptr, 0, true, nullptr, ""},
    {"refresh_min", Group::Hdmi, "Lowest refresh rate to match", "Lower refresh-rate bound; vsync_adjust/VRR won't be applied below it.", "0 (no limit) unless your display can't handle very low refresh rates.", Kind::Number, "0", 0, 1000, nullptr, 0, true, nullptr, ""},
    {"refresh_max", Group::Hdmi, "Highest refresh rate to match", "Upper refresh-rate bound; vsync_adjust/VRR won't be applied above it.", "0 (no limit) unless your display can't handle very high refresh rates.", Kind::Number, "0", 0, 1000, nullptr, 0, true, nullptr, ""},
    {"hdr", Group::Hdmi, "HDR", "Enables HDR output: 1 via HLG, 2 via the DCI-P3 color space.", "0 unless your display supports HDR; HLG (1) is the suggested mode when enabling.", Kind::Choice, "Disabled", 0, 99999, kChoices_hdr, 3, true, nullptr, ""},
    {"hdr_max_nits", Group::Hdmi, "HDR peak brightness", "Peak brightness value sent in HDR metadata.", "Set to your display's actual peak luminance for accurate HDR tone mapping.", Kind::Number, "1000", 100, 10000, nullptr, 0, true, nullptr, "nits"},
    {"hdr_avg_nits", Group::Hdmi, "HDR average brightness", "Average brightness value sent in HDR metadata.", "At least hdr_max_nits/4, per MiSTer's own guidance.", Kind::Number, "250", 50, 10000, nullptr, 0, true, nullptr, "nits"},
    {"vrr_min_framerate", Group::Hdmi, "VRR lowest frame rate", "Lowest frame rate for variable refresh rate. 0 lets MiSTer decide.", "Leave at 0 unless your display needs a limit.", Kind::Number, "0", 0, 1000, nullptr, 0, true, nullptr, ""},
    {"vrr_max_framerate", Group::Hdmi, "VRR highest frame rate", "Highest frame rate for variable refresh rate. 0 lets MiSTer decide.", "Leave at 0 unless your display needs a limit.", Kind::Number, "0", 0, 1000, nullptr, 0, true, nullptr, ""},
    {"video_brightness", Group::Color, "Brightness", "HDMI output brightness, 0-100.", "50 (neutral) unless correcting your specific display's rendering.", Kind::Number, "50", 0, 100, nullptr, 0, true, nullptr, ""},
    {"video_contrast", Group::Color, "Contrast", "HDMI output contrast, 0-100.", "50 (neutral) as a starting point.", Kind::Number, "50", 0, 100, nullptr, 0, true, nullptr, ""},
    {"video_saturation", Group::Color, "Saturation", "HDMI output color saturation, 0-100.", "100 (neutral) unless you prefer a desaturated look.", Kind::Number, "100", 0, 100, nullptr, 0, true, nullptr, ""},
    {"video_hue", Group::Color, "Hue", "HDMI output hue, 0-360 (HSL model).", "0 (neutral) unless correcting a color cast.", Kind::Number, "0", 0, 360, nullptr, 0, true, nullptr, ""},
    {"video_gain_offset", Group::Color, "RGB gain and offset", "Per-channel RGB gain/offset pairs (gain,offset x3) for fine color calibration.", "Leave at neutral (1,0,1,0,1,0) unless deliberately calibrating color.", Kind::Text, "1,0,1,0,1,0", 0, 99999, nullptr, 0, true, nullptr, ""},
    {"vfilter_default", Group::Filters, "Default video filter", "Default video shader/filter file applied automatically (path relative to the Filters folder).", "Set it if you always want a specific scanline/CRT filter applied by default.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"vfilter_vertical_default", Group::Filters, "Default vertical video filter", "Default vertical-orientation video filter file.", "Set only if you regularly play vertically-oriented (TATE) games.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"vfilter_scanlines_default", Group::Filters, "Default scanline filter", "Default scanline filter file.", "Set it if you always want scanlines applied by default.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"shmask_default", Group::Filters, "Default shadow mask", "Default shadow mask file.", "Set it only if you always want a specific shadow mask applied.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"shmask_mode_default", Group::Filters, "Shadow mask mode", "Default shadow mask mode: 0 none, 1 1x, 2 2x, 3 1x rotated, 4 2x rotated.", "Set alongside shmask_default to match your preferred CRT-mask look.", Kind::Choice, "None", 0, 99999, kChoices_shmask_mode_default, 5, false, nullptr, ""},
    {"dvi_mode", Group::Audio, "DVI mode", "Forces DVI mode (no audio over HDMI) instead of auto-detecting a DVI-only display.", "Leave unset unless MiSTer wrongly treats a DVI-only display as HDMI (missing audio isn't the symptom to fix this with).", Kind::Switch, "automatic", 0, 99999, nullptr, 0, true, "DVI mode turns the sound on HDMI off. Leave it unset unless your display needs it.", ""},
    {"hdmi_audio_96k", Group::Audio, "96 kHz HDMI sound", "Uses 96kHz/16-bit HDMI audio instead of 48kHz/16-bit.", "0 (48kHz) unless your receiver specifically benefits from 96kHz.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"afilter_default", Group::Audio, "Default audio filter", "Default audio filter file (path relative to the Filters_audio folder).", "Only set if you want a specific audio filter applied by default.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"menu_pal", Group::Menu, "Menu in PAL mode", "Runs the Menu core itself in PAL mode.", "0 (NTSC timing) unless you specifically need PAL menu timing.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"logo", Group::Menu, "Logo in the menu", "Shows the MiSTer logo in the Menu core.", "Cosmetic choice; set 0 to disable it for a plainer menu.", Kind::Switch, "on", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"bootscreen", Group::Menu, "Boot screen", "Disables the boot screen splash shown by some cores (e.g. Minimig).", "Leave unset (splash shown) unless you prefer a faster, silent boot.", Kind::Choice, "shown", 0, 99999, kChoices_bootscreen, 2, false, nullptr, ""},
    {"osd_timeout", Group::Menu, "Hide the menu after", "Seconds before the OSD auto-hides in the Menu core (0 = never).", "30 is a sensible default; raise it if you like browsing without the OSD disappearing.", Kind::Number, "30", 0, 3600, nullptr, 0, false, nullptr, "seconds"},
    {"video_off", Group::Menu, "Black screen when idle", "Minutes of inactivity in the Menu core after which a black frame is shown (requires osd_timeout>0).", "0 (disabled) unless you want screen-saver-like blanking.", Kind::Number, "0", 0, 1440, nullptr, 0, false, nullptr, "minutes"},
    {"video_off_logo", Group::Menu, "Moving logo when idle", "Shows a moving MiSTer logo during video_off instead of a plain black screen.", "1 if you enable video_off and want visual confirmation it isn't just a dead TV.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"osd_rotate", Group::Menu, "Rotate the menu", "Rotates the OSD menu: 0 none, 1 right (+90°), 2 left (-90°).", "0 unless your display/cabinet is physically rotated.", Kind::Choice, "No rotation", 0, 99999, kChoices_osd_rotate, 3, false, nullptr, ""},
    {"osd_lock", Group::Menu, "Menu lock code", "Button-combo code (U/D/L/R/A/B) required to unlock OSD access while a core is running.", "Set only if you want to prevent accidental or unwanted OSD access (e.g. shared/arcade cabinet use).", Kind::Text, "disabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"osd_lock_time", Group::Menu, "Lock grace time", "Grace period (seconds) to reopen the OSD without re-entering the unlock code (0 = always require it).", "5 is a sensible default if you use osd_lock.", Kind::Number, "5", 0, 3600, nullptr, 0, false, nullptr, "seconds"},
    {"rbf_hide_datecode", Group::Menu, "Hide dates in core names", "Hides the build datecode suffix from .rbf core file names in listings (F2 toggles it temporarily).", "0 to keep seeing versions; 1 for a cleaner-looking list.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"lookahead", Group::Menu, "Centered file list cursor", "Keeps the cursor centered while scrolling file lists instead of only scrolling at the edges.", "1 for smoother browsing.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"browse_expand", Group::Menu, "Two-line file names", "Shows a second line for long file names in file listings.", "Leave unset (expanded) unless you prefer compact single-line listings.", Kind::Switch, "on", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"bootcore", Group::Startup, "Core to start at power-on", "Autoboot target on startup: lastcore, lastexactcore, a core name, or an exact dated .rbf.", "Leave unset unless you want MiSTer to jump straight into one core/game on power-up.", Kind::Text, "disabled (stays on Menu)", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"bootcore_timeout", Group::Startup, "Delay before that core starts", "Seconds to wait before autobooting (only relevant if bootcore is set).", "10 is a reasonable default; lower it for a snappier autoboot.", Kind::Number, "10", 0, 3600, nullptr, 0, false, nullptr, "seconds"},
    {"font", Group::Startup, "Menu font file", "Custom bitmap font (8x8) for the OSD/menu.", "Cosmetic choice; leave unset for the default font unless you like a themed look.", Kind::Text, "built-in default font", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"waitmount", Group::Startup, "Wait for a mount point", "Waits for a specific mount point before starting the core (useful when games live on slow USB/network storage).", "Only needed for debugging or slow-to-mount external storage.", Kind::Text, "disabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"preset_default", Group::Startup, "Default video preset", "Default video processing preset applied to cores (path relative to the presets/ folder).", "Set it if you have a favorite preset you want applied everywhere by default.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"custom_aspect_ratio_1", Group::Startup, "Custom aspect ratio 1", "First of two custom aspect ratio presets selectable in a core's OSD.", "Only needed if a game/system benefits from a non-standard aspect ratio.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"custom_aspect_ratio_2", Group::Startup, "Custom aspect ratio 2", "Second of two custom aspect ratio presets selectable in a core's OSD.", "Only needed if a game/system benefits from a non-standard aspect ratio.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"shared_folder", Group::Startup, "Shared folder", "Custom shared folder for cores that support it (currently Minimig and ao486 only). Must exist before the core starts.", "Leave empty unless you specifically use a shared folder with those cores.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"recents", Group::Startup, "Remember recent files", "Tracks recently loaded/mounted files.", "0 - enabling this writes to the SD card on every load/mount, increasing wear and corruption risk if power is lost mid-write.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"key_menu_as_rgui", Group::Input, "Menu key as Right Amiga", "Maps the MENU key to RGUI in Minimig (useful for a Right Amiga key).", "0 unless you specifically need RGUI mapped to MENU.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"reset_combo", Group::Input, "Reset key combo", "Key combo emulating the USER/reset button: 0 lctrl+lalt+ralt, 1 lctrl+lgui+rgui, 2 lctrl+lalt+del, 3 same as 0 on Keyrah.", "0 (default) unless a combo conflicts with something you use.", Kind::Choice, "lctrl+lalt+ralt", 0, 99999, kChoices_reset_combo, 4, false, nullptr, ""},
    {"controller_info", Group::Input, "Show controller buttons", "Seconds to show a controller's button map on first keypress (0 disables it).", "A few seconds is handy while learning a new pad; 0 once you're familiar with it.", Kind::Number, "6", 0, 60, nullptr, 0, false, nullptr, "seconds"},
    {"gamepad_defaults", Group::Input, "Gamepad layout", "Internal SNES-style joypad mapping: 0 by button name, 1 by physical position.", "0 (by name) is the common default; 1 only if you prefer positional mapping.", Kind::Choice, "By button name", 0, 99999, kChoices_gamepad_defaults, 2, false, nullptr, ""},
    {"controller_unique_mapping", Group::Input, "Map each controller and port", "Maps buttons per controller AND per USB port individually, instead of by controller model (or restricts this to one VID:PID).", "0 unless you have DIY/generic controllers needing per-port mapping - enabling it requires configuring buttons for every port.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"sniper_mode", Group::Input, "Swap mouse speeds", "Swaps which mouse-emulation-by-joystick speed (normal vs. sniper-button-held) is the faster one.", "0 (default) unless the swapped feel suits you better.", Kind::Choice, "Normal default (faster in non-sniper mode)", 0, 99999, kChoices_sniper_mode, 2, false, nullptr, ""},
    {"disable_autofire", Group::Input, "Turn autofire off", "Globally disables autofire, in case it's accidentally triggered.", "0 unless autofire is causing problems for you.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"autofire_on_directions", Group::Input, "Autofire on directions", "Allows autofire to apply to directional inputs too.", "Leave unset (disabled) - not recommended for normal play.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"autofire_rates", Group::Input, "Autofire rates", "Custom autofire rates in Hz, or literal on/off bit patterns per frame.", "Only set if the default autofire speed doesn't suit a specific game.", Kind::Text, "built-in default rate", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"mouse_throttle", Group::Input, "Slow the mouse down", "Divides mouse movement speed (1-100) for very sensitive mice.", "Only set if your mouse feels too fast in menus/cores.", Kind::Number, "disabled", 1, 100, nullptr, 0, false, nullptr, ""},
    {"keyrah_mode", Group::Input, "Keyrah adapter", "VID/PID of a Keyrah adapter, for special key translation.", "Only relevant if you use a Keyrah; otherwise leave unset.", Kind::Text, "disabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"jamma_vid", Group::Input, "JAMMA device vendor ID", "VID of a JammaSD/J-PAC/I-PAC device mapped to players 1+2.", "Only relevant with JAMMA/I-PAC hardware; match your actual device.", Kind::Text, "0x04D8 (JammaSD)", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"jamma_pid", Group::Input, "JAMMA device product ID", "PID of a JammaSD/J-PAC/I-PAC device mapped to players 1+2.", "Only relevant with JAMMA/I-PAC hardware; match your actual device.", Kind::Text, "0xF3AD (JammaSD)", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"jamma2_vid", Group::Input, "Second JAMMA vendor ID", "VID of a second JAMMA/I-PAC device mapped to players 3+4.", "Only meaningful if you actually have a second JAMMA interface; the stock example value is a placeholder (0x1111), not a real device ID.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"jamma2_pid", Group::Input, "Second JAMMA product ID", "PID of a second JAMMA/I-PAC device mapped to players 3+4.", "Only meaningful if you actually have a second JAMMA interface; the stock example value is a placeholder (0x2222), not a real device ID.", Kind::Text, "none", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"no_merge_vid", Group::Input, "Do not merge devices: vendor ID", "Disables merging identical input devices sharing this VID (fixes 'only player 1 works' issues).", "Only set if you experience that specific symptom.", Kind::Text, "merging enabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"no_merge_pid", Group::Input, "Do not merge devices: product ID", "Narrows no_merge_vid to a specific PID as well.", "Only set alongside no_merge_vid if needed.", Kind::Text, "unset", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"no_merge_vidpid", Group::Input, "Do not merge devices: both IDs", "Same as no_merge_vid/pid, but as one combined hex VIDPID; repeatable for multiple devices.", "Only set if you experience 'only player 1 works' with multiple identical controllers.", Kind::Text, "merging enabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"deadzone", Group::Input, "Stick dead zone", "Per-device joystick dead-zone radius, to ignore small stick drift.", "Only set for specific worn or imprecise controllers.", Kind::Text, "no dead zone applied", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"player_1_controller", Group::Input, "Player 1 controller", "Permanently pins a specific controller (by USB path or MAC) to player 1.", "Useful for arcade cabinets with built-in controls; not needed for casual multi-controller use.", Kind::Text, "auto-assigned", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"player_2_controller", Group::Input, "Player 2 controller", "Permanently pins a specific controller (by USB path or MAC) to player 2.", "Useful for arcade cabinets with built-in controls; not needed for casual multi-controller use.", Kind::Text, "auto-assigned", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"player_3_controller", Group::Input, "Player 3 controller", "Permanently pins a specific controller (by USB path or MAC) to player 3.", "Useful for arcade cabinets with built-in controls; not needed for casual multi-controller use.", Kind::Text, "auto-assigned", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"player_4_controller", Group::Input, "Player 4 controller", "Permanently pins a specific controller (by USB path or MAC) to player 4.", "Useful for arcade cabinets with built-in controls; not needed for casual multi-controller use.", Kind::Text, "auto-assigned", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"wheel_force", Group::Input, "Wheel centering force", "Force-feedback wheel centering force, 0-100.", "Tune to taste, only if you use a force-feedback wheel.", Kind::Number, "50", 0, 100, nullptr, 0, false, nullptr, ""},
    {"wheel_range", Group::Input, "Wheel turning range", "Steering wheel rotation range in degrees (support depends on the wheel model).", "Match your wheel's supported range if you use one.", Kind::Text, "driver default", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"spinner_vid", Group::Input, "Spinner mouse vendor ID", "Treats a specific mouse's X movement as a spinner/paddle input (0xFFFF = all mice).", "Only relevant if you use a spinner-style controller.", Kind::Text, "disabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"spinner_pid", Group::Input, "Spinner mouse product ID", "Narrows spinner_vid to a specific PID as well (0xFFFF = all).", "Only relevant alongside spinner_vid.", Kind::Text, "disabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"spinner_throttle", Group::Input, "Spinner speed", "Spinner speed divisor (100 = 1:1 speed); negative values reverse direction.", "Tune to taste, only if using a spinner. Negative values need a hand edit of MiSTer.ini.", Kind::Text, "100", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"spinner_axis", Group::Input, "Spinner axis", "Which mouse axis drives the spinner: 0 X, 1 Y, 2 wheel.", "Only relevant with spinner_vid/pid set.", Kind::Choice, "X axis", 0, 99999, kChoices_spinner_axis, 3, false, nullptr, ""},
    {"xbe2_shift", Group::Input, "Xbox Elite 2 shift button", "Xbox Elite 2 button used as a shift key to emulate a chatpad's extra keys (cabled/dongle only, not Bluetooth).", "Only relevant if you use an XBE2 controller with the chatpad accessory.", Kind::Text, "disabled", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"bt_auto_disconnect", Group::Bluetooth, "Disconnect idle controllers after", "Minutes of Bluetooth controller inactivity before auto-disconnect/shutdown (0 disables it).", "Set a value (e.g. 15-30) to save controller battery if it has no auto-off of its own.", Kind::Number, "0", 0, 1440, nullptr, 0, false, nullptr, "minutes"},
    {"bt_reset_before_pair", Group::Bluetooth, "Reset Bluetooth before pairing", "Resets the Bluetooth dongle before showing the pairing dialog.", "Enable only if your dongle (often CSR-based) has trouble pairing without a reset.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
    {"debug", Group::Advanced, "Debug log", "Enables debug logging; 2 additionally writes to /tmp/debug.txt.", "Leave at 0 unless troubleshooting a core/system issue.", Kind::Choice, "Off", 0, 99999, kChoices_debug, 3, false, nullptr, ""},
    {"log_file_entry", Group::Advanced, "Write the selected file name", "Writes the filename under the file-browser cursor out, for external tools to read.", "0 unless you actively use an external integration that needs this.", Kind::Switch, "off", 0, 99999, nullptr, 0, false, nullptr, ""},
};

}  // namespace

const Option *options(int &count) {
    count = int(sizeof(kOptions) / sizeof(kOptions[0]));
    return kOptions;
}

}  // namespace mister
}  // namespace patsgui

#include <cstring>

namespace patsgui {
namespace mister {

const Option *find(const std::string &key) {
    int count = 0;
    const Option *all = options(count);
    for (int i = 0; i < count; ++i)
        if (key == all[i].key) return &all[i];
    return nullptr;
}

const char *groupName(Group group) {
    switch (group) {
        case Group::Video: return "Video output and scaling";
        case Group::Hdmi: return "HDMI and refresh rate";
        case Group::Color: return "Color";
        case Group::Filters: return "Filters and shaders";
        case Group::Audio: return "Audio";
        case Group::Menu: return "Menu and on-screen display";
        case Group::Startup: return "Start-up";
        case Group::Input: return "Controllers and input";
        case Group::Bluetooth: return "Bluetooth";
        case Group::Advanced: return "Advanced";
    }
    return "";
}

const char *groupHelp(Group group) {
    switch (group) {
        case Group::Video: return "Analog signal, scaling and borders.";
        case Group::Hdmi: return "Resolution, V-Sync, HDR and variable refresh rate.";
        case Group::Color: return "Brightness, contrast, saturation and hue.";
        case Group::Filters: return "Default filters, scanlines and shadow masks.";
        case Group::Audio: return "HDMI sound quality, DVI mode and the audio filter.";
        case Group::Menu: return "Time-outs, idle screen and rotation.";
        case Group::Startup: return "Which core starts, files and folders.";
        case Group::Input: return "Keyboard, joysticks, mice, wheels and autofire.";
        case Group::Bluetooth: return "Idle disconnect and pairing.";
        case Group::Advanced: return "Logging and tools.";
    }
    return "";
}

const Choice *choiceFor(const Option &option, const std::string &value) {
    for (int i = 0; i < option.choiceCount; ++i)
        if (value == option.choices[i].value) return &option.choices[i];
    return nullptr;
}

}  // namespace mister
}  // namespace patsgui
