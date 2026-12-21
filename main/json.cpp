#include "json.h"
#include "util.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cctype>

Json Json::make_obj() { Json j; j.type = OBJ; return j; }
Json Json::make_arr() { Json j; j.type = ARR; return j; }
Json Json::make_str(const std::string &v) { Json j; j.type = STR; j.s = v; return j; }
Json Json::make_num(double v) { Json j; j.type = NUM; j.n = v; return j; }
Json Json::make_bool(bool v) { Json j; j.type = BOOL; j.b = v; return j; }

void Json::set(const std::string &key, const Json &v) {
    if (type != OBJ) type = OBJ;
    for (auto &p : obj) if (p.first == key) { p.second = v; return; }
    obj.push_back({key, v});
}
void Json::push(const Json &v) {
    if (type != ARR) type = ARR;
    arr.push_back(v);
}
const Json *Json::get(const std::string &key) const {
    if (type != OBJ) return nullptr;
    for (auto &p : obj) if (p.first == key) return &p.second;
    return nullptr;
}
std::string Json::as_str(const std::string &def) const {
    return type == STR ? s : def;
}

static void dump_str(std::string &out, const std::string &s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                snprintf(b, sizeof b, "\\u%04x", c);
                out += b;
            } else out += (char)c;
        }
    }
    out += '"';
}

static void dump_val(std::string &out, const Json &j) {
    switch (j.type) {
    case Json::NUL: out += "null"; break;
    case Json::BOOL: out += j.b ? "true" : "false"; break;
    case Json::NUM: {
        char b[48];
        if (std::fabs(j.n - (double)(long long)j.n) < 1e-9) snprintf(b, sizeof b, "%lld", (long long)j.n);
        else snprintf(b, sizeof b, "%.6g", j.n);
        out += b;
        break;
    }
    case Json::STR: dump_str(out, j.s); break;
    case Json::ARR: {
        out += '[';
        for (size_t i = 0; i < j.arr.size(); i++) {
            if (i) out += ',';
            dump_val(out, j.arr[i]);
        }
        out += ']';
        break;
    }
    case Json::OBJ: {
        out += '{';
        for (size_t i = 0; i < j.obj.size(); i++) {
            if (i) out += ',';
            dump_str(out, j.obj[i].first);
            out += ':';
            dump_val(out, j.obj[i].second);
        }
        out += '}';
        break;
    }
    }
}
std::string Json::dump() const {
    std::string out;
    dump_val(out, *this);
    return out;
}

struct JParser {
    const std::string &t;
    size_t i = 0;
    bool err = false;
    explicit JParser(const std::string &text) : t(text) {}
    void ws() {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) i++;
    }
    std::string parse_string() {
        std::string out;
        if (i >= t.size() || t[i] != '"') { err = true; return out; }
        i++;
        while (i < t.size()) {
            char c = t[i++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            if (i >= t.size()) break;
            char e = t[i++];
            switch (e) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case '/': out += '/'; break;
            case '\\': out += '\\'; break;
            case '"': out += '"'; break;
            case 'u': {
                if (i + 4 > t.size()) { err = true; return out; }
                uint32_t cp = (uint32_t)strtoul(t.substr(i, 4).c_str(), nullptr, 16);
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u') {
                    uint32_t lo = (uint32_t)strtoul(t.substr(i + 2, 4).c_str(), nullptr, 16);
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        i += 6;
                    }
                }
                out += u8enc(cp);
                break;
            }
            default: out += e;
            }
        }
        err = true;
        return out;
    }
    Json parse_val() {
        ws();
        Json j;
        if (i >= t.size()) { err = true; return j; }
        char c = t[i];
        if (c == '{') {
            i++;
            j.type = Json::OBJ;
            ws();
            if (i < t.size() && t[i] == '}') { i++; return j; }
            while (i < t.size()) {
                ws();
                if (t[i] != '"') { err = true; return j; }
                std::string k = parse_string();
                ws();
                if (i >= t.size() || t[i] != ':') { err = true; return j; }
                i++;
                Json v = parse_val();
                j.obj.push_back({k, v});
                ws();
                if (i < t.size() && t[i] == ',') { i++; continue; }
                if (i < t.size() && t[i] == '}') { i++; return j; }
                err = true;
                return j;
            }
            err = true;
            return j;
        }
        if (c == '[') {
            i++;
            j.type = Json::ARR;
            ws();
            if (i < t.size() && t[i] == ']') { i++; return j; }
            while (i < t.size()) {
                j.arr.push_back(parse_val());
                ws();
                if (i < t.size() && t[i] == ',') { i++; continue; }
                if (i < t.size() && t[i] == ']') { i++; return j; }
                err = true;
                return j;
            }
            err = true;
            return j;
        }
        if (c == '"') { j.type = Json::STR; j.s = parse_string(); return j; }
        if (c == 't' && t.compare(i, 4, "true") == 0) { i += 4; j.type = Json::BOOL; j.b = true; return j; }
        if (c == 'f' && t.compare(i, 5, "false") == 0) { i += 5; j.type = Json::BOOL; j.b = false; return j; }
        if (c == 'n' && t.compare(i, 4, "null") == 0) { i += 4; j.type = Json::NUL; return j; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            size_t start = i;
            while (i < t.size() && (isdigit((unsigned char)t[i]) || t[i] == '-' || t[i] == '+' || t[i] == '.' || t[i] == 'e' || t[i] == 'E')) i++;
            j.type = Json::NUM;
            j.n = strtod(t.substr(start, i - start).c_str(), nullptr);
            return j;
        }
        err = true;
        return j;
    }
};

Json Json::parse(const std::string &text, bool *ok) {
    JParser p(text);
    Json j = p.parse_val();
    if (ok) *ok = !p.err;
    return j;
}