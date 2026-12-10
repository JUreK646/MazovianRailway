#pragma once
// Minimalny parser JSON (extras z Blendera, manifest er75_manifest.json).
#include <string>
#include <utility>
#include <vector>

namespace jsonl {

struct Value {
    enum class Type : unsigned char { Null, Bool, Num, Str, Arr, Obj } type = Type::Null;
    double n = 0.0;
    bool b = false;
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> o;

    bool isObj() const { return type == Type::Obj; }
    bool isArr() const { return type == Type::Arr; }
    bool isNum() const { return type == Type::Num; }
    bool isStr() const { return type == Type::Str; }
    const Value* get(const std::string& k) const;
    double num(const std::string& k, double def) const;
    std::string str(const std::string& k, const std::string& def = "") const;
    // liczba albo napis z liczba
    double asNum(double def = 0.0) const;
};

bool parse(const std::string& text, Value& out, std::string* err = nullptr);
bool parseFile(const std::string& path, Value& out, std::string* err = nullptr);

}  // namespace jsonl
