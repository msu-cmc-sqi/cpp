// json.h — минимальный парсер JSON (только стандартная библиотека).
// Поддерживает: объекты (порядок ключей сохраняется), массивы, строки
// (с экранированием \uXXXX, включая суррогатные пары), числа, bool, null.
// Достаточно для структуры app/data.json.
#pragma once
#include <string>
#include <vector>
#include <stdexcept>
#include <cstdint>

namespace odjson {

class Value {
public:
    enum Type { Null, Bool, Num, Str, Arr, Obj };
    Type type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Value> arr;
    std::vector<std::pair<std::string, Value>> obj;

    const Value* find(const std::string& k) const {
        if (type != Obj) return nullptr;
        for (auto& p : obj) if (p.first == k) return &p.second;
        return nullptr;
    }
    std::string asStr(const std::string& def = "") const { return type == Str ? str : def; }
    double asNum(double def = 0) const { return type == Num ? num : def; }
    int asInt(int def = 0) const { return type == Num ? (int)num : def; }
    const Value* at(size_t i) const { return (type == Arr && i < arr.size()) ? &arr[i] : nullptr; }
    size_t size() const { return type == Arr ? arr.size() : (type == Obj ? obj.size() : 0); }
    bool isNull() const { return type == Null; }
};

inline std::string utf8Encode(uint32_t cp) {
    std::string s;
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) {
        s += (char)(0xE0 | (cp >> 12));
        s += (char)(0x80 | ((cp >> 6) & 63));
        s += (char)(0x80 | (cp & 63));
    } else {
        s += (char)(0xF0 | (cp >> 18));
        s += (char)(0x80 | ((cp >> 12) & 63));
        s += (char)(0x80 | ((cp >> 6) & 63));
        s += (char)(0x80 | (cp & 63));
    }
    return s;
}

class Parser {
    const std::string& s;
    size_t i = 0;
public:
    explicit Parser(const std::string& src) : s(src) {}

    Value parse() {
        Value v = value();
        skipWs();
        if (i != s.size()) throw std::runtime_error("json: trailing data @" + std::to_string(i));
        return v;
    }
private:
    [[noreturn]] void fail(const std::string& what) const {
        throw std::runtime_error("json: " + what + " @" + std::to_string(i));
    }
    void skipWs() { while (i < s.size() && (s[i]==' '||s[i]=='\t'||s[i]=='\n'||s[i]=='\r')) ++i; }
    void expect(const char* w) {
        size_t n = 0; while (w[n]) ++n;
        if (s.compare(i, n, w) != 0) fail(std::string("expected '") + w + "'");
        i += n;
    }
    Value value() {
        skipWs();
        if (i >= s.size()) fail("eof");
        char c = s[i];
        if (c == '{') return obj();
        if (c == '[') return arr();
        if (c == '"') { Value v; v.type = Value::Str; v.str = string(); return v; }
        if (c == 't') { expect("true");  Value v; v.type = Value::Bool; v.b = true;  return v; }
        if (c == 'f') { expect("false"); Value v; v.type = Value::Bool; v.b = false; return v; }
        if (c == 'n') { expect("null");  return Value(); }
        return num();
    }
    Value obj() {
        Value v; v.type = Value::Obj;
        ++i; // {
        skipWs();
        if (i < s.size() && s[i] == '}') { ++i; return v; }
        while (true) {
            skipWs();
            if (i >= s.size() || s[i] != '"') fail("object key");
            std::string k = string();
            skipWs();
            if (i >= s.size() || s[i] != ':') fail("':'");
            ++i;
            v.obj.emplace_back(std::move(k), value());
            skipWs();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == '}') { ++i; break; }
            fail("',' or '}'");
        }
        return v;
    }
    Value arr() {
        Value v; v.type = Value::Arr;
        ++i; // [
        skipWs();
        if (i < s.size() && s[i] == ']') { ++i; return v; }
        while (true) {
            v.arr.push_back(value());
            skipWs();
            if (i < s.size() && s[i] == ',') { ++i; continue; }
            if (i < s.size() && s[i] == ']') { ++i; break; }
            fail("',' or ']'");
        }
        return v;
    }
    Value num() {
        size_t b = i;
        if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
        while (i < s.size() && ((s[i]>='0'&&s[i]<='9') || s[i]=='.' || s[i]=='e' || s[i]=='E' || s[i]=='-' || s[i]=='+')) ++i;
        if (i == b) fail("number");
        Value v; v.type = Value::Num;
        v.num = std::stod(s.substr(b, i - b));
        return v;
    }
    unsigned hex4() {
        if (i + 4 > s.size()) fail("\\uXXXX");
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else fail("\\uXXXX");
        }
        return v;
    }
    std::string string() {
        ++i; // "
        std::string out;
        while (i < s.size()) {
            unsigned char c = (unsigned char)s[i];
            if (c == '"') { ++i; return out; }
            if (c != '\\') { out += (char)c; ++i; continue; }
            ++i;
            if (i >= s.size()) fail("escape");
            char e = s[i++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp = hex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i] == '\\' && s[i+1] == 'u') {
                        i += 2;
                        uint32_t lo = hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    out += utf8Encode(cp);
                    break;
                }
                default: fail("escape");
            }
        }
        fail("unterminated string");
    }
};

inline Value parse(const std::string& src) { return Parser(src).parse(); }

} // namespace odjson
