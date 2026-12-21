#!/usr/bin/env python3
"""Generate trimmed CJK symbol list + trimmed pinyin dictionary for Cardputer ADV."""
import struct, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT.parent / "bonsai-gtd"
OUT = ROOT / "build_assets"
OUT.mkdir(exist_ok=True)
MAX_CAND = 6

def gb_level1():
    s = []
    for hi in range(0xB0, 0xD8):
        for lo in range(0xA1, 0xFF):
            try:
                ch = bytes([hi, lo]).decode("gb2312")
            except UnicodeDecodeError:
                continue
            s.append(ch)
    return s

def main():
    lvl1 = gb_level1()
    lvl1set = set(lvl1)
    # --- symbol set: keep ASCII + symbols/punct from original symbols.txt (non-CJK) + GB2312 level-1
    orig = (SRC / "fonts" / "symbols.txt").read_text(encoding="utf-8")
    sym = []
    seen = set()
    for ch in orig:
        if ch in seen: continue
        if ord(ch) < 0x2E80:  # ASCII / latin / punctuation / arrows / box drawing / misc symbols
            seen.add(ch); sym.append(ch)
    for ch in lvl1:
        if ch not in seen:
            seen.add(ch); sym.append(ch)
    for ch in "、。！（），：；？":
        if ch not in seen:
            seen.add(ch); sym.append(ch)
    (OUT / "symbols_adv.txt").write_text("".join(sym), encoding="utf-8")
    print("symbols_adv:", len(sym))

    # --- pinyin dict: parse rime, keep GB level-1 single chars + common phrases over kept chars
    rows = []
    started = False
    with open(SRC / "third_party/rime-pinyin/pinyin_simp.dict.yaml", encoding="utf-8") as f:
        for line in f:
            if not started:
                if line.strip() == "...": started = True
                continue
            if not line or line[0] == "#": continue
            parts = line.rstrip("\n").split("\t")
            if len(parts) >= 2: rows.append(parts)
    table = {}
    syl = set()
    phrases = []
    def add(key, cand, weight):
        t = table.setdefault(key, {})
        old = t.get(cand)
        if old is None or weight > old: t[cand] = weight
    n_single = 0
    for r in rows:
        text = r[0]; py = r[1].strip().lower()
        try: weight = int(r[2]) if len(r) > 2 and r[2] else 0
        except ValueError: weight = 0
        parts = [p for p in py.split(" ") if p]
        if not parts or any(not p.isalpha() or not p.isascii() for p in parts): continue
        key = "".join(parts)
        if len(text) == 1:
            if text in lvl1set:
                add(key, text, weight + 1_000_000_000); n_single += 1
                if len(parts) == 1: syl.add(parts[0])
        elif 2 <= len(text) <= 4 and len(key) <= 10:
            if all(c in lvl1set for c in text):
                phrases.append((text, key, weight))
    phrases.sort(key=lambda t: -t[2])
    kept = 0
    for text, key, weight in phrases:
        if weight >= 1200:
            add(key, text, weight); kept += 1
            if kept >= 9000: break
    keys = sorted(table.keys())
    header_size = 28
    idx_off = header_size
    data_off = idx_off + 4 * len(keys)
    data = bytearray(); offsets = []
    for k in keys:
        cands = sorted(table[k].items(), key=lambda kv: -kv[1])[:MAX_CAND]
        offsets.append(data_off + len(data))
        kb = k.encode()
        # keep only max 4 bytes per key? keys vary
        data.append(len(kb)); data += kb
        data.append(len(cands))
        for c, _ in cands:
            cb = c.encode()
            if len(cb) > 255: continue
            data.append(len(cb)); data += cb
    syl_off = data_off + len(data)
    blend = bytearray()
    for s in sorted(syl):
        sb = s.encode(); blend.append(len(sb)); blend += sb
    outp = OUT / "pinyin.bin"
    with open(outp, "wb") as f:
        f.write(struct.pack("<4sIIIIII", b"PYNB", 1, len(keys), idx_off, data_off, len(syl), syl_off))
        for o in offsets: f.write(struct.pack("<I", o))
        f.write(data); f.write(blend)
    print(f"pinyin.bin: single={n_single} phrase_kept={kept} keys={len(keys)} size={outp.stat().st_size} bytes syl={len(syl)}")

if __name__ == "__main__":
    main()
