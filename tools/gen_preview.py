#!/usr/bin/env python3
"""Render 1:1 preview screenshots of every Bonsai GTD ADV screen.

Layout coordinates/colors are copied from main/app.cpp + main/theme.cpp, and the
text is drawn with the same fonts the firmware embeds: Noto Sans CJK SC
(10/11/12/14 px), Noto Emoji (monochrome) and NotoSansSymbols for dingbats.
Each screen is rendered at 3x (720x405) for readability.
"""
import math
import os
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

S = 3
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "docs", "img", "fonts-preview")
CJK = "/home/user/Doubao/chats/38460822658880770/bonsai-gtd/fonts/NotoSansCJKsc-Regular.otf"
EMO = "/tmp/NotoEmoji-Regular-static.ttf"
SYM = "/usr/share/fonts/truetype/noto/NotoSansSymbols-Regular.ttf"

# Nordic light palette (theme 0, light)
P = dict(bg="FBF9F4", bg2="F3F0E8", tint="EAF0EC", ink="2C2A26", mut="8D8779",
         line="EAE5DA", line2="DBD5C6", accent="5F7F6C", accentDark="3F5D4F",
         accent2="6E8A9C", warn="B87057")

_cmaps = {}
def has(path):
    if path not in _cmaps:
        _cmaps[path] = TTFont(path, lazy=True).getBestCmap()
    return _cmaps[path]

_fonts = {}
def font(path, px):
    k = (path, px)
    if k not in _fonts:
        _fonts[k] = ImageFont.truetype(path, int(round(px * S)))
    return _fonts[k]

def pick(ch, base):
    cp = ord(ch)
    if ch in " \t":
        return base
    if cp < 0x80:
        return base
    if cp in has(base):
        return base
    if cp in has(EMO):
        return EMO
    if cp in has(SYM):
        return SYM
    return base

def hexc(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))

def runs(s, base):
    out = []
    for ch in s:
        p = pick(ch, base)
        if out and out[-1][0] == p:
            out[-1][1] += ch
        else:
            out.append([p, ch])
    return out

def measure(s, base, px):
    w = 0
    for p, seg in runs(s, base):
        w += font(p, px).getlength(seg)
    return w / S

def text(d, x, y, s, px, col, w=None, align="left", base=CJK, dots=True):
    """Draw one line like lv_label (top-left widget at x,y)."""
    if w is not None:
        if dots and measure(s, base, px) > w:
            while s and measure(s + "…", base, px) > w:
                s = s[:-1]
            s += "…"
        tw = measure(s, base, px)
        if align == "right":
            x = x + w - tw
        elif align == "center":
            x = x + (w - tw) / 2
    cx = x * S
    yy = (y - 1.0) * S   # LVGL draws glyph ink slightly higher than PIL's ascender anchor
    for p, seg in runs(s, base):
        f = font(p, px)
        d.text((cx, yy), seg, font=f, fill=hexc(col) if isinstance(col, str) else col)
        cx += f.getlength(seg)

def wrap(s, px, maxw, base=CJK):
    lines, cur = [], ""
    for ch in s:
        if ch == "\n":
            lines.append(cur); cur = ""; continue
        if cur and measure(cur + ch, base, px) > maxw:
            lines.append(cur); cur = ch
        else:
            cur += ch
    lines.append(cur)
    return lines

def rect(d, x, y, w, h, fill, r=0, outline=None, ow=1):
    box = [x * S, y * S, (x + w) * S - 1, (y + h) * S - 1]
    if r:
        d.rounded_rectangle(box, radius=r * S, fill=hexc(fill) if fill else None,
                            outline=hexc(outline) if outline else None, width=ow * S)
    else:
        d.rectangle(box, fill=hexc(fill) if fill else None, outline=hexc(outline) if outline else None, width=ow * S)

def new_screen():
    im = Image.new("RGB", (240 * S, 135 * S), hexc(P["bg"]))
    return im, ImageDraw.Draw(im)

def topbar(d, left, right="", rc=None):
    rect(d, 0, 0, 240, 20, P["bg2"]); rect(d, 0, 20, 240, 1, P["line"])
    text(d, 6, 3, left, 12, P["ink"], w=150)
    if right:
        text(d, 120, 4, right, 10, rc or P["mut"], w=114, align="right")

def footer(d, hint):
    rect(d, 0, 119, 240, 16, P["bg2"]); rect(d, 0, 119, 240, 1, P["line"])
    text(d, 4, 121, hint, 10, P["mut"], w=232)

