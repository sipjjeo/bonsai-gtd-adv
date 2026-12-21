#include "lvgl.h"
#include "display.h"
#include "kbd.h"
#include "store.h"
#include "dict.h"
#include "ai.h"
#include "kb.h"
#include "kb_http.h"
#include "theme.h"
#include "util.h"

#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <cmath>
#include <cstdio>

#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "hal/usb_serial_jtag_ll.h"
#include "esp_adc/adc_oneshot.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern "C" {
LV_FONT_DECLARE(font_cn_10);
LV_FONT_DECLARE(font_cn_11);
LV_FONT_DECLARE(font_cn_12);
LV_FONT_DECLARE(font_cn_14);
}

static const char *TAG = "app";

/* ============================== state ============================== */
enum Screen { SC_LIST = 0, SC_DETAIL, SC_EDIT, SC_AI, SC_SETTINGS, SC_HOME, SC_AICFG, SC_INPUT, SC_ABOUT,
              SC_KB, SC_KB_READ, SC_KB_EDIT, SC_KB_IMP, SC_KB_GRAPH };
enum InputKind { IN_NONE = 0, IN_WIFI_SSID, IN_WIFI_PASS, IN_AI_URL, IN_AI_MODEL, IN_AI_KEY, IN_KB_TITLE };

static Store store;
static Ime ime;
static lv_display_t *g_disp = NULL;
static lv_obj_t *g_scr = NULL;
static const ThemePalette *P = NULL;

static int g_theme = 0;
static int g_dark_mode = THEME_MODE_AUTO;
static int g_font_idx = 1; /* 0:10 1:11 2:12 3:14 */
static const lv_font_t *kFonts[4] = {&font_cn_10, &font_cn_11, &font_cn_12, &font_cn_14};
static const int kFontPx[4] = {10, 11, 12, 14};
static const char *kFontNames[4] = {"10 px（小）", "11 px（中）", "12 px（大）", "14 px（特大）"};

static int g_screen = SC_LIST;

/* list */
struct Row { long long id; int depth; bool has_children; bool matched; };
static std::vector<Row> g_rows;
static int g_match_count = 0;
static int g_view_idx = 0;
static int g_sel = 0, g_top = 0;

/* detail */
static long long g_detail_id = 0;
static int g_detail_field = 0; /* 0 type 1 prio 2 status 3 due 4 progress */

/* edit */
static Item g_edit;
static bool g_edit_new = false;
static int g_edit_field = 0; /* 0 title 1 note 2 type 3 prio 4 due */
static bool g_edit_text_mode = false;

/* settings / menu / ai config */
static int g_settings_sel = 0;
static int g_home_sel = 0; /* home hub card: 0 tasks, 1 knowledge, 2 AI */
static int g_aicfg_sel = 0;

/* knowledge base (Obsidian-style markdown notes on /data/kb) */
static std::vector<KbDoc> g_kb_docs;
static int g_kb_sel = 0, g_kb_top = 0;
static std::string g_kb_cur;      /* vault-relative path of the open note */
static std::string g_kb_raw;      /* raw markdown of the note being edited (<= 8KB) */
static int g_kb_page = 0;         /* reader page index (streamed, no whole-note buffer) */
static int g_kb_pages = 1;        /* reader page count of the open note */
static std::string g_kb_edit_buf;
static lv_obj_t *g_kb_scroll_cont = NULL;
static int g_kb_imp_seen = 0;
static int g_kb_back = SC_KB;     /* where Esc in the reader returns to */
static long long g_kb_imp_poll = 0;
static long long g_kb_del_until = 0;
static std::string g_kb_del_path;

/* knowledge graph screen (ego network around one note) */
static std::vector<KbEdge> g_kg_edges;      /* resolved [[wikilinks]] for the whole vault */
static std::vector<int> g_kg_deg;           /* degree per doc */
static std::vector<int> g_kg_nb;            /* neighbours of g_kg_focus (doc indices) */
static std::vector<char> g_kg_dir;          /* '>' out, '<' in, '=' mutual */
static int g_kg_focus = 0;                  /* centre doc index */
static int g_kg_sel = 0, g_kg_top = 0;      /* selection in the neighbour list */
static int g_kg_back = SC_KB;               /* screen to return to */
static lv_point_precise_t g_kg_pts[16][2];  /* line geometry kept alive for lv_line */

/* single-line input screen */
static int g_input_kind = IN_NONE;
static std::string g_input_title;
static std::string g_input_buf;
static bool g_input_secret = false;
static int g_input_return = SC_SETTINGS;

/* AI screen */
static std::vector<ChatMsg> g_ai_msgs;
static std::string g_ai_draft;
static bool g_ai_streaming = false;
static lv_obj_t *g_ai_stream_label = NULL;
static lv_obj_t *g_ai_scroll = NULL;
static bool g_ai_blink_on = true;
/* Blinking cursor is applied by only swapping the text of one label, instead of
 * rebuilding the whole widget tree (which repainted the whole screen at 2 Hz). */
static lv_obj_t *g_blink_label = NULL;
static std::string g_blink_on_text, g_blink_off_text;
static void blink_register(lv_obj_t *l, const std::string &on, const std::string &off) {
    g_blink_label = l; g_blink_on_text = on; g_blink_off_text = off;
}
static void blink_apply() {
    if (!g_blink_label) return;
    lv_label_set_text(g_blink_label, (g_ai_blink_on ? g_blink_on_text : g_blink_off_text).c_str());
}

/* toast */
static std::string g_toast;
static long long g_toast_until = 0;

/* battery */
static adc_oneshot_unit_handle_t s_adc = NULL;

/* forward declarations (implemented in the actions section) */
static bool kb_ctx_on();
static void kb_reload();
static void kb_open_list();
static void kb_open_read(const std::string &rel);
static void kb_open_edit(const std::string &rel);
static void kb_save_edit();
static void kb_open_graph(int focus_doc);
static void kg_set_center(int idx, int prefer_doc);

/* ============================== helpers ============================== */
static int font_px() { return kFontPx[g_font_idx < 0 ? 0 : (g_font_idx > 3 ? 3 : g_font_idx)]; }
static const lv_font_t *font_body() { return kFonts[g_font_idx < 0 ? 0 : (g_font_idx > 3 ? 3 : g_font_idx)]; }
static const lv_font_t *font_small() { return &font_cn_10; }

static void toast(const std::string &msg) {
    g_toast = msg;
    g_toast_until = now_ms() + 1800;
}

static int est_cp_width(uint32_t cp, int px) {
    return (cp < 0x2E80) ? (px / 2 + 1) : px;
}

/* Return the tail of s that fits into maxw px (for single-line editing). */
static std::string tail_fit(const std::string &s, const lv_font_t *font, int px, int maxw, int *out_w = nullptr) {
    if (s.empty()) { if (out_w) *out_w = 0; return ""; }
    /* collect codepoint start offsets */
    std::vector<size_t> offs;
    for (size_t i = 0; i < s.size();) {
        offs.push_back(i);
        i = u8next(s, i);
    }
    int w = 0;
    size_t start_idx = offs.size();
    for (size_t k = offs.size(); k-- > 0;) {
        uint32_t cp = u8cp(s, offs[k]);
        int cw = est_cp_width(cp, px);
        if (w + cw > maxw && w > 0) break;
        w += cw;
        start_idx = k;
    }
    if (out_w) *out_w = w;
    return s.substr(offs[start_idx]);
}

static void pop_u8(std::string &s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    s.erase(i);
}

static void append_limited(std::string &buf, const std::string &t, size_t maxb) {
    size_t i = 0;
    while (i < t.size()) {
        size_t n = u8next(t, i);
        if (buf.size() + (n - i) > maxb) break;
        buf.append(t, i, n - i);
        i = n;
    }
}

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static bool is_dark_now() {
    int hour = 10;
    time_t t = time(nullptr);
    if (t > 1700000000) {
        struct tm tmv;
        localtime_r(&t, &tmv);
        hour = tmv.tm_hour;
    }
    return theme_is_dark(g_dark_mode, hour);
}

static int weekday_cn(const std::string &ymd) {
    if (!valid_ymd(ymd)) return -1;
    struct tm tmv;
    memset(&tmv, 0, sizeof tmv);
    tmv.tm_year = atoi(ymd.substr(0, 4).c_str()) - 1900;
    tmv.tm_mon = atoi(ymd.substr(5, 2).c_str()) - 1;
    tmv.tm_mday = atoi(ymd.substr(8, 2).c_str());
    tmv.tm_hour = 12;
    mktime(&tmv);
    return tmv.tm_wday;
}

static std::string item_meta(const Item &it) {
    if (!it.due.empty()) {
        int d = ymd_diff_from_today(it.due);
        if (d == 0) return "今天";
        if (d == 1) return "明天";
        if (d == -1) return "昨天";
        if (d > 1 && d < 7) return std::to_string(d) + "天";
        return it.due.size() >= 10 ? it.due.substr(5, 2) + "/" + it.due.substr(8, 2) : it.due;
    }
    if (it.type == "项目" || it.type == "任务") return std::to_string(it.progress) + "%";
    return "—";
}

static std::string due_text(const std::string &due) {
    if (due.empty()) return "到期 —";
    int d = ymd_diff_from_today(due);
    if (d == 0) return "今天到期";
    if (d == 1) return "明天到期";
    static const char *wd[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
    int w = weekday_cn(due);
    std::string s = (due.size() >= 10 ? due.substr(5, 2) + "/" + due.substr(8, 2) : due);
    if (w >= 0) s += std::string(" ") + wd[w];
    return s;
}

static int battery_percent() {
    if (!s_adc) return -1;
    int raw = 0;
    if (adc_oneshot_read(s_adc, ADC_CHANNEL_9, &raw) != ESP_OK) return -1;
    if (raw <= 0) return -1;
    float v = (float)raw / 4095.0f * 3.3f * 2.0f;
    if (v < 2.8f) return -1;
    int pct = (int)((v - 3.3f) / (4.2f - 3.3f) * 100.0f);
    return clamp_int(pct, 0, 100);
}

/* ============================== LVGL helpers ============================== */
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius = 0) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    if (radius) lv_obj_set_style_radius(o, radius, 0);
    return o;
}

static lv_obj_t *label(lv_obj_t *parent, int x, int y, const std::string &text, const lv_font_t *font, uint32_t color, int w = 0, int h = 0) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text.c_str());
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_pos(l, x, y);
    if (w > 0) lv_obj_set_width(l, w);
    if (h > 0) lv_obj_set_height(l, h);
    return l;
}

