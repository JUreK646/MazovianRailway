#include "sim/json_lite.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace jsonl {

const Value* Value::get(const std::string& k) const {
    if (type != Type::Obj) return nullptr;
    for (const auto& kv : o)
        if (kv.first == k) return &kv.second;
    return nullptr;
}

double Value::asNum(double def) const {
    if (type == Type::Num) return n;
    if (type == Type::Bool) return b ? 1.0 : 0.0;
    if (type == Type::Str && !s.empty()) {
        char* end = nullptr;
        double v = std::strtod(s.c_str(), &end);
        if (end && end != s.c_str()) return v;
    }
    return def;
}

double Value::num(const std::string& k, double def) const {
    const Value* v = get(k);
    return v ? v->asNum(def) : def;
}

std::string Value::str(const std::string& k, const std::string& def) const {
    const Value* v = get(k);
    if (!v) return def;
    if (v->type == Type::Str) return v->s;
    if (v->type == Type::Num) {
        std::ostringstream os;
        os << v->n;
        return os.str();
    }
    return def;
}

namespace {
struct P {
    const std::string& t;
    size_t i = 0;
    std::string err;
    void ws() {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) ++i;
    }
    bool fail(const char* m) {
        if (err.empty()) err = std::string(m) + " @" + std::to_string(i);
        return false;
    }
    static void utf8(std::string& o, unsigned cp) {
        if (cp < 0x80) o += char(cp);
        else if (cp < 0x800) { o += char(0xC0 | (cp >> 6)); o += char(0x80 | (cp & 0x3F)); }
        else { o += char(0xE0 | (cp >> 12)); o += char(0x80 | ((cp >> 6) & 0x3F)); o += char(0x80 | (cp & 0x3F)); }
    }
    bool str(std::string& o) {
        if (t[i] != '"') return fail("oczekiwano \"");
        ++i;
        while (i < t.size() && t[i] != '"') {
            char c = t[i++];
            if (c == '\\' && i < t.size()) {
                char e = t[i++];
                switch (e) {
                    case 'n': o += '\n'; break;
                    case 't': o += '\t'; break;
                    case 'r': o += '\r'; break;
                    case 'b': o += '\b'; break;
                    case 'f': o += '\f'; break;
                    case 'u': {
                        if (i + 4 > t.size()) return fail("zly \\u");
                        unsigned cp = unsigned(std::strtoul(t.substr(i, 4).c_str(), nullptr, 16));
                        i += 4;
                        utf8(o, cp);
                        break;
                    }
                    default: o += e;
                }
            } else {
                o += c;
            }
        }
        if (i >= t.size()) return fail("niezamkniety napis");
        ++i;
        return true;
    }
    bool val(Value& v) {
        ws();
        if (i >= t.size()) return fail("koniec danych");
        char c = t[i];
        if (c == '{') {
            v.type = Value::Type::Obj;
            ++i;
            ws();
            if (i < t.size() && t[i] == '}') { ++i; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!str(k)) return false;
                ws();
                if (i >= t.size() || t[i] != ':') return fail("oczekiwano :");
                ++i;
                Value ch;
                if (!val(ch)) return false;
                v.o.emplace_back(std::move(k), std::move(ch));
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == '}') { ++i; return true; }
                return fail("oczekiwano , lub }");
            }
        }
        if (c == '[') {
            v.type = Value::Type::Arr;
            ++i;
            ws();
            if (i < t.size() && t[i] == ']') { ++i; return true; }
            for (;;) {
                Value ch;
                if (!val(ch)) return false;
                v.a.push_back(std::move(ch));
                ws();
                if (i < t.size() && t[i] == ',') { ++i; continue; }
                if (i < t.size() && t[i] == ']') { ++i; return true; }
                return fail("oczekiwano , lub ]");
            }
        }
        if (c == '"') {
            v.type = Value::Type::Str;
            return str(v.s);
        }
        if (t.compare(i, 4, "true") == 0) { v.type = Value::Type::Bool; v.b = true; i += 4; return true; }
        if (t.compare(i, 5, "false") == 0) { v.type = Value::Type::Bool; v.b = false; i += 5; return true; }
        if (t.compare(i, 4, "null") == 0) { v.type = Value::Type::Null; i += 4; return true; }
        char* end = nullptr;
        double d = std::strtod(t.c_str() + i, &end);
        if (!end || end == t.c_str() + i) return fail("nieznany token");
        v.type = Value::Type::Num;
        v.n = d;
        i = size_t(end - t.c_str());
        return true;
    }
};
}  // namespace

bool parse(const std::string& text, Value& out, std::string* err) {
    P p{text};
    out = Value{};
    bool ok = p.val(out);
    if (!ok && err) *err = p.err;
    return ok;
}

bool parseFile(const std::string& path, Value& out, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (err) *err = "brak pliku";
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    return parse(ss.str(), out, err);
}

}  // namespace jsonl
