// text.h — UTF-8 / текст-хелперы (портирует текстовые функции из app/logic.js).
// Работаем с вектором кодовых точек (CP), чтобы корректно обрабатывать кириллицу.
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <algorithm>

namespace odtext {

using CP = std::vector<uint32_t>;

/* ---------------- кодировка / декодирование ---------------- */

inline CP toCPs(const std::string& s) {
    CP out;
    size_t i = 0, n = s.size();
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp; int len;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
        else { cp = c & 0x07; len = 4; }
        for (int k = 1; k < len && i + k < n; ++k)
            cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        out.push_back(cp);
        i += len;
    }
    return out;
}

inline std::string fromCPs(const CP& v) {
    std::string s;
    for (uint32_t cp : v) {
        if (cp < 0x80) s += (char)cp;
        else if (cp < 0x800) {
            s += (char)(0xC0 | (cp >> 6));
            s += (char)(0x80 | (cp & 63));
        } else if (cp < 0x10000) {
            s += (char)(0xE0 | (cp >> 12));
            s += (char)(0x80 | ((cp >> 6) & 63));
            s += (char)(0x80 | (cp & 63));
        } else {
            s += (char)(0xF0 | (cp >> 18));
            s += (char)(0x80 | ((cp >> 12) & 63));
            s += (char)(0x80 | ((cp >> 6) & 63));
            s += (char)(0x80 | (cp & 63));
        }
    }
    return s;
}

/* ---------------- классы символов (соответствуют классам JS-регулярок) ----- */

inline bool isDigit(uint32_t c)  { return c >= '0' && c <= '9'; }
inline bool isLatinLower(uint32_t c) { return c >= 'a' && c <= 'z'; }
inline bool isCyrLower(uint32_t c)   { return c >= 0x430 && c <= 0x44F; } // а..я
inline bool isWordL(uint32_t c) { return isLatinLower(c) || isCyrLower(c); } // [а-яa-z]
inline bool isUpperAny(uint32_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 0x410 && c <= 0x42F); // A-Z, А-Я
}
inline bool isWs(uint32_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

inline uint32_t lowerCp(uint32_t c) {
    if (c >= 'A' && c <= 'Z') return c - 'A' + 'a';
    if (c >= 0x410 && c <= 0x42F) return c - 0x410 + 0x430;
    if (c == 0x405) return 0x451; // Ё -> ё
    return c;
}

/* ---------------- поиск подстроки в CP ------------------------------------- */

inline int findCp(const CP& hay, const CP& needle) {
    if (needle.empty() || hay.size() < needle.size()) return -1;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool ok = true;
        for (size_t k = 0; k < needle.size(); ++k)
            if (hay[i + k] != needle[k]) { ok = false; break; }
        if (ok) return (int)i;
    }
    return -1;
}

inline CP sub(const CP& v, size_t from, size_t to) {
    return CP(v.begin() + from, v.begin() + to);
}

inline bool startsWith(const CP& v, size_t at, const CP& pre) {
    if (at + pre.size() > v.size()) return false;
    for (size_t k = 0; k < pre.size(); ++k) if (v[at + k] != pre[k]) return false;
    return true;
}

inline bool endsWith(const CP& v, const CP& suf) {
    if (suf.size() > v.size()) return false;
    for (size_t k = 0; k < suf.size(); ++k)
        if (v[v.size() - suf.size() + k] != suf[k]) return false;
    return true;
}

inline CP trim(const CP& v) {
    size_t a = 0, b = v.size();
    while (a < b && isWs(v[a])) ++a;
    while (b > a && isWs(v[b - 1])) --b;
    return sub(v, a, b);
}

/* ---------------- normText (портирует normText из logic.js) ---------------- */

inline CP normText(const std::string& s) {
    CP v = toCPs(s);
    // toLowerCase + ё -> е
    for (auto& c : v) {
        c = lowerCp(c);
        if (c == 0x451) c = 0x443; // ё -> е
    }
    // \u00a0 -> пробел
    for (auto& c : v) if (c == 0x00A0) c = ' ';

    // pass 1: (\d)([а-яa-z])(?![а-яa-z])  -> "5л" => "5 л"
    {
        CP out; out.reserve(v.size() + 8);
        for (size_t i = 0; i < v.size(); ++i) {
            out.push_back(v[i]);
            if (i + 1 < v.size() && isDigit(v[i]) && isWordL(v[i + 1]) &&
                (i + 2 >= v.size() || !isWordL(v[i + 2])))
                out.push_back(' ');
        }
        v.swap(out);
    }
    // pass 2: (\d)(шт|мл|уп|кор|кан|рул|пач)(?![а-яa-z])  -> "100шт" => "100 шт"
    {
        std::vector<CP> suf = { toCPs("шт"), toCPs("мл"), toCPs("уп"),
                                toCPs("кор"), toCPs("кан"), toCPs("рул"), toCPs("пач") };
        CP out; out.reserve(v.size() + 8);
        for (size_t i = 0; i < v.size(); ++i) {
            out.push_back(v[i]);
            if (isDigit(v[i])) {
                for (auto& p : suf) {
                    if (startsWith(v, i + 1, p) &&
                        (i + 1 + p.size() >= v.size() || !isWordL(v[i + 1 + p.size()]))) {
                        out.push_back(' ');
                        break;
                    }
                }
            }
        }
        v.swap(out);
    }
    return v;
}

inline std::string normTextStr(const std::string& s) { return fromCPs(normText(s)); }

/* ---------------- tokens (портирует tokens из logic.js) --------------------- */

inline std::vector<std::string> tokens(const std::string& s) {
    CP v = normText(s);
    std::vector<std::string> out;
    size_t i = 0, n = v.size();
    while (i < n) {
        if (isWordL(v[i]) || isDigit(v[i])) {
            size_t j = i;
            while (j < n && (isWordL(v[j]) || isDigit(v[j]))) ++j;
            out.push_back(fromCPs(sub(v, i, j)));
            i = j;
        } else ++i;
    }
    return out;
}

inline bool tkContains(const std::vector<std::string>& tk, const std::string& w) {
    return std::find(tk.begin(), tk.end(), w) != tk.end();
}
inline bool tkHasPrefix(const std::vector<std::string>& tk, const std::string& p) {
    for (auto& t : tk) if (t.rfind(p, 0) == 0) return true;
    return false;
}

} // namespace odtext
