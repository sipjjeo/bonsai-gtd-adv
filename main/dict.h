#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

/* Trimmed pinyin dictionary embedded in flash (memory-mapped rodata, no RAM copy).
 * Binary layout (PYNB, see tools/make_assets.py):
 *   header 28 bytes: magic[4], version, n_entries, idx_off, data_off, syl_count, syl_off
 *   idx: n x uint32 offsets -> record [u8 key_len][key][u8 n_cand]{[u8 cand_len][cand]} */
struct BinDict {
    const uint8_t *data = nullptr;
    size_t size = 0;
    uint32_t n = 0, idxOff = 0, dataOff = 0, sylCount = 0, sylOff = 0;

    bool loadEmbedded(const uint8_t *buf, size_t len);
    const uint8_t *entry(uint32_t i) const;
    bool lookup(const std::string &key, std::vector<std::string> &out, int maxN = 8) const;
    bool isSyllable(const std::string &s) const;
};

/* Minimal pinyin IME: English / Pinyin (Ctrl+Space toggles), 5 candidates per page. */
struct Ime {
    enum Mode { EN = 0, PINYIN = 2 };
    Mode mode = EN;
    std::string code;
    std::vector<std::string> cands;
    int page = 0;
    int splitLen = 0;
    std::string pendingCommit;
    BinDict pinyin;
    int perPage = 5;

    bool load();
    void resetMode(Mode m) { mode = m; code.clear(); cands.clear(); page = 0; splitLen = 0; pendingCommit.clear(); }
    void toggleEn() { resetMode(mode == EN ? PINYIN : EN); }
    void compute();
    void clear() { code.clear(); cands.clear(); page = 0; splitLen = 0; }
    void feedLetter(char c);
    bool feedDigit(int d);
    bool commitFirst();
    bool commitAt(int absoluteIndex);
    bool nextPage();
    bool backspaceCode();
    std::string takeCommit();
    std::string displayCode() const;
    int totalCands() const { return (int)cands.size(); }
    int pageCount() const { return (totalCands() + perPage - 1) / perPage; }
    const char *tag() const { return mode == EN ? "英" : "中"; }
};