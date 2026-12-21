#!/usr/bin/env python3
"""Regenerate the four embedded LVGL fonts (10/11/12/14 px).

Coverage (see the txt lists next to this script):
  * font_symbols.txt : GB2312 hanzi + CJK punctuation + full-width forms + circled numbers
  * emoji_symbols.txt: common monochrome emoji (NotoEmoji)
  * symbols_extra.txt: dingbats/symbols not present in the above fonts

Prerequisites:
  npm i lv_font_conv@1.5.3
  NotoSansCJKsc-Regular.otf   (same file the GTD app uses; see bonsai-gtd/fonts)
  NotoEmoji-Regular.ttf       (static instance, e.g. instanced from the variable font at wght=400)
  NotoSansSymbols-Regular.ttf (from the noto fonts package)

Usage:
  python3 tools/gen_fonts.py --lv-font-conv /path/to/lv_font_conv \
      --cjk /path/to/NotoSansCJKsc-Regular.otf \
      --emoji /path/to/NotoEmoji-Regular.ttf \
      --symbols /path/to/NotoSansSymbols-Regular.ttf [sizes...]
"""
import argparse
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lv-font-conv", required=True)
    ap.add_argument("--cjk", required=True)
    ap.add_argument("--emoji", required=True)
    ap.add_argument("--symbols", required=True)
    ap.add_argument("sizes", nargs="*", type=int, default=[10, 11, 12, 14])
    args = ap.parse_args()

    def rd(name):
        return (ROOT / "tools" / name).read_text(encoding="utf-8").strip("\n")

    cjk, emoji, extra = rd("font_symbols.txt"), rd("emoji_symbols.txt"), rd("symbols_extra.txt")
    out_dir = ROOT / "main" / "fonts"
    out_dir.mkdir(parents=True, exist_ok=True)
    for size in args.sizes:
        out = out_dir / f"font_cn_{size}.c"
        cmd = [
            args.lv_font_conv, "--size", str(size), "--bpp", "4", "--format", "lvgl",
            "--font", args.cjk, "--symbols", cjk,
            "--font", args.emoji, "--symbols", emoji,
            "--font", args.symbols, "--symbols", extra,
            "-o", str(out), "--no-compress", "--no-kerning", "--lv-include", "lvgl.h",
        ]
        subprocess.run(cmd, check=True)
        print(f"{out.name}: {out.stat().st_size} bytes", flush=True)


if __name__ == "__main__":
    main()