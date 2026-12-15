// Офлайн-тесты. Вместо HTTP здесь подставляем строки, похожие на ответы сервера.
#include "files.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {

using namespace blackbox;
using nlohmann::json;

// В отличие от assert, эта проверка работает и в сборке Release.
// condition — ожидаемый результат проверки. Если он false, message объяснит, что пошло не так.
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// Для неверных данных ждём исключение и проверяем характерный текст ошибки.
// Шаблон принимает любое действие, которое можно вызвать как action(), например лямбду.
template <typename Action>
void expect_error(Action action, const std::string& phrase) {
    try {
        // Запускаем операцию, от которой ждём ошибку.
        action();
    } catch (const std::exception& error) {
        // Ищем ожидаемый фрагмент внутри фактической ошибки. Текст целиком совпадать не обязан.
        check(std::string(error.what()).find(phrase) != std::string::npos, error.what());
        return;
    }
    // Если дошли сюда, операция неожиданно завершилась успешно. Это провал теста.
    throw std::runtime_error("expected error: " + phrase);
}

// Строка становится потоком, поэтому тест вызывает тот же парсер, что и CLI.
std::vector<Event> log_from(const std::string& text) {
    // Поток читает из памяти. Тесту не нужно готовить отдельный файл на диске.
    std::istringstream input(text);
    return parse_log(input);
}

// Имитируем внешний JSON API. В content лежит вложенный JSON в виде строки.
// content — данные модели, reason — признак завершения. При пропуске reason используется stop.
std::string api_reply(const std::string& content, const std::string& reason = "stop") {
    // Собираем внешний объект с массивом из одного ответа. dump() превращает его в строку.
    return json{{"choices", json::array({
        {{"finish_reason", reason}, {"message", {{"content", content}}}}
    })}}.dump();
}

// Проверяем нумерацию после пустой строки, BOM, CRLF и переход через високосный день.
void test_parser() {
    // Соседние литералы складываются в один лог. В нём две записи и пустая физическая строка.
    auto events = log_from("\xEF\xBB\xBF" "2024-02-29T23:59:59Z INFO app Готово\r\n"
                           "\r\n2024-03-01T00:00:00Z WARN app retry  \r\n");
    check(events.size() == 2 && events[1].line == 3, "original line numbers must survive blank lines");
    check(events[0].message == "Готово" && events[1].message == "retry", "UTF-8 and trimming");
    // Между 23:59:59 и полуночью проходит одна секунда, даже при смене месяца.
    check(events[1].seconds - events[0].seconds == 1, "midnight on leap day");
    // Проверяем календарные ошибки и строки, которые не соответствуют формату лога.
    expect_error([] { parse_time("1900-02-29T01:00:00Z"); }, "calendar");
    expect_error([] { parse_time("2024-12-01T24:00:00Z"); }, "calendar");
    expect_error([] { parse_time("2024-12-01T01:00:00+00:00"); }, "timestamp");
    expect_error([] { log_from("2026-01-01T00:00:00Z FATAL svc bug\n"); }, "log line 1");
    expect_error([] { log_from("2026-01-01T00:00:00Z INFO svc\n"); }, "1-320");
    expect_error([] { log_from("\n \n"); }, "no events");
}

// Лог намеренно не по порядку. В нём есть повторы, посторонняя запись и явная причина.
Selection test_selection() {
    const auto events = log_from(
        "2026-01-01T08:03:00Z ERROR other outside filter\n"
        "2026-01-01T08:00:59Z ERROR api CAUSE: port busy\n"
        "2026-01-01T08:01:00Z ERROR api startup failed\n"
        "2026-01-01T08:00:50Z WARN api retry\n"
        "2026-01-01T08:00:51Z WARN api retry\n"
        "2026-01-01T08:00:52Z INFO unrelated metrics\n"
        "2026-01-01T08:01:01Z WARN db slow login\n");
    // В {} заполняем поля Filter по порядку: минимальный уровень, нижняя и верхняя границы.
    Filter filter{Level::warn, parse_time("2026-01-01T08:00:50Z"),
                  parse_time("2026-01-01T08:01:01Z")};
    const auto result = select_events(events, filter);
    // После фильтра остаются пять событий. Два одинаковых WARN объединяются в одну группу.
    check(result.matched == 5 && result.events.size() == 4, "inclusive filters and grouping");
    // По исходным номерам подтверждаем, что выбраны отдельные строки сбоя и причины.
    check(result.anchor->line == 3 && result.explicit_cause->line == 2, "anchor and cause");
    check(result.events[0].event.line == 5 && result.events[0].count == 2, "nearest repeated event");
    // back() возвращает последний элемент хронологии. В примере это соседний WARN компонента db.
    check(result.events.back().event.line == 7, "nearby cross-component warning");
    // Двигаем начало окна. Сначала остаётся ровно одна WARN, затем не остаётся событий.
    filter.from = parse_time("2026-01-01T08:01:01Z");
    check(select_events(events, filter).anchor->line == 7, "WARN fallback");
    filter.from = parse_time("2026-01-01T08:01:02Z");
    check(!select_events(events, filter).anchor, "empty selection");
    // Эту же проверенную выборку дальше использует тест JSON и отчёта.
    return result;
}

