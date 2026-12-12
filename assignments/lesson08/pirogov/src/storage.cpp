#include "cards.hpp"

#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#endif

std::string read_text(const fs::path& path, int limit) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Не удалось открыть: " + path.u8string());
    }
    std::string text(limit + 1, '\0');
    file.read(text.data(), limit + 1);
    if (file.bad() || file.gcount() > limit) {
        throw std::runtime_error("Ошибка чтения или файл слишком большой: " + path.u8string());
    }
    text.resize(static_cast<std::size_t>(file.gcount()));
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        text.erase(0, 3);
    }
    return text;
}

Config load_config(const fs::path& path) {
    Json data = Json::parse(read_text(path, 4096));
    std::string model = trim(data.at("model").get<std::string>());
    fs::path deck = fs::u8path(data.at("deck").get<std::string>());
    if (model.empty() || deck.empty() || deck.has_root_path()) {
        throw std::runtime_error("Укажите имя модели и относительный путь к колоде.");
    }
    return {number(data.at("port"), 1, 65535), model,
            number(data.at("timeout_seconds"), 1, 600), path.parent_path() / deck};
}

std::vector<Card> load_deck(const fs::path& path) {
    if (!fs::exists(path)) {
        return {};
    }
    Json data = Json::parse(read_text(path, 2000000));
    if (!data.is_object() || data.at("version") != 1 || !data.at("cards").is_array()) {
        throw std::runtime_error("Неизвестный формат колоды.");
    }
    std::vector<Card> deck;
    for (const Json& item : data.at("cards")) {
        Card card{item.at("question").get<std::string>(),
                  item.at("answer").get<std::string>(),
                  item.at("source").get<std::string>(),
                  item.at("quote").get<std::string>(),
                  number(item.at("line"), 1, 24), number(item.at("due"), 0, 3000000),
                  number(item.at("reviews"), 0, 1000000000),
                  number(item.at("last_grade"), 0, 3)};
        if (!valid_card(card)) {
            throw std::runtime_error("В колоде есть некорректная карточка.");
        }
        deck.push_back(card);
    }
    return deck;
}

void save_deck(const fs::path& path, const std::vector<Card>& deck) {
    Json items = Json::array();
    for (const Card& card : deck) {
        items.push_back({{"question", card.question}, {"answer", card.answer},
            {"source", card.source}, {"quote", card.quote}, {"line", card.line},
            {"due", card.due}, {"reviews", card.reviews}, {"last_grade", card.last_grade}});
    }
    std::string text = Json{{"version", 1}, {"cards", items}}.dump(2);
    if (text.size() + 1 > 2000000) {
        throw std::runtime_error("В колоде закончилось место.");
    }
    fs::path temp = path;
    temp += ".tmp";
    std::ofstream file(temp, std::ios::binary);
    file << text << '\n';
    file.close();
    if (!file) {
        throw std::runtime_error("Не удалось записать временный файл колоды.");
    }
#ifdef _WIN32
    // Заменяем старую колоду только после завершения записи.
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        throw std::runtime_error("Не удалось заменить файл колоды.");
    }
#else
    fs::rename(temp, path);
#endif
}

void export_deck(const fs::path& path, const std::vector<Card>& deck) {
    if (fs::exists(path)) {
        throw std::runtime_error("Для экспорта укажите имя нового файла.");
    }
    std::ofstream file(path, std::ios::binary);
    for (const Card& card : deck) {
        file << "Вопрос: " << card.question << "\nОтвет: " << card.answer
             << "\nИсточник: " << card.source << ':' << card.line
             << "\nЦитата: " << card.quote << "\n\n";
    }
    file.close();
    if (!file) {
        throw std::runtime_error("Не удалось записать экспорт.");
    }
}
