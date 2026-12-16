#include "search.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

using json = nlohmann::json;

namespace askfolder {
namespace {

bool is_stop_word(const std::string& w) {
    static const std::unordered_set<std::string> stops = {
        "и", "в", "во", "не", "что", "он", "на", "я", "с", "со", "как", "а", "то",
        "все", "она", "так", "его", "но", "да", "ты", "к", "у", "же", "вы", "за",
        "бы", "по", "только", "ее", "мне", "было", "вот", "от", "меня", "еще", "нет",
        "о", "из", "ему", "теперь", "когда", "или", "ни", "быть", "был", "до", "вас",
        "для", "мы", "их", "чем", "без", "под", "будет", "кто", "этот", "этого",
        "какой", "этом", "один", "мой", "чтобы", "сейчас", "где", "есть", "надо",
        "можно", "при", "два", "об", "после", "над", "тот", "через", "эти", "про",
        "the", "is", "in", "at", "of", "on", "and", "a", "to", "for", "with"
    };
    return stops.count(w) > 0;
}

// Усечение длинных русских окончаний (в UTF-8 кириллический символ = 2 байта)
std::string stem_russian(const std::string& token) {
    if (token.empty() || token.size() % 2 != 0) return token;
    for (std::size_t i = 0; i < token.size(); i += 2) {
        auto b = static_cast<unsigned char>(token[i]);
        if (b != 0xD0 && b != 0xD1) return token;
    }
    std::size_t chars = token.size() / 2;
    if (chars >= 7) return token.substr(0, token.size() - 4);
    if (chars >= 5) return token.substr(0, token.size() - 2);
    return token;
}

} // namespace

std::vector<std::string> tokenize(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;

    auto flush = [&]() {
        if (cur.size() >= 2 && !is_stop_word(cur)) {
            out.push_back(stem_russian(cur));
        }
        cur.clear();
    };

    for (std::size_t i = 0; i < text.size();) {
        auto b1 = static_cast<unsigned char>(text[i]);
        if (b1 < 0x80) {
            if (std::isalnum(b1)) {
                cur.push_back(static_cast<char>(std::tolower(b1)));
            } else {
                flush();
            }
            ++i;
            continue;
        }
        if ((b1 == 0xD0 || b1 == 0xD1) && i + 1 < text.size()) {
            auto b2 = static_cast<unsigned char>(text[i + 1]);
            if ((b1 == 0xD0 && b2 == 0x81) || (b1 == 0xD1 && b2 == 0x91)) {
                cur.push_back(static_cast<char>(0xD0));
                cur.push_back(static_cast<char>(0xB5)); // Ё/ё -> е
            } else if (b1 == 0xD0 && b2 >= 0x90 && b2 <= 0x9F) {
                cur.push_back(static_cast<char>(0xD0));
                cur.push_back(static_cast<char>(b2 + 0x20));
            } else if (b1 == 0xD0 && b2 >= 0xA0 && b2 <= 0xAF) {
                cur.push_back(static_cast<char>(0xD1));
                cur.push_back(static_cast<char>(b2 - 0x20));
            } else if ((b1 == 0xD0 && b2 >= 0xB0 && b2 <= 0xBF) ||
                       (b1 == 0xD1 && b2 >= 0x80 && b2 <= 0x8F)) {
                cur.push_back(static_cast<char>(b1));
                cur.push_back(static_cast<char>(b2));
            } else {
                flush();
            }
            i += 2;
            continue;
        }
        flush();
        if ((b1 & 0xE0) == 0xC0) i += 2;
        else if ((b1 & 0xF0) == 0xE0) i += 3;
        else if ((b1 & 0xF8) == 0xF0) i += 4;
        else ++i;
    }
    flush();
    return out;
}

std::vector<SearchHit> search_chunks(
    const DocumentIndex& index,
    const std::string& query,
    std::size_t top_k,
    double min_score
) {
    if (index.chunks.empty() || top_k == 0) return {};

    std::vector<std::string> q_tokens;
    std::unordered_set<std::string> seen_q;
    for (const auto& t : tokenize(query)) {
        if (seen_q.insert(t).second) q_tokens.push_back(t);
    }
    if (q_tokens.empty()) return {};

    const std::size_t N = index.chunks.size();
    std::vector<std::unordered_map<std::string, std::size_t>> tf(N);
    std::vector<std::size_t> len(N, 0);
    std::unordered_map<std::string, std::size_t> df;
    double total_len = 0.0;

    for (std::size_t i = 0; i < N; ++i) {
        auto toks = tokenize(index.chunks[i].content);
        len[i] = toks.size();
        total_len += static_cast<double>(toks.size());
        std::unordered_set<std::string> uniq;
        for (const auto& t : toks) {
            ++tf[i][t];
            if (uniq.insert(t).second) ++df[t];
        }
    }

    double avg_dl = total_len > 0.0 ? total_len / static_cast<double>(N) : 1.0;
    constexpr double k1 = 1.2, b = 0.75;

    std::vector<SearchHit> hits;
    for (std::size_t i = 0; i < N; ++i) {
        double score = 0.0;
        for (const auto& qt : q_tokens) {
            auto it = tf[i].find(qt);
            if (it == tf[i].end()) continue;
            double f = static_cast<double>(it->second);
            double d = static_cast<double>(df[qt]);
            double idf = std::log((static_cast<double>(N) - d + 0.5) / (d + 0.5) + 1.0);
            double norm = 1.0 - b + b * (static_cast<double>(len[i]) / avg_dl);
            score += idf * ((f * (k1 + 1.0)) / (f + k1 * norm));
        }
        if (score >= min_score) {
            hits.push_back(SearchHit{index.chunks[i], score});
        }
    }

    std::sort(hits.begin(), hits.end(), [](const SearchHit& a, const SearchHit& b) {
        if (std::abs(a.score - b.score) > 1e-9) return a.score > b.score;
        return a.chunk.id < b.chunk.id;
    });
    if (hits.size() > top_k) hits.resize(top_k);
    return hits;
}

VerifiedAnswer verify_model_answer(
    const std::string& raw_model_text,
    const std::vector<SearchHit>& candidates
) {
    std::size_t l = raw_model_text.find('{');
    std::size_t r = raw_model_text.rfind('}');
    if (l == std::string::npos || r == std::string::npos || r < l) {
        throw std::runtime_error("Ответ модели не содержит JSON");
    }

    json j;
    try {
        j = json::parse(raw_model_text.substr(l, r - l + 1));
    } catch (const json::parse_error& e) {
        throw std::runtime_error(std::string("Невалидный JSON от модели: ") + e.what());
    }

    if (!j.is_object() || !j.contains("answer") || !j["answer"].is_string()) {
        throw std::runtime_error("Неверная схема JSON в ответе модели");
    }

    VerifiedAnswer res;
    res.found = j.value("found", false);
    res.answer = j["answer"].get<std::string>();

    if (!res.found) {
        res.answer = "В источниках не найдено.";
        return res;
    }
    if (!j.contains("sources") || !j["sources"].is_array()) {
        throw std::runtime_error("В ответе модели отсутствует массив 'sources'");
    }

    std::unordered_set<std::size_t> used;
    for (const auto& s : j["sources"]) {
        if (!s.is_number_integer()) continue;
        long idx = s.get<long>();
        if (idx >= 1 && static_cast<std::size_t>(idx) <= candidates.size()) {
            std::size_t pos = static_cast<std::size_t>(idx - 1);
            if (used.insert(pos).second) {
                res.sources.push_back(candidates[pos]);
            }
        }
    }

    // Если модель не подтвердила ответ ни одним реальным источником — блокируем
    if (res.sources.empty()) {
        res.found = false;
        res.answer = "В источниках не найдено.";
    }
    return res;
}

} // namespace askfolder