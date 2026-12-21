#pragma once
#include <cstdint>

/* Theme palettes for Bonsai GTD ADV (5 themes x light/dark = 10 palettes). */
struct ThemePalette {
    uint32_t bg, bg2, tint;
    uint32_t ink, mut, line, line2;
    uint32_t accent, accentDark, accent2, warn;
    bool dark;
};
#define THEME_COUNT 5
#define THEME_NORDIC 0
#define THEME_GUOFENG 1
#define THEME_MODERN 2
#define THEME_TECH 3
#define THEME_CITYPOP 4
#define THEME_MODE_AUTO 0
#define THEME_MODE_LIGHT 1
#define THEME_MODE_DARK 2
const ThemePalette &theme_palette(int theme, bool dark);
const char *theme_name(int theme);
bool theme_is_dark(int mode, int hour24);
int theme_clamp(int theme);