// Причина первой ошибки не переносится на следующий сбой того же компонента.
void test_cause_boundary() {
    const auto events = log_from(
        "2026-01-01T10:00:00Z ERROR api CAUSE: port 8080 already in use\n"
        "2026-01-01T10:00:00Z ERROR cache Cache failed\n"
        "2026-01-01T10:00:01Z ERROR api Startup failed\n"
        "2026-01-01T10:01:00Z ERROR api Database connection failed\n");
    // {} создаёт стандартный Filter. Последняя ошибка api — сбой подключения к базе на строке 4.
    const auto later = select_events(events, {});
    check(later.anchor && later.anchor->line == 4 && !later.explicit_cause,
          "an intermediate error from the same component must block the old cause");
    // Старая причина остаётся в хронологии. В данных для модели явной причины уже нет.
    check(later.events.size() == 3 && later.events.front().event.line == 1,
          "the boundary applies only to explicit cause selection");
    const auto request = make_request({8088, "test-model", 5}, later);
    // messages[1] — сообщение с данными, его content разбираем как отдельный JSON.
    const auto facts = json::parse(request.at("messages").at(1).at("content").get<std::string>());
    check(facts.at("explicit_cause_line").is_null(), "later incident must not claim the old cause");
    // Подставляем готовый ответ модели и строим строку отчёта в памяти. HTTP и запись файла не нужны.
    const auto report = render_report("example.txt", "output.md", {}, later,
                                      Explanation{"Database connection failed", "Check the database", {4}}, 0);
    check(report.find("Status: hypothesis only") != std::string::npos,
          "the report must mark the cause as unknown");

    // Если ограничить интервал первым сбоем, ERROR другого компонента не мешает найти причину.
    Filter filter;
    filter.to = parse_time("2026-01-01T10:00:01Z");
    const auto first = select_events(events, filter);
    check(first.anchor && first.anchor->line == 3 && first.explicit_cause &&
          first.explicit_cause->line == 1, "the first incident keeps its own cause");
}

// При избытке разных сообщений проверяем предел выборки и сохранение двух ключевых строк.
void test_budget() {
    std::ostringstream input;
    input << "2026-01-01T00:00:00Z ERROR api CAUSE: port busy\n";
    // Число i делает сообщения worker разными, поэтому каждое может занять отдельную группу.
    for (int i = 0; i < 14; ++i) {
        input << "2026-01-01T00:01:00Z ERROR worker retry " << i << '\n';
    }
    input << "2026-01-01T00:01:00Z ERROR api startup failed\n";
    const auto result = select_events(log_from(input.str()), {});
    // Проверяем лимит, а по front()/back() убеждаемся, что первая и последняя нужные строки на месте.
    check(result.events.size() == 10 && result.anchor->line == 16 && result.explicit_cause &&
          result.explicit_cause->line == 1 &&
          result.events.front().event.line == 1 && result.events.back().event.line == 16,
          "selection cap must keep cause and anchor");
}

// Получаем выборку из test_selection и проверяем запрос, ответ и Markdown на одних данных.
void test_model_and_report(const Selection& selection) {
    // Проверяем форму JSON-запроса, включая вложенную схему и разрешённые ссылки.
    const auto request = make_request({8088, "test-model", 5}, selection);
    // По цепочке at открываем вложенную схему, не копируя её.
    const auto& schema = request.at("response_format").at("json_schema").at("schema");
    check(schema.at("required").size() == 3,
          "schema must be inside the llama-server schema wrapper");
    check(schema.at("properties").at("evidence_lines").at("items").at("enum").size() == 4,
          "schema restricts citations to transmitted lines");
    const auto sent = json::parse(request.at("messages").at(1).at("content").get<std::string>());
    check(sent.at("events").size() == 4 && sent.at("incident_line") == 3, "only selected context");
    // В ответах меняем только номера ссылок, чтобы отдельно проверить их правила.
    // lines уже содержит фрагмент JSON вроде [2,3]. Лямбда подставляет его в тело ответа.
    const auto check_lines = [&](const std::string& lines) {
        return parse_explanation(api_reply(
            "{\"summary\":\"<untrusted>\",\"first_check\":\"Check the port\",\"evidence_lines\":" +
            lines + "}"), selection);
    };
    const auto valid = check_lines("[2,3]");
    // Для векторов == проверяет длину, значения и их порядок.
    check(valid.lines == std::vector<int>({2,3}), "valid model reply");
    // Проверяем строку из-за пределов выборки, переполнение int, дробь и повтор номера.
    expect_error([&] { check_lines("[3,6]"); }, "unknown evidence line");
    expect_error([&] { check_lines("[4294967299]"); }, "unknown evidence line");
    expect_error([&] { check_lines("[3.0]"); }, "unknown evidence line");
    expect_error([&] { check_lines("[3,3]"); }, "duplicate evidence line");
    expect_error([&] { parse_explanation(api_reply("bad"), selection); }, "invalid model response");
    expect_error([&] { parse_explanation(api_reply("{}", "length"), selection); }, "incomplete");
    // Проверяем статус отчёта, пробел в адресе ссылки и экранирование текста модели.
    const auto report = render_report("example log.txt", "output.md", {}, selection, valid, 123);
    check(report.find("cause stated by the log") != std::string::npos &&
          report.find("example%20log.txt#L2") != std::string::npos &&
          report.find("\\<untrusted\\>") != std::string::npos, "citation/escaping in report");
    // Пустая выборка и пустой optional дают короткий отчёт без интерпретации модели.
    check(render_report("example.txt", "output.md", {}, {}, {}, 0).find("no incident") !=
          std::string::npos, "no incident report without a model");
}

}  // namespace

int main() {
    // Любая неудачная проверка даёт код 1, по которому CTest отмечает тест как упавший.
    try {
        // Тесты идут по очереди. Если любой бросит исключение, выполнение перейдёт в catch.
        test_parser();
        const auto selection = test_selection();
        test_cause_boundary();
        test_budget();
        test_model_and_report(selection);
        std::cout << "Parser, selection, model validation and report passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failed: " << error.what() << '\n';
        return 1;
    }
}
