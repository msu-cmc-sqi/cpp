#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "config.h"
#include "http_client.h"
#include "request_construct.h"
#include "schedule.h"
#include "source_check.h"
#include "text_utils.h"
#include "test_framework.h"

using json = nlohmann::json;
using std::string;
using std::vector;

static string readFile(const string& path) {
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

int main() {
    TestRunner t;

    string parliament = readFile(string(PROJECT_SOURCE_DIR) + "/Texts/parliament_rf.txt");
    vector<string> sentences = splitSentences(parliament);
    loadConfig(string(PROJECT_SOURCE_DIR) + "/config.json");

    // 1. Корректная ссылка: номер 2 -> цитата про недоверие Правительству.
    string quote;
    bool ok = resolveSentenceSource(json(2), sentences, quote);
    t.check("01. Корректная ссылка на предложение 2",
            ok && quote.find("Правительству") != string::npos &&
                 quote.find("недоверие") != string::npos,
            "true, цитата содержит 'Правительству' и 'недоверие'",
            (ok ? "true" : "false") + string(", цитата: ") +
                (quote.size() > 80 ? quote.substr(0, 80) + "..." : quote));

    // 2. Неверная ссылка: номер 0.
    ok = resolveSentenceSource(json(0), sentences, quote);
    t.check("02. Неверная ссылка: номер 0",
            !ok, "false (карточка отклоняется)", ok ? "true" : "false");

    // 3. Неверная ссылка: номер за пределами текста.
    ok = resolveSentenceSource(json(99), sentences, quote);
    t.check("03. Неверная ссылка: номер 99 вне диапазона",
            !ok, "false (карточка отклоняется)", ok ? "true" : "false");

    // 4. Неверная ссылка: строка вместо числа.
    ok = resolveSentenceSource(json("Текст"), sentences, quote);
    t.check("04. Неверная ссылка: строка 'Текст'",
            !ok, "false (карточка отклоняется)", ok ? "true" : "false");

    // 5. Дубликат: тот же вопрос в другом регистре и без пунктуации.
    bool dup = contentsDuplicate(
        "Что делает Совет Федерации?", "Представляет интересы субъектов.",
        "Цитата",
        "что делает совет федерации", "Другой ответ.", "Другая цитата");
    t.check("05. Дубликат карточки (регистр/пунктуация/цитата)",
            dup, "true", dup ? "true" : "false");

    // 6. Не дубликат: разные вопросы и ответы.
    dup = contentsDuplicate("Вопрос A", "Ответ A", "Цитата A",
                            "Вопрос B", "Ответ B", "Цитата B");
    t.check("06. Разные карточки не считаются дубликатом",
            !dup, "false", dup ? "true" : "false");

    // 7. Пустой текст.
    vector<string> empty = splitSentences("");
    json empty_req = request_construct_1("", 1);
    t.check("07. Пустой текст: 0 предложений, запрос формируется",
            empty.empty() && empty_req.contains("messages"),
            "0 предложений, запрос с messages",
            std::to_string(empty.size()) + " предложений, messages: " +
                (empty_req.contains("messages") ? "есть" : "нет"));

    // 8. Недоступный сервер.
    string actual_server_result;
    bool got_error = false;
    try {
        sendHttpRequest("http://127.0.0.1:1/v1/chat/completions", "{}");
        actual_server_result = "ответ получен без ошибки";
    } catch (const std::exception& e) {
        got_error = true;
        actual_server_result = string("исключение: ") + e.what();
    }
    t.check("08. Недоступный сервер: ошибка сети",
            got_error && actual_server_result.find("Ошибка сети") != string::npos,
            "исключение с текстом 'Ошибка сети'",
            actual_server_result);

    // 9. Нумерация предложений в запросе к модели.
    json req = request_construct_1(parliament, 2);
    string user_msg = req["messages"][1]["content"].get<string>();
    t.check("09. Нумерованные предложения в запросе",
            user_msg.find("1. Федеральное Собрание") != string::npos &&
                user_msg.find("4. Основная схема") != string::npos &&
                user_msg.find("N = 2") != string::npos,
            "есть '1. ...', '4. ...', 'N = 2'",
            "длина сообщения: " + std::to_string(user_msg.size()) + " символов");

    // 10. JSON-схема ответа модели.
    json props = req["response_format"]["json_schema"]["schema"]
                    ["properties"]["cards"]["items"]["properties"];
    bool schema_ok = props["source"]["type"] == "integer" &&
                     props["source"]["minimum"] == 1 &&
                     props["source"]["maximum"] == 4 &&
                     props["question"]["maxLength"] == 160 &&
                     props["answer"]["maxLength"] == 300;
    t.check("10. Схема: source integer 1..4, лимиты длины",
            schema_ok,
            "source=integer[1..4], question<=160, answer<=300",
            props.dump());

    // 11. Сокращение слишком длинного ответа.
    string long_text(500, 'а');
    string limited = limitText(long_text, MAX_ANSWER_SENTENCES, MAX_ANSWER_CHARS);
    // 300 символов кириллицы в UTF-8 — до 600 байт, плюс 3 байта многоточия.
    t.check("11. Длинный ответ обрезается до 300 символов",
            splitSentences(limited).size() <= MAX_ANSWER_SENTENCES &&
                limited.size() <= MAX_ANSWER_CHARS * 2 + 1 &&
                limited.rfind("…", limited.size() - 3) != string::npos,
            "<= 3 предложений, <= 300 символов, многоточие в конце",
            std::to_string(splitSentences(limited).size()) + " предложений, " +
                std::to_string(limited.size()) + " байт");

    // 12. Расписание: плохая оценка -> завтра.
    string next_bad = nextReviewForScore(1, "2026-12-22");
    t.check("12. Плохая оценка 1 -> следующий показ завтра",
            next_bad == "2026-12-23", "2026-12-23", next_bad);

    // 13. Расписание: хорошая оценка -> через несколько дней.
    string next_good = nextReviewForScore(5, "2026-12-22");
    t.check("13. Хорошая оценка 5 -> следующий показ через 3 дня",
            next_good == "2026-12-25", "2026-12-25", next_good);

    // 14. Фильтр карточек к повторению.
    bool due_today = isDueOn("2026-12-22", "2026-12-22");
    bool not_due = isDueOn("2026-12-23", "2026-12-22");
    t.check("14. Карточка на будущем сроке не показывается раньше",
            due_today && !not_due,
            "сегодня due=true, будущее due=false",
            string("сегодня due=") + (due_today ? "true" : "false") +
                ", будущее due=" + (not_due ? "true" : "false"));

    // 15. Старая карточка без даты считается готовой к повторению.
    bool legacy_due = isDueOn("", "2026-12-22");
    t.check("15. Карточка без даты повторения показывается сразу",
            legacy_due, "true", legacy_due ? "true" : "false");

    return t.finish("CONTROL TESTS");
}
