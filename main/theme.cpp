#include "theme.h"

/* Light / dark palettes. Field order:
 * bg, bg2, tint, ink, mut, line, line2, accent, accentDark, accent2, warn */
static const ThemePalette kPalettes[THEME_COUNT][2] = {
    /* 0: Nordic minimal (light / dark) */
    { {0xFBF9F4, 0xF3F0E8, 0xEAF0EC, 0x2C2A26, 0x8D8779, 0xEAE5DA, 0xDBD5C6, 0x5F7F6C, 0x3F5D4F, 0x6E8A9C, 0xB87057, false},
      {0x1B1E1C, 0x232725, 0x2B3A33, 0xE9E5DA, 0x9C978A, 0x303531, 0x3C443F, 0x7FB095, 0xA5CFB7, 0x8FB0C4, 0xE08A6E, true} },
    /* 1: 国风 · 宣纸青绿 / 墨夜朱砂 */
    { {0xF4EEE1, 0xECE3D0, 0xDDE7DD, 0x2B2620, 0x7C6F5E, 0xE2D7C3, 0xD2C4AB, 0x3F7B6B, 0x2C5C50, 0x4A6B82, 0xB6422E, false},
      {0x14181B, 0x1C2226, 0x243430, 0xECE4D2, 0xA39882, 0x2A3135, 0x3A4448, 0x6FB39E, 0x9AD4BF, 0x8FB0C6, 0xE07057, true} },
    /* 2: 现代 · 包豪斯钴蓝 / 石墨霓虹 */
    { {0xF5F6F8, 0xFFFFFF, 0xE7EDFF, 0x14161A, 0x6C737F, 0xE3E6EC, 0xD2D7E0, 0x2451E6, 0x1A3BB0, 0x0F8B8D, 0xE64A19, false},
      {0x0F1115, 0x171A20, 0x202A42, 0xF1F3F7, 0x9AA1AD, 0x232830, 0x303744, 0x6C9BFF, 0xA3C0FF, 0x45C7C9, 0xFF7A59, true} },
    /* 3: 科技 · 冰白天青 / 深空霓虹 */
    { {0xEDF5F8, 0xF7FBFC, 0xD7EDF3, 0x0C2230, 0x587080, 0xD3E2E8, 0xBFD4DD, 0x0A8FA6, 0x076C7E, 0x1F6BFF, 0xD6455D, false},
      {0x060C12, 0x0B151E, 0x102A36, 0xD9F4FF, 0x7FA0B0, 0x152531, 0x1E3949, 0x22D3EE, 0x8AEAF6, 0x6EA8FF, 0xFF6B6B, true} },
    /* 4: Citypop · 落日粉橙 / 霓虹夜色 */
    { {0xFFF0E4, 0xFFF7F0, 0xFFE0EA, 0x2A1B3D, 0x8A6A78, 0xF5DCCB, 0xEBC8B4, 0xE0468A, 0xB4306C, 0x1E9BB5, 0xF2681C, false},
      {0x140F2B, 0x1D1438, 0x2E1B4C, 0xFDEBFF, 0xB08FB8, 0x2E2450, 0x442F66, 0xFF5FA2, 0xFFA6CB, 0x4CE1EA, 0xFFB347, true} },
};

static const char *kNames[THEME_COUNT] = {"北欧", "国风", "现代", "科技", "Citypop"};

const ThemePalette &theme_palette(int theme, bool dark) {
    int t = theme_clamp(theme);
    return kPalettes[t][dark ? 1 : 0];
}

const char *theme_name(int theme) { return kNames[theme_clamp(theme)]; }

bool theme_is_dark(int mode, int hour24) {
    if (mode == THEME_MODE_DARK) return true;
    if (mode == THEME_MODE_LIGHT) return false;
    int h = ((hour24 % 24) + 24) % 24;
    return h < 6 || h >= 18; /* day 06:00-17:59, night otherwise */
}

int theme_clamp(int theme) {
    if (theme < 0 || theme >= THEME_COUNT) return 0;
    return theme;
}