def chip(d, x, y, s, active=False, col=None):
    w = 8 + sum(5 if ord(c) < 0x2E80 else 10 for c in s)
    if x + w > 236:
        return x
    rect(d, x, y, w, 15, (col or P["accent"]) if active else P["line"], r=4)
    text(d, x + 4, y + 1, s, 10, "FFFFFF" if active else P["ink"])
    return x + w + 4

def ime_bar(d, y, cn=True, comp="", cands=None, hint=None):
    rect(d, 0, y, 240, 35, P["bg2"]); rect(d, 0, y, 240, 1, P["line"])
    rect(d, 4, y + 2, 16, 13, P["accent"], r=3)
    text(d, 4, y + 2, "中" if cn else "英", 10, P["bg"], w=16, align="center")
    if comp:
        text(d, 24, y + 2, comp, 10, P["ink"], w=130)
    elif cn:
        text(d, 24, y + 2, "拼音输入中…", 10, P["mut"], w=130)
    text(d, 138, y + 2, "Ctrl+Space 英" if cn else "Ctrl+Space 中", 10, P["mut"], w=98, align="right")
    if cands:
        x = 6
        for i, c in enumerate(cands):
            item = f"{i+1} {c}"
            text(d, x, y + 18, item, 12, P["ink"])
            if i == 0:
                rect(d, x, y + 31, measure(item, CJK, 12), 1, P["accent"])
            x += 9 + len(c) * 12 + 2
    elif hint:
        text(d, 6, y + 19, hint, 10, P["mut"], w=230)

def save(im, name):
    os.makedirs(OUT, exist_ok=True)
    p = os.path.join(OUT, name + ".png")
    im.save(p, optimize=True)
    print("wrote", p)
    return p

# ---------------------------------------------------------------- screens
def s_home():
    im, d = new_screen()
    topbar(d, "Bonsai GTD", "Wi-Fi - ■78%")
    titles = ["○ 任务", "■ 知识", "● AI"]
    cx = [6, 84, 162]
    big = ["12", "134", "KB 开"]; subs = ["条未完成", "128 篇启用", "128 篇可查"]
    for i in range(3):
        x, y, w, h = cx[i], 27, 72, 50
        sel = i == 1
        rect(d, x, y, w, h, P["tint"] if sel else P["bg2"], r=6,
             outline=P["accent"] if sel else P["line"], ow=2 if sel else 1)
        text(d, x + 6, y + 5, titles[i], 10, P["accent"] if sel else P["mut"], w=60)
        text(d, x + 6, y + 19, big[i], 14, P["ink"], w=62)
        text(d, x + 6, y + 36, subs[i], 10, P["mut"], w=62)
    text(d, 8, 84, "Obsidian 笔记 134 篇 · 启用 128", 11, P["ink"], w=226)
    text(d, 8, 101, "Enter 进入（K） · I 导入 · AI 自动检索", 10, P["mut"], w=226)
    footer(d, ",/ 选择 · Enter 进入 · N 新建 · S 设置 · H 关于")
    return save(im, "01_home")

def s_list():
    im, d = new_screen()
    topbar(d, "▼ 全部 · 8", "Wi-Fi - ■78%")
    rows = [(0, "○", P["mut"], "收件箱", P["ink"], "—", False, False),
            (0, "▼", P["accent"], "装修厨房", P["ink"], "45%", True, False),
            (1, "✓", P["mut"], "量橱柜尺寸", P["mut"], "2天", False, False),
            (1, "○", P["mut"], "联系木工老陈报价", P["ink"], "2天", False, False),
            (1, "◐", P["accent"], "选定台面材料", P["ink"], "40%", False, False)]
    for i, (depth, g, gc, title, tc, meta, prio, sel) in enumerate(rows):
        y = 21 + i * 18
        if sel:
            rect(d, 0, y, 240, 18, P["tint"]); rect(d, 0, y, 2, 18, P["accent"])
        x = (8 if sel else 6) + min(depth, 3) * 7
        text(d, x, y + 3, g, 11, gc, w=14)
        x += 13
        if prio:
            text(d, x, y + 3, "!", 11, P["warn"]); x += 7
        text(d, x, y + 3, title, 11, tc, w=168 - x)
        text(d, 172, y + 3, meta, 10, P["mut"], w=62, align="right")
    footer(d, "Tab 视图 · Enter 详情 · N 新建 · Esc 菜单")
    return save(im, "02_list")

