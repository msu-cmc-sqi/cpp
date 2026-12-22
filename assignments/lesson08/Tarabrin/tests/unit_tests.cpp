#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "config.h"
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

    string parliament_path = string(PROJECT_SOURCE_DIR) + "/Texts/parliament_rf.txt";
    string october_path    = string(PROJECT_SOURCE_DIR) + "/Texts/october_revolution.txt";
    string parliament = readFile(parliament_path);
    string october    = readFile(october_path);

    // ==================== Ссылки на предложения ====================
    vector<string> sentences = splitSentences(parliament);
    t.checkEqInt("links: парламент разбит на 4 предложения", 4, sentences.size());
    t.checkEqInt("links: октябрьская революция — одно предложение",
                 1, splitSentences(october).size());

    string numbered = formatNumberedSentences(sentences);
    t.checkTrue("links: нумерация начинается с '1. '",
                numbered.rfind("1. Федеральное Собрание", 0) == 0);
    t.checkTrue("links: в нумерации есть '4. Основная схема'",
                numbered.find("\n4. Основная схема") != string::npos);

    string quote;
    t.checkTrue("links: корректная ссылка 2 принимается",
                resolveSentenceSource(json(2), sentences, quote));
    t.checkTrue("links: цитата 2 содержит 'недоверие'",
                quote.find("недоверие") != string::npos);
    t.checkTrue("links: цитата 2 содержит 'Правительству'",
                quote.find("Правительству") != string::npos);
    t.checkFalse("links: номер 0 отклоняется",
                 resolveSentenceSource(json(0), sentences, quote));
    t.checkFalse("links: отрицательный номер отклоняется",
                 resolveSentenceSource(json(-1), sentences, quote));
    t.checkFalse("links: номер за верхней границей отклоняется",
                 resolveSentenceSource(json(5), sentences, quote));
    t.checkFalse("links: строка 'Текст' отклоняется",
                 resolveSentenceSource(json("Текст"), sentences, quote));
    t.checkFalse("links: строка '2' отклоняется",
                 resolveSentenceSource(json("2"), sentences, quote));
    t.checkFalse("links: дробное число 2.5 отклоняется",
                 resolveSentenceSource(json(2.5), sentences, quote));
    t.checkFalse("links: null отклоняется",
                 resolveSentenceSource(json(nullptr), sentences, quote));

    vector<string> empty_sentences = splitSentences("");
    t.checkEqInt("links: пустой текст — 0 предложений", 0, empty_sentences.size());
    t.checkFalse("links: в пустом тексте ссылка 1 отклоняется",
                 resolveSentenceSource(json(1), empty_sentences, quote));

    // ==================== Формирование запроса ====================
    loadConfig(string(PROJECT_SOURCE_DIR) + "/config.json");
    json req = request_construct_1(parliament, 2);
    string user_msg = req["messages"][1]["content"].get<string>();
    t.checkTrue("request: текст отправлен с нумерацией '1. '",
                user_msg.find("1. Федеральное Собрание") != string::npos);
    t.checkTrue("request: текст отправлен с нумерацией '2. '",
                user_msg.find("2. Государственная Дума") != string::npos);
    json source_schema = req["response_format"]["json_schema"]["schema"]
                            ["properties"]["cards"]["items"]["properties"]["source"];
    t.checkEq("request: source — integer",
              "integer", source_schema["type"].get<string>());
    t.checkEqInt("request: source minimum = 1", 1, source_schema["minimum"].get<int>());
    t.checkEqInt("request: source maximum = 4", 4, source_schema["maximum"].get<int>());

    json empty_req = request_construct_1("", 1);
    t.checkEq("request: пустой текст не ломает формирование запроса",
              "flashcards",
              empty_req["response_format"]["json_schema"]["name"].get<string>());

    // ==================== Дубликаты и ограничение длины ====================
    t.checkTrue("duplicate: одинаковый вопрос с разным регистром/пунктуацией",
                contentsDuplicate("Что делает Совет Федерации?",
                                  "Ответ 1", "Цитата",
                                  "что делает совет федерации",
                                  "Ответ 2", "Другая цитата"));
    t.checkFalse("duplicate: разные карточки не считаются дубликатом",
                 contentsDuplicate("Вопрос 1", "Ответ 1", "Цитата 1",
                                   "Вопрос 2", "Ответ 2", "Цитата 2"));
    t.checkTrue("duplicate: одинаковые ответ и цитата",
                contentsDuplicate("Вопрос 1", "Один ответ.", "Одна цитата.",
                                  "Вопрос 2", "один ответ", "одна цитата"));
    string limited_answer = limitText(string(1000, 'а'), 3, MAX_ANSWER_CHARS);
    t.checkTrue("limit: длинный ответ обрезается до 300 символов",
                limited_answer.size() <= MAX_ANSWER_CHARS * 2 + 1 &&
                limited_answer.rfind("…", limited_answer.size() - 3) != string::npos);
    t.checkEqInt("limit: ответ из 5 предложений обрезается до 3",
                 3, splitSentences(limitText("Раз. Два. Три. Четыре. Пять.",
                                             MAX_ANSWER_SENTENCES,
                                             MAX_ANSWER_CHARS)).size());

    // ==================== Расчёт даты ====================
    t.checkTrue("date: 2026-12-22 корректна", isValidDate("2026-12-22"));
    t.checkTrue("date: 2024-02-29 корректна (високосный)", isValidDate("2024-02-29"));
    t.checkFalse("date: 2025-02-29 некорректна", isValidDate("2025-02-29"));
    t.checkFalse("date: 2026-13-01 некорректна", isValidDate("2026-13-01"));
    t.checkFalse("date: 22-12-2026 некорректна", isValidDate("22-12-2026"));
    t.checkFalse("date: пустая строка некорректна", isValidDate(""));

    t.checkEq("date: +0 дней", "2026-12-22", addDaysToDate("2026-12-22", 0));
    t.checkEq("date: +1 день", "2026-12-23", addDaysToDate("2026-12-22", 1));
    t.checkEq("date: +3 дня", "2026-12-25", addDaysToDate("2026-12-22", 3));
    t.checkEq("date: переход через месяц", "2026-02-01",
              addDaysToDate("2026-01-31", 1));
    t.checkEq("date: переход через год", "2027-01-01",
              addDaysToDate("2026-12-31", 1));
    t.checkEq("date: 28 февраля високосного года", "2024-02-29",
              addDaysToDate("2024-02-28", 1));
    t.checkEq("date: 28 февраля невисокосного года", "2025-03-01",
              addDaysToDate("2025-02-28", 1));
    t.checkEq("date: високосный февраль + 2 дня", "2024-03-01",
              addDaysToDate("2024-02-29", 1));
    t.checkEq("date: некорректная дата -> пустая строка", "",
              addDaysToDate("2025-02-29", 1));

    t.checkTrue("schedule: пустая дата — пора повторять",
                isDueOn("", "2026-12-22"));
    t.checkTrue("schedule: некорректная дата — пора повторять",
                isDueOn("abc", "2026-12-22"));
    t.checkTrue("schedule: дата в прошлом — пора повторять",
                isDueOn("2026-12-21", "2026-12-22"));
    t.checkTrue("schedule: дата сегодня — пора повторять",
                isDueOn("2026-12-22", "2026-12-22"));
    t.checkFalse("schedule: дата в будущем — рано",
                 isDueOn("2026-12-23", "2026-12-22"));

    t.checkEqInt("schedule: оценка 1 -> 1 день", 1, intervalDaysForScore(1));
    t.checkEqInt("schedule: оценка 2 -> 1 день", 1, intervalDaysForScore(2));
    t.checkEqInt("schedule: оценка 3 -> 3 дня", 3, intervalDaysForScore(3));
    t.checkEqInt("schedule: оценка 5 -> 3 дня", 3, intervalDaysForScore(5));
    t.checkEq("schedule: оценка 1 от 2026-12-22", "2026-12-23",
              nextReviewForScore(1, "2026-12-22"));
    t.checkEq("schedule: оценка 5 от 2026-12-22", "2026-12-25",
              nextReviewForScore(5, "2026-12-22"));
    t.checkTrue("schedule: todayDate() возвращает корректную дату",
                isValidDate(todayDate()));
    t.checkTrue("schedule: dateAfterDays(1) корректна",
                isValidDate(dateAfterDays(1)));

    return t.finish("UNIT TESTS");
}
