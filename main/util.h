#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

/* ---------- UTF-8 helpers ---------- */
size_t u8len(const std::string &s);
size_t u8next(const std::string &s, size_t i);
size_t u8prev(const std::string &s, size_t i);
uint32_t u8cp(const std::string &s, size_t i, size_t *next = nullptr);
std::string u8enc(uint32_t cp);
std::string u8_insert(const std::string &s, size_t pos, const std::string &ins);
size_t u8_backspace(std::string &s, size_t pos, size_t *removed_start = nullptr);
size_t u8_delete(std::string &s, size_t pos);
std::string u8_sub(const std::string &s, size_t b0, size_t b1);

/* ---------- string helpers ---------- */
bool starts_with(const std::string &s, const std::string &p);
bool ends_with(const std::string &s, const std::string &suf);
std::string trim(const std::string &s);
std::string lower_ascii(const std::string &s);
std::vector<std::string> split(const std::string &s, char sep);
std::string replace_all(std::string s, const std::string &from, const std::string &to);
std::string simple_hash_hex(const std::string &s);

/* ---------- files ---------- */
std::string read_file(const std::string &path, bool *ok = nullptr);
bool write_file(const std::string &path, const std::string &data);
bool mkdir_p(const std::string &path);
std::vector<std::string> list_dir(const std::string &dir); /* names, no . / .. */
bool file_exists(const std::string &path);
long long file_mtime(const std::string &path);

/* ---------- time ---------- */
long long now_ms();
long long now_unix();
std::string today_ymd();
std::string ymd_add_days(const std::string &ymd, int days);
int ymd_diff_from_today(const std::string &ymd); /* huge positive/negative if invalid */
bool valid_ymd(const std::string &s);
std::string ymd_short(const std::string &ymd); /* "MM-DD" */
std::string clock_hhmm();