static void topbar(lv_obj_t *scr, const char *left, const char *right, uint32_t right_color) {
    box(scr, 0, 0, 240, 20, P->bg2);
    box(scr, 0, 20, 240, 1, P->line);
    lv_obj_t *l = label(scr, 6, 3, left, &font_cn_12, P->ink, 150, 15);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    if (right && right[0]) {
        lv_obj_t *r = label(scr, 120, 4, right, &font_cn_10, right_color ? right_color : P->mut, 114, 13);
        lv_obj_set_style_text_align(r, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(r, LV_LABEL_LONG_MODE_DOTS);
    }
}

static std::string net_bar_text() {
    std::string s = ai_net_status_text();
    int b = battery_percent();
    if (b >= 0) s += " ■" + std::to_string(b) + "%";
    return s;
}

static void footer_hint(lv_obj_t *scr, const char *hint) {
    box(scr, 0, 119, 240, 16, P->bg2);
    box(scr, 0, 119, 240, 1, P->line);
    std::string t = (now_ms() < g_toast_until && !g_toast.empty()) ? g_toast : hint;
    uint32_t col = (now_ms() < g_toast_until && !g_toast.empty()) ? P->accent : P->mut;
    lv_obj_t *l = label(scr, 4, 121, t, &font_cn_10, col, 232, 13);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
}

/* Candidate bar: 35px tall at y..y+35. */
static void ime_bar(lv_obj_t *scr, int y) {
    box(scr, 0, y, 240, 35, P->bg2);
    box(scr, 0, y, 240, 1, P->line);
    bool cn = ime.mode != Ime::EN;
    /* status capsule 中 / 英 */
    box(scr, 4, y + 2, 16, 13, P->accent, 3);
    lv_obj_t *cap = label(scr, 4, y + 2, cn ? "中" : "英", &font_cn_10, P->bg, 16, 13);
    lv_obj_set_style_text_align(cap, LV_TEXT_ALIGN_CENTER, 0);

    std::string comp;
    if (cn && !ime.code.empty()) comp = ime.displayCode();
    if (!comp.empty()) {
        label(scr, 24, y + 2, comp, &font_cn_10, P->ink, 130, 13);
    } else if (cn) {
        label(scr, 24, y + 2, "拼音输入中…", &font_cn_10, P->mut, 130, 13);
    }
    lv_obj_t *r = label(scr, 138, y + 2, cn ? "Ctrl+Space 英" : "Ctrl+Space 中", &font_cn_10, P->mut, 98, 13);
    lv_obj_set_style_text_align(r, LV_TEXT_ALIGN_RIGHT, 0);

    if (cn && !ime.cands.empty()) {
        int n = ime.totalCands();
        int start = ime.page * ime.perPage;
        int end = std::min(start + ime.perPage, n);
        /* pick font so 5 candidates fit in 236 px */
        int maxlen = 1;
        for (int i = start; i < end; i++) {
            size_t l = u8len(ime.cands[i]);
            if ((int)l > maxlen) maxlen = (int)l;
        }
        const lv_font_t *cf = &font_cn_12;
        int cpx = 12;
        if (maxlen >= 3 && maxlen < 4) { cf = &font_cn_11; cpx = 11; }
        else if (maxlen >= 4) { cf = &font_cn_10; cpx = 10; }
        int x = 6;
        for (int i = start; i < end; i++) {
            const std::string &c = ime.cands[i];
            int cw = 6 + 3 + (int)u8len(c) * cpx;
            std::string item = std::to_string(i - start + 1) + " " + c;
            lv_obj_t *l = label(scr, x, y + 18, item, cf, i == start ? P->ink : P->ink, 0, 0);
            if (i == start) {
                lv_obj_set_style_border_width(l, 1, 0);
                lv_obj_set_style_border_color(l, lv_color_hex(P->accent), 0);
                lv_obj_set_style_border_side(l, LV_BORDER_SIDE_BOTTOM, 0);
                lv_obj_set_style_pad_bottom(l, 0, 0);
            }
            x += cw + 2;
        }
        if (ime.pageCount() > 1) {
            label(scr, 230, y + 18, "›", cf, P->accent, 0, 0);
        }
    } else {
        const char *hint;
        if (g_screen == SC_KB_EDIT)
            hint = cn ? "空格上屏 · 1–5 选词 · ,. 翻页 · Enter 换行"
                      : "Ctrl+Space 中文 · Enter 换行 · ` 保存返回";
        else
            hint = cn ? "空格上屏 · 1–5 选词 · ,. 翻页 · ` 取消"
                      : "Ctrl+Space 切换中文 · 输入字母组拼音";
        lv_obj_t *l = label(scr, 6, y + 19, hint, &font_cn_10, P->mut, 230, 13);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    }
}

static void chip(lv_obj_t *scr, int *x, int y, const std::string &text, bool active, uint32_t active_col, bool dim) {
    int w = 8;
    for (size_t i = 0; i < text.size();) {
        uint32_t cp = u8cp(text, i, &i);
        w += est_cp_width(cp, 10);
    }
    if (*x + w > 236) return;
    uint32_t bgc = active ? active_col : P->line;
    uint32_t fgc = active ? (P->dark ? 0x000000 : 0xFFFFFF) : (dim ? P->mut : P->ink);
    if (!active) fgc = P->ink;
    box(scr, *x, y, w, 15, bgc, 4);
    label(scr, *x + 4, y + 1, text, &font_cn_10, fgc, 0, 13);
    *x += w + 4;
}

/* ============================== views / rows ============================== */
static const ViewDef *cur_view() {
    if (store.views.empty()) return NULL;
    if (g_view_idx < 0) g_view_idx = 0;
    if (g_view_idx >= (int)store.views.size()) g_view_idx = (int)store.views.size() - 1;
    return &store.views[g_view_idx];
}

static std::vector<Row> collect_rows(const ViewDef &v, long long id, int depth) {
    std::vector<Row> out;
    const Item *it = store.findItem(id);
    if (!it || depth > 6) return out;
    std::vector<Row> childRows;
    auto kids = store.childIds(id);
    for (auto k : kids) {
        auto cr = collect_rows(v, k, depth + 1);
        childRows.insert(childRows.end(), cr.begin(), cr.end());
    }
    bool m = view_matches(v, *it);
    if (!m && childRows.empty()) return out;
    out.push_back({id, depth, !kids.empty(), m});
    if (!it->folded) out.insert(out.end(), childRows.begin(), childRows.end());
    return out;
}

static void build_rows() {
    g_rows.clear();
    g_match_count = 0;
    if (const ViewDef *v = cur_view()) {
        for (auto id : store.childIds(0)) {
            auto r = collect_rows(*v, id, 0);
            g_rows.insert(g_rows.end(), r.begin(), r.end());
        }
        for (auto &r : g_rows) if (r.matched) g_match_count++;
    }
    if (g_sel >= (int)g_rows.size()) g_sel = (int)g_rows.size() - 1;
    if (g_sel < 0) g_sel = 0;
    if (g_sel < g_top) g_top = g_sel;
    if (g_sel >= g_top + 5) g_top = g_sel - 4;
    if (g_top < 0) g_top = 0;
}

static int row_index_of(long long id) {
    for (int i = 0; i < (int)g_rows.size(); i++) if (g_rows[i].id == id) return i;
    return -1;
}

/* ============================== screen builders ============================== */
static void build_list(lv_obj_t *scr);

static void build_list(lv_obj_t *scr) {
    build_rows();
    std::string title = "▼ ";
    if (const ViewDef *v = cur_view()) title += v->name;
    title += " · " + std::to_string(g_match_count);
    std::string nb = net_bar_text();
    topbar(scr, title.c_str(), nb.c_str(), P->mut);

    const lv_font_t *fb = font_body();
    int lh = fb->line_height;

    if (g_rows.empty()) {
        lv_obj_t *l = label(scr, 0, 58, "这里还没有条目\n按 N 新建", fb, P->mut, 240, 40);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    }
    for (int i = 0; i < 5; i++) {
        int idx = g_top + i;
        if (idx < 0 || idx >= (int)g_rows.size()) break;
        const Row &r = g_rows[idx];
        const Item *it = store.findItem(r.id);
        if (!it) continue;
        int y = 21 + i * 18;
        bool sel = (idx == g_sel);
        if (sel) {
            box(scr, 0, y, 240, 18, P->tint);
            box(scr, 0, y, 2, 18, P->accent);
        }
        int x = (sel ? 8 : 6) + std::min(r.depth, 3) * 7;
        const char *glyph;
        uint32_t gc;
        if (r.has_children) { glyph = it->folded ? "▶" : "▼"; gc = P->accent; }
        else if (it->status == 3) { glyph = "✓"; gc = P->mut; }
        else if (it->status == 1) { glyph = "◐"; gc = P->accent2; }
        else if (it->status == 2) { glyph = "…"; gc = P->warn; }
        else { glyph = "○"; gc = P->mut; }
        int gy = y + (18 - lh) / 2;
        if (gy < y) gy = y;
        label(scr, x, gy, glyph, fb, gc, 14, lh);
        x += 13;
        if (it->prio == 1 && it->status != 3) {
            label(scr, x, y + (18 - lh) / 2, "!", fb, P->warn, 0, 0);
            x += 7;
        }
        label(scr, 172, y + (18 - 13) / 2, item_meta(*it), &font_cn_10, P->mut, 62, 13);
        int tw = 168 - x;
        if (tw < 20) tw = 20;
        lv_obj_t *tl = label(scr, x, gy, it->title, fb, it->status == 3 ? P->mut : P->ink, tw, lh);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_MODE_DOTS);
    }
    footer_hint(scr, "` 主页 · ;. 上下 · Enter 详情 · N 新建 · Tab 视图");
}

static void build_detail(lv_obj_t *scr) {
    const Item *it = store.findItem(g_detail_id);
    if (!it) { g_screen = SC_LIST; build_list(scr); return; }
    topbar(scr, "‹ 详情", "E 编辑", P->accent);

    lv_obj_t *tl = label(scr, 8, 22, it->title, &font_cn_14, P->ink, 224, 18);
    lv_label_set_long_mode(tl, LV_LABEL_LONG_MODE_DOTS);

    /* chips: type(0) prio(1) status(2) due(3) + category */
    int x = 6;
    int cy = 43;
    chip(scr, &x, cy, it->type, g_detail_field == 0, P->accent, false);
    std::string prio_t = it->prio == 1 ? "！高优先" : it->prio == 2 ? "中优先" : it->prio == 3 ? "低优先" : "优先 —";
    chip(scr, &x, cy, prio_t, g_detail_field == 1, P->accent, false);
    static const char *st[] = {"待办", "进行中", "等待", "已完成"};
    chip(scr, &x, cy, st[clamp_int(it->status, 0, 3)], g_detail_field == 2, P->accent, false);
    std::string dt = it->due.empty() ? "到期 —" : due_text(it->due);
    chip(scr, &x, cy, dt, g_detail_field == 3, P->accent, false);
    if (!it->category.empty()) {
        std::string ct = std::string("#") + it->category;
        chip(scr, &x, cy, ct, false, P->accent, false);
    }

    /* note */
    int ny = 62;
    if (it->note.empty()) {
        label(scr, 8, ny, "（无备注）", &font_cn_11, P->mut, 224, 40);
    } else {
        lv_obj_t *nl = label(scr, 8, ny, it->note, &font_cn_11, P->ink, 224, 40);
        lv_label_set_long_mode(nl, LV_LABEL_LONG_MODE_WRAP);
        /* clip overflowing lines */
        lv_obj_set_style_max_height(nl, 40, 0);
    }

    /* progress row (field 4) */
    bool pact = g_detail_field == 4;
    if (pact) {
        lv_obj_t *hb = box(scr, 4, 104, 232, 15, P->bg);
        lv_obj_set_style_border_width(hb, 1, 0);
        lv_obj_set_style_border_color(hb, lv_color_hex(P->accent), 0);
        lv_obj_set_style_radius(hb, 4, 0);
    }
    label(scr, 8, 105, "进度", &font_cn_10, P->mut, 30, 13);
    box(scr, 40, 108, 130, 7, P->line2, 3);
    int pw = 130 * clamp_int(it->progress, 0, 100) / 100;
    if (pw > 0) box(scr, 40, 108, pw < 4 ? 4 : pw, 7, P->accent, 3);
    label(scr, 176, 105, std::to_string(it->progress) + "%", &font_cn_10, P->ink, 50, 13);

    footer_hint(scr, "` 返回 · ;. 选字段 · ,/ 调整 · E 编辑");
}

static void build_edit(lv_obj_t *scr) {
    topbar(scr, g_edit_new ? "新建任务" : "编辑任务", "` 保存", P->accent);
    const lv_font_t *fb = font_body();
    int px = font_px();

    auto text_row = [&](int idx, int y, const char *name, const std::string &value, bool is_secret_placeholder) {
        (void)is_secret_placeholder;
        bool sel = (g_edit_field == idx);
        bool editing = sel && g_edit_text_mode;
        if (sel) {
            box(scr, 0, y, 240, 19, P->tint);
            box(scr, 0, y, 2, 19, P->accent);
        }
        int ly = y + (19 - 13) / 2;
        label(scr, 8, ly, name, &font_cn_10, P->mut, 34, 13);
        int vw = 186;
        int w = 0;
        std::string tail_off = tail_fit(value, fb, px, vw, &w);
        std::string tail_on = editing ? tail_fit(value + "▌", fb, px, vw, &w) : tail_off;
        std::string init = editing ? (g_ai_blink_on ? tail_on : tail_off) : tail_off;
        lv_obj_t *l = label(scr, 44, y + (19 - fb->line_height) / 2, init.empty() ? " " : init, fb, value.empty() && !editing ? P->mut : P->ink, vw, fb->line_height);
        if (value.empty() && !editing) lv_label_set_text(l, idx == 1 ? "（无备注）" : "（空）");
        if (editing) blink_register(l, tail_on.empty() ? "▌" : tail_on, tail_off.empty() ? " " : tail_off);
        if (idx == 1) {
            /* thin separator */
            box(scr, 8, y + 18, 224, 1, P->line);
        }
    };
    text_row(0, 21, "标题：", g_edit.title, false);
    text_row(1, 40, "备注：", g_edit.note, false);

    int x = 6;
    int cy = 63;
    chip(scr, &x, cy, "类型 " + g_edit.type, g_edit_field == 2, P->accent, false);
    std::string pt = g_edit.prio == 1 ? "高" : g_edit.prio == 2 ? "中" : g_edit.prio == 3 ? "低" : "无";
    chip(scr, &x, cy, "优先级 " + pt, g_edit_field == 3, P->accent, false);
    chip(scr, &x, cy, g_edit.due.empty() ? "到期 —" : due_text(g_edit.due), g_edit_field == 4, P->accent, false);

    /* help line */
    std::string help;
    if (g_edit_field == 0 || g_edit_field == 1) {
        help = g_edit_text_mode ? "Enter 完成 · ` 退出 · Tab 中/英"
                                : "Enter 输入文字（支持拼音，空格上屏）";
    } else if (g_edit_field == 2) {
        help = ",/ 切换类型：待办 / 任务 / 项目 / 备注";
    } else if (g_edit_field == 3) {
        help = ",/ 切换优先级：无 / 高 / 中 / 低";
    } else {
        help = ",/ 到期日 -/+ 一天（" + std::string(g_edit.due.empty() ? "无" : g_edit.due) + "）· 当天再减清除";
    }
    lv_obj_t *hl = label(scr, 6, 83, help, &font_cn_10, P->mut, 230, 15);
    lv_label_set_long_mode(hl, LV_LABEL_LONG_MODE_DOTS);

    ime_bar(scr, 100);
}

static void build_settings(lv_obj_t *scr) {
    topbar(scr, "设置", "Enter 编辑", P->accent);
    static const char *names[7] = {"主题", "明暗", "字号", "输入法", "Wi-Fi", "AI API", "知识库"};
    std::string darkv = g_dark_mode == THEME_MODE_AUTO ? "自动（时段）" : g_dark_mode == THEME_MODE_LIGHT ? "浅色" : "深色";
    std::string ssid = store.getSetting("wifi_ssid", "");
    std::string wifi_v = ssid.empty() ? "未配置 ›" : ssid + (ai_net_connected() ? " ✓" : " …");
    std::string akey = store.getSetting("ai_key", "");
    std::string aiv = akey.empty() ? "未配置 ›" : "已设置 •••• ›";
    int en = kb_enabled_count();
    std::string kbv = std::string(kb_ctx_on() ? "开" : "关") + " · " + std::to_string(en) + " 篇 ›";
    std::string vals[7] = {
        std::string(theme_name(g_theme)) + " " + std::to_string(g_theme + 1) + "/5 ›",
        darkv + " ›",
        std::string(kFontNames[clamp_int(g_font_idx, 0, 3)]) + " ›",
        std::string(ime.mode == Ime::EN ? "英文 / 拼音" : "拼音 / 英文") + " ›",
        wifi_v,
        aiv,
        kbv,
    };
    for (int i = 0; i < 7; i++) {
        int y = 21 + i * 14;
        bool sel = (i == g_settings_sel);
        if (sel) {
            box(scr, 0, y, 240, 14, P->tint);
            box(scr, 0, y, 2, 14, P->accent);
        }
        label(scr, 8, y + 1, names[i], &font_cn_10, sel ? P->ink : P->ink, 64, 13);
        lv_obj_t *v = label(scr, 72, y + 1, vals[i], &font_cn_10, sel ? P->ink : P->mut, 160, 13);
        lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
    }
    footer_hint(scr, "` 返回 · ;. 选 · ,/ 调 · Enter 切");
}

