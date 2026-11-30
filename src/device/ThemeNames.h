#pragma once

// The names under which the color theme and the high-contrast highlight are saved in preferences.txt. The file format is
// older than the framework's palettes, so the names stay as they are (the order is the framework's theme order, see
// src/ui-framework/kit/Palettes.cpp); a name is looked up by text, an index is only kept in memory.
namespace ThemeNames {

constexpr int kHighContrastColors = 8;
constexpr int kDefaultHighContrastColor = 2;   // Yellow
inline const char *highContrastColorName(int index) {
    static const char *const kNames[kHighContrastColors] = {
        "White", "Pink", "Yellow", "Cyan", "Lime Green", "Electric Blue", "Orange", "Lavender"};
    return kNames[index >= 0 && index < kHighContrastColors ? index : kDefaultHighContrastColor];
}

constexpr int kColorThemes = 22;
constexpr int kDefaultColorTheme = 0;   // "MiSTer Pat"
inline int colorThemeCount() { return kColorThemes; }
inline const char *colorThemeName(int index) {
    static const char *const kNames[kColorThemes] = {
        "MiSTer Pat", "Nintendo", "PlayStation", "XBOX", "Batman", "Superman", "Flash", "Green Lantern", "Iron Man", "Gold",
        "Silver", "Mint", "Barby", "Violet", "Amber", "Teal", "Ruby", "Ice", "Orange", "Lime", "Lavender", "Coral"};
    return kNames[index >= 0 && index < kColorThemes ? index : kDefaultColorTheme];
}

}  // namespace ThemeNames
