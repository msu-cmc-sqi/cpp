#include "protocol.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <nlohmann/json.hpp>

namespace {
using nlohmann::json;

void expect(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string(message));
    }
}

template<class Operation>
void expect_error(Operation operation, std::string_view message) {
    try {
        operation();
    } catch (const std::exception& error) {
        expect(std::string_view(error.what()).find(message) != std::string_view::npos,
               error.what());
        return;
    }
    throw std::runtime_error("Ожидалась ошибка: " + std::string(message));
}

Transcript parse(const std::string& text) {
    std::istringstream input(text);
    return read_transcript(input);
}

json sample() {
    return json::parse(R"({"records":[
      {"id":1,"type":"decision","status":"replaced","text":"Сдать в пятницу","references":[1],"replaced_by":2},
      {"id":2,"type":"decision","status":"active","text":"Сдать в понедельник","references":[2],"replaced_by":null},
      {"id":3,"type":"task","status":"active","text":"Сверить цифры","references":[3],"replaced_by":null,"assignee":null,"due":null}
    ]})");
}
}

int main() {
    try {
        auto transcript = parse("1. Маша: Сдать в пятницу.\r\n\n"
                                "2. Маша: Переносим на понедельник.\n"
                                "3. Илья: Нужно сверить цифры: итог и суммы.\n");
        expect(transcript.size() == 3, "Импорт реплик");
        expect(transcript.at(3).text == "Нужно сверить цифры: итог и суммы.", "Текст с двоеточием");
        expect_error([] { parse("1. Маша: Первая\n1. Илья: Вторая\n"); }, "Повтор номера");
        expect_error([] { parse("Неверная строка\n"); }, "формат строки");
        expect_error([] { parse("\n"); }, "стенограмму");

        auto draft = sample();
        auto protocol = render_protocol(transcript, draft);
        expect(protocol.find("заменено решением № 2") != std::string::npos, "Замена решения");
        expect(protocol.find("Исполнитель — не указано") != std::string::npos, "Неизвестный исполнитель");
        expect(protocol.find("](#turn-3)") != std::string::npos, "Ссылка на исходную реплику");
        draft["records"][2]["assignee"] = "Илья";
        expect(render_protocol(transcript, draft).find("Исполнитель — Илья") != std::string::npos,
               "Ручная правка исполнителя");
        draft["records"][2]["assignee"] = "Анна";
        expect_error([&] { render_protocol(transcript, draft); }, "списке участников");

        draft = sample();
        draft["records"][2]["references"] = {99};
        expect_error([&] { render_protocol(transcript, draft); }, "Некорректная ссылка");
        draft = sample();
        draft["records"][2]["references"] = json::array();
        expect_error([&] { render_protocol(transcript, draft); }, "должны быть ссылки");
        draft = sample();
        draft["records"][1]["status"] = "replaced";
        draft["records"][1]["replaced_by"] = 1;
        expect_error([&] { render_protocol(transcript, draft); }, "цикл замен");
        render_protocol(transcript, {{"records", json::array()}});
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
