#include <string>
#include <vector>

#include "source_check.h"
#include "text_utils.h"

using std::string;
using std::vector;

namespace {

// Декодирует одну UTF-8 кодовую точку из позиции pos, возвращает её длину в байтах.
size_t decodeUtf8(const string& s, size_t pos, unsigned int& cp) {
    unsigned char c = static_cast<unsigned char>(s[pos]);
    if (c < 0x80) {
        cp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0 && pos + 1 < s.size()) {
        cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[pos + 1]) & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && pos + 2 < s.size()) {
        cp = ((c & 0x0F) << 12) |
             ((static_cast<unsigned char>(s[pos + 1]) & 0x3F) << 6) |
             (static_cast<unsigned char>(s[pos + 2]) & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && pos + 3 < s.size()) {
        cp = ((c & 0x07) << 18) |
             ((static_cast<unsigned char>(s[pos + 1]) & 0x3F) << 12) |
             ((static_cast<unsigned char>(s[pos + 2]) & 0x3F) << 6) |
             (static_cast<unsigned char>(s[pos + 3]) & 0x3F);
        return 4;
    }
    cp = c; // некорректный байт — считаем одним символом
    return 1;
}

void appendUtf8(string& out, unsigned int cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

bool isAsciiLetter(unsigned int cp) {
    return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
}

bool isCyrillicLetter(unsigned int cp) {
    return (cp >= 0x0410 && cp <= 0x044F) || cp == 0x0401 || cp == 0x0451;
}

unsigned int toLowerRu(unsigned int cp) {
    if (cp >= 'A' && cp <= 'Z') return cp - 'A' + 'a';
    if (cp >= 0x0410 && cp <= 0x042F) return cp + 0x20; // А-Я -> а-я
    if (cp == 0x0401) return 0x0451;                    // Ё -> ё
    return cp;
}

size_t countCodepoints(const string& s, size_t byte_limit) {
    size_t count = 0;
    size_t pos = 0;
    while (pos < s.size() && pos < byte_limit) {
        unsigned int cp = 0;
        pos += decodeUtf8(s, pos, cp);
        ++count;
    }
    return count;
}

// Возвращает позицию конца подстроки не длиннее max_chars символов.
size_t byteOffsetForChars(const string& s, size_t max_chars) {
    size_t pos = 0;
    size_t count = 0;
    while (pos < s.size() && count < max_chars) {
        unsigned int cp = 0;
        pos += decodeUtf8(s, pos, cp);
        ++count;
    }
    return pos;
}

string trimSpaces(const string& s) {
    size_t begin = 0;
    while (begin < s.size() && (s[begin] == ' ' || s[begin] == '\n' ||
                                s[begin] == '\r' || s[begin] == '\t')) {
        ++begin;
    }
    size_t end = s.size();
    while (end > begin && (s[end - 1] == ' ' || s[end - 1] == '\n' ||
                           s[end - 1] == '\r' || s[end - 1] == '\t')) {
        --end;
    }
    return s.substr(begin, end - begin);
}

} // namespace

string normalizeText(const string& text) {
    string result;
    bool pending_space = false;
    size_t pos = 0;
    while (pos < text.size()) {
        unsigned int cp = 0;
        pos += decodeUtf8(text, pos, cp);
        cp = toLowerRu(cp);

        bool keep = isAsciiLetter(cp) || isCyrillicLetter(cp) ||
                    (cp >= '0' && cp <= '9');
        if (keep) {
            if (pending_space && !result.empty()) result += ' ';
            appendUtf8(result, cp);
            pending_space = false;
        } else {
            pending_space = true;
        }
    }
    return result;
}

bool contentsDuplicate(const string& question1,
                       const string& answer1,
                       const string& source1,
                       const string& question2,
                       const string& answer2,
                       const string& source2) {
    string nq1 = normalizeText(question1);
    string nq2 = normalizeText(question2);
    if (!nq1.empty() && nq1 == nq2) return true;

    string na1 = normalizeText(answer1);
    string na2 = normalizeText(answer2);
    string ns1 = normalizeText(source1);
    string ns2 = normalizeText(source2);
    if (!na1.empty() && na1 == na2 &&
        !ns1.empty() && ns1 == ns2) return true;
    return false;
}

string limitText(const string& text,
                 size_t max_sentences,
                 size_t max_chars) {
    if (max_chars == 0 || max_sentences == 0) return "";

    vector<string> sentences = splitSentences(text);
    string result = text;
    bool changed = false;

    if (!sentences.empty()) {
        if (sentences.size() > max_sentences) {
            result.clear();
            for (size_t i = 0; i < max_sentences; ++i) {
                if (!result.empty()) result += ' ';
                result += sentences[i];
            }
            changed = true;
        } else {
            result = trimSpaces(text);
        }
    } else {
        result = trimSpaces(text);
    }

    if (countCodepoints(result, result.size()) > max_chars) {
        // Оставляем место под многоточие.
        size_t limit = max_chars > 1 ? max_chars - 1 : max_chars;
        string cut = result.substr(0, byteOffsetForChars(result, limit));
        // По возможности режем по границе слова.
        size_t last_space = cut.find_last_of(' ');
        if (last_space != string::npos && last_space > 0) {
            cut = cut.substr(0, last_space);
        }
        cut = trimSpaces(cut);
        // Убираем висящие знаки препинания перед многоточием.
        while (!cut.empty()) {
            unsigned char c = static_cast<unsigned char>(cut.back());
            if (c == ',' || c == ';' || c == ':' || c == '-' || c == ' ') {
                cut.pop_back();
            } else {
                break;
            }
        }
        result = cut;
        if (max_chars > 1) result += "…";
        changed = true;
    }

    (void)changed;
    return result;
}
