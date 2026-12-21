#include "dict.h"
#include <cstring>
#include <algorithm>

extern "C" const uint8_t pinyin_bin_start[] asm("_binary_pinyin_bin_start");
extern "C" const uint8_t pinyin_bin_end[] asm("_binary_pinyin_bin_end");

static inline uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool BinDict::loadEmbedded(const uint8_t *buf, size_t len) {
    if (!buf || len < 28 || memcmp(buf, "PYNB", 4) != 0) return false;
    data = buf;
    size = len;
    n = rd32(buf + 8);
    idxOff = rd32(buf + 12);
    dataOff = rd32(buf + 16);
    sylCount = rd32(buf + 20);
    sylOff = rd32(buf + 24);
    if (idxOff + 4ull * n > size || dataOff > size || sylOff > size) { data = nullptr; return false; }
    return true;
}

const uint8_t *BinDict::entry(uint32_t i) const {
    uint32_t off = rd32(data + idxOff + 4 * i);
    if (off >= size) return nullptr;
    return data + off;
}

static int key_cmp(const uint8_t *rec, const std::string &key) {
    if (!rec) return 1;
    uint8_t kl = rec[0];
    size_t minl = std::min<size_t>(kl, key.size());
    int c = memcmp(rec + 1, key.data(), minl);
    if (c != 0) return c;
    if (kl < key.size()) return -1;
    if (kl > key.size()) return 1;
    return 0;
}

bool BinDict::lookup(const std::string &key, std::vector<std::string> &out, int maxN) const {
    if (!data || n == 0 || key.empty()) return false;
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        const uint8_t *rec = entry(mid);
        int c = key_cmp(rec, key);
        if (c == 0) {
            const uint8_t *q = rec + 1 + rec[0];
            int nc = *q++;
            for (int i = 0; i < nc && (int)out.size() < maxN; i++) {
                uint8_t l = *q++;
                out.emplace_back((const char *)q, l);
                q += l;
            }
            return true;
        }
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return false;
}

bool BinDict::isSyllable(const std::string &s) const {
    if (!data || sylCount == 0 || sylOff >= size) return false;
    const uint8_t *q = data + sylOff;
    const uint8_t *end = data + size;
    for (uint32_t i = 0; i < sylCount && q < end; i++) {
        uint8_t l = *q++;
        if (q + l > end) break;
        if (l == s.size() && memcmp(q, s.data(), l) == 0) return true;
        q += l;
    }
    return false;
}

bool Ime::load() {
    return pinyin.loadEmbedded(pinyin_bin_start, (size_t)(pinyin_bin_end - pinyin_bin_start));
}

void Ime::compute() {
    cands.clear();
    page = 0;
    splitLen = 0;
    if (mode == EN || code.empty()) return;
    if (pinyin.lookup(code, cands, 10)) { splitLen = (int)code.size(); return; }
    int maxl = std::min<int>(6, (int)code.size());
    for (int l = maxl; l >= 1; l--) {
        std::string pref = code.substr(0, l);
        if (pinyin.isSyllable(pref)) {
            splitLen = l;
            pinyin.lookup(pref, cands, 10);
            break;
        }
    }
}

void Ime::feedLetter(char c) {
    pendingCommit.clear();
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (mode == EN) return;
    if (c < 'a' || c > 'z') return;
    if (code.size() >= 24) return;
    code.push_back(c);
    compute();
}

bool Ime::commitAt(int idx) {
    if (idx < 0 || idx >= (int)cands.size()) return false;
    pendingCommit += cands[idx];
    if (splitLen > 0) code = code.substr(splitLen);
    else code.clear();
    compute();
    return true;
}

bool Ime::feedDigit(int d) {
    if (mode == EN) return false;
    int idx = page * perPage + (d - 1);
    if (idx < 0 || idx >= (int)cands.size()) return false;
    return commitAt(idx);
}

bool Ime::commitFirst() {
    if (mode == EN || cands.empty()) return false;
    return commitAt(page * perPage);
}

bool Ime::nextPage() {
    if (pageCount() <= 1) return false;
    page = (page + 1) % pageCount();
    return true;
}

bool Ime::backspaceCode() {
    if (code.empty()) return false;
    code.pop_back();
    compute();
    return true;
}

std::string Ime::takeCommit() {
    std::string s = pendingCommit;
    pendingCommit.clear();
    return s;
}

/* "zhengli" -> "zheng'li" for the composition display */
std::string Ime::displayCode() const {
    std::string out;
    size_t i = 0;
    while (i < code.size()) {
        if (!out.empty()) out.push_back('\'');
        int best = 0;
        for (int l = std::min<int>(6, (int)code.size() - (int)i); l >= 1; l--) {
            if (pinyin.isSyllable(code.substr(i, l))) { best = l; break; }
        }
        if (best == 0) best = (int)code.size() - (int)i;
        out.append(code, i, best);
        i += best;
    }
    return out;
}