#include "util.h"
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <dirent.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <algorithm>

size_t u8len(const std::string &s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i++) if (((unsigned char)s[i] & 0xC0) != 0x80) n++;
    return n;
}

size_t u8next(const std::string &s, size_t i) {
    if (i >= s.size()) return s.size();
    i++;
    while (i < s.size() && (((unsigned char)s[i]) & 0xC0) == 0x80) i++;
    return i;
}

size_t u8prev(const std::string &s, size_t i) {
    if (i == 0) return 0;
    i--;
    while (i > 0 && (((unsigned char)s[i]) & 0xC0) == 0x80) i--;
    return i;
}

uint32_t u8cp(const std::string &s, size_t i, size_t *next) {
    if (i >= s.size()) { if (next) *next = s.size(); return 0; }
    unsigned char c = (unsigned char)s[i];
    uint32_t cp = 0;
    size_t len = 1;
    if (c < 0x80) { cp = c; len = 1; }
    else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
    else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
    else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
    else { cp = c; len = 1; }
    for (size_t k = 1; k < len && i + k < s.size(); k++) {
        unsigned char cc = (unsigned char)s[i + k];
        if ((cc & 0xC0) == 0x80) cp = (cp << 6) | (cc & 0x3F);
        else { len = k; break; }
    }
    if (next) *next = i + len;
    return cp;
}

std::string u8enc(uint32_t cp) {
    std::string o;
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) {
        o += (char)(0xC0 | (cp >> 6));
        o += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        o += (char)(0xE0 | (cp >> 12));
        o += (char)(0x80 | ((cp >> 6) & 0x3F));
        o += (char)(0x80 | (cp & 0x3F));
    } else {
        o += (char)(0xF0 | (cp >> 18));
        o += (char)(0x80 | ((cp >> 12) & 0x3F));
        o += (char)(0x80 | ((cp >> 6) & 0x3F));
        o += (char)(0x80 | (cp & 0x3F));
    }
    return o;
}

std::string u8_insert(const std::string &s, size_t pos, const std::string &ins) {
    if (pos > s.size()) pos = s.size();
    return s.substr(0, pos) + ins + s.substr(pos);
}

size_t u8_backspace(std::string &s, size_t pos, size_t *removed_start) {
    if (pos == 0) return 0;
    size_t p = u8prev(s, pos);
    if (removed_start) *removed_start = p;
    s.erase(p, pos - p);
    return p;
}

size_t u8_delete(std::string &s, size_t pos) {
    if (pos >= s.size()) return pos;
    size_t n = u8next(s, pos);
    s.erase(pos, n - pos);
    return pos;
}

std::string u8_sub(const std::string &s, size_t b0, size_t b1) {
    if (b0 > s.size()) b0 = s.size();
    if (b1 > s.size()) b1 = s.size();
    if (b1 < b0) b1 = b0;
    return s.substr(b0, b1 - b0);
}

bool starts_with(const std::string &s, const std::string &p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}
bool ends_with(const std::string &s, const std::string &suf) {
    return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0;
}
std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}
std::string lower_ascii(const std::string &s) {
    std::string o = s;
    for (auto &c : o) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return o;
}
std::vector<std::string> split(const std::string &s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    return out;
}
std::string replace_all(std::string s, const std::string &from, const std::string &to) {
    if (from.empty()) return s;
    size_t p = 0;
    while ((p = s.find(from, p)) != std::string::npos) {
        s.replace(p, from.size(), to);
        p += to.size();
    }
    return s;
}
std::string simple_hash_hex(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    char b[16];
    snprintf(b, sizeof b, "%08x", (unsigned)h);
    return b;
}

std::string read_file(const std::string &path, bool *ok) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { if (ok) *ok = false; return ""; }
    std::string out;
    /* keep this buffer small: read_file() is also called from tasks with modest stacks (httpd, AI worker) */
    char buf[2048];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    if (ok) *ok = true;
    return out;
}
bool write_file(const std::string &path, const std::string &data) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) return false;
    size_t w = fwrite(data.data(), 1, data.size(), f);
    fclose(f);
    return w == data.size();
}
bool mkdir_p(const std::string &path) {
    if (path.empty()) return false;
    std::string cur;
    size_t i = 0;
    if (path[0] == '/') { cur = "/"; i = 1; }
    while (i <= path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        if (j > i) {
            if (!cur.empty() && cur.back() != '/') cur += '/';
            cur += path.substr(i, j - i);
            mkdir(cur.c_str(), 0755);
        }
        i = j + 1;
    }
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
std::vector<std::string> list_dir(const std::string &dir) {
    std::vector<std::string> out;
    DIR *d = opendir(dir.c_str());
    if (!d) return out;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        out.push_back(de->d_name);
    }
    closedir(d);
    std::sort(out.begin(), out.end());
    return out;
}
bool file_exists(const std::string &path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}
long long file_mtime(const std::string &path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return 0;
    return (long long)st.st_mtime;
}

long long now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
long long now_unix() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (long long)tv.tv_sec;
}
std::string today_ymd() {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    char b[48];
    snprintf(b, sizeof b, "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    return b;
}
std::string clock_hhmm() {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    char b[32];
    snprintf(b, sizeof b, "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    return b;
}
bool valid_ymd(const std::string &s) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (size_t i = 0; i < s.size(); i++) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
    }
    int m = atoi(s.substr(5, 2).c_str()), d = atoi(s.substr(8, 2).c_str());
    if (m < 1 || m > 12 || d < 1 || d > 31) return false;
    return true;
}
static time_t ymd_to_time_t(const std::string &ymd) {
    struct tm tmv;
    memset(&tmv, 0, sizeof tmv);
    tmv.tm_year = atoi(ymd.substr(0, 4).c_str()) - 1900;
    tmv.tm_mon = atoi(ymd.substr(5, 2).c_str()) - 1;
    tmv.tm_mday = atoi(ymd.substr(8, 2).c_str());
    tmv.tm_hour = 12;
    tmv.tm_isdst = -1;
    return mktime(&tmv);
}
std::string ymd_add_days(const std::string &ymd, int days) {
    if (!valid_ymd(ymd)) return ymd;
    time_t t = ymd_to_time_t(ymd) + (time_t)days * 86400;
    struct tm tmv;
    localtime_r(&t, &tmv);
    char b[48];
    snprintf(b, sizeof b, "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    return b;
}
int ymd_diff_from_today(const std::string &ymd) {
    if (!valid_ymd(ymd)) return 100000;
    time_t a = ymd_to_time_t(today_ymd());
    time_t b = ymd_to_time_t(ymd);
    return (int)((b - a) / 86400);
}
std::string ymd_short(const std::string &ymd) {
    if (ymd.size() >= 10) return ymd.substr(5, 5);
    return ymd;
}