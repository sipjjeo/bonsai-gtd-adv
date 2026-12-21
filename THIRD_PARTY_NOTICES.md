# Third-Party Notices

Bonsai GTD for Cardputer ADV (this repository) is released under the MIT License (see `LICENSE`).
It builds on and embeds the following third-party works:

## LVGL 9.4.0 — MIT License

- Project: <https://github.com/lvgl/lvgl>
- Fetched automatically by the ESP-IDF component manager (`main/idf_component.yml` → `lvgl/lvgl` 9.4.0);
  not vendored in this repository.
- License: MIT. Copyright (c) 2021 LVGL Kft.

## Pinyin dictionary — Rime `pinyin_simp` (Apache License 2.0)

- Source: `rime/rime-pinyin-simp` `pinyin_simp.dict.yaml` (Apache License 2.0).
- `tools/make_assets.py` parses the dictionary, keeps GB2312 level-1 single characters (4,082)
  and the most frequent 2–4 character words (6,571), and packs the result into `main/assets/pinyin.bin`
  (PYNB v1, 135,039 bytes).
- If you rebuild the dictionary you need your own copy of `rime-pinyin-simp`; the generated
  `build_assets/pinyin.bin` is already committed here, so a normal build does **not** need the upstream data.

## Fonts — Noto Sans CJK SC (SIL Open Font License 1.1)

- Source: `NotoSansCJKsc-Regular.otf` (Google / Adobe, SIL Open Font License 1.1).
- Subsetted to ~3,900 glyphs (ASCII + symbols + GB2312 level-1 + full-width punctuation), rendered
  at 10 / 11 / 12 / 14 px in 4 bpp by `lv_font_conv` into `main/fonts/font_cn_*.c`.
- The subsetted glyph bitmaps are embedded in this repository under the same OFL 1.1 terms.

## Hardware references (no code copied)

Pin definitions were written from the public M5Stack Cardputer / Cardputer-Adv documentation and
the M5GFX / M5Cardputer-UserDemo repositories (MIT). LCD init values (`MADCTL`, `RAMCTRL`) follow
M5GFX's `Panel_ST7789` driver.
