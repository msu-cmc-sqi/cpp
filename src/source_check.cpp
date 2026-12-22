#include <cctype>
#include <limits>
#include <string>
#include <vector>

#include "source_check.h"

using std::string;
using std::vector;

namespace {

bool isSpaceChar(unsigned char c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\v';
}

// Проверяет, начинается ли в позиции i символ многоточия «…» (UTF-8).
bool isEllipsisAt(const string& text, size_t i) {
    return i + 2 < text.size() &&
           static_cast<unsigned char>(text[i]) == 0xE2 &&
           static_cast<unsigned char>(text[i + 1]) == 0x80 &&
           static_cast<unsigned char>(text[i + 2]) == 0xA6;
}

// Проверяет, начинается ли в позиции i закрывающая кавычка/скобка.
bool isClosingAt(const string& text, size_t i, size_t& len) {
    unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == '"' || c == '\'' || c == ')' || c == ']' || c == '}') {
        len = 1;
        return true;
    }
    // » (C2 BB)
    if (c == 0xC2 && i + 1 < text.size() &&
        static_cast<unsigned char>(text[i + 1]) == 0xBB) {
        len = 2;
        return true;
    }
    // ” (E2 80 9D) и ’ (E2 80 99)
    if (c == 0xE2 && i + 2 < text.size() &&
        static_cast<unsigned char>(text[i + 1]) == 0x80 &&
        (static_cast<unsigned char>(text[i + 2]) == 0x9D ||
         static_cast<unsigned char>(text[i + 2]) == 0x99)) {
        len = 3;
        return true;
    }
    return false;
}

bool isEndPunctuation(const string& text, size_t i, size_t& len) {
    if (text[i] == '.' || text[i] == '!' || text[i] == '?') {
        len = 1;
        return true;
    }
    if (isEllipsisAt(text, i)) {
        len = 3;
        return true;
    }
    return false;
}

string trimAndNormalize(const string& s) {
    string out;
    bool pending_space = false;
    for (char ch : s) {
        if (isSpaceChar(static_cast<unsigned char>(ch))) {
            if (!out.empty()) pending_space = true;
        } else {
            if (pending_space) out += ' ';
            out += ch;
            pending_space = false;
        }
    }
    return out;
}

// Проверяет, что токен состоит из одной буквы (латиница или кириллица).
bool isSingleLetterToken(const string& token) {
    if (token.size() == 1) {
        return std::isalpha(static_cast<unsigned char>(token[0])) != 0;
    }
    if (token.size() == 2) {
        unsigned char lead = static_cast<unsigned char>(token[0]);
        return lead == 0xD0 || lead == 0xD1; // кириллица в UTF-8
    }
    return false;
}

// Проверяет, похож ли токен перед точкой на сокращение или инициал.
bool looksLikeAbbreviation(const string& current) {
    size_t end = current.size();
    if (end == 0 || current[end - 1] != '.') return false;
    // Многоточие — не сокращение.
    if (end >= 2 && current[end - 2] == '.') return false;

    size_t start = end - 1;
    while (start > 0 && !isSpaceChar(static_cast<unsigned char>(current[start - 1]))) {
        --start;
    }
    string token = current.substr(start, end - 1 - start);
    if (token.empty()) return false;

    // Одиночная буква (инициал или сокращение вроде «г.»).
    if (isSingleLetterToken(token)) {
        return true;
    }

    static const vector<string> abbreviations = {
        "г", "гг", "в", "вв", "век", "т", "д", "п", "пр", "др",
        "см", "ср", "им", "ул", "стр", "рис", "табл", "гл", "пп",
        "т.е", "т.к", "д.т", "т.д", "т.п", "н.э"
    };

    string lower;
    lower.reserve(token.size());
    for (char ch : token) {
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    for (const string& abbr : abbreviations) {
        if (lower == abbr) return true;
    }
    return false;
}

bool hasBoundaryAfter(const string& text, size_t after) {
    return after >= text.size() ||
           isSpaceChar(static_cast<unsigned char>(text[after]));
}

} // namespace

vector<string> splitSentences(const string& text) {
    vector<string> sentences;
    string current;

    auto flush = [&]() {
        string sentence = trimAndNormalize(current);
        if (!sentence.empty()) sentences.push_back(sentence);
        current.clear();
    };

    size_t i = 0;
    while (i < text.size()) {
        size_t punct_len = 0;
        if (isEndPunctuation(text, i, punct_len)) {
            bool is_period = (punct_len == 1 && text[i] == '.');
            current.append(text, i, punct_len);
            i += punct_len;

            // Забираем подряд идущие знаки препинания и закрывающие кавычки.
            while (i < text.size()) {
                size_t next_len = 0;
                if (isEndPunctuation(text, i, next_len)) {
                    current.append(text, i, next_len);
                    i += next_len;
                } else if (isClosingAt(text, i, next_len)) {
                    current.append(text, i, next_len);
                    i += next_len;
                } else {
                    break;
                }
            }

            bool boundary = hasBoundaryAfter(text, i);
            if (is_period && looksLikeAbbreviation(current)) {
                boundary = false;
            }
            if (boundary) flush();
        } else {
            current += text[i];
            ++i;
        }
    }
    flush();
    return sentences;
}

string formatNumberedSentences(const vector<string>& sentences) {
    string result;
    for (size_t i = 0; i < sentences.size(); ++i) {
        result += std::to_string(i + 1) + ". " + sentences[i] + "\n";
    }
    return result;
}

bool resolveSentenceSource(const nlohmann::json& source,
                           const vector<string>& sentences,
                           string& quote) {
    if (!source.is_number_integer() && !source.is_number_unsigned()) {
        return false;
    }

    long long number = 0;
    try {
        if (source.is_number_unsigned()) {
            unsigned long long value = source.get<unsigned long long>();
            if (value > static_cast<unsigned long long>(std::numeric_limits<long long>::max())) {
                return false;
            }
            number = static_cast<long long>(value);
        } else {
            number = source.get<long long>();
        }
    } catch (...) {
        return false;
    }

    if (number < 1 || number > static_cast<long long>(sentences.size())) {
        return false;
    }

    quote = sentences[static_cast<size_t>(number - 1)];
    return true;
}
