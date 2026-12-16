#include "diagnostics.hpp"

#include <functional>
#include <iostream>
#include <stdexcept>
#include <utility>


static void require(bool condition)
{
    if (!condition) { throw std::runtime_error("Условие не выполнено"); }
}


static void rejects(const std::function<void()> &action)
{
    try { action(); }
    catch (const std::exception &) { return; }
    throw std::runtime_error("Ожидался отказ");
}


int main()
{
    const std::vector<std::pair<std::string, std::function<void()>>> tests = {
        {"позиция и сообщение", []
        {
            const auto log = parse_log("sample.cpp:3:7: error: invalid conversion\n");
            require(log.groups.size() == 1 && log.unparsed.empty());
            const auto &item = log.groups[0].primary;
            require(item.id == "D1" && item.kind == "error" && item.message == "invalid conversion");
            require(item.location.file == "sample.cpp" && item.location.line == 3 && item.location.column == 7);
            require(item.log_line == 1);
        }},
        {"связанные примечания", []
        {
            const auto log = parse_log("a.cpp:3:7: error: bad argument\na.cpp:1:2: note: declared here\n");
            require(log.groups.size() == 1 && log.groups[0].notes.size() == 1);
            require(log.groups[0].notes[0].id == "D2" && log.groups[0].notes[0].location.line == 1);
        }},
        {"независимые ошибки и общий контекст", []
        {
            const auto log = parse_log("a.cpp: In function 'int main()':\na.cpp:2:1: error: first\na.cpp:3:1: error: second\n");
            require(log.groups.size() == 2 && log.contexts.size() == 1);
            require(log.groups[0].context_indices == log.groups[1].context_indices);
            require(log.groups[1].primary.id == "D2");
        }},
        {"кадр инстанцирования", []
        {
            const auto log = parse_log("a.cpp: In instantiation of 'void f(T)':\na.cpp:9:4:   required from here\na.cpp:2:3: error: bad member\n");
            require(log.groups.size() == 1 && log.groups[0].context_indices.size() == 2);
            require(log.contexts[1].location.file == "a.cpp" && log.contexts[1].location.line == 9);
            require(log.contexts[1].log_line == 2 && log.unparsed.empty());
        }},
        {"контекст не переносится на другой файл без основания", []
        {
            const auto log = parse_log("a.cpp: In function 'f()':\na.cpp:1:2: error: first\nb.cpp:1:2: error: second\n");
            require(log.groups[0].context_indices.size() == 1 && log.groups[1].context_indices.empty());
        }},
        {"включения перед примечанием", []
        {
            const auto log = parse_log("a.cpp:2:3: error: deleted\nIn file included from /usr/include/c++/13/memory:78:\nlib.h:4:2: note: declared here\n");
            require(log.groups.size() == 1 && log.groups[0].notes.size() == 1);
            require(log.contexts[0].location.line == 78 && log.groups[0].context_indices.size() == 1);
        }},
        {"примечание без основной ошибки", []
        {
            const auto log = parse_log("a.cpp:1:2: note: candidate\na.cpp:2:2: note: another\n");
            require(log.groups.size() == 2 && log.groups[0].primary.kind == "note");
            require(log.groups[0].notes.empty());
        }},
        {"ANSI, OSC, BOM и CRLF", []
        {
            const auto log = parse_log("\xef\xbb\xbf\x1b[01mёж.cpp:3:7: \x1b[31mwarning: \x1b]8;;https://example.invalid\aопасность\x1b]8;;\a\x1b[0m\r\n");
            require(log.groups.size() == 1 && log.unparsed.empty());
            require(log.groups[0].primary.location.file == "ёж.cpp");
            require(log.groups[0].primary.message == "опасность");
            require(log.lines[0].find('\x1b') == std::string::npos);
        }},
        {"пути с пробелами и двоеточием", []
        {
            const auto log = parse_log("src/a: test.cpp:4:9: error: mistake\n");
            require(log.groups[0].primary.location.file == "src/a: test.cpp");
        }},
        {"без колонки", []
        {
            const auto log = parse_log("a.cpp:12: warning: risky\n");
            require(log.groups[0].primary.location.line == 12 && log.groups[0].primary.location.column == 0);
            const auto zero = parse_log("a.cpp:12:0: warning: risky\n");
            require(zero.groups[0].primary.location.line == 12 && zero.groups[0].primary.location.column == 0);
        }},
        {"сообщение драйвера без позиции", []
        {
            const auto log = parse_log("/usr/bin/g++-13: error: unrecognized option\n");
            require(log.groups.size() == 1 && log.groups[0].primary.location.file.empty());
        }},
        {"неподдерживаемые сообщения", []
        {
            const auto log = parse_log("collect2: error: ld returned 1 exit status\nошибка: неизвестно\n");
            require(log.groups.empty() && log.unparsed.size() == 2);
        }},
        {"шум не привязывает следующее примечание", []
        {
            const auto log = parse_log("a.cpp:1:2: error: first\n[2/3] Building another file\na.cpp:4:2: note: candidate\n");
            require(log.groups.size() == 2 && log.groups[0].notes.empty());
            require(log.unparsed.size() == 1 && log.unparsed[0].log_line == 2);
        }},
        {"контекст без диагностики не теряется", []
        {
            const auto log = parse_log("a.cpp: In function 'f()':\n");
            require(log.groups.empty() && log.unparsed.size() == 1);
        }},
        {"исходный код в оформлении GCC не создаёт ошибку", []
        {
            const auto log = parse_log("a.cpp:1:1: error: bad\n  1 | const char* text = \"fake.cpp:3:4: error: fake\";\n    | ^~~~~\n");
            require(log.groups.size() == 1 && log.unparsed.empty() && log.lines.size() == 3);
        }},
        {"пустой лог", []
        {
            const auto log = parse_log("\n \t\r\n");
            require(log.groups.empty() && log.unparsed.empty());
        }},
        {"обрывок оформления не считается пустым логом", []
        {
            for (const std::string text : {"  1 | source", " | ^~~~", "compilation terminated."})
            {
                const auto log = parse_log(text);
                require(log.groups.empty() && log.unparsed.size() == 1);
            }
        }},
        {"оборванное оформление не теряется молча", []
        {
            for (const std::string text : {"\x1b[31", "\x1b]8;;url", "\x1b"})
            {
                rejects([&] { parse_log(text); });
            }
        }},
        {"неверные номера строк", []
        {
            const auto log = parse_log("a.cpp:0:1: error: bad\na.cpp:9999999999999:1: error: bad\n");
            require(log.groups.empty() && log.unparsed.size() == 2);
        }},
        {"предел файла и строки", []
        {
            Limits limits;
            limits.max_log_bytes = 8;
            rejects([&] { parse_log("123456789", limits); });
            limits.max_log_bytes = 100;
            limits.max_line_bytes = 5;
            rejects([&] { parse_log("123456", limits); });
        }},
        {"предел количества сообщений и строк", []
        {
            Limits limits;
            limits.max_diagnostics = 1;
            rejects([&] { parse_log("a.cpp:1:1: error: one\na.cpp:2:1: error: two\n", limits); });
            limits.max_lines = 1;
            rejects([&] { parse_log("\n\n", limits); });
        }},
        {"предел контекста", []
        {
            Limits limits;
            limits.max_context_lines = 1;
            rejects([&] { parse_log("a.cpp: In instantiation of 'f()':\na.cpp:2:3: required from here\n", limits); });
        }},
        {"неверный UTF-8 и NUL", []
        {
            for (const std::string bad : {std::string("a\0b", 3), std::string("\xc0\xaf", 2),
                                         std::string("\xed\xa0\x80", 3), std::string("\xf4\x90\x80\x80", 4),
                                         std::string("\xe2\x82", 2)})
            {
                rejects([&] { parse_log(bad); });
            }
        }},
        {"длинная строка без рекурсивных регулярных выражений", []
        {
            const auto log = parse_log("a.cpp:1:1: error: " + std::string(60000, 'x'));
            require(log.groups.size() == 1 && log.groups[0].primary.message.size() == 60000);
        }}
    };
    int failed = 0;
    for (const auto &test : tests)
    {
        try { test.second(); std::cout << "OK: " << test.first << '\n'; }
        catch (const std::exception &error)
        {
            failed++;
            std::cerr << "FAIL: " << test.first << ": " << error.what() << '\n';
        }
    }
    std::cout << "Проверок: " << tests.size() << ", ошибок: " << failed << '\n';
    return failed == 0 ? 0 : 1;
}
