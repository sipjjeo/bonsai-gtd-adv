#!/usr/bin/env python3
"""Upload an Obsidian vault (or single Markdown files) to Bonsai GTD on Cardputer ADV over USB serial.

Usage:
    python tools/kb_import.py COM6 "C:/Users/me/Documents/MyObsidianVault"
    python tools/kb_import.py /dev/ttyACM0 ./notes --list
    python tools/kb_import.py COM6 --query "装修预算多少"
    python tools/kb_import.py COM6 --list

The device keeps each note's path relative to the vault root (nested folders are
preserved under /data/kb). Hidden folders (.obsidian, .trash, ...), non-Markdown
files, empty files and files > 48KB are skipped. Existing notes with the same
path are overwritten. Requires pyserial (`pip install pyserial`).
"""
import argparse
import os
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("缺少 pyserial：请先运行  pip install pyserial")

EXT = (".md", ".markdown", ".txt")
MAX_FILE = 48000
MAX_TOTAL = 1600000


def open_port(port, baud):
    s = serial.Serial(port, baud, timeout=0.1, write_timeout=20)
    # ESP32-S3 native USB-Serial/JTAG: never assert DTR/RTS (RTS holds the chip in reset)
    s.dtr = False
    s.rts = False
    time.sleep(0.15)
    s.reset_input_buffer()
    return s


def read_line(s, deadline):
    buf = bytearray()
    while time.time() < deadline:
        c = s.read(1)
        if not c:
            continue
        if c == b"\n":
            return buf.decode("utf-8", "replace").rstrip("\r")
        buf += c
    return None


def wait_tag(s, tags, timeout):
    """Read lines until one of tags is seen; returns (tag, line) or (None, None)."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        ln = read_line(s, deadline)
        if ln is None:
            break
        for t in tags:
            if ln.startswith(t):
                return t, ln
    return None, None


def collect_files(target):
    files = []
    if os.path.isfile(target):
        files.append((os.path.basename(target), target))
        return files
    root = os.path.abspath(target)
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if not d.startswith(".") and d != "node_modules")
        for fn in sorted(filenames):
            if fn.startswith(".") or not fn.lower().endswith(EXT):
                continue
            full = os.path.join(dirpath, fn)
            rel = os.path.relpath(full, root).replace(os.sep, "/")
            files.append((rel, full))
    return files


def put_file(s, rel, full, size):
    s.reset_input_buffer()
    cmd = ("kbput %d %s\n" % (size, rel)).encode("utf-8")
    s.write(cmd)
    s.flush()
    tag, ln = wait_tag(s, ("#KBRDY", "#KBERR"), 6)
    if tag is None:
        return False, "no response (device busy or firmware has no kbput)"
    if tag == "#KBERR":
        return False, ln[7:].strip()
    with open(full, "rb") as f:
        data = f.read(size)
    s.write(data)
    s.flush()
    tag, ln = wait_tag(s, ("#KBOK", "#KBERR"), 30)
    if tag == "#KBOK":
        return True, ln
    return False, (ln[7:].strip() if ln else "no ack")


def cmd_list(s):
    s.reset_input_buffer()
    s.write(b"kblist\n")
    s.flush()
    while True:
        ln = read_line(s, time.time() + 5)
        if ln is None:
            break
        if ln.startswith("#KBEND"):
            break
        if ln.startswith("#KB "):
            parts = ln[4:].split(" ", 2)
            if len(parts) == 3:
                en, by, rest = parts
                print("  [%s] %6s B  %s" % ("●" if en == "1" else "○", by, rest))
            else:
                print("  " + ln)


def cmd_query(s, q):
    s.reset_input_buffer()
    s.write(("kbquery %s\n" % q).encode("utf-8"))
    s.flush()
    deadline = time.time() + 8
    while time.time() < deadline:
        ln = read_line(s, deadline)
        if ln is None:
            break
        if ln.startswith("#KBQ") or ln.startswith("#KBU") or ln.startswith("#KBC"):
            print(ln)
            if ln.startswith("#KBC"):
                break


def main():
    ap = argparse.ArgumentParser(description="Upload Obsidian vault to Bonsai GTD ADV")
    ap.add_argument("port", help="serial port, e.g. COM6 or /dev/ttyACM0")
    ap.add_argument("path", nargs="?", help="Obsidian vault directory or .md file")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--list", action="store_true", help="list notes on device")
    ap.add_argument("--query", metavar="Q", help="run KB retrieval self-test on device")
    ap.add_argument("--dry-run", action="store_true", help="only list files that would be uploaded")
    args = ap.parse_args()

    if not args.path and not args.list and not args.query:
        ap.error("请给出库目录/文件，或使用 --list / --query")

    if args.path and not args.dry_run:
        files = collect_files(args.path)
        if not files:
            sys.exit("没有找到 .md/.markdown/.txt 文件")
    else:
        files = []

    if args.dry_run:
        total = 0
        for rel, full in files:
            size = os.path.getsize(full)
            skip = "" if (0 < size <= MAX_FILE) else "  (skip: size)"
            if not skip:
                total += size
            print("%7d  %s%s" % (size, rel, skip))
        print("共 %d 个文件，%d 字节" % (len(files), total))
        return

    s = open_port(args.port, args.baud)
    try:
        if args.query:
            cmd_query(s, args.query)
            return
        if args.list:
            cmd_list(s)
            return
        ok = fail = skipped = 0
        sent_bytes = 0
        n = len(files)
        for i, (rel, full) in enumerate(files):
            size = os.path.getsize(full)
            if size <= 0 or size > MAX_FILE or len(rel.encode("utf-8")) > 96:
                print("[%d/%d] skip %s (size %d)" % (i + 1, n, rel, size))
                skipped += 1
                continue
            if sent_bytes + size > MAX_TOTAL:
                print("[%d/%d] skip %s (device KB full)" % (i + 1, n, rel))
                skipped += 1
                continue
            good, info = put_file(s, rel, full, size)
            if good:
                ok += 1
                sent_bytes += size
                print("[%d/%d]  %s  (%d B)" % (i + 1, n, rel, size))
            else:
                fail += 1
                print("[%d/%d]  FAIL %s -> %s" % (i + 1, n, rel, info))
        print("完成：成功 %d 篇，失败 %d 篇，跳过 %d 篇" % (ok, fail, skipped))
        print("设备上当前笔记：")
        cmd_list(s)
    finally:
        s.close()


if __name__ == "__main__":
    main()