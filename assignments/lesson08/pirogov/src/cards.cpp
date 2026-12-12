#include "cards.hpp"

#include <sstream>
#include <stdexcept>

bool clean_line(const std::string& text) {
    for (unsigned char ch : text) {
        if (ch < 32 && ch != '\t') {
            return false;
        }
    }
    return true;
}

std::string trim(const std::string& text) {
    auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return "";
    }
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

int number(const Json& value, int minimum, int maximum) {
    if (!value.is_number_integer() || value < minimum || value > maximum) {
        throw std::runtime_error("Ожидалось целое число в допустимом диапазоне.");
    }
    return value.get<int>();
}

std::vector<std::string> split_note(const std::string& note) {
    std::istringstream input(note);
    std::vector<std::string> lines;
    std::string line;
    bool has_text = false;
    while (std::getline(input, line)) {
        line = trim(line);
        if (lines.size() == 24 || line.size() > 350 || !clean_line(line)) {
            throw std::runtime_error("Нужно до 24 строк, до 350 байт в каждой, без управляющих символов.");
        }
        lines.push_back(line);
        if (!line.empty() && line[0] != '#') {
            has_text = true;
        }
    }
    if (!has_text) {
        throw std::runtime_error("В конспекте нет текста для карточек.");
    }
    return lines;
}

bool valid_card(const Card& card) {
    return !trim(card.question).empty() && card.question.size() <= 240
        && clean_line(card.question) && clean_line(card.quote)
        && !trim(card.answer).empty() && card.quote.find(card.answer) != std::string::npos
        && !card.source.empty() && card.line > 0;
}

std::vector<Card> parse_cards(const std::string& reply,
    const std::vector<std::string>& lines, const std::string& source, int today) {
    Json data = Json::parse(reply);
    if (!data.is_object() || data.size() != 1 || !data.contains("cards")) {
        throw std::runtime_error("Модель должна вернуть объект с полем cards.");
    }
    const Json& items = data.at("cards");
    if (!items.is_array() || items.size() > 3) {
        throw std::runtime_error("В ответе модели ожидается массив до трёх карточек.");
    }
    std::vector<Card> cards;
    for (const Json& item : items) {
        if (!item.is_object() || item.size() != 2) {
            throw std::runtime_error("Карточка модели должна содержать question и line.");
        }
        int line = number(item.at("line"), 1, static_cast<int>(lines.size()));
        std::string quote = lines[line - 1];
        Card card{trim(item.at("question").get<std::string>()),
                  quote, source, quote, line, today};
        if (!valid_card(card) || quote[0] == '#') {
            throw std::runtime_error("Некорректный вопрос или ссылка на пустую строку либо заголовок.");
        }
        cards.push_back(card);
    }
    return cards;
}

bool duplicate(const std::vector<Card>& deck, const Card& candidate) {
    for (const Card& card : deck) {
        if (card.question == candidate.question || card.quote == candidate.quote) {
            return true;
        }
    }
    return false;
}

void grade(Card& card, int score, int today) {
    const int days[] = {1, 3, 7};
    if (score < 1 || score > 3) {
        throw std::runtime_error("Оценка должна быть от 1 до 3.");
    }
    card.due = today + days[score - 1];
    card.reviews++;
    card.last_grade = score;
}