def s_detail():
    im, d = new_screen()
    topbar(d, "‹ 详情", "E 编辑", P["accent"])
    text(d, 8, 22, "装修厨房", 14, P["ink"], w=224)
    x = 6
    for s, act in [("项目", False), ("！高优先", True), ("进行中", False), ("到期 —", False), ("#家", False)]:
        x = chip(d, x, 43, s, act)
    note = "整体翻新：橱柜、台面、地面。预算控制在 8 万以内。"
    for i, ln in enumerate(wrap(note, 11, 224)[:3]):
        text(d, 8, 62 + i * 14, ln, 11, P["ink"])
    text(d, 8, 105, "进度", 10, P["mut"], w=30)
    rect(d, 40, 108, 130, 7, P["line2"], r=3)
    rect(d, 40, 108, int(130 * 45 / 100), 7, P["accent"], r=3)
    text(d, 176, 105, "45%", 10, P["ink"], w=50)
    footer(d, "` 返回 · ;. 选字段 · ,/ 调整 · E 编辑")
    return save(im, "03_detail")

def s_edit():
    im, d = new_screen()
    topbar(d, "编辑任务", "` 保存", P["accent"])
    rows = [("标题：", "装修厨房", 21, True), ("备注：", "整体翻新：橱柜、台面、地面。", 40, False)]
    for i, (nm, val, y, sel) in enumerate(rows):
        if sel:
            rect(d, 0, y, 240, 19, P["tint"]); rect(d, 0, y, 2, 19, P["accent"])
        text(d, 8, y + 3, nm, 10, P["mut"], w=34)
        text(d, 44, y + 3, val, 11, P["ink"], w=186)
        if i == 1:
            rect(d, 8, y + 18, 224, 1, P["line"])
    x = 6
    for s, act in [("类型 项目", False), ("优先级 高", True), ("到期 —", False)]:
        x = chip(d, x, 63, s, act)
    text(d, 6, 83, "Enter 输入文字（支持拼音，空格上屏）", 10, P["mut"], w=230)
    ime_bar(d, 100, cn=True, comp="", hint="空格上屏 · 1–5 选词 · ,. 翻页 · ` 取消")
    return save(im, "04_edit")

def s_settings():
    im, d = new_screen()
    topbar(d, "设置", "Enter 编辑", P["accent"])
    names = ["主题", "明暗", "字号", "输入法", "Wi-Fi", "AI API", "知识库"]
    vals = ["北欧 1/5 ›", "自动（时段） ›", "11 px（中） ›", "拼音 / 英文 ›",
            "HKT-Office ✓", "已设置 •••• ›", "开 · 128 篇 ›"]
    for i in range(7):
        y = 21 + i * 14
        sel = i == 2
        if sel:
            rect(d, 0, y, 240, 14, P["tint"]); rect(d, 0, y, 2, 14, P["accent"])
        text(d, 8, y + 1, names[i], 10, P["ink"], w=64)
        text(d, 72, y + 1, vals[i], 10, P["ink"] if sel else P["mut"], w=160, align="right")
    footer(d, "` 返回 · ;. 选 · ,/ 调 · Enter 切")
    return save(im, "05_settings")

def s_ai():
    im, d = new_screen()
    topbar(d, "AI 助手", "KB 128篇", P["accent"])
    y = 24
    msgs = [("你: ", "帮我总结《八大苦》的核心内容 📚", P["mut"]),
            ("AI: ", "人生八苦：生、老、病、死、爱别离、怨憎会、求不得、五蕴炽盛。✅ 已引用《八大苦》笔记", P["ink"])]
    for pre, body, col in msgs:
        full = pre + body
        for ln in wrap(full, 11, 230):
            text(d, 4, y, ln, 11, col); y += 15
    rect(d, 4, 101, 232, 17, P["bg2"], r=4)
    text(d, 10, 102, "> 继续追问…", 11, P["mut"], w=220)
    footer(d, "` 返回 · Enter 发送 · Ctrl+K KB")
    return save(im, "06_ai")

def s_aicfg():
    im, d = new_screen()
    topbar(d, "AI 配置", "兼容 OpenAI 接口", P["mut"])
    names = ["API 地址", "模型", "API Key"]
    vals = ["https://api.minimaxi.com/v1", "MiniMax-M2.5", "••••••（已设置）"]
    for i in range(3):
        y = 24 + i * 24
        sel = i == 0
        if sel:
            rect(d, 0, y, 240, 23, P["tint"]); rect(d, 0, y, 2, 23, P["accent"])
        text(d, 8, y + 1, names[i], 10, P["mut"], w=80)
        text(d, 8, y + 12, vals[i], 11, P["ink"], w=224)
    text(d, 8, 100, "留空 Key 时仍可配置本地/无鉴权服务", 10, P["mut"], w=224)
    footer(d, "` 返回 · ;. 选择 · Enter 编辑")
    return save(im, "07_aicfg")

