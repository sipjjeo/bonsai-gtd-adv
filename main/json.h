#pragma once
#include <string>
#include <vector>
#include <utility>

struct Json {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ };
    Type type = NUL;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    static Json make_obj();
    static Json make_arr();
    static Json make_str(const std::string &v);
    static Json make_num(double v);
    static Json make_bool(bool v);
    static Json parse(const std::string &text, bool *ok = nullptr);

    void set(const std::string &key, const Json &v);
    void push(const Json &v);
    const Json *get(const std::string &key) const;
    std::string as_str(const std::string &def = "") const;
    std::string dump() const;
};