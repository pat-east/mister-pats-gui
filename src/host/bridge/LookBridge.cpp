#include "bridge/LookBridge.h"

#include "Preferences.h"
#include "SpaceGroteskDownload.h"

int frameworkColorTheme(int classicIndex) {
    // The framework carries all of Classic's 22 color themes in Classic's order (src/ui-framework/kit/Palettes.cpp kThemes, the names say
    // the color instead of a brand), so the Preferences index is the framework index. An index the framework does not
    // have (a future Classic theme) shows the framework default.
    int count = 0;
    ui::builtinColorThemes(count);
    return classicIndex >= 0 && classicIndex < count ? classicIndex : -1;
}

patsgui::LookSettings classicLook(const Context &context) { return classicLook(context.preferences); }

patsgui::LookSettings classicLook(const Preferences &prefs) {
    patsgui::LookSettings look;
    look.textScale = prefs.fontSizeScale();
    look.hintScale = prefs.hintSizeScale();
    look.highContrast = prefs.highContrast();
    look.highlight = prefs.highContrastColor();
    look.colorTheme = frameworkColorTheme(prefs.colorTheme());
    look.dark = prefs.darkMode();
    look.buttonLayout = ui::withConfirmOnRight(ui::buttonLayoutFromName(prefs.faceButtonStyle()),   // "xbox" | "playstation" | "nintendo"
                                               prefs.confirmOnRight());
    // The interface font is Space Grotesk when the user enabled it and both files are installed, else the built-in font
    // (an empty path), as Classic's Theme::loadFonts decided.
    const bool spaceGrotesk = prefs.useSpaceGrotesk() && SpaceGroteskDownload::availableCached();
    look.regularFontPath = spaceGrotesk ? SpaceGroteskDownload::regularPath() : "";
    look.boldFontPath = spaceGrotesk ? SpaceGroteskDownload::boldPath() : "";
    return look;
}