def s_input():
    im, d = new_screen()
    topbar(d, "Wi-Fi 名称", "Enter 保存", P["accent"])
    rect(d, 6, 30, 228, 26, P["bg2"], r=4, outline=P["accent"], ow=1)
    text(d, 12, 36, "HKT-Office▌", 12, P["ink"], w=216)
    text(d, 6, 66, "输入 Wi-Fi 名称（2.4GHz），Enter 下一步", 10, P["mut"], w=228)
    text(d, 6, 86, "` 取消 · Tab 中/英 · Enter 保存", 10, P["mut"], w=228)
    ime_bar(d, 100, cn=True, comp="hkt", hint="空格上屏 · 1–5 选词 · ,. 翻页 · ` 取消")
    return save(im, "08_input")

def s_kb_list():
    im, d = new_screen()
    topbar(d, "知识库 · 134", "I 导入", P["accent"])
    rows = [("📚 八大苦", True, "12.3K"), ("🧠 第二大脑索引", True, "哲学"),
            ("🎯 年度目标 2026", True, "OKR"), ("✅ 每日复盘模板", True, "模板"),
            ("🔍 检索测试笔记", False, "测试")]
    for i, (title, en, meta) in enumerate(rows):
        y = 21 + i * 18
        sel = i == 0
        if sel:
            rect(d, 0, y, 240, 18, P["tint"]); rect(d, 0, y, 2, 18, P["accent"])
        text(d, 7, y + 3, "●" if en else "○", 10, P["accent"] if en else P["line2"], w=12)
        text(d, 20, y + 3, title, 11, P["ink"] if en else P["mut"], w=148)
        text(d, 170, y + 3, meta, 10, P["mut"], w=64, align="right")
    footer(d, "` 返回 · Enter 读 · G 图谱 · E 改 · T 启停")
    return save(im, "09_kb_list")

def s_kb_read():
    im, d = new_screen()
    topbar(d, "‹ 八大苦", "E 编辑", P["accent"])
    lines = ["人生八苦 📖", "", "· 生、老、病、死", "· 爱别离、怨憎会、求不得、五蕴炽盛",
             "· 读《八大苦》有感：✅ 知苦 → 离苦"]
    for i, ln in enumerate(lines[:5]):
        text(d, 8, 25 + i * 15, ln, 11, P["ink"], w=224)
    footer(d, "` 返回 · ;. 翻页 · E 改 · T 启停 · 1/5")
    return save(im, "10_kb_read")

def s_kb_edit():
    im, d = new_screen()
    topbar(d, "编辑笔记", "` 保存", P["accent"])
    lines = ["# 八大苦", "", "人生八苦：生、老、病、死…", "· 爱别离、怨憎会、求不得", "· 读《八大苦》有感 ✅▌"]
    for i, ln in enumerate(lines):
        text(d, 8, 24 + i * 15, ln, 11, P["ink"], w=224)
    ime_bar(d, 100, cn=True, hint="空格上屏 · 1–5 选词 · ,. 翻页 · Enter 换行")
    return save(im, "11_kb_edit")

def s_kb_imp():
    im, d = new_screen()
    topbar(d, "导入 Obsidian 库", "` 返回", P["mut"])
    text(d, 8, 24, "同一 Wi-Fi 下，电脑浏览器打开：", 10, P["mut"], w=224)
    text(d, 8, 38, "http://192.168.1.23:8080", 12, P["accent"], w=224)
    text(d, 8, 58, "选 Obsidian 库文件夹或 .md 文件上传，", 10, P["ink"], w=224)
    text(d, 8, 71, "自动跳过 .obsidian 等隐藏目录。", 10, P["ink"], w=224)
    text(d, 8, 86, "已上传 37 篇 · 知识库共 134 篇", 11, P["accent"], w=224)
    rect(d, 0, 100, 240, 19, P["bg2"])
    text(d, 6, 103, "USB: python tools/kb_import.py COM6 <库目录>", 10, P["mut"], w=230)
    footer(d, "` 返回 · 上传完成自动刷新知识库")
    return save(im, "12_kb_import")

