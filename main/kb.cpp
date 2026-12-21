#include "kb.h"
#include "util.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

static std::string s_root = "/data/kb";

void kb_set_root(const std::string &root) {
    s_root = root;
    while (s_root.size() > 1 && s_root.back() == '/') s_root.pop_back();
}
const std::string &kb_root() { return s_root; }

/* ------------------------------ small helpers ------------------------------ */
static bool is_md_ext(const std::string &name) {
    std::string l = lower_ascii(name);
    return ends_with(l, ".md") || ends_with(l, ".markdown") || ends_with(l, ".txt");
}
static std::string stem_of(const std::string &name) {
    size_t dot = name.rfind('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}
static std::string parent_dir(const std::string &path) {
    size_t p = path.rfind('/');
    if (p == std::string::npos) return "";
    if (p == 0) return "/";
    return path.substr(0, p);
}
/* cut to at most maxc codepoints */
static std::string u8_cut(const std::string &s, size_t maxc) {
    size_t i = 0, n = 0;
    while (i < s.size() && n < maxc) { i = u8next(s, i); n++; }
    return s.substr(0, i);
}
/* cut so that result.size() <= maxb bytes (never splits a UTF-8 sequence) */
static std::string u8_cut_bytes(const std::string &s, size_t maxb) {
    if (s.size() <= maxb) return s;
    size_t i = 0;
    while (i < s.size()) {
        size_t nx = u8next(s, i);
        if (nx > maxb) break;
        i = nx;
    }
    return s.substr(0, i);
}

std::string kb_norm_rel(const std::string &rel) {
    std::string r = trim(rel);
    for (auto &c : r) if (c == '\\') c = '/';
    while (r.size() >= 2 && r[0] == '.' && r[1] == '/') r.erase(0, 2);
    while (!r.empty() && r[0] == '/') r.erase(0, 1);
    return r;
}

bool kb_rel_ok(const std::string &rel) {
    if (rel.empty() || rel.size() > 96) return false;
    if (!is_md_ext(rel)) return false;
    size_t i = 0;
    while (i <= rel.size()) {
        size_t j = rel.find('/', i);
        if (j == std::string::npos) j = rel.size();
        std::string seg = rel.substr(i, j - i);
        if (seg.empty() || seg == "." || seg == "..") return false;
        if (seg[0] == '.') return false;
        if (seg.size() > 56) return false;
        for (unsigned char c : seg) {
            if (c < 0x20 || c == 0x7F) return false;
            if (strchr(":*?\"<>|", (int)c)) return false;
        }
        if (j == rel.size()) break;
        i = j + 1;
    }
    return true;
}

/* ------------------------------ disabled list ------------------------------ */
static std::string disabled_path() {
    std::string p = parent_dir(s_root);
    if (p == "/") return "/kb_disabled.txt";
    if (p.empty()) return "kb_disabled.txt";
    return p + "/kb_disabled.txt";
}
static std::vector<std::string> disabled_load() {
    std::vector<std::string> out;
    std::string s = read_file(disabled_path());
    for (auto &l : split(s, '\n')) {
        std::string t = trim(l);
        if (!t.empty()) out.push_back(t);
    }
    return out;
}
static void disabled_store(const std::vector<std::string> &v) {
    std::string out;
    for (auto &n : v) out += n + "\n";
    write_file(disabled_path(), out);
}
bool kb_is_enabled(const std::string &rel) {
    auto off = disabled_load();
    return std::find(off.begin(), off.end(), rel) == off.end();
}
bool kb_set_enabled(const std::string &rel, bool enabled) {
    if (!kb_rel_ok(rel)) return false;
    auto off = disabled_load();
    off.erase(std::remove(off.begin(), off.end(), rel), off.end());
    if (!enabled) off.push_back(rel);
    disabled_store(off);
    return true;
}

/* ------------------------------ markdown helpers ------------------------------ */
static bool is_hr_line(const std::string &t) {
    if (t.size() < 3) return false;
    char c = t[0];
    if (c != '-' && c != '*' && c != '_') return false;
    int n = 0;
    for (char ch : t) {
        if (ch == c) n++;
        else if (ch != ' ' && ch != '\t') return false;
    }
    return n >= 3;
}
/* Returns the index of the first byte after the YAML front matter block (0 if none). */
static size_t frontmatter_end(const std::string &c) {
    size_t i = 0;
    if (c.size() >= 3 && (unsigned char)c[0] == 0xEF && (unsigned char)c[1] == 0xBB && (unsigned char)c[2] == 0xBF) i = 3;
    /* first line must be --- */
    size_t e = c.find('\n', i);
    if (e == std::string::npos) return 0;
    std::string first = trim(c.substr(i, e - i));
    if (first != "---") return 0;
    size_t pos = e + 1;
    while (pos < c.size()) {
        size_t ne = c.find('\n', pos);
        if (ne == std::string::npos) ne = c.size();
        std::string line = trim(c.substr(pos, ne - pos));
        if (line == "---" || line == "...") return ne < c.size() ? ne + 1 : c.size();
        pos = ne + 1;
    }
    return 0; /* unterminated: not front matter */
}

std::string md_title(const std::string &content, const std::string &fallback) {
    size_t start = frontmatter_end(content);
    /* front matter title: */
    if (start > 0) {
        std::string fm = content.substr(0, start);
        size_t p = 0;
        while (p < fm.size()) {
            size_t e = fm.find('\n', p);
            if (e == std::string::npos) e = fm.size();
            std::string line = trim(fm.substr(p, e - p));
            if (starts_with(line, "title:")) {
                std::string t = trim(line.substr(6));
                if (t.size() >= 2 && (t.front() == '"' || t.front() == '\'') && t.back() == t.front())
                    t = t.substr(1, t.size() - 2);
                t = trim(t);
                if (!t.empty()) return u8_cut(t, 48);
            }
            p = e + 1;
        }
    }
    size_t i = start;
    std::string first_plain;
    while (i < content.size()) {
        size_t e = content.find('\n', i);
        if (e == std::string::npos) e = content.size();
        std::string line = content.substr(i, e - i);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string t = trim(line);
        i = e + 1;
        if (t.empty()) continue;
        if (t[0] == '#') {
            size_t k = 0;
            while (k < t.size() && t[k] == '#') k++;
            if (k < t.size() && t[k] == ' ') {
                std::string h = trim(t.substr(k));
                while (!h.empty() && h.back() == '#') h.pop_back();
                h = trim(h);
                if (!h.empty()) return u8_cut(h, 48);
            }
        }
        if (first_plain.empty()) {
            /* skip pure code fences / rules as titles */
            if (!(t.size() >= 3 && (t.substr(0, 3) == "```" || t.substr(0, 3) == "~~~")) && !is_hr_line(t))
                first_plain = t;
        }
    }
    if (!first_plain.empty()) return u8_cut(first_plain, 32);
    return u8_cut(fallback, 48);
}

/* Convert one raw Markdown line into readable plain text (Obsidian flavour).
 * in_code / prev_blank carry state across lines. Returns true when out_line
 * should be emitted (an empty out_line means a paragraph break). */
static bool md_convert_line(const std::string &line0, bool &in_code, bool &prev_blank, std::string &out_line) {
    out_line.clear();
    std::string line = line0;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    /* Obsidian notes often carry NBSP / zero-width / BOM characters pasted from
     * the web; they have no glyph and would show as tofu boxes, so normalise. */
    line = replace_all(line, "\xC2\xA0", " ");          /* U+00A0 NBSP */
    line = replace_all(line, "\xE2\x80\x8B", "");       /* U+200B zero-width space */
    line = replace_all(line, "\xEF\xBB\xBF", "");       /* U+FEFF BOM */
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::string t = trim(line);
    if (starts_with(t, "```") || starts_with(t, "~~~")) { in_code = !in_code; return false; }
    if (in_code) {
        out_line = line;
        prev_blank = false;
        return true;
    }
    if (t.empty()) {
        if (!prev_blank) { prev_blank = true; return true; }
        return false;
    }
    if (is_hr_line(t)) return false;
    /* skip markdown table separator rows */
    {
        bool sep = t.find('-') != std::string::npos || t.find(':') != std::string::npos;
        for (char c : t) if (c != '|' && c != '-' && c != ':' && c != ' ') { sep = false; break; }
        if (sep && t.find('|') != std::string::npos) return false;
    }
    std::string l = line;
    /* heading */
    {
        size_t k = 0;
        while (k < l.size() && l[k] == ' ') k++;
        size_t h = k;
        while (h < l.size() && l[h] == '#') h++;
        if (h > k && h < l.size() && l[h] == ' ') {
            std::string body = trim(l.substr(h));
            while (!body.empty() && body.back() == '#') body.pop_back();
            l = trim(body);
        }
    }
    /* blockquote */
    {
        std::string tt = trim(l);
        while (!tt.empty() && tt[0] == '>') { tt = trim(tt.substr(1)); }
        /* Obsidian callout: [!NOTE] Title */
        if (!tt.empty() && tt[0] == '[') {
            size_t rb = tt.find(']');
            if (rb != std::string::npos && rb > 1 && tt[1] == '!') tt = trim(tt.substr(rb + 1));
        }
        l = tt;
    }
    /* lists */
    {
        size_t s = 0;
        while (s < l.size() && (l[s] == ' ' || l[s] == '\t')) s++;
        std::string rest = l.substr(s);
        if (rest.size() >= 6 && rest[0] == '-' && rest[1] == ' ' && rest[2] == '[' && rest[4] == ']' && rest[5] == ' ') {
            char mark = rest[3];
            l = std::string(mark == ' ' ? "□ " : "■ ") + rest.substr(6);
        } else if (rest.size() >= 2 && (rest[0] == '-' || rest[0] == '*' || rest[0] == '+') && rest[1] == ' ') {
            l = std::string("· ") + rest.substr(2);
        } else {
            l = rest;
        }
    }
    /* tables: drop pipes */
    if (l.find('|') != std::string::npos) {
        std::string r;
        for (char c : l) r += (c == '|') ? ' ' : c;
        l = trim(r);
    }
    /* embeds & images before links: ![[x]] / ![alt](url) */
    {
        std::string r;
        size_t p = 0;
        while (p < l.size()) {
            size_t a = l.find("![[", p);
            if (a != std::string::npos) {
                size_t b = l.find("]]", a + 3);
                if (b != std::string::npos) {
                    r += l.substr(p, a - p);
                    std::string name = l.substr(a + 3, b - a - 3);
                    size_t bar = name.find('|');
                    if (bar != std::string::npos) name = name.substr(bar + 1);
                    r += "[图:" + name + "]";
                    p = b + 2;
                    continue;
                }
            }
            a = l.find("![", p);
            if (a != std::string::npos) {
                size_t b = l.find("](", a + 2);
                size_t c = (b == std::string::npos) ? b : l.find(')', b + 2);
                if (c != std::string::npos) {
                    r += l.substr(p, a - p);
                    std::string alt = l.substr(a + 2, b - a - 2);
                    r += alt.empty() ? "[图]" : ("[图:" + alt + "]");
                    p = c + 1;
                    continue;
                }
            }
            r += l.substr(p);
            break;
        }
        l = r;
    }
    /* wikilinks [[target|alias]] / [[target]] */
    {
        std::string r;
        size_t p = 0;
        while (p < l.size()) {
            size_t a = l.find("[[", p);
            size_t b = (a == std::string::npos) ? a : l.find("]]", a + 2);
            if (a == std::string::npos || b == std::string::npos) { r += l.substr(p); break; }
            r += l.substr(p, a - p);
            std::string inner = l.substr(a + 2, b - a - 2);
            size_t bar = inner.find('|');
            if (bar != std::string::npos) inner = inner.substr(bar + 1);
            else {
                size_t hash = inner.find('#');
                if (hash != std::string::npos) inner = inner.substr(0, hash) + " " + inner.substr(hash + 1);
            }
            r += trim(inner);
            p = b + 2;
        }
        l = r;
    }
    /* markdown links [text](url) */
    {
        std::string r;
        size_t p = 0;
        while (p < l.size()) {
            size_t a = l.find('[', p);
            if (a == std::string::npos) { r += l.substr(p); break; }
            size_t b = l.find("]", a + 1);
            if (b == std::string::npos || b + 1 >= l.size() || l[b + 1] != '(') { r += l.substr(p, a + 1 - p); p = a + 1; continue; }
            size_t c = l.find(')', b + 2);
            if (c == std::string::npos) { r += l.substr(p, a + 1 - p); p = a + 1; continue; }
            r += l.substr(p, a - p);
            std::string text = l.substr(a + 1, b - a - 1);
            std::string url = l.substr(b + 2, c - b - 2);
            if (text.empty()) text = url;
            r += text;
            if (starts_with(url, "http") && !starts_with(text, "http")) r += " (" + url + ")";
            p = c + 1;
        }
        l = r;
    }
    /* emphasis / code markers */
    l = replace_all(l, "**", "");
    l = replace_all(l, "__", "");
    l = replace_all(l, "~~", "");
    l = replace_all(l, "==", "");
    l = replace_all(l, "`", "");
    l = trim(l);
    out_line = l;
    prev_blank = false;
    return true;
}

/* Obsidian markdown → readable plain text. */
std::string md_plain(const std::string &content) {
    std::string out;
    out.reserve(std::min<size_t>(content.size(), 8192));
    size_t start = frontmatter_end(content);
    bool in_code = false;
    bool prev_blank = true;
    size_t i = start;
    while (i < content.size()) {
        size_t e = content.find('\n', i);
        if (e == std::string::npos) e = content.size();
        std::string line = content.substr(i, e - i);
        i = e + 1;
        std::string l;
        if (md_convert_line(line, in_code, prev_blank, l)) {
            out += l;
            out += '\n';
        }
    }
    /* trim trailing blank lines */
    while (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

/* ------------------------------ scan / list ------------------------------ */
static void scan_dir(const std::string &relDir, int depth, const std::vector<std::string> &off, std::vector<KbDoc> &out) {
    if (depth > 5 || out.size() >= KB_MAX_DOCS) return;
    std::string abs = relDir.empty() ? s_root : s_root + "/" + relDir;
    for (auto &name : list_dir(abs)) {
        if (name.empty() || name[0] == '.') continue;
        std::string relp = relDir.empty() ? name : relDir + "/" + name;
        if (relp.size() > 96) continue;
        std::string full = s_root + "/" + relp;
        struct stat st;
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { scan_dir(relp, depth + 1, off, out); continue; }
        if (!is_md_ext(name)) continue;
        KbDoc d;
        d.path = relp;
        d.folder = relDir;
        d.bytes = (int)st.st_size;
        d.mtime = (long long)st.st_mtime;
        d.enabled = std::find(off.begin(), off.end(), relp) == off.end();
        std::string head;
        FILE *f = fopen(full.c_str(), "rb");
        if (f) {
            /* heap buffer: scan_dir() recurses and also runs on the httpd task with a small stack */
            std::string hb;
            hb.resize(1200);
            size_t n = fread(&hb[0], 1, hb.size(), f);
            fclose(f);
            hb.resize(n);
            head = hb;
        }
        d.title = md_title(head, stem_of(name));
        out.push_back(d);
        if (out.size() >= KB_MAX_DOCS) return;
    }
}

std::vector<KbDoc> kb_list() {
    std::vector<KbDoc> out;
    auto off = disabled_load();
    scan_dir("", 0, off, out);
    std::sort(out.begin(), out.end(), [](const KbDoc &a, const KbDoc &b) {
        if (a.folder != b.folder) return a.folder < b.folder;
        return a.title < b.title;
    });
    return out;
}

size_t kb_total_bytes() {
    size_t total = 0;
    for (auto &d : kb_list()) total += (size_t)d.bytes;
    return total;
}
int kb_enabled_count() {
    int n = 0;
    for (auto &d : kb_list()) if (d.enabled) n++;
    return n;
}

/* ------------------------------ read / write / delete ------------------------------ */
static std::string read_capped(const std::string &path, size_t cap, bool *ok) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { if (ok) *ok = false; return ""; }
    std::string out;
    struct stat st;
    if (stat(path.c_str(), &st) == 0 && st.st_size > 0) {
        size_t want = std::min((size_t)st.st_size, cap);
        /* exact reserve: avoids 2x growth temporarily needing twice the note size */
        out.reserve(want);
    }
    char buf[2048];
    size_t n;
    while (out.size() < cap && (n = fread(buf, 1, std::min(sizeof buf, cap - out.size()), f)) > 0) out.append(buf, n);
    fclose(f);
    if (ok) *ok = true;
    return out;
}

bool kb_read(const std::string &rel, std::string &out) {
    if (!kb_rel_ok(rel)) return false;
    bool ok = false;
    out = read_capped(s_root + "/" + rel, 65536, &ok);
    return ok;
}

long kb_file_size(const std::string &rel) {
    if (!kb_rel_ok(rel)) return -1;
    struct stat st;
    if (stat((s_root + "/" + rel).c_str(), &st) != 0) return -1;
    return (long)st.st_size;
}

/* Stream a note line by line: strips UTF-8 BOM + YAML front matter and runs
 * the same Markdown -> plain conversion as md_plain(), without ever holding
 * the whole note in RAM.  cb(line) is called per converted line (empty line =
 * paragraph break); return false from cb to stop early. */
template <typename F>
static bool stream_note_lines(const std::string &rel, F cb) {
    if (!kb_rel_ok(rel)) return false;
    FILE *f = fopen((s_root + "/" + rel).c_str(), "rb");
    if (!f) return false;
    bool in_code = false, prev_blank = true;
    int fm_state = 0;        /* 0 = before first line, 1 = inside frontmatter, 2 = body */
    bool first_line = true;
    bool stop = false;
    auto process_line = [&](std::string line) {
        if (stop) return;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first_line) {
            first_line = false;
            if (line.size() >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
                line.erase(0, 3);
            if (trim(line) == "---") { fm_state = 1; return; }
            fm_state = 2;
        }
        if (fm_state == 1) {
            std::string t = trim(line);
            if (t == "---" || t == "...") fm_state = 2;
            return;
        }
        std::string l;
        if (md_convert_line(line, in_code, prev_blank, l)) {
            if (!cb(l)) stop = true;
        }
    };
    char buf[512];
    std::string pending;
    while (!stop && fgets(buf, sizeof buf, f)) {
        pending += buf;
        if (!pending.empty() && pending.back() == '\n') {
            pending.pop_back();
            process_line(std::move(pending));
            pending.clear();
        } else if (pending.size() > 4000) {
            /* very long single line: flush a chunk to keep RAM small */
            process_line(std::move(pending));
            pending.clear();
        }
    }
    if (!stop && !pending.empty()) process_line(std::move(pending));
    fclose(f);
    return true;
}

/* Streaming reader: convert a note into wrapped display lines (same Markdown
 * rules as md_plain) without ever holding the whole note in RAM.  Lines wider
 * than ~200px are hard-wrapped.  Counts every display line and appends the
 * lines in [first, first+count) to *out.  Returns the total display line count. */
int kb_stream_lines(const std::string &rel, int first, int count, std::vector<std::string> *out, int px) {
    if (out) out->clear();
    if (px < 8) px = 8;
    if (px > 20) px = 20;
    int total = 0;
    stream_note_lines(rel, [&](const std::string &text) -> bool {
        if (text.empty()) return true;
        const int kMaxW = 208;                  /* px, conservative vs 224 label width */
        const int kCjkW = px;                   /* full-width glyph incl. emoji */
        const int kAscW = px / 2 + 1;           /* ASCII/Latin half-width */
        std::string cur;
        int w = 0;
        size_t i = 0;
        while (i < text.size()) {
            size_t n = u8next(text, i);
            int cw = (n - i == 1) ? kAscW : kCjkW;
            if (!cur.empty() && w + cw > kMaxW) {
                if (out && total >= first && total < first + count) out->push_back(cur);
                total++;
                cur.clear();
                w = 0;
            }
            cur.append(text, i, n - i);
            w += cw;
            i = n;
        }
        if (!cur.empty()) {
            if (out && total >= first && total < first + count) out->push_back(cur);
            total++;
        }
        return true;
    });
    return total;
}

bool kb_write(const std::string &rel, const std::string &content, std::string *err) {
    if (!kb_rel_ok(rel)) { if (err) *err = "非法路径"; return false; }
    if (content.size() > KB_MAX_FILE) { if (err) *err = "笔记过大"; return false; }
    std::string full = s_root + "/" + rel;
    /* total size check (allow overwrite of existing file) */
    size_t oldsz = 0;
    struct stat st;
    if (stat(full.c_str(), &st) == 0) oldsz = (size_t)st.st_size;
    if (kb_total_bytes() - oldsz + content.size() > KB_MAX_TOTAL) { if (err) *err = "知识库空间已满"; return false; }
    std::string dir = parent_dir(full);
    if (!dir.empty()) mkdir_p(dir);
    std::string tmp = full + ".kbtmp";
    if (!write_file(tmp, content)) { if (err) *err = "写入失败"; return false; }
    remove(full.c_str());
    if (rename(tmp.c_str(), full.c_str()) != 0) {
        /* FAT rename can fail; fall back to direct write */
        remove(tmp.c_str());
        if (!write_file(full, content)) { if (err) *err = "写入失败"; return false; }
    }
    return true;
}

bool kb_delete(const std::string &rel) {
    if (!kb_rel_ok(rel)) return false;
    bool ok = remove((s_root + "/" + rel).c_str()) == 0;
    if (kb_is_enabled(rel) == false) {
        auto off = disabled_load();
        off.erase(std::remove(off.begin(), off.end(), rel), off.end());
        disabled_store(off);
    }
    return ok;
}

std::string kb_new_note(const std::string &title) {
    std::string base = trim(title);
    std::string clean;
    for (size_t i = 0; i < base.size();) {
        size_t n = u8next(base, i);
        std::string ch = base.substr(i, n - i);
        i = n;
        if (ch.size() == 1 && (ch[0] == '/' || ch[0] == '\\' || strchr(":*?\"<>|", ch[0]))) ch = " ";
        clean += ch;
    }
    clean = trim(clean);
    clean = u8_cut(clean, 28);
    if (clean.empty()) clean = "新笔记";
    std::string rel;
    for (int k = 1; k < 100; k++) {
        rel = clean + (k == 1 ? "" : "-" + std::to_string(k)) + ".md";
        if (!file_exists(s_root + "/" + rel)) break;
    }
    std::string body = "# " + clean + "\n\n";
    if (!kb_write(rel, body)) return "";
    return rel;
}

/* ------------------------------ RAG retrieval ------------------------------ */
struct Term { std::string s; float w; };
struct Cand { float score; int doc; std::string text; };

static bool is_cjk(uint32_t cp) {
    return (cp >= 0x4E00 && cp <= 0x9FFF) || (cp >= 0x3400 && cp <= 0x4DBF) || (cp >= 0xF900 && cp <= 0xFAFF);
}
static bool ascii_alnum(unsigned char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

static std::string lower_u8(const std::string &s) {
    std::string o = s;
    for (auto &c : o) if ((unsigned char)c < 128 && c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return o;
}

static const char *kStopChars = "的了是在有和与及就都而着吗呢吧啊我你他她它这那哪个一些什么怎如何请帮可以能否想要关于以及如果因为所以把被给对从到让为不没有会要能上下里中时";

static std::vector<Term> query_terms(const std::string &q) {
    std::vector<Term> out;
    auto add = [&](const std::string &t, float w) {
        if (t.empty() || out.size() >= 28) return;
        for (auto &x : out) if (x.s == t) { if (w > x.w) x.w = w; return; }
        out.push_back({t, w});
    };
    static const char *stopw[] = {"the","and","for","are","was","were","with","that","this","from","what","how","why","who","when","where","which","does","did","can","could","would","should","you","your","please","tell","about","have","has","not","but","its","it's","is","are","to","of","in","on","at","by","do","my","me","i","a","an"};
    size_t i = 0;
    while (i < q.size()) {
        unsigned char c = (unsigned char)q[i];
        if (c < 128 && ascii_alnum(c)) {
            std::string w;
            while (i < q.size() && (unsigned char)q[i] < 128 && ascii_alnum((unsigned char)q[i])) {
                char ch = (char)q[i++];
                if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
                w.push_back(ch);
            }
            if (w.size() >= 2) {
                bool stop = false;
                for (auto sw : stopw) if (w == sw) { stop = true; break; }
                if (!stop) add(w, 1.0f + 0.12f * (float)std::min<size_t>(w.size(), 10));
            }
            continue;
        }
        uint32_t cp = u8cp(q, i, &i);
        if (is_cjk(cp)) {
            /* gather a run of CJK code points */
            std::vector<uint32_t> run;
            run.push_back(cp);
            while (i < q.size()) {
                size_t j = i;
                uint32_t c2 = u8cp(q, j, &j);
                if (!is_cjk(c2)) break;
                run.push_back(c2);
                i = j;
            }
            if (run.size() == 1) {
                add(u8enc(run[0]), 0.4f);
            } else {
                for (size_t k = 0; k + 1 < run.size(); k++) {
                    /* skip bigrams made only of stop characters */
                    bool s0 = strstr(kStopChars, u8enc(run[k]).c_str()) != nullptr;
                    bool s1 = strstr(kStopChars, u8enc(run[k + 1]).c_str()) != nullptr;
                    if (s0 && s1) continue;
                    std::string bg = u8enc(run[k]) + u8enc(run[k + 1]);
                    add(bg, 1.0f);
                }
            }
            continue;
        }
        /* other punctuation / symbols: skipped */
    }
    return out;
}

static int find_ci(const std::string &hay, const std::string &needle, size_t from) {
    if (needle.empty() || hay.size() < needle.size()) return -1;
    size_t n = needle.size();
    for (size_t i = from; i + n <= hay.size(); i++) {
        bool eq = true;
        for (size_t j = 0; j < n; j++) {
            unsigned char a = (unsigned char)hay[i + j];
            unsigned char b = (unsigned char)needle[j];
            if (a < 128 && b < 128) {
                if (a >= 'A' && a <= 'Z') a = (unsigned char)(a - 'A' + 'a');
                if (a != b) { eq = false; break; }
            } else if (a != b) { eq = false; break; }
        }
        if (eq) return (int)i;
    }
    return -1;
}
static int count_ci(const std::string &hay, const std::string &needle) {
    int c = 0;
    size_t pos = 0;
    while (c < 40) {
        int p = find_ci(hay, needle, pos);
        if (p < 0) break;
        c++;
        pos = (size_t)p + needle.size();
    }
    return c;
}

static float score_terms(const std::string &piece, const std::vector<Term> &terms) {
    float sc = 0;
    for (auto &tm : terms) {
        int tf = count_ci(piece, tm.s);
        if (tf > 0) sc += tm.w * (1.0f + logf((float)tf + 1.0f));
    }
    return sc;
}

std::string kb_build_context(const std::string &query, size_t maxBytes,
                             std::vector<std::string> *used_titles, bool *found) {
    if (used_titles) used_titles->clear();
    if (found) *found = false;
    auto docs = kb_list();
    /* Compact disabled docs out in place instead of copying into a second
     * vector: a full copy of 134 KbDoc (96 B each + strings) doubled the peak
     * heap and could fail right after an HTTPS request fragmented the heap. */
    {
        size_t w = 0;
        for (size_t i = 0; i < docs.size(); i++) {
            if (!docs[i].enabled) continue;
            if (w != i) docs[w] = std::move(docs[i]);
            w++;
        }
        docs.resize(w);
    }
    auto &en = docs;
    if (en.empty()) return "";

    /* catalog of enabled titles */
    std::string cat;
    size_t cat_lim = 420;
    for (size_t i = 0; i < en.size(); i++) {
        std::string piece = (i ? "、" : "") + en[i].title;
        if (cat.size() + piece.size() + 16 > cat_lim) {
            cat += "…等" + std::to_string(en.size()) + "篇";
            break;
        }
        cat += piece;
    }
    std::string head = "\n\n【知识库（Obsidian 笔记）】\n知识库目录（已启用 " + std::to_string(en.size()) + " 篇）：" + cat + "\n";

    auto terms = query_terms(query);
    std::vector<Cand> top;
    const size_t kKeep = 28;
    const int kMaxPerDoc = 2;

    if (!terms.empty()) {
        auto consider = [&](int di, const std::string &piece, float tboost) {
            float sc = score_terms(piece, terms);
            if (sc <= 0) return;
            sc += tboost;
            Cand c;
            c.score = sc;
            c.doc = di;
            c.text = piece;
            if (top.size() < kKeep) top.push_back(std::move(c));
            else {
                size_t mi = 0;
                for (size_t k = 1; k < top.size(); k++) if (top[k].score < top[mi].score) mi = k;
                if (sc > top[mi].score) top[mi] = std::move(c);
            }
        };
        for (size_t di = 0; di < en.size(); di++) {
            /* Stream the note and score ~560B plain-text chunks as they are
             * produced: a whole note never has to live in RAM. */
            std::string title_l = lower_u8(en[di].title + " " + en[di].path);
            float tboost = 0;
            for (auto &tm : terms) if (count_ci(title_l, tm.s) > 0) tboost += 2.5f * tm.w;
            std::string acc;
            stream_note_lines(en[di].path, [&](const std::string &line) -> bool {
                if (line.empty()) {
                    if (!acc.empty() && acc.back() != '\n') acc += '\n';
                } else {
                    acc += line;
                    acc += '\n';
                }
                while (acc.size() >= 560) {
                    size_t cut = acc.rfind('\n', 560);
                    if (cut == std::string::npos || cut < 160) {
                        cut = 560;
                        while (cut > 0 && ((unsigned char)acc[cut] & 0xC0) == 0x80) cut--;
                    } else {
                        cut += 1;
                    }
                    if (cut == 0) break;
                    std::string piece = acc.substr(0, cut);
                    acc.erase(0, cut);
                    consider((int)di, piece, tboost);
                }
                return true;
            });
            if (!acc.empty()) consider((int)di, acc, tboost);
        }
    }
    std::sort(top.begin(), top.end(), [](const Cand &a, const Cand &b) { return a.score > b.score; });

    std::string blocks;
    size_t used_bytes = head.size() + 220; /* account for grounding rules below */
    int chosen = 0;
    int per_doc[KB_MAX_DOCS];
    for (int k = 0; k < KB_MAX_DOCS; k++) per_doc[k] = 0;
    for (auto &c : top) {
        if (chosen >= 4) break;
        if (c.doc >= (int)en.size()) continue;
        if (per_doc[c.doc] >= kMaxPerDoc) continue;
        std::string piece = trim(c.text);
        if (piece.empty()) continue;
        std::string header = "\n（片段 " + std::to_string(chosen + 1) + " · 来源：" + en[c.doc].title + "）\n";
        size_t room = maxBytes > used_bytes + header.size() ? maxBytes - used_bytes - header.size() : 0;
        if (room < 80) break;
        if (piece.size() + 1 > room) piece = u8_cut_bytes(piece, room - 1);
        blocks += header;
        blocks += piece;
        blocks += "\n";
        used_bytes += header.size() + piece.size() + 1;
        per_doc[c.doc]++;
        chosen++;
        if (used_titles && std::find(used_titles->begin(), used_titles->end(), en[c.doc].title) == used_titles->end())
            used_titles->push_back(en[c.doc].title);
    }

    if (chosen > 0 && found) *found = true;
    std::string out = head;
    out += "以下是与问题最相关的笔记片段。回答用户关于笔记/知识库的问题时，必须优先且严格依据这些片段；片段里没有的信息要直接说“知识库中没有找到相关内容”，不要编造。引用时在句末用（来源：笔记标题）标注。\n";
    if (chosen > 0) out += blocks;
    else out += "（未检索到与问题直接相关的片段，以上仅为知识库目录。）\n";
    if (out.size() > maxBytes) out = u8_cut_bytes(out, maxBytes);
    return out;
}

/* ------------------------------ knowledge graph ------------------------------ */

/* Collect the raw contents of every [[...]] / ![[...]] occurrence in one note.
 * Reads the file in small chunks so a 48 KB note never has to sit in RAM. */
static void scan_note_links(const std::string &full, std::vector<std::string> &out) {
    FILE *f = fopen(full.c_str(), "rb");
    if (!f) return;
    std::string acc;
    acc.reserve(300);
    char buf[512];
    bool in = false;
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) {
        acc.append(buf, got);
        size_t i = 0;
        for (;;) {
            if (!in) {
                size_t p = acc.find("[[", i);
                if (p == std::string::npos) {
                    /* keep a trailing '[' — its partner may be in the next chunk */
                    if (!acc.empty()) acc.erase(0, acc.size() - 1);
                    break;
                }
                i = p + 2;
                in = true;
            } else {
                size_t p = acc.find("]]", i);
                if (p == std::string::npos) {
                    if (acc.size() - i > 160) { in = false; i = acc.size(); }
                    else acc.erase(0, i);          /* keep the partial link for the next chunk */
                    break;
                }
                if (p - i <= 160 && out.size() < 2000) out.push_back(acc.substr(i, p - i));
                i = p + 2;
                in = false;
            }
        }
    }
    fclose(f);
}

/* [[target|alias]] / [[target#heading]] / [[folder/target.md]] -> "target" form. */
static std::string link_target_norm(const std::string &raw) {
    std::string s = raw;
    size_t bar = s.find('|');
    if (bar != std::string::npos) s = s.substr(0, bar);
    size_t hash = s.find('#');
    if (hash != std::string::npos) s = s.substr(0, hash);
    s = trim(s);
    while (starts_with(s, "./")) s = s.substr(2);
    while (!s.empty() && (s[0] == '/' || s[0] == '\\')) s.erase(0, 1);
    s = replace_all(s, "\\", "/");
    s = lower_ascii(s);
    if (ends_with(s, ".markdown")) s = s.substr(0, s.size() - 9);
    else if (ends_with(s, ".md")) s = s.substr(0, s.size() - 3);
    return s;
}

static std::string strip_md_ext_lower(const std::string &p) {
    std::string s = lower_ascii(p);
    if (ends_with(s, ".markdown")) s = s.substr(0, s.size() - 9);
    else if (ends_with(s, ".md")) s = s.substr(0, s.size() - 3);
    else if (ends_with(s, ".txt")) s = s.substr(0, s.size() - 4);
    return s;
}

int kb_graph_build(const std::vector<KbDoc> &docs, std::vector<KbEdge> *edges,
                   std::vector<int> *degree, int *unresolved) {
    if (edges) edges->clear();
    if (degree) degree->assign(docs.size(), 0);
    if (unresolved) *unresolved = 0;
    int n = (int)docs.size();
    if (n <= 0) return 0;

    /* pre-computed lookup keys per doc (heap vectors: ~300 docs max) */
    std::vector<std::string> pno(n), stem(n), titl(n);
    for (int i = 0; i < n; i++) {
        pno[i] = strip_md_ext_lower(docs[i].path);
        size_t sl = pno[i].rfind('/');
        std::string fn = sl == std::string::npos ? pno[i] : pno[i].substr(sl + 1);
        stem[i] = fn;
        titl[i] = trim(lower_ascii(docs[i].title));
    }

    static const char *kAtt[] = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".pdf",
                                 ".bmp", ".mp3", ".mp4", ".wav", ".m4a", ".canvas", ".zip"};
    std::vector<KbEdge> out;
    std::vector<std::string> raw;
    int unres = 0;
    for (int from = 0; from < n; from++) {
        raw.clear();
        scan_note_links(s_root + "/" + docs[from].path, raw);
        for (auto &r : raw) {
            std::string t = link_target_norm(r);
            if (t.empty()) continue;
            bool att = false;
            for (size_t k = 0; k < sizeof(kAtt) / sizeof(kAtt[0]); k++)
                if (ends_with(t, kAtt[k])) { att = true; break; }
            if (att) continue;
            int to = -1;
            for (int j = 0; j < n && to < 0; j++) if (pno[j] == t) to = j;
            if (to < 0 && t.find('/') == std::string::npos)
                for (int j = 0; j < n && to < 0; j++) if (stem[j] == t) to = j;
            if (to < 0)
                for (int j = 0; j < n && to < 0; j++) if (!titl[j].empty() && titl[j] == t) to = j;
            if (to < 0) {
                std::string suf = "/" + t;
                for (int j = 0; j < n && to < 0; j++) if (ends_with(pno[j], suf)) to = j;
            }
            if (to < 0) { unres++; continue; }
            if (to == from) continue;
            bool dup = false;
            for (auto &e : out) if (e.from == from && e.to == to) { dup = true; break; }
            if (dup) continue;
            if ((int)out.size() >= KB_MAX_EDGES) break;
            KbEdge e; e.from = from; e.to = to;
            out.push_back(e);
        }
        if ((int)out.size() >= KB_MAX_EDGES) break;
    }
    if (degree) {
        for (auto &e : out) { (*degree)[e.from]++; (*degree)[e.to]++; }
    }
    if (unresolved) *unresolved = unres;
    if (edges) *edges = out;
    return (int)out.size();
}