static std::string human_bytes(int b) {
    char buf[16];
    if (b >= 1024) { snprintf(buf, sizeof buf, "%.1fK", b / 1024.0); return buf; }
    snprintf(buf, sizeof buf, "%dB", b);
    return buf;
}

static void build_home(lv_obj_t *scr) {
    /* NOTE: g_kb_docs is kept in sync by kb_reload() on every mutation / import;
     * do not rescan 100+ files on every home repaint (heap churn + fragmentation). */
    topbar(scr, "Bonsai GTD", net_bar_text().c_str(), P->mut);

    int open_n = 0, doing_n = 0, done_n = 0;
    for (auto &it : store.items) {
        if (it.status == 3) done_n++;
        else { open_n++; if (it.status == 1) doing_n++; }
    }
    int kb_total = (int)g_kb_docs.size();
    int kb_en = 0;
    for (auto &d : g_kb_docs) if (d.enabled) kb_en++;
    bool kb_on = kb_ctx_on();

    static const char *titles[3] = {"○ 任务", "■ 知识", "● AI"};
    int cx[3] = {6, 84, 162};
    for (int i = 0; i < 3; i++) {
        int x = cx[i], y = 27, w = 72, h = 50;
        bool sel = (g_home_sel == i);
        lv_obj_t *c = box(scr, x, y, w, h, sel ? P->tint : P->bg2, 6);
        lv_obj_set_style_border_width(c, sel ? 2 : 1, 0);
        lv_obj_set_style_border_color(c, lv_color_hex(sel ? P->accent : P->line), 0);
        label(scr, x + 6, y + 5, titles[i], &font_cn_10, sel ? P->accent : P->mut, 64, 13);
        std::string big, sub;
        if (i == 0) { big = std::to_string(open_n); sub = "条未完成"; }
        else if (i == 1) {
            big = std::to_string(kb_total);
            sub = kb_total ? (std::to_string(kb_en) + " 篇启用") : "点此导入";
        } else {
            big = kb_on ? "KB 开" : "KB 关";
            sub = kb_en ? (std::to_string(kb_en) + " 篇可查") : "暂无笔记";
        }
        lv_obj_t *bl = label(scr, x + 6, y + 19, big, &font_cn_14, P->ink, 62, 18);
        lv_label_set_long_mode(bl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_t *sl = label(scr, x + 6, y + 36, sub, &font_cn_10, P->mut, 62, 13);
        lv_label_set_long_mode(sl, LV_LABEL_LONG_MODE_DOTS);
    }

    std::string l1, l2;
    if (g_home_sel == 0) {
        l1 = "待办 " + std::to_string(open_n) + " · 进行中 " + std::to_string(doing_n) + " · 已完成 " + std::to_string(done_n);
        l2 = "Enter 进入大纲（T） · N 新建任务";
    } else if (g_home_sel == 1) {
        l1 = "Obsidian 笔记 " + std::to_string(kb_total) + " 篇 · 启用 " + std::to_string(kb_en);
        l2 = "Enter 进入（K） · I 导入 · AI 自动检索";
    } else {
        l1 = std::string("知识库上下文：") + (kb_on ? "开" : "关") + " · 挂载 " + std::to_string(kb_en) + " 篇";
        l2 = "Enter 问 AI（A） · Ctrl+K 开关知识库";
    }
    lv_obj_t *a = label(scr, 8, 84, l1, &font_cn_11, P->ink, 226, 14);
    lv_label_set_long_mode(a, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_t *b = label(scr, 8, 101, l2, &font_cn_10, P->mut, 226, 13);
    lv_label_set_long_mode(b, LV_LABEL_LONG_MODE_DOTS);
    footer_hint(scr, ",/ 选择 · Enter 进入 · N 新建 · S 设置 · H 关于");
}

/* ------------------------------ knowledge base screens ------------------------------ */
static void build_kb_list(lv_obj_t *scr) {
    int n = (int)g_kb_docs.size();
    std::string title = "知识库 · " + std::to_string(n);
    topbar(scr, title.c_str(), "I 导入", P->accent);
    const lv_font_t *fb = font_body();
    int lh = fb->line_height;
    if (n == 0) {
        label(scr, 12, 34, "知识库还是空的", &font_cn_12, P->ink, 216, 16);
        lv_obj_t *l2 = label(scr, 12, 56, "按 I 导入 Obsidian 库：\n浏览器（Wi-Fi）或 USB 串口脚本\n也可以按 N 新建一篇笔记", &font_cn_10, P->mut, 216, 50);
        lv_label_set_long_mode(l2, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_line_space(l2, 2, 0);
    }
    if (g_kb_sel >= n) g_kb_sel = n > 0 ? n - 1 : 0;
    if (g_kb_sel < 0) g_kb_sel = 0;
    if (g_kb_sel < g_kb_top) g_kb_top = g_kb_sel;
    if (g_kb_sel >= g_kb_top + 5) g_kb_top = g_kb_sel - 4;
    if (g_kb_top < 0) g_kb_top = 0;
    for (int i = 0; i < 5; i++) {
        int idx = g_kb_top + i;
        if (idx < 0 || idx >= n) break;
        const KbDoc &d = g_kb_docs[idx];
        int y = 21 + i * 18;
        bool sel = (idx == g_kb_sel);
        if (sel) {
            box(scr, 0, y, 240, 18, P->tint);
            box(scr, 0, y, 2, 18, P->accent);
        }
        label(scr, 7, y + (18 - 13) / 2 + 1, d.enabled ? "●" : "○", &font_cn_10, d.enabled ? P->accent : P->line2, 12, 13);
        lv_obj_t *tl = label(scr, 20, y + (18 - lh) / 2, d.title, fb, d.enabled ? P->ink : P->mut, 148, lh);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_MODE_DOTS);
        std::string meta = d.folder.empty() ? human_bytes(d.bytes) : d.folder;
        lv_obj_t *ml = label(scr, 170, y + (18 - 13) / 2 + 1, meta, &font_cn_10, P->mut, 64, 13);
        lv_obj_set_style_text_align(ml, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(ml, LV_LABEL_LONG_MODE_DOTS);
    }
    footer_hint(scr, "` 返回 · Enter 读 · G 图谱 · E 改 · T 启停");
}

static void build_kb_read(lv_obj_t *scr) {
    std::string title;
    for (auto &d : g_kb_docs) if (d.path == g_kb_cur) { title = d.title; break; }
    if (title.empty()) {
        title = g_kb_cur;
        size_t sl = title.rfind('/');
        if (sl != std::string::npos) title = title.substr(sl + 1);
        size_t dot = title.rfind('.');
        if (dot != std::string::npos) title = title.substr(0, dot);
    }
    bool en = kb_is_enabled(g_kb_cur);
    std::string tl = std::string("‹ ") + title;
    topbar(scr, tl.c_str(), en ? "E 编辑" : "已停用", en ? P->accent : P->warn);

    g_kb_scroll_cont = NULL;
    lv_obj_t *cont = lv_obj_create(scr);
    lv_obj_remove_style_all(cont);
    lv_obj_set_pos(cont, 0, 21);
    lv_obj_set_size(cont, 240, 98);
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_left(cont, 8, 0);
    lv_obj_set_style_pad_right(cont, 8, 0);
    lv_obj_set_style_pad_top(cont, 4, 0);
    lv_obj_set_style_pad_bottom(cont, 8, 0);
    lv_obj_remove_flag(cont, LV_OBJ_FLAG_SCROLLABLE);

    /* Paged, streamed reader: only the visible page (~5 short lines) is ever
     * put into an LVGL label, so 48KB notes no longer exhaust the heap. */
    const lv_font_t *fb = font_body();   /* same body font/size as the GTD screens */
    int px = font_px();
    int lh = fb->line_height + 2;
    int lpp = (98 - 4 - 8) / lh;
    if (lpp < 1) lpp = 1;
    std::vector<std::string> lines;
    int total = kb_stream_lines(g_kb_cur, g_kb_page * lpp, lpp, &lines, px);
    g_kb_pages = (total + lpp - 1) / lpp;
    if (g_kb_pages < 1) g_kb_pages = 1;
    if (g_kb_page > g_kb_pages - 1) {
        g_kb_page = g_kb_pages - 1;
        total = kb_stream_lines(g_kb_cur, g_kb_page * lpp, lpp, &lines, px);
    }
    if (g_kb_page < 0) g_kb_page = 0;
    std::string body;
    if (total == 0) body = "（空笔记，按 E 编辑）";
    else {
        for (auto &ln : lines) { body += ln; body += "\n"; }
    }
    lv_obj_t *l = lv_label_create(cont);
    lv_label_set_text(l, body.c_str());
    lv_obj_set_style_text_font(l, fb, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(P->ink), 0);
    lv_obj_set_width(l, 224);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_line_space(l, 2, 0);
    lv_obj_update_layout(cont);
    char hint[96];
    if (g_kb_pages > 1)
        snprintf(hint, sizeof hint, "` 返回 · ;. 翻页 · G 图谱 · E 改 · T 启停 · %d/%d", g_kb_page + 1, g_kb_pages);
    else
        snprintf(hint, sizeof hint, "` 返回 · G 图谱 · E 改 · T 启停 · 100%%");
    footer_hint(scr, hint);
}

static void build_kb_edit(lv_obj_t *scr) {
    topbar(scr, "编辑笔记", "` 保存", P->accent);
    g_kb_scroll_cont = NULL;
    lv_obj_t *cont = lv_obj_create(scr);
    lv_obj_remove_style_all(cont);
    lv_obj_set_pos(cont, 0, 21);
    lv_obj_set_size(cont, 240, 79);
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_left(cont, 8, 0);
    lv_obj_set_style_pad_right(cont, 8, 0);
    lv_obj_set_style_pad_top(cont, 3, 0);
    lv_obj_set_style_pad_bottom(cont, 4, 0);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(cont, LV_DIR_VER);

    std::string on = g_kb_edit_buf + "▌";
    lv_obj_t *l = lv_label_create(cont);
    lv_label_set_text(l, (g_ai_blink_on ? on : g_kb_edit_buf).c_str());
    lv_obj_set_style_text_font(l, font_body(), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(P->ink), 0);
    lv_obj_set_width(l, 224);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_line_space(l, 2, 0);
    lv_obj_update_layout(cont);
    int bottom = lv_obj_get_scroll_y(cont) + lv_obj_get_scroll_bottom(cont);
    lv_obj_scroll_to_y(cont, bottom, LV_ANIM_OFF);
    g_kb_scroll_cont = cont;
    blink_register(l, on, g_kb_edit_buf + " ");
    ime_bar(scr, 100);
}

static void build_kb_imp(lv_obj_t *scr) {
    topbar(scr, "导入 Obsidian 库", "` 返回", P->mut);
    bool net = ai_net_connected();
    std::string ip = ai_net_ip();
    if (net && !ip.empty()) {
        label(scr, 8, 24, "同一 Wi-Fi 下，电脑浏览器打开：", &font_cn_10, P->mut, 224, 13);
        std::string url = "http://" + ip + ":8080";
        label(scr, 8, 38, url.c_str(), &font_cn_12, P->accent, 224, 16);
        label(scr, 8, 58, "选 Obsidian 库文件夹或 .md 文件上传，", &font_cn_10, P->ink, 224, 13);
        label(scr, 8, 71, "自动跳过 .obsidian 等隐藏目录。", &font_cn_10, P->ink, 224, 13);
        int up = kb_http_uploaded();
        std::string st = "已上传 " + std::to_string(up) + " 篇 · 知识库共 " + std::to_string((int)g_kb_docs.size()) + " 篇";
        label(scr, 8, 86, st.c_str(), &font_cn_11, up > 0 ? P->accent : P->mut, 224, 14);
    } else {
        label(scr, 8, 30, "Wi-Fi 未连接，网页导入不可用。", &font_cn_11, P->warn, 224, 14);
        label(scr, 8, 50, "请先到 设置 → Wi-Fi 配置并连接，", &font_cn_10, P->mut, 224, 13);
        label(scr, 8, 66, "或直接用下方 USB 串口方式导入。", &font_cn_10, P->mut, 224, 13);
    }
    box(scr, 0, 100, 240, 19, P->bg2);
    lv_obj_t *u = label(scr, 6, 103, "USB: python tools/kb_import.py COM6 <库目录>", &font_cn_10, P->mut, 230, 13);
    lv_label_set_long_mode(u, LV_LABEL_LONG_MODE_DOTS);
    footer_hint(scr, "` 返回 · 上传完成自动刷新知识库");
}

/* ------------------------------ knowledge graph screen ------------------------------ */
static void kg_set_center(int idx, int prefer_doc) {
    g_kg_focus = idx;
    g_kg_nb.clear();
    g_kg_dir.clear();
    for (size_t i = 0; i < g_kg_edges.size(); i++) {
        const KbEdge &e = g_kg_edges[i];
        if (e.from == idx) { g_kg_nb.push_back(e.to); g_kg_dir.push_back('>'); }
    }
    for (size_t i = 0; i < g_kg_edges.size(); i++) {
        const KbEdge &e = g_kg_edges[i];
        if (e.to != idx) continue;
        bool found = false;
        for (size_t k = 0; k < g_kg_nb.size(); k++)
            if (g_kg_nb[k] == e.from) { g_kg_dir[k] = '='; found = true; break; }
        if (!found) { g_kg_nb.push_back(e.from); g_kg_dir.push_back('<'); }
    }
    g_kg_sel = 0;
    g_kg_top = 0;
    if (prefer_doc >= 0)
        for (size_t k = 0; k < g_kg_nb.size(); k++)
            if (g_kg_nb[k] == prefer_doc) { g_kg_sel = (int)k; break; }
    int n = (int)g_kg_nb.size();
    if (g_kg_sel >= n) g_kg_sel = n > 0 ? n - 1 : 0;
    if (g_kg_sel >= 6) g_kg_top = g_kg_sel - 5;
}

static void build_kb_graph(lv_obj_t *scr) {
    if (g_kb_docs.empty() || g_kg_focus < 0 || g_kg_focus >= (int)g_kb_docs.size()) {
        topbar(scr, "知识图谱", "", P->mut);
        label(scr, 8, 44, "知识库为空，请先导入笔记", &font_cn_11, P->mut, 224, 14);
        footer_hint(scr, "` 返回");
        return;
    }
    const KbDoc &fd = g_kb_docs[g_kg_focus];
    int out_n = 0, in_n = 0;
    for (auto &e : g_kg_edges) {
        if (e.from == g_kg_focus) out_n++;
        if (e.to == g_kg_focus) in_n++;
    }
    int nbn = (int)g_kg_nb.size();
    std::string title = "图谱 · " + fd.title;
    std::string right = "→" + std::to_string(out_n) + " ←" + std::to_string(in_n);
    if (nbn > 6) right += " " + std::to_string(g_kg_sel + 1) + "/" + std::to_string(nbn);
    topbar(scr, title.c_str(), right.c_str(), P->accent);

    /* ---- left panel: neighbour list (→ outgoing, ← backlink, ↔ mutual) ---- */
    const int kRows = 6, kRowH = 15, kTop = 23;
    if (g_kg_sel >= nbn) g_kg_sel = nbn > 0 ? nbn - 1 : 0;
    if (g_kg_sel < g_kg_top) g_kg_top = g_kg_sel;
    if (g_kg_sel >= g_kg_top + kRows) g_kg_top = g_kg_sel - kRows + 1;
    if (g_kg_top < 0) g_kg_top = 0;
    int max_top = nbn - kRows; if (max_top < 0) max_top = 0;
    if (g_kg_top > max_top) g_kg_top = max_top;

    if (nbn == 0) {
        label(scr, 6, 27, "这篇笔记还没有", &font_cn_10, P->mut, 96, 13);
        label(scr, 6, 44, "[[双链]]", &font_cn_11, P->ink, 96, 14);
        lv_obj_t *h = label(scr, 6, 64, "在别的笔记里写\n[[这篇标题]]\n就会连到这里", &font_cn_10, P->mut, 96, 44);
        lv_label_set_long_mode(h, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_line_space(h, 2, 0);
    } else {
        for (int i = 0; i < kRows; i++) {
            int idx = g_kg_top + i;
            if (idx >= nbn) break;
            int y = kTop + i * kRowH;
            bool sel = idx == g_kg_sel;
            if (sel) { box(scr, 0, y, 104, kRowH, P->tint); box(scr, 0, y, 2, kRowH, P->accent); }
            const char *ar = g_kg_dir[idx] == '=' ? "↔" : g_kg_dir[idx] == '<' ? "←" : "→";
            label(scr, 4, y + 1, ar, &font_cn_10, sel ? P->accent : P->mut, 12, 13);
            const KbDoc &nd = g_kb_docs[g_kg_nb[idx]];
            lv_obj_t *tl = label(scr, 18, y + 1, nd.title, &font_cn_11, nd.enabled ? P->ink : P->mut, 84, 14);
            lv_label_set_long_mode(tl, LV_LABEL_LONG_MODE_DOTS);
        }
    }

    box(scr, 105, 23, 1, 94, P->line);

    /* ---- right panel: radial local graph, centre + up to 16 neighbour dots ---- */
    const int cx = 173, cy = 68, rx = 52, ry = 27;
    lv_obj_t *ctl = label(scr, 108, 23, fd.title, &font_cn_10, P->accent, 128, 13);
    lv_obj_set_style_text_align(ctl, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(ctl, LV_LABEL_LONG_MODE_DOTS);

    int ring = nbn > 16 ? 16 : nbn;
    static const float kTau = 6.2831853f;
    static int kRingX[16], kRingY[16];
    for (int i = 0; i < ring; i++) {
        float a = -1.5707963f + kTau * (float)i / (float)(ring > 1 ? ring : 1);
        kRingX[i] = cx + (int)(rx * cosf(a));
        kRingY[i] = cy + (int)(ry * sinf(a));
    }
    for (int i = 0; i < ring; i++) {
        int nx = kRingX[i], ny = kRingY[i];
        int ox = nx < cx ? nx : cx;
        int oy = ny < cy ? ny : cy;
        g_kg_pts[i][0].x = cx - ox; g_kg_pts[i][0].y = cy - oy;
        g_kg_pts[i][1].x = nx - ox; g_kg_pts[i][1].y = ny - oy;
        bool act = (i == g_kg_sel);
        lv_obj_t *ln = lv_line_create(scr);
        lv_obj_remove_flag(ln, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(ln, ox, oy);
        lv_line_set_points(ln, g_kg_pts[i], 2);
        lv_obj_set_style_line_width(ln, act ? 2 : 1, 0);
        lv_obj_set_style_line_color(ln, lv_color_hex(act ? P->accent : P->line2), 0);
        lv_obj_set_style_line_opa(ln, LV_OPA_COVER, 0);
        lv_obj_set_style_line_rounded(ln, true, 0);
    }
    for (int i = 0; i < ring; i++) {
        bool act = (i == g_kg_sel);
        const KbDoc &nd = g_kb_docs[g_kg_nb[i]];
        uint32_t dc = act ? P->accent : (nd.enabled ? P->mut : P->line2);
        int sz = act ? 7 : 5;
        box(scr, kRingX[i] - sz / 2, kRingY[i] - sz / 2, sz, sz, dc, sz / 2);
    }
    /* centre node drawn last so it covers the line ends */
    box(scr, cx - 4, cy - 4, 8, 8, P->accentDark, 4);

    if (nbn > 0) {
        const KbDoc &nd = g_kb_docs[g_kg_nb[g_kg_sel]];
        std::string cap = std::string(g_kg_dir[g_kg_sel] == '=' ? "↔ " : g_kg_dir[g_kg_sel] == '<' ? "← " : "→ ") + nd.title;
        lv_obj_t *cl = label(scr, 108, 102, cap.c_str(), &font_cn_10, P->accent, 128, 13);
        lv_obj_set_style_text_align(cl, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(cl, LV_LABEL_LONG_MODE_DOTS);
    } else {
        lv_obj_t *cl = label(scr, 108, 62, "无链接", &font_cn_11, P->mut, 128, 14);
        lv_obj_set_style_text_align(cl, LV_TEXT_ALIGN_CENTER, 0);
    }
    footer_hint(scr, nbn > 0 ? "` 返回 · ;. 选 · Enter 打开 · Tab 为中心" : "` 返回 · 去笔记里用 [[标题]] 建双链");
}

static void build_aicfg(lv_obj_t *scr) {
    topbar(scr, "AI 配置", "兼容 OpenAI 接口", P->mut);
    const char *names[3] = {"API 地址", "模型", "API Key"};
    std::string url = store.getSetting("ai_url", "https://api.minimaxi.com/v1");
    std::string model = store.getSetting("ai_model", "MiniMax-M2.5");
    std::string key = store.getSetting("ai_key", "");
    std::string vals[3] = {url, model, key.empty() ? "未配置" : "••••••（已设置）"};
    for (int i = 0; i < 3; i++) {
        int y = 24 + i * 24;
        bool sel = (i == g_aicfg_sel);
        if (sel) {
            box(scr, 0, y, 240, 23, P->tint);
            box(scr, 0, y, 2, 23, P->accent);
        }
        label(scr, 8, y + 1, names[i], &font_cn_10, P->mut, 80, 13);
        lv_obj_t *v = label(scr, 8, y + 12, vals[i], &font_cn_11, P->ink, 224, 14);
        lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
    }
    label(scr, 8, 100, "留空 Key 时仍可配置本地/无鉴权服务", &font_cn_10, P->mut, 224, 14);
    footer_hint(scr, "` 返回 · ;. 选择 · Enter 编辑");
}

static void build_input(lv_obj_t *scr) {
    topbar(scr, g_input_title.c_str(), "Enter 保存", P->accent);
    box(scr, 6, 30, 228, 26, P->bg2, 4);
    lv_obj_set_style_border_width(lv_obj_get_child(scr, lv_obj_get_child_count(scr) - 1), 1, 0);
    lv_obj_set_style_border_color(lv_obj_get_child(scr, lv_obj_get_child_count(scr) - 1), lv_color_hex(g_input_secret ? P->line2 : P->accent), 0);
    std::string shown;
    if (g_input_secret) {
        size_t n = u8len(g_input_buf);
        for (size_t i = 0; i < n; i++) shown += "•";
    } else {
        shown = g_input_buf;
    }
    std::string tail_off = tail_fit(shown, &font_cn_12, 12, 216);
    std::string tail_on = tail_fit(shown + "▌", &font_cn_12, 12, 216);
    std::string init = g_ai_blink_on ? tail_on : tail_off;
    lv_obj_t *fl = label(scr, 12, 36, init.empty() ? " " : init, &font_cn_12, P->ink, 216, 15);
    blink_register(fl, tail_on.empty() ? "▌" : tail_on, tail_off.empty() ? " " : tail_off);

    std::string hint;
    switch (g_input_kind) {
    case IN_WIFI_SSID: hint = "输入 Wi-Fi 名称（2.4GHz），Enter 下一步"; break;
    case IN_WIFI_PASS: hint = "密码仅存本机 · Enter 保存并连接"; break;
    case IN_AI_URL: hint = "OpenAI 兼容的 /v1 地址"; break;
    case IN_AI_MODEL: hint = "模型名，如 MiniMax-M2.5 / deepseek-chat"; break;
    case IN_AI_KEY: hint = "API Key，仅保存在本机 Flash"; break;
    default: break;
    }
    lv_obj_t *hl = label(scr, 6, 66, hint, &font_cn_10, P->mut, 228, 13);
    lv_label_set_long_mode(hl, LV_LABEL_LONG_MODE_DOTS);
    label(scr, 6, 86, "` 取消 · Tab 中/英 · Enter 保存", &font_cn_10, P->mut, 228, 13);
    ime_bar(scr, 100);
}

static void build_ai(lv_obj_t *scr) {
    bool cn = ime.mode != Ime::EN;
    bool busy = (ai_state() == AI_BUSY) || g_ai_streaming;
    /* top bar */
    if (busy) {
        topbar(scr, "AI 助手", "● 流式中 · ` 取消", P->accent);
    } else {
        int en = 0;
        for (auto &d : g_kb_docs) if (d.enabled) en++;
        std::string kb = kb_ctx_on() ? (en > 0 ? ("KB " + std::to_string(en) + "篇") : "KB 空") : "KB 关";
        topbar(scr, "AI 助手", kb.c_str(), (kb_ctx_on() && en > 0) ? P->accent : P->mut);
    }

    int chat_h = cn ? 45 : 80;
    int input_y = 20 + chat_h;
    lv_obj_t *cont = lv_obj_create(scr);
    lv_obj_remove_style_all(cont);
    lv_obj_set_pos(cont, 0, 21);
    lv_obj_set_size(cont, 240, chat_h - 1);
    lv_obj_set_style_bg_opa(cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(cont, 3, 0);
    lv_obj_set_style_pad_row(cont, 2, 0);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_OFF);
    g_ai_scroll = cont;
    g_ai_stream_label = NULL;

    const lv_font_t *cf = &font_cn_11;
    if (g_ai_msgs.empty() && !busy && g_ai_draft.empty()) {
        int en = 0;
        for (auto &d : g_kb_docs) if (d.enabled) en++;
        std::string tip = (kb_ctx_on() && en > 0)
            ? ("问点什么？\n已挂知识库 " + std::to_string(en) + " 篇，会按问题引用相关笔记")
            : std::string("问点什么？\n例如：帮我把本周任务排个优先级");
        lv_obj_t *l = label(cont, 4, 18, tip, cf, P->mut, 228, 40);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(l, 224);
    }
    for (size_t i = 0; i < g_ai_msgs.size(); i++) {
        const ChatMsg &m = g_ai_msgs[i];
        std::string prefix = m.role == "user" ? "你: " : m.role == "sys" ? "! " : "AI: ";
        uint32_t col = m.role == "user" ? P->mut : m.role == "sys" ? P->warn : P->ink;
        bool is_stream = g_ai_streaming && (i + 1 == g_ai_msgs.size()) && m.role == "assistant";
        std::string text = prefix + m.content;
        if (is_stream) text += g_ai_blink_on ? "▌" : " ";
        lv_obj_t *l = lv_label_create(cont);
        lv_label_set_text(l, text.c_str());
        lv_obj_set_style_text_font(l, cf, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(is_stream ? P->ink : col), 0);
        lv_obj_set_width(l, 230);
        lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
        if (is_stream) g_ai_stream_label = l;
    }
    lv_obj_update_layout(cont);
    if (g_ai_stream_label) lv_obj_scroll_to_view(g_ai_stream_label, LV_ANIM_OFF);
    else if (lv_obj_get_child_count(cont) > 0) lv_obj_scroll_to_view(lv_obj_get_child(cont, lv_obj_get_child_count(cont) - 1), LV_ANIM_OFF);

    /* input bar 19px */
    lv_obj_t *ib = box(scr, 4, input_y + 1, 232, 17, P->bg2, 4);
    (void)ib;
    if (busy) {
        label(scr, 10, input_y + 2, "AI 正在回答，` 取消…", &font_cn_11, P->mut, 220, 14);
    } else if (g_ai_draft.empty()) {
        label(scr, 10, input_y + 2, "> 继续追问…", &font_cn_11, P->mut, 220, 14);
    } else {
        std::string tail_off = tail_fit("> " + g_ai_draft, &font_cn_11, 11, 222);
        std::string tail_on = tail_fit("> " + g_ai_draft + "▌", &font_cn_11, 11, 222);
        lv_obj_t *dl = label(scr, 10, input_y + 2, g_ai_blink_on ? tail_on : tail_off, &font_cn_11, P->ink, 222, 14);
        blink_register(dl, tail_on, tail_off);
    }

    if (cn) {
        ime_bar(scr, input_y + 20);
    } else {
        footer_hint(scr, "` 返回 · Enter 发送 · Ctrl+K KB");
    }
}

static void build_about(lv_obj_t *scr) {
#ifdef KB_BOARD_V11
    topbar(scr, "关于 Bonsai GTD", "V1.1", P->accent);
#else
    topbar(scr, "关于 Bonsai GTD", "ADV", P->accent);
#endif
    const char *lines =
#ifdef KB_BOARD_V11
        "Bonsai GTD · Cardputer V1.1 原生版\n"
#else
        "Bonsai GTD · Cardputer ADV 原生版\n"
#endif
        "ESP32-S3FN8 · 8MB Flash · 512KB SRAM\n"
        "主页：,/ 选 · Enter 进 · N 新建 · S 设置\n"
        "任务：;. 上下 · Enter 详情 · Tab 视图 · E 改\n"
        "知识：Enter 读 · G 图谱 · E 改 · T 启停 · I 导\n"
        "AI：Enter 发送 · Ctrl+K 知识库开关\n"
        "` Esc/返回 · BS 返回 · D×2 删除任务";
    lv_obj_t *l = label(scr, 8, 23, lines, &font_cn_10, P->ink, 226, 94);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_line_space(l, 1, 0);
    footer_hint(scr, "` 返回主页");
}

static void rebuild_ui() {
    if (!g_scr) return;
    P = &theme_palette(theme_clamp(g_theme), is_dark_now());
    lv_obj_clean(g_scr);
    lv_obj_set_style_bg_color(g_scr, lv_color_hex(P->bg), 0);
    g_ai_stream_label = NULL;
    g_ai_scroll = NULL;
    g_kb_scroll_cont = NULL;
    g_blink_label = NULL;
    g_blink_on_text.clear();
    g_blink_off_text.clear();
    switch (g_screen) {
    case SC_LIST: build_list(g_scr); break;
    case SC_DETAIL: build_detail(g_scr); break;
    case SC_EDIT: build_edit(g_scr); break;
    case SC_AI: build_ai(g_scr); break;
    case SC_SETTINGS: build_settings(g_scr); break;
    case SC_HOME: build_home(g_scr); break;
    case SC_AICFG: build_aicfg(g_scr); break;
    case SC_INPUT: build_input(g_scr); break;
    case SC_ABOUT: build_about(g_scr); break;
    case SC_KB: build_kb_list(g_scr); break;
    case SC_KB_READ: build_kb_read(g_scr); break;
    case SC_KB_EDIT: build_kb_edit(g_scr); break;
    case SC_KB_IMP: build_kb_imp(g_scr); break;
    case SC_KB_GRAPH: build_kb_graph(g_scr); break;
    default: build_list(g_scr); break;
    }
}

/* ============================== text input (IME) ============================== */
/* Returns: 1 consumed, 2 cancel/leave (Esc, no composition), 3 commit (Enter, no composition), 0 not handled */
static int text_key(const KeyEvent &ev, std::string &buf, size_t maxb) {
    uint16_t s = ev.sym;
    if (ime.mode == Ime::PINYIN) {
        if ((s >= 'a' && s <= 'z') || (s >= 'A' && s <= 'Z')) {
            ime.feedLetter((char)s);
            return 1;
        }
        if (s >= '1' && s <= '5' && !ime.cands.empty()) {
            ime.feedDigit(s - '0');
            std::string c = ime.takeCommit();
            if (!c.empty()) append_limited(buf, c, maxb);
            return 1;
        }
        if (s == ',' || s == '<') {
            if (!ime.cands.empty() && ime.pageCount() > 1) {
                ime.page = (ime.page - 1 + ime.pageCount()) % ime.pageCount();
            } else if (ime.code.empty()) {
                append_limited(buf, ",", maxb);
            }
            return 1;
        }
        if (s == '.' || s == '>') {
            if (!ime.cands.empty()) {
                ime.nextPage();
            } else if (ime.code.empty()) {
                append_limited(buf, ".", maxb);
            }
            return 1;
        }
        if (s == ' ') {
            if (!ime.cands.empty()) {
                ime.commitFirst();
                std::string c = ime.takeCommit();
                if (!c.empty()) append_limited(buf, c, maxb);
            } else if (ime.code.empty()) {
                append_limited(buf, " ", maxb);
            }
            return 1;
        }
        if (s == K_BS) {
            if (!ime.code.empty()) ime.backspaceCode();
            else pop_u8(buf);
            return 1;
        }
        if (s == K_ESC) {
            if (!ime.code.empty()) { ime.clear(); return 1; }
            return 2;
        }
        if (s == K_ENTER) {
            if (!ime.code.empty()) {
                if (!ime.cands.empty()) {
                    ime.commitFirst();
                    std::string c = ime.takeCommit();
                    if (!c.empty()) append_limited(buf, c, maxb);
                }
                return 1;
            }
            return 3;
        }
        if (!ime.code.empty()) return 1;
        if (s >= 32 && s < 127) { append_limited(buf, std::string(1, (char)s), maxb); return 1; }
        return 1;
    }
    /* English */
    if (s == K_ESC) return 2;
    if (s == K_ENTER) return 3;
    if (s == K_BS) { pop_u8(buf); return 1; }
    if (s == K_DEL) return 1;
    if (s >= 32 && s < 127) { append_limited(buf, std::string(1, (char)s), maxb); return 1; }
    return 0;
}

/* ============================== list / navigation ============================== */
static void open_detail(long long id) {
    if (!store.findItem(id)) return;
    g_detail_id = id;
    g_detail_field = 0;
    g_screen = SC_DETAIL;
    rebuild_ui();
}

static void open_edit(long long id, bool is_new) {
    g_edit_new = is_new;
    if (is_new) {
        g_edit = Item();
        g_edit.type = "待办";
        g_edit.status = 0;
        /* default parent: selected container (project / 收集箱) */
        if (g_sel >= 0 && g_sel < (int)g_rows.size()) {
            const Item *sel = store.findItem(g_rows[g_sel].id);
            if (sel && (sel->type == "项目" || sel->title == "收集箱")) {
                g_edit.parent = sel->id;
                int maxp = -1;
                for (auto cid : store.childIds(sel->id)) {
                    const Item *c = store.findItem(cid);
                    if (c && c->pos > maxp) maxp = c->pos;
                }
                g_edit.pos = maxp + 1;
            } else {
                g_edit.parent = 0;
                int maxp = -1;
                for (auto cid : store.childIds(0)) {
                    const Item *c = store.findItem(cid);
                    if (c && c->pos > maxp) maxp = c->pos;
                }
                g_edit.pos = maxp + 1;
            }
        }
    } else {
        const Item *it = store.findItem(id);
        if (!it) return;
        g_edit = *it;
        g_detail_id = id;
    }
    g_edit_field = 0;
    g_edit_text_mode = false;
    ime.clear();
    g_screen = SC_EDIT;
    rebuild_ui();
}

static void save_edit_and_back() {
    g_edit_text_mode = false;
    ime.clear();
    if (g_edit_new) {
        if (trim(g_edit.title).empty()) {
            toast("标题为空，已取消新建");
            g_screen = SC_LIST;
            rebuild_ui();
            return;
        }
        long long id = store.insertItem(g_edit);
        g_detail_id = id;
        toast("已新建并保存");
    } else {
        if (trim(g_edit.title).empty()) {
            toast("标题不能为空");
            return;
        }
        store.updateItem(g_edit);
        toast("已保存");
    }
    store.save();
    g_screen = SC_DETAIL;
    rebuild_ui();
}

static void cycle_field(Item &it, int field, int dir) {
    if (field == 2) {
        static const char *types[4] = {"待办", "任务", "项目", "备注"};
        int idx = 0;
        for (int i = 0; i < 4; i++) if (it.type == types[i]) { idx = i; break; }
        idx = (idx + dir + 4) % 4;
        it.type = types[idx];
    } else if (field == 3) {
        int v = clamp_int(it.prio, 0, 3);
        v = (v + dir + 4) % 4;
        it.prio = v;
    } else if (field == 4) {
        if (dir > 0) {
            it.due = it.due.empty() ? today_ymd() : ymd_add_days(it.due, 1);
        } else {
            if (it.due.empty()) return;
            int d = ymd_diff_from_today(it.due);
            if (d <= 0) it.due.clear();
            else it.due = ymd_add_days(it.due, -1);
        }
    }
}

static void detail_adjust(int dir) {
    Item *it = store.findItem(g_detail_id);
    if (!it) return;
    switch (g_detail_field) {
    case 0: cycle_field(*it, 2, dir); break;
    case 1: cycle_field(*it, 3, dir); break;
    case 2: {
        int v = (clamp_int(it->status, 0, 3) + dir + 4) % 4;
        it->status = v;
        if (v == 3) { it->progress = 100; if (it->done_at.empty()) it->done_at = today_ymd(); }
        else it->done_at.clear();
        break;
    }
    case 3: cycle_field(*it, 4, dir); break;
    case 4: {
        it->progress = clamp_int(it->progress + dir * 5, 0, 100);
        if (it->progress > 0 && it->status == 0 && dir > 0) it->status = 1;
        if (it->progress == 100) { it->status = 3; if (it->done_at.empty()) it->done_at = today_ymd(); }
        else if (it->status == 3 && dir < 0) it->status = 1;
        break;
    }
    }
    store.markDirty();
    rebuild_ui();
}

/* ============================== settings actions ============================== */
static void open_input(int kind, int return_screen) {
    g_input_kind = kind;
    g_input_return = return_screen;
    ime.clear();
    g_input_secret = false;
    switch (kind) {
    case IN_WIFI_SSID:
        g_input_title = "Wi-Fi 名称";
        g_input_buf = store.getSetting("wifi_ssid", "");
        break;
    case IN_WIFI_PASS:
        g_input_title = "Wi-Fi 密码";
        g_input_buf = "";
        g_input_secret = true;
        break;
    case IN_AI_URL:
        g_input_title = "API 地址";
        g_input_buf = store.getSetting("ai_url", "https://api.minimaxi.com/v1");
        break;
    case IN_AI_MODEL:
        g_input_title = "模型";
        g_input_buf = store.getSetting("ai_model", "MiniMax-M2.5");
        break;
    case IN_AI_KEY:
        g_input_title = "API Key";
        g_input_buf = store.getSetting("ai_key", "");
        g_input_secret = true;
        break;
    case IN_KB_TITLE:
        g_input_title = "新建笔记标题";
        g_input_buf = "";
        break;
    default: break;
    }
    g_screen = SC_INPUT;
    rebuild_ui();
}

static void commit_input() {
    std::string v = trim(g_input_buf);
    ime.clear();
    switch (g_input_kind) {
    case IN_WIFI_SSID:
        if (v.empty()) { toast("Wi-Fi 名称不能为空"); return; }
        store.setSetting("wifi_ssid", v);
        store.save();
        open_input(IN_WIFI_PASS, SC_SETTINGS);
        return;
    case IN_WIFI_PASS: {
        std::string ssid = store.getSetting("wifi_ssid", "");
        store.setSetting("wifi_pass", g_input_buf);
        store.save();
        ai_net_set_creds(ssid, g_input_buf);
        toast("正在连接 Wi-Fi…");
        g_screen = SC_SETTINGS;
        rebuild_ui();
        return;
    }
    case IN_AI_URL:
        store.setSetting("ai_url", v);
        break;
    case IN_AI_MODEL:
        store.setSetting("ai_model", v);
        break;
    case IN_AI_KEY:
        store.setSetting("ai_key", g_input_buf);
        break;
    case IN_KB_TITLE: {
        std::string rel = kb_new_note(v);
        if (rel.empty()) { toast("新建失败：知识库空间不足"); return; }
        kb_reload();
        g_kb_sel = 0;
        for (int i = 0; i < (int)g_kb_docs.size(); i++) if (g_kb_docs[i].path == rel) { g_kb_sel = i; break; }
        toast("已新建笔记");
        g_kb_back = SC_KB;
        kb_open_edit(rel);
        return;
    }
    default: break;
    }
    store.save();
    toast("已保存");
    g_screen = g_input_return;
    rebuild_ui();
}

static void settings_adjust(int dir) {
    switch (g_settings_sel) {
    case 0:
        g_theme = (theme_clamp(g_theme) + dir + THEME_COUNT) % THEME_COUNT;
        store.setSetting("theme", std::to_string(g_theme));
        break;
    case 1:
        g_dark_mode = (g_dark_mode + dir + 3) % 3;
        store.setSetting("dark", std::to_string(g_dark_mode));
        break;
    case 2:
        g_font_idx = (g_font_idx + dir + 4) % 4;
        store.setSetting("font", std::to_string(g_font_idx));
        break;
    case 3:
        ime.toggleEn();
        store.setSetting("ime_mode", ime.mode == Ime::EN ? "en" : "py");
        toast(ime.mode == Ime::EN ? "输入法：英文" : "输入法：拼音");
        break;
    case 6:
        store.setSetting("kb_ctx", kb_ctx_on() ? "0" : "1");
        store.save();
        toast(kb_ctx_on() ? "AI 知识库上下文：开" : "AI 知识库上下文：关");
        break;
    default: return;
    }
    store.save();
    rebuild_ui();
}

static void settings_enter() {
    switch (g_settings_sel) {
    case 0: case 1: case 2: case 3: settings_adjust(+1); break;
    case 4: open_input(IN_WIFI_SSID, SC_SETTINGS); break;
    case 5: g_aicfg_sel = 0; g_screen = SC_AICFG; rebuild_ui(); break;
    case 6:
        store.setSetting("kb_ctx", kb_ctx_on() ? "0" : "1");
        store.save();
        toast(kb_ctx_on() ? "AI 知识库上下文：开" : "AI 知识库上下文：关");
        rebuild_ui();
        break;
    default: break;
    }
}

/* ============================== knowledge base actions ============================== */
static bool kb_ctx_on() { return store.getSetting("kb_ctx", "1") == "1"; }

static void kb_reload() {
    g_kb_docs = kb_list();
    int n = (int)g_kb_docs.size();
    if (g_kb_sel >= n) g_kb_sel = n > 0 ? n - 1 : 0;
    if (g_kb_sel < 0) g_kb_sel = 0;
    if (g_kb_top > g_kb_sel) g_kb_top = g_kb_sel;
}

static void kb_open_list() {
    kb_reload();
    g_kb_back = SC_KB;
    g_screen = SC_KB;
    rebuild_ui();
}

static void kb_open_read(const std::string &rel) {
    if (kb_file_size(rel) < 0) { toast("读取失败"); return; }
    g_kb_back = (g_screen == SC_KB_GRAPH) ? SC_KB_GRAPH : SC_KB;
    g_kb_cur = rel;
    g_kb_page = 0;
    g_kb_pages = 1;
    g_screen = SC_KB_READ;
    rebuild_ui();
}

/* Build the wikilink graph for the current vault and focus `focus_doc`. */
static void kb_open_graph(int focus_doc) {
    if (g_kb_docs.empty()) { toast("知识库为空"); return; }
    if (focus_doc < 0) focus_doc = 0;
    if (focus_doc >= (int)g_kb_docs.size()) focus_doc = (int)g_kb_docs.size() - 1;
    int prev = g_screen;
    g_kg_edges.clear();
    g_kg_deg.clear();
    kb_graph_build(g_kb_docs, &g_kg_edges, &g_kg_deg, nullptr);
    kg_set_center(focus_doc, -1);
    g_kg_back = (prev == SC_KB_READ) ? SC_KB_READ : SC_KB;
    g_screen = SC_KB_GRAPH;
    rebuild_ui();
}

static void kb_open_edit(const std::string &rel) {
    long sz = kb_file_size(rel);
    if (sz < 0) { toast("读取失败"); return; }
    if (sz > KB_MAX_EDIT) {
        toast("笔记超过 8KB，设备上暂不支持编辑");
        return;
    }
    g_kb_cur = rel;
    if (!kb_read(rel, g_kb_raw)) { toast("读取失败"); return; }
    g_kb_edit_buf = g_kb_raw;
    ime.clear();
    g_screen = SC_KB_EDIT;
    rebuild_ui();
}

static void kb_save_edit() {
    ime.clear();
    std::string err;
    if (kb_write(g_kb_cur, g_kb_edit_buf, &err)) {
        g_kb_raw = g_kb_edit_buf;
        g_kb_page = 0;
        kb_reload();
        toast("已保存");
        g_screen = SC_KB_READ;
    } else {
        toast(("保存失败：" + err).c_str());
        g_screen = SC_KB_READ;
    }
    rebuild_ui();
}

static bool kb_delete_confirm(const std::string &rel) {
    long long t = now_ms();
    if (rel == g_kb_del_path && t <= g_kb_del_until) {
        g_kb_del_path.clear();
        bool ok = kb_delete(rel);
        if (ok) { kb_reload(); toast("已删除笔记"); }
        else toast("删除失败");
        return ok;
    }
    g_kb_del_path = rel;
    g_kb_del_until = t + 2500;
    toast("再按一次 D 确认删除笔记");
    return false;
}

/* ============================== AI actions ============================== */
static void ai_enter_screen() {
    kb_reload();
    g_screen = SC_AI;
    g_ai_msgs = store.loadChat(6);
    for (auto &m : g_ai_msgs)
        if (m.role == "assistant") m.content = ai_strip_think(m.content);
    g_ai_draft.clear();
    g_ai_streaming = false;
    ime.clear();
    rebuild_ui();
}

static void ai_send() {
    if (g_ai_draft.empty()) return;
    {
        std::string url0 = store.getSetting("ai_url", "https://api.minimaxi.com/v1");
        if (starts_with(url0, "https://")) {
            std::string why;
            if (store.getSetting("wifi_ssid", "").empty())
                why = "未配置 Wi-Fi：请先到 设置 → Wi-Fi 填写名称和密码";
            else if (!ai_net_connected())
                why = "Wi-Fi 未连接：请检查密码/信号，稍候重试";
            if (!why.empty()) {
                ChatMsg em;
                em.role = "sys";
                em.content = why;
                g_ai_msgs.push_back(em);
                rebuild_ui();
                return;
            }
        }
    }
    std::string question = g_ai_draft;
    store.addChat("user", question);
    store.save();
    /* keep UI messages = last 6 incl. new user msg */
    g_ai_msgs = store.loadChat(6);
    std::vector<std::pair<std::string, std::string>> history;
    for (auto &m : g_ai_msgs) {
        if (m.role == "assistant") m.content = ai_strip_think(m.content);
        if (m.role == "user" || m.role == "assistant") history.push_back({m.role, m.content});
    }

    /* ---- knowledge base retrieval (Obsidian notes) ---- */
    std::string kb_note;
    std::string kb_ctx;
    if (kb_ctx_on()) {
        std::vector<std::string> kb_used;
        bool kb_found = false;
        kb_ctx = kb_build_context(question, 3000, &kb_used, &kb_found);
        ESP_LOGI(TAG, "kb ctx bytes=%u pages=%d", (unsigned)kb_ctx.size(), (int)kb_used.size());
        if (!kb_ctx.empty()) {
            if (kb_found) {
                kb_note = "知识库：引用 " + std::to_string(kb_used.size()) + " 篇（";
                for (size_t i = 0; i < kb_used.size(); i++) kb_note += (i ? " / " : "") + kb_used[i];
                kb_note += "）";
            } else {
                kb_note = "知识库：未命中相关片段，仅附上目录";
            }
        }
    }
    std::string summary = store.gtdSummary();
    if (!kb_ctx.empty()) {
        if (summary.size() > 900) summary = u8_sub(summary, 0, u8prev(summary, 900));
    } else if (summary.size() > 1800) {
        summary = u8_sub(summary, 0, u8prev(summary, 1800));
    }
    std::string sys_prompt = summary + kb_ctx;

    AiConfig cfg;
    cfg.base_url = store.getSetting("ai_url", "https://api.minimaxi.com/v1");
    cfg.model = store.getSetting("ai_model", "MiniMax-M2.5");
    cfg.api_key = store.getSetting("ai_key", "");
    g_ai_draft.clear();
    ime.clear();
    if (!kb_note.empty()) {
        ChatMsg nm;
        nm.role = "sys";
        nm.content = kb_note;
        g_ai_msgs.push_back(nm);
    }
    ChatMsg am;
    am.role = "assistant";
    am.content = "";
    g_ai_msgs.push_back(am);
    g_ai_streaming = true;
    if (!ai_chat_start(cfg, sys_prompt, history)) {
        g_ai_streaming = false;
        g_ai_msgs.pop_back();
        ChatMsg em;
        em.role = "sys";
        em.content = ai_error();
        g_ai_msgs.push_back(em);
    }
    g_ai_blink_on = true;
    rebuild_ui();
}

static void ai_leave() {
    if (ai_state() == AI_BUSY) ai_cancel();
    g_ai_streaming = false;
    ime.clear();
    g_screen = SC_HOME;
    rebuild_ui();
}

/* ============================== key dispatch ============================== */
static int lower_sym(uint16_t s) { return (s >= 'A' && s <= 'Z') ? (s - 'A' + 'a') : s; }

static bool cmd_key(const KeyEvent &ev, char c) {
    return ev.sym == (uint16_t)c || ev.sym == (uint16_t)(c - 'a' + 'A');
}

/* ---------- Direct keys on Cardputer ADV (no Fn combos needed) ----------
 *   `            top-left key printed "esc"  : Esc / 返回 / 取消 (also while typing)
 *   ; , . /      the four keys printed with orange arrows: ↑ ← ↓ → (not while typing)
 *   Enter        confirm / open / edit / save / send
 *   Backspace    menus: back one level (on list: open menu); typing: delete char
 *   N new task · E edit · D delete (press D twice within 2.5 s) · H help/about
 *   Space fold/unfold · Tab switch view (list) or 中/英 toggle (typing)
 * Fn combos still work as a fallback; nothing requires Fn.
 */
static long long g_del_arm_id = -1;
static long long g_del_arm_until = 0;

static bool delete_with_confirm(long long id) {
    long long t = now_ms();
    if (id >= 0 && g_del_arm_id == id && t <= g_del_arm_until) {
        g_del_arm_id = -1;
        store.deleteItemRecursive(id);
        store.save();
        toast("已删除");
        return true;
    }
    g_del_arm_id = id;
    g_del_arm_until = t + 2500;
    toast("再按一次 D 确认删除");
    return false;
}

static void app_handle_key(KeyEvent ev) {
    ESP_LOGI(TAG, "key sym=0x%x mods=0x%x screen=%d", (unsigned)ev.sym, (unsigned)ev.mods, g_screen);
    /* global Ctrl+Space: toggle English / Pinyin */
    if ((ev.mods & KMOD_CTRL) && ev.sym == ' ') {
        ime.toggleEn();
        store.setSetting("ime_mode", ime.mode == Ime::EN ? "en" : "py");
        toast(ime.mode == Ime::EN ? "输入法：英文" : "输入法：拼音");
        rebuild_ui();
        return;
    }

    /* Ctrl+K: toggle knowledge-base context for AI (any screen) */
    if ((ev.mods & KMOD_CTRL) && (ev.sym == 'k' || ev.sym == 'K')) {
        store.setSetting("kb_ctx", kb_ctx_on() ? "0" : "1");
        store.save();
        toast(kb_ctx_on() ? "AI 知识库上下文：开" : "AI 知识库上下文：关");
        rebuild_ui();
        return;
    }

    /* direct-key translation (ADV only, no Fn) */
    if (ev.sym == '`') ev.sym = K_ESC; /* the key printed "esc" */
    bool typing = (g_screen == SC_INPUT) || (g_screen == SC_AI) ||
                  (g_screen == SC_EDIT && g_edit_text_mode) || (g_screen == SC_KB_EDIT);
    if (typing && ev.sym == K_TAB) {
        ime.toggleEn();
        store.setSetting("ime_mode", ime.mode == Ime::EN ? "en" : "py");
        toast(ime.mode == Ime::EN ? "输入法：英文" : "输入法：拼音");
        rebuild_ui();
        return;
    }
    if (!typing) {
        if (ev.sym == ';') ev.sym = K_UP;
        else if (ev.sym == '.') ev.sym = K_DOWN;
        else if (ev.sym == ',') ev.sym = K_LEFT;
        else if (ev.sym == '/') ev.sym = K_RIGHT;
    }

    switch (g_screen) {
    case SC_LIST: {
        int n = (int)g_rows.size();
        if (ev.sym == K_UP) { if (g_sel > 0) g_sel--; rebuild_ui(); }
        else if (ev.sym == K_DOWN) { if (g_sel < n - 1) g_sel++; rebuild_ui(); }
        else if (ev.sym == K_LEFT) {
            if (g_sel < n) { Item *it = store.findItem(g_rows[g_sel].id); if (it && g_rows[g_sel].has_children) { it->folded = 1; store.markDirty(); } }
            rebuild_ui();
        } else if (ev.sym == K_RIGHT) {
            if (g_sel < n) { Item *it = store.findItem(g_rows[g_sel].id); if (it && g_rows[g_sel].has_children) { it->folded = 0; store.markDirty(); } }
            rebuild_ui();
        } else if (ev.sym == K_TAB) {
            if (!store.views.empty()) {
                g_view_idx = (g_view_idx + 1) % (int)store.views.size();
                store.setSetting("view", std::to_string(g_view_idx));
                g_sel = 0; g_top = 0;
                rebuild_ui();
            }
        } else if (ev.sym == K_ENTER) {
            if (g_sel < n) open_detail(g_rows[g_sel].id);
        } else if (cmd_key(ev, 'n')) {
            open_edit(0, true);
        } else if (cmd_key(ev, 'e')) {
            if (g_sel < n) open_edit(g_rows[g_sel].id, false);
        } else if (cmd_key(ev, 'd')) {
            if (g_sel < n) {
                delete_with_confirm(g_rows[g_sel].id);
                if (g_sel >= (int)g_rows.size() && g_sel > 0) g_sel--;
                rebuild_ui();
            }
        } else if (ev.sym == K_BS || ev.sym == K_ESC || cmd_key(ev, 'm')) {
            g_home_sel = 0; g_screen = SC_HOME; rebuild_ui();
        } else if (ev.sym == K_DEL) {
            if (g_sel < n) {
                store.deleteItemRecursive(g_rows[g_sel].id);
                store.save();
                toast("已删除");
                rebuild_ui();
            }
        } else if (ev.sym == ' ') {
            if (g_sel < n) {
                Item *it = store.findItem(g_rows[g_sel].id);
                if (it && g_rows[g_sel].has_children) { it->folded = !it->folded; store.markDirty(); rebuild_ui(); }
            }
        } else if (cmd_key(ev, 'h')) {
            g_screen = SC_ABOUT; rebuild_ui();
        }
        break;
    }
    case SC_DETAIL: {
        if (ev.sym == K_UP) { g_detail_field = (g_detail_field + 4) % 5; rebuild_ui(); }
        else if (ev.sym == K_DOWN) { g_detail_field = (g_detail_field + 1) % 5; rebuild_ui(); }
        else if (ev.sym == K_LEFT) detail_adjust(-1);
        else if (ev.sym == K_RIGHT || ev.sym == ' ') detail_adjust(+1);
        else if (ev.sym == K_ENTER || cmd_key(ev, 'e')) open_edit(g_detail_id, false);
        else if (ev.sym == K_ESC || ev.sym == K_BS) { g_screen = SC_LIST; rebuild_ui(); }
        else if (cmd_key(ev, 'd')) {
            if (delete_with_confirm(g_detail_id)) g_screen = SC_LIST;
            rebuild_ui();
        } else if (ev.sym == K_DEL) {
            store.deleteItemRecursive(g_detail_id);
            store.save();
            toast("已删除");
            g_screen = SC_LIST;
            rebuild_ui();
        }
        break;
    }
    case SC_EDIT: {
        if (g_edit_text_mode) {
            std::string &buf = (g_edit_field == 0) ? g_edit.title : g_edit.note;
            size_t maxb = (g_edit_field == 0) ? 96 : 360;
            int r = text_key(ev, buf, maxb);
            if (r == 2) { g_edit_text_mode = false; ime.clear(); }
            else if (r == 3) { g_edit_text_mode = false; }
            rebuild_ui();
            return;
        }
        if (ev.sym == K_UP) { g_edit_field = (g_edit_field + 4) % 5; rebuild_ui(); }
        else if (ev.sym == K_DOWN) { g_edit_field = (g_edit_field + 1) % 5; rebuild_ui(); }
        else if (ev.sym == K_LEFT) {
            if (g_edit_field >= 2) { cycle_field(g_edit, g_edit_field, -1); rebuild_ui(); }
        } else if (ev.sym == K_RIGHT || ev.sym == ' ') {
            if (g_edit_field >= 2) { cycle_field(g_edit, g_edit_field, +1); rebuild_ui(); }
        } else if (ev.sym == K_ENTER) {
            if (g_edit_field <= 1) {
                g_edit_text_mode = true;
                ime.clear();
                rebuild_ui();
            } else {
                cycle_field(g_edit, g_edit_field, +1);
                rebuild_ui();
            }
        } else if (ev.sym == K_ESC || ev.sym == K_BS) {
            save_edit_and_back();
        }
        break;
    }
    case SC_AI: {
        bool busy = (ai_state() == AI_BUSY) || g_ai_streaming;
        if (ev.sym == K_ESC) {
            if (busy) { ai_cancel(); toast("已取消"); }
            else ai_leave();
            rebuild_ui();
            break;
        }
        if (busy) break;
        /* scroll history with ; / . only while the draft is empty, so typing keeps working */
        if (g_ai_draft.empty() && ime.code.empty() && (ev.sym == ';' || ev.sym == '.')) {
            if (g_ai_scroll) lv_obj_scroll_by(g_ai_scroll, 0, ev.sym == ';' ? -22 : 22, LV_ANIM_OFF);
            break;
        }
        {
            int r = text_key(ev, g_ai_draft, 330);
            if (r == 2) { if (!g_ai_draft.empty()) { g_ai_draft.clear(); rebuild_ui(); } else ai_leave(); }
            else if (r == 3) { ai_send(); }
            else rebuild_ui();
        }
        break;
    }
    case SC_SETTINGS: {
        if (ev.sym == K_UP) { g_settings_sel = (g_settings_sel + 6) % 7; rebuild_ui(); }
        else if (ev.sym == K_DOWN) { g_settings_sel = (g_settings_sel + 1) % 7; rebuild_ui(); }
        else if (ev.sym == K_LEFT) settings_adjust(-1);
        else if (ev.sym == K_RIGHT) settings_adjust(+1);
        else if (ev.sym == K_ENTER || ev.sym == ' ') settings_enter();
        else if (ev.sym == K_ESC || ev.sym == K_BS) { g_screen = SC_HOME; rebuild_ui(); }
        break;
    }
    case SC_HOME: {
        if (ev.sym == K_LEFT || ev.sym == K_UP) { g_home_sel = (g_home_sel + 2) % 3; rebuild_ui(); }
        else if (ev.sym == K_RIGHT || ev.sym == K_DOWN) { g_home_sel = (g_home_sel + 1) % 3; rebuild_ui(); }
        else if (ev.sym == K_ENTER || ev.sym == ' ') {
            if (g_home_sel == 0) { g_screen = SC_LIST; rebuild_ui(); }
            else if (g_home_sel == 1) kb_open_list();
            else ai_enter_screen();
        } else if (cmd_key(ev, 't')) { g_screen = SC_LIST; rebuild_ui(); }
        else if (cmd_key(ev, 'k')) kb_open_list();
        else if (cmd_key(ev, 'a')) ai_enter_screen();
        else if (cmd_key(ev, 'n')) { g_sel = -1; open_edit(0, true); }
        else if (cmd_key(ev, 's')) { g_settings_sel = 0; g_screen = SC_SETTINGS; rebuild_ui(); }
        else if (cmd_key(ev, 'h')) { g_screen = SC_ABOUT; rebuild_ui(); }
        break;
    }
    case SC_KB: {
        int n = (int)g_kb_docs.size();
        if (ev.sym == K_UP) { if (g_kb_sel > 0) g_kb_sel--; rebuild_ui(); }
        else if (ev.sym == K_DOWN) { if (g_kb_sel < n - 1) g_kb_sel++; rebuild_ui(); }
        else if (ev.sym == K_ENTER) {
            if (g_kb_sel < n) kb_open_read(g_kb_docs[g_kb_sel].path);
        } else if (cmd_key(ev, 'e')) {
            if (g_kb_sel < n) kb_open_edit(g_kb_docs[g_kb_sel].path);
        } else if (cmd_key(ev, 'g')) {
            if (g_kb_sel < n) kb_open_graph(g_kb_sel);
        } else if (cmd_key(ev, 't')) {
            if (g_kb_sel < n) {
                bool en = !g_kb_docs[g_kb_sel].enabled;
                if (kb_set_enabled(g_kb_docs[g_kb_sel].path, en)) {
                    g_kb_docs[g_kb_sel].enabled = en;
                    toast(en ? "已启用，可被 AI 检索" : "已停用，不进入 AI 上下文");
                }
                rebuild_ui();
            }
        } else if (cmd_key(ev, 'd')) {
            if (g_kb_sel < n) {
                kb_delete_confirm(g_kb_docs[g_kb_sel].path);
                g_kb_sel = clamp_int(g_kb_sel, 0, std::max(0, (int)g_kb_docs.size() - 1));
                rebuild_ui();
            }
        } else if (cmd_key(ev, 'i')) {
            g_kb_imp_seen = kb_http_uploaded();
            g_screen = SC_KB_IMP;
            rebuild_ui();
        } else if (cmd_key(ev, 'n')) {
            open_input(IN_KB_TITLE, SC_KB);
        } else if (ev.sym == K_ESC || ev.sym == K_BS) {
            g_screen = SC_HOME; g_home_sel = 1; rebuild_ui();
        }
        break;
    }
    case SC_KB_READ: {
        if (ev.sym == K_UP || ev.sym == K_LEFT) { if (g_kb_page > 0) { g_kb_page--; rebuild_ui(); } }
        else if (ev.sym == K_DOWN || ev.sym == K_RIGHT) { if (g_kb_page + 1 < g_kb_pages) { g_kb_page++; rebuild_ui(); } }
        else if (ev.sym == K_ENTER || cmd_key(ev, 'e')) kb_open_edit(g_kb_cur);
        else if (cmd_key(ev, 'g')) {
            int fi = 0;
            for (int i = 0; i < (int)g_kb_docs.size(); i++) if (g_kb_docs[i].path == g_kb_cur) { fi = i; break; }
            kb_open_graph(fi);
        } else if (cmd_key(ev, 't')) {
            bool en = !kb_is_enabled(g_kb_cur);
            if (kb_set_enabled(g_kb_cur, en)) {
                kb_reload();
                toast(en ? "已启用，可被 AI 检索" : "已停用，不进入 AI 上下文");
                rebuild_ui();
            }
        } else if (cmd_key(ev, 'd')) {
            if (kb_delete_confirm(g_kb_cur)) {
                g_screen = SC_KB;
                rebuild_ui();
            }
        } else if (ev.sym == K_ESC || ev.sym == K_BS) {
            if (g_kb_back == SC_KB_GRAPH) {
                g_screen = SC_KB_GRAPH;
                rebuild_ui();
            } else {
                kb_reload();
                g_screen = SC_KB;
                rebuild_ui();
            }
        }
        break;
    }
    case SC_KB_GRAPH: {
        int nbn = (int)g_kg_nb.size();
        if (ev.sym == K_UP || ev.sym == K_LEFT) {
            if (g_kg_sel > 0) { g_kg_sel--; rebuild_ui(); }
        } else if (ev.sym == K_DOWN || ev.sym == K_RIGHT) {
            if (g_kg_sel < nbn - 1) { g_kg_sel++; rebuild_ui(); }
        } else if (ev.sym == K_TAB) {
            if (g_kg_sel < nbn) {
                int old = g_kg_focus;
                int nf = g_kg_nb[g_kg_sel];
                kg_set_center(nf, old);
                rebuild_ui();
            }
        } else if (ev.sym == K_ENTER) {
            if (g_kg_sel < nbn) kb_open_read(g_kb_docs[g_kg_nb[g_kg_sel]].path);
        } else if (ev.sym == K_ESC || ev.sym == K_BS) {
            if (g_kg_back == SC_KB_READ) {
                g_kb_back = SC_KB;      /* next Esc from the reader goes to the list */
                g_screen = SC_KB_READ;
            } else {
                g_screen = SC_KB;
            }
            rebuild_ui();
        }
        break;
    }
    case SC_KB_EDIT: {
        int r = text_key(ev, g_kb_edit_buf, KB_MAX_EDIT);
        if (r == 2) {
            kb_save_edit();
        } else if (r == 3) {
            if (g_kb_edit_buf.size() + 1 > KB_MAX_EDIT) toast("已达 8KB 编辑上限");
            else g_kb_edit_buf += "\n";
            rebuild_ui();
        } else {
            rebuild_ui();
        }
        break;
    }
    case SC_KB_IMP: {
        if (ev.sym == K_ESC || ev.sym == K_BS) {
            kb_reload();
            g_screen = SC_KB;
            rebuild_ui();
        }
        break;
    }
    case SC_AICFG: {
        if (ev.sym == K_UP) { g_aicfg_sel = (g_aicfg_sel + 2) % 3; rebuild_ui(); }
        else if (ev.sym == K_DOWN) { g_aicfg_sel = (g_aicfg_sel + 1) % 3; rebuild_ui(); }
        else if (ev.sym == K_ENTER || ev.sym == ' ') {
            if (g_aicfg_sel == 0) open_input(IN_AI_URL, SC_AICFG);
            else if (g_aicfg_sel == 1) open_input(IN_AI_MODEL, SC_AICFG);
            else open_input(IN_AI_KEY, SC_AICFG);
        } else if (ev.sym == K_ESC || ev.sym == K_BS) { g_screen = SC_SETTINGS; rebuild_ui(); }
        break;
    }
    case SC_INPUT: {
        int r = text_key(ev, g_input_buf, 220);
        if (r == 2) {
            ime.clear();
            g_screen = g_input_return;
            rebuild_ui();
        } else if (r == 3) {
            if (trim(g_input_buf).empty() && g_input_kind != IN_WIFI_PASS && g_input_kind != IN_AI_KEY) {
                toast("内容不能为空");
            } else {
                commit_input();
            }
        } else rebuild_ui();
        break;
    }
    case SC_ABOUT: {
        if (ev.sym == K_ESC || ev.sym == K_ENTER || ev.sym == K_BS) { g_screen = SC_HOME; rebuild_ui(); }
        break;
    }
    default: break;
    }
}

/* ============================== LVGL display glue ============================== */
/* One full-screen buffer: each LVGL refresh is pushed to the panel as a single
 * GRAM window update instead of a series of 20-line strips, so no tearing /
 * strip flicker while scrolling or animating. */
static uint8_t s_fb[240 * 135 * 2] __attribute__((aligned(4)));
static lv_display_t *s_lv_disp = NULL;

static void flush_done_cb(void) {
    if (s_lv_disp) lv_display_flush_ready(s_lv_disp);
}

/* Dev-only USB serial screenshot buffer: when non-NULL every flushed region is
 * mirrored here so the rendered frame can be dumped to a host as hex text. */
static uint16_t *s_shot = NULL;

static void lv_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    s_lv_disp = disp;
    if (s_shot) {
        int x1 = area->x1, y1 = area->y1;
        int w = area->x2 - x1 + 1, h = area->y2 - y1 + 1;
        if (x1 >= 0 && y1 >= 0 && x1 + w <= 240 && y1 + h <= 135) {
            for (int r = 0; r < h; r++)
                memcpy(s_shot + (size_t)(y1 + r) * 240 + x1, px_map + (size_t)r * w * 2, (size_t)w * 2);
        }
    }
    display_draw(area->x1, area->y1, area->x2 + 1, area->y2 + 1, (const uint16_t *)px_map, flush_done_cb);
}

/* ====================== USB serial diag console (dev helper) ======================
 * Line commands received on the USB-Serial-JTAG RX FIFO:
 *   k <sym> [mods]  inject a key event (sym is ASCII or K_* code, mods as kbd.h)
 *   shot            render the active screen into RAM and dump it as "#S yyy hhhhh..." hex lines
 *   state           log current UI state
 *   reboot          software reset
 */
static void diag_send_shot(void) {
    if (!s_shot) {
        s_shot = (uint16_t *)heap_caps_malloc(240 * 135 * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!s_shot) { printf("#ERR no_mem\n"); fflush(stdout); return; }
    }
    memset(s_shot, 0, 240 * 135 * 2);
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    static char line[8 + 240 * 4 + 2];
    static const char hex[] = "0123456789abcdef";
    printf("#SHOT 240 135\n");
    for (int y = 0; y < 135; y++) {
        int n = sprintf(line, "#S %03d ", y);
        for (int x = 0; x < 240; x++) {
            uint16_t v = s_shot[y * 240 + x];
            line[n++] = hex[(v >> 12) & 0xF];
            line[n++] = hex[(v >> 8) & 0xF];
            line[n++] = hex[(v >> 4) & 0xF];
            line[n++] = hex[v & 0xF];
        }
        line[n++] = '\n';
        line[n] = 0;
        fwrite(line, 1, n, stdout);
    }
    printf("#END\n");
    fflush(stdout);
    heap_caps_free(s_shot);
    s_shot = NULL;
}

/* --- serial KB upload: "kbput <bytes> <vault-rel-path>\n" + handshake + raw bytes --- */
static FILE *s_put_fp = NULL;
static long s_put_rem = 0, s_put_total = 0;
static std::string s_put_rel, s_put_tmp;

static void kb_serial_recv(void) {
    uint8_t buf[512];
    bool ok = true;
    long long deadline = now_ms() + 8000;
    while (s_put_rem > 0) {
        uint32_t n = usb_serial_jtag_ll_read_rxfifo(buf, (uint32_t)std::min<long>((long)sizeof buf, s_put_rem));
        if (n > 0) {
            if (fwrite(buf, 1, n, s_put_fp) != n) { ok = false; break; }
            s_put_rem -= (long)n;
            deadline = now_ms() + 8000;
            continue;
        }
        if (now_ms() > deadline) { ok = false; break; }
        vTaskDelay(1);
    }
    fclose(s_put_fp);
    s_put_fp = NULL;
    std::string full = kb_root() + "/" + s_put_rel;
    if (ok && s_put_rem == 0) {
        remove(full.c_str());
        if (rename(s_put_tmp.c_str(), full.c_str()) != 0) ok = false;
    }
    if (ok) {
        printf("#KBOK %ld %s\n", s_put_total, s_put_rel.c_str());
        kb_reload();
    } else {
        remove(s_put_tmp.c_str());
        printf("#KBERR recv_failed %s\n", s_put_rel.c_str());
    }
    fflush(stdout);
}

static void kb_serial_put_cmd(const char *args) {
    long size = 0; int off = 0;
    if (sscanf(args, "%ld %n", &size, &off) != 1 || size <= 0 || size > KB_MAX_FILE) {
        printf("#KBERR bad_size\n"); fflush(stdout); return;
    }
    std::string rel = kb_norm_rel(std::string(args + off));
    if (!kb_rel_ok(rel)) { printf("#KBERR bad_path\n"); fflush(stdout); return; }
    std::string full = kb_root() + "/" + rel;
    size_t oldsz = 0;
    FILE *of = fopen(full.c_str(), "rb");
    if (of) { fseek(of, 0, SEEK_END); long e = ftell(of); if (e > 0) oldsz = (size_t)e; fclose(of); }
    if (kb_total_bytes() - oldsz + (size_t)size > KB_MAX_TOTAL) {
        printf("#KBERR storage_full\n"); fflush(stdout); return;
    }
    size_t sl = full.rfind('/');
    if (sl != std::string::npos) mkdir_p(full.substr(0, sl));
    s_put_tmp = full + ".kbtmp";
    s_put_fp = fopen(s_put_tmp.c_str(), "wb");
    if (!s_put_fp) { printf("#KBERR open_failed\n"); fflush(stdout); return; }
    s_put_rel = rel;
    s_put_total = size;
    s_put_rem = size;
    printf("#KBRDY %ld %s\n", size, rel.c_str());
    fflush(stdout);
    kb_serial_recv();
}

static void diag_command(const char *cmd) {
    if (strcmp(cmd, "shot") == 0) {
        diag_send_shot();
    } else if (strcmp(cmd, "state") == 0) {
        ESP_LOGI(TAG, "diag: screen=%d sel=%d top=%d detail_field=%d edit_field=%d edit_text=%d settings_sel=%d home_sel=%d aicfg_sel=%d input_kind=%d kb_sel=%d kb_docs=%d kb_page=%d kb_pages=%d",
                 g_screen, g_sel, g_top, g_detail_field, g_edit_field, (int)g_edit_text_mode,
                 g_settings_sel, g_home_sel, g_aicfg_sel, g_input_kind, g_kb_sel, (int)g_kb_docs.size(), g_kb_page, g_kb_pages);
    } else if (strcmp(cmd, "mem") == 0) {
        printf("#MEM free=%lu min=%lu largest=%lu\n",
               (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
               (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
               (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        fflush(stdout);
    } else if (strcmp(cmd, "chat") == 0) {
        int n = (int)store.chat.size();
        printf("#CHAT %d\n", n);
        int from = n > 14 ? n - 14 : 0;
        for (int i = from; i < n; i++) {
            std::string c = store.chat[i].content;
            for (auto &ch : c) if (ch == '\n' || ch == '\r') ch = ' ';
            printf("#MSG %s %s\n", store.chat[i].role.c_str(), c.substr(0, 600).c_str());
        }
        printf("#CHATEND\n");
        fflush(stdout);
    } else if (strcmp(cmd, "rebuild") == 0) {
        rebuild_ui();
    } else if (strcmp(cmd, "kbdinfo") == 0) {
        kbd_dump_info();
    } else if (strcmp(cmd, "i2cscan") == 0) {
        kbd_i2c_scan();
    } else if (strcmp(cmd, "kblist") == 0) {
        auto docs = kb_list();
        printf("#KBSTART %d\n", (int)docs.size());
        for (auto &d : docs) printf("#KB %d %d %s | %s\n", (int)d.enabled, d.bytes, d.path.c_str(), d.title.c_str());
        printf("#KBEND\n");
        fflush(stdout);
    } else if (strncmp(cmd, "kbquery ", 8) == 0) {
        std::vector<std::string> used;
        bool found = false;
        std::string ctx = kb_build_context(cmd + 8, 3000, &used, &found);
        printf("#KBQ found=%d bytes=%d used=%d\n", (int)found, (int)ctx.size(), (int)used.size());
        for (auto &t : used) printf("#KBU %s\n", t.c_str());
        std::string one = replace_all(ctx, "\n", " | ");
        printf("#KBC %s\n", one.substr(0, 1200).c_str());
        fflush(stdout);
    } else if (strncmp(cmd, "aiask ", 6) == 0) {
        /* diag: send a question through the real AI path (same as typing + Enter) */
        if (g_screen != SC_AI) ai_enter_screen();
        g_ai_draft = cmd + 6;
        ai_send();
    } else if (strncmp(cmd, "kbput ", 6) == 0) {
        kb_serial_put_cmd(cmd + 6);
    } else if (strncmp(cmd, "k ", 2) == 0) {
        unsigned long sym = 0, mods = 0;
        if (sscanf(cmd + 2, "%li %li", (long *)&sym, (long *)&mods) >= 1) {
            KeyEvent ev; ev.sym = (uint16_t)sym; ev.mods = (uint8_t)mods;
            app_handle_key(ev);
        }
    }
}

static void diag_poll(void) {
    static char s_cmd_line[256];
    static int s_cmd_len = 0;
    uint8_t buf[64];
    uint32_t n;
    while ((n = usb_serial_jtag_ll_read_rxfifo(buf, sizeof buf)) > 0) {
        for (uint32_t i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\r' || c == '\n') {
                if (s_cmd_len > 0) {
                    s_cmd_line[s_cmd_len] = 0;
                    diag_command(s_cmd_line);
                    s_cmd_len = 0;
                }
            } else if (s_cmd_len < (int)sizeof(s_cmd_line) - 1) {
                s_cmd_line[s_cmd_len++] = c;
            }
        }
    }
}

static uint32_t tick_cb(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void update_stream_label() {
    if (!g_ai_stream_label || g_ai_msgs.empty()) return;
    const ChatMsg &m = g_ai_msgs.back();
    std::string text = "AI: " + m.content + (g_ai_blink_on ? "▌" : " ");
    lv_label_set_text(g_ai_stream_label, text.c_str());
    if (g_ai_scroll) {
        lv_obj_update_layout(g_ai_scroll);
        lv_obj_scroll_to_view(g_ai_stream_label, LV_ANIM_OFF);
    }
}

/* ============================== init / loop ============================== */
void app_init(void) {
#ifdef KB_BOARD_V11
    ESP_LOGI(TAG, "Bonsai GTD (Cardputer v1.1) starting");
#else
    ESP_LOGI(TAG, "Bonsai GTD ADV starting");
#endif

    display_init();
    kbd_init();
    bool ime_ok = ime.load();
    ESP_LOGI(TAG, "pinyin dict: %s", ime_ok ? "ok" : "FAILED");

    s_adc = NULL;
    adc_oneshot_unit_init_cfg_t u = {};
    u.unit_id = ADC_UNIT_1;
    if (adc_oneshot_new_unit(&u, &s_adc) == ESP_OK) {
        adc_oneshot_chan_cfg_t c = {};
        c.atten = ADC_ATTEN_DB_12;
        c.bitwidth = ADC_BITWIDTH_12;
        adc_oneshot_config_channel(s_adc, ADC_CHANNEL_9, &c);
    }

    /* LVGL */
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *disp = lv_display_create(240, 135);
    lv_display_set_flush_cb(disp, lv_flush_cb);
    lv_display_set_buffers(disp, s_fb, NULL, sizeof(s_fb), LV_DISPLAY_RENDER_MODE_PARTIAL);

    /* storage + settings */
    store.open("/data");
    g_theme = clamp_int(store.getSettingInt("theme", 0), 0, THEME_COUNT - 1);
    g_dark_mode = clamp_int(store.getSettingInt("dark", THEME_MODE_AUTO), 0, 2);
    g_font_idx = clamp_int(store.getSettingInt("font", 1), 0, 3);
    g_view_idx = store.getSettingInt("view", 0);
    if (store.getSetting("ime_mode", "en") == "py") ime.resetMode(Ime::PINYIN);
    g_scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(g_scr);
    lv_obj_set_style_bg_opa(g_scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(g_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_screen_load(g_scr);

    /* network */
    ai_net_init();
    ai_net_set_creds(store.getSetting("wifi_ssid", ""), store.getSetting("wifi_pass", ""));

    kb_reload();
    g_screen = SC_HOME;
    g_home_sel = 0;
    g_sel = 0; g_top = 0;
    rebuild_ui();

    /* boot self-test (visible on USB serial log) */
    {
        std::vector<std::string> cands;
        bool ok = ime.pinyin.lookup("zhengli", cands, 3);
        ESP_LOGI(TAG, "selftest: dict=%s lookup(zhengli)=%s first=%s", ime_ok ? "ok" : "FAIL", ok ? "ok" : "FAIL",
                 cands.empty() ? "-" : cands[0].c_str());
        ESP_LOGI(TAG, "selftest: items=%u views=%u chat=%u kb=%u heap_free=%lu heap_min=%lu",
                 (unsigned)store.items.size(), (unsigned)store.views.size(), (unsigned)store.chat.size(),
                 (unsigned)g_kb_docs.size(),
                 (unsigned long)esp_get_free_heap_size(), (unsigned long)esp_get_minimum_free_heap_size());
        if (store.getSetting("seeded_adv", "0") == "0") {
            store.setSetting("seeded_adv", "1");
            store.save();
        }
    }
}

void app_loop_once(void) {
    static long long last_poll = 0;
    static long long last_save = 0;
    static long long last_blink = 0;
    static int last_ai_state = AI_IDLE;
    static bool last_net = false;
    long long t = now_ms();

    diag_poll();
    kbd_poll();
    KeyEvent ev;
    while (kbd_next(&ev)) app_handle_key(ev);

    ai_net_poll();

    /* knowledge-base import server lives only while the import screen is open */
    if (g_screen == SC_KB_IMP) {
        static long long last_http_try = 0;
        if (!kb_http_running() && ai_net_connected() && !ai_net_ip().empty() && t - last_http_try > 1500) {
            last_http_try = t;
            kb_http_start(8080);
        }
        if (t - g_kb_imp_poll > 600) {
            g_kb_imp_poll = t;
            int up = kb_http_uploaded();
            if (up != g_kb_imp_seen) {
                g_kb_imp_seen = up;
                kb_reload();
                rebuild_ui();
            }
        }
    } else if (kb_http_running()) {
        kb_http_stop();
    }

    /* AI streaming + blink */
    int st = ai_state();
    if (g_screen == SC_AI && g_ai_streaming) {
        if (st == AI_BUSY) {
            std::string d;
            if (ai_take_delta(d)) {
                if (g_ai_msgs.empty() || g_ai_msgs.back().role != "assistant") {
                    ChatMsg am; am.role = "assistant"; g_ai_msgs.push_back(am);
                }
                g_ai_msgs.back().content += d;
                if (!g_ai_stream_label) rebuild_ui();
                else update_stream_label();
            }
        } else if (st == AI_DONE || st == AI_ERROR) {
            g_ai_streaming = false;
            ESP_LOGI(TAG, "ai finish st=%d len=%u", st,
                     (unsigned)(g_ai_msgs.empty() ? 0 : g_ai_msgs.back().content.size()));
            if (st == AI_DONE) {
                if (!g_ai_msgs.empty() && g_ai_msgs.back().role == "assistant")
                    store.addChat("assistant", g_ai_msgs.back().content);
                store.save();
            } else {
                if (!g_ai_msgs.empty() && g_ai_msgs.back().role == "assistant" && g_ai_msgs.back().content.empty())
                    g_ai_msgs.pop_back();
                ChatMsg em; em.role = "sys"; em.content = ai_error();
                g_ai_msgs.push_back(em);
            }
            g_ai_draft.clear();
            rebuild_ui();
        }
    }
    last_ai_state = st;

    /* blink cursor ~2Hz for edit/input/ai screens */
    if (t - last_blink >= 450) {
        last_blink = t;
        g_ai_blink_on = !g_ai_blink_on;
        if (g_screen == SC_AI && g_ai_streaming && g_ai_stream_label) update_stream_label();
        else if (g_blink_label) blink_apply();
    }

    /* toast expiry: rebuild footer */
    if (!g_toast.empty() && t >= g_toast_until && g_screen != SC_EDIT && g_screen != SC_AI) {
        g_toast.clear();
        rebuild_ui();
    }

    /* network state changes in settings screen (wifi … → ✓) */
    bool net = ai_net_connected();
    if (net != last_net && (g_screen == SC_SETTINGS || g_screen == SC_KB_IMP || g_screen == SC_HOME)) {
        last_net = net;
        rebuild_ui();
    }

    /* periodic save of dirty data */
    if (store.dirty && t - last_save > 2000) {
        last_save = t;
        store.save();
    }

    lv_timer_handler();
    vTaskDelay(pdMS_TO_TICKS(10));
}