def s_about():
    im, d = new_screen()
    topbar(d, "关于 Bonsai GTD", "ADV", P["accent"])
    lines = ["Bonsai GTD · Cardputer ADV 原生版", "ESP32-S3FN8 · 8MB Flash · 512KB SRAM",
             "主页：,/ 选 · Enter 进 · N 新建 · S 设置", "任务：;. 上下 · Enter 详情 · Tab 视图 · E 改",
             "知识：Enter 读 · E 改 · T 启停 · I 导入 · D 删", "AI：Enter 发送 · Ctrl+K 知识库开关",
             "` Esc/返回 · BS 返回 · D×2 删除任务"]
    for i, ln in enumerate(lines):
        text(d, 8, 24 + i * 12, ln, 10, P["ink"], w=226)
    footer(d, "` 返回主页")
    return save(im, "13_about")

def s_kb_graph():
    im, d = new_screen()
    topbar(d, "图谱 · 八大苦", "→4 ←1", P["accent"])
    rows = [("→", "四圣谛"), ("↔", "八正道"), ("←", "大念处经"), ("→", "五蕴"), ("→", "十二因缘")]
    for i, (ar, t) in enumerate(rows):
        y = 23 + i * 15
        sel = i == 0
        if sel:
            rect(d, 0, y, 104, 15, P["tint"]); rect(d, 0, y, 2, 15, P["accent"])
        text(d, 4, y + 1, ar, 10, P["accent"] if sel else P["mut"], w=12)
        text(d, 18, y + 1, t, 11, P["ink"], w=84)
    rect(d, 105, 23, 1, 94, P["line"])
    cx, cy, rx, ry = 173, 68, 52, 27
    text(d, 108, 23, "八大苦", 10, P["accent"], w=128, align="center")
    pts = []
    for i in range(len(rows)):
        a = -math.pi / 2 + 2 * math.pi * i / len(rows)
        pts.append((cx + rx * math.cos(a), cy + ry * math.sin(a)))
    for i, (x, y) in enumerate(pts):
        col = "5F7F6C" if i == 0 else P["line2"]
        d.line([cx * S, cy * S, x * S, y * S], fill=hexc(col), width=(2 if i == 0 else 1) * S)
    for i, (x, y) in enumerate(pts):
        sz = 7 if i == 0 else 5
        col = P["accent"] if i == 0 else P["mut"]
        rect(d, x - sz // 2, y - sz // 2, sz, sz, col, r=sz // 2)
    rect(d, cx - 4, cy - 4, 8, 8, P["accentDark"], r=4)
    text(d, 108, 102, "→ 四圣谛", 10, P["accent"], w=128, align="center")
    footer(d, "` 返回 · ;. 选 · Enter 打开 · Tab 为中心")
    return save(im, "14_kb_graph")

SCREENS = [("主页 SC_HOME", s_home), ("任务列表 SC_LIST", s_list), ("任务详情 SC_DETAIL", s_detail),
           ("编辑任务 SC_EDIT", s_edit), ("设置 SC_SETTINGS", s_settings), ("AI 助手 SC_AI", s_ai),
           ("AI 配置 SC_AICFG", s_aicfg), ("文本输入 SC_INPUT", s_input), ("知识库列表 SC_KB", s_kb_list),
           ("知识库阅读 SC_KB_READ", s_kb_read), ("知识库编辑 SC_KB_EDIT", s_kb_edit),
           ("导入 SC_KB_IMP", s_kb_imp), ("关于 SC_ABOUT", s_about), ("知识图谱 SC_KB_GRAPH", s_kb_graph)]

def build_sheet():
    """One contact sheet: 13 screens in 3 columns with captions."""
    paths = [(name, fn()) for name, fn in SCREENS]
    cols, pad, cap = 3, 14, 30
    w, h = 240 * 2, 135 * 2
    rows = (len(paths) + cols - 1) // cols
    W = cols * w + (cols + 1) * pad
    H = rows * (h + cap) + (rows + 1) * pad
    sheet = Image.new("RGB", (W, H), hexc("2B2B2B"))
    dr = ImageDraw.Draw(sheet)
    f = ImageFont.truetype(CJK, 18)
    for i, (name, p) in enumerate(paths):
        r, c = divmod(i, cols)
        x = pad + c * (w + pad); y = pad + r * (h + cap + pad)
        im = Image.open(p).convert("RGB").resize((w, h), Image.LANCZOS)
        sheet.paste(im, (x, y))
        dr.text((x + 4, y + h + 4), name, font=f, fill=(235, 235, 235))
    outp = os.path.join(OUT, "00_contact_sheet.png")
    sheet.save(outp, optimize=True)
    print("wrote", outp)

if __name__ == "__main__":
    build_sheet()