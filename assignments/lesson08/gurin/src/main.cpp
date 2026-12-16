#include "analysis.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>


static void help()
{
    std::cout << R"(Разбор диагностик GCC 13
cpp-explain analyze --log FILE [параметры]
  --log FILE        Английский текстовый лог GCC в UTF-8
  --root DIR        Разрешить чтение исходников из DIR
  --build-dir DIR   Где запускали GCC (по умолчанию корень исходников)
  --group G2        Выбрать группу (по умолчанию первая ошибка, иначе G1)
  --explain         Запросить объяснение у локального llama-server
  --out DIR         Создать новый каталог с report.md и report.json
  --format FORMAT   Вывод в stdout, text или json
  --config FILE     Лимиты, порт и таймаут в JSON
  --help            Эта справка
Для --group, --build-dir и --explain нужен --root.
Коды выхода: 0 — разбор выполнен, 1 — ошибка ввода или записи,
2 — лог не распознан, 3 — запрошенное объяснение недоступно.
)";
}


static Settings read_config(const std::string &path)
{
    Settings settings;
    auto &limits = settings.limits;
    Limits config_limits;
    config_limits.max_log_bytes = 65536;
    auto callback = [](int depth, json::parse_event_t, json &) -> bool
    {
        if (depth > 2) { throw std::runtime_error("В конфигурации не должно быть вложенных объектов."); }
        return true;
    };
    const auto config = json::parse(read_log(path, config_limits), callback);
    if (!config.is_object()) { throw std::runtime_error("Конфигурация должна быть JSON-объектом."); }
    for (const auto &entry : config.items())
    {
        const auto &key = entry.key();
        std::size_t maximum = 0;
        if (key == "max_log_bytes") { maximum = 64 * 1024 * 1024; }
        else if (key == "max_line_bytes") { maximum = 1024 * 1024; }
        else if (key == "port") { maximum = 65535; }
        else if (key == "timeout_seconds") { maximum = 600; }
        else { throw std::runtime_error("Неизвестный параметр конфигурации: " + key); }
        const auto &value = entry.value();
        if (!value.is_number_integer() || value < 1 || value > maximum)
        {
            throw std::runtime_error("Параметр " + key + " должен быть положительным целым, не больше " + std::to_string(maximum));
        }
        if (key == "max_log_bytes") { limits.max_log_bytes = value.get<std::size_t>(); }
        else if (key == "port") { settings.port = value.get<long>(); }
        else if (key == "timeout_seconds") { settings.timeout_seconds = value.get<long>(); }
        else { limits.max_line_bytes = value.get<std::size_t>(); }
    }
    return settings;
}


static json analyze(const ParsedLog &log, const std::string &id, const std::string &root,
                    const std::string &build_dir, bool ask, const Settings &settings)
{
    auto selected = std::find_if(log.groups.begin(), log.groups.end(), [&](const Group &group)
    {
        if (!id.empty()) { return group.id == id; }
        return group.primary.kind == "error" || group.primary.kind == "fatal error";
    });
    if (selected == log.groups.end())
    {
        if (!id.empty()) { throw std::runtime_error("Нет группы " + id); }
        selected = log.groups.begin();
    }
    auto result = sources(log, *selected, root, build_dir);
    result["diagnostic"] = selected->primary.kind + ": " + selected->primary.message;
    if (selected->primary.message.find("[-Wreturn-local-addr]") != std::string::npos)
    {
        result["check"] = "Проверьте тип возврата функции. Замены выражения в return может быть недостаточно. "
                          "Если нужно вернуть число по значению, используйте int вместо const int& или int*.";
    }
    if (!ask) { return result; }
    if (result["snippets"].empty())
    {
        result["error"] = "Нет доступных строк кода. Запрос не отправлен.";
        return result;
    }
    const auto start = std::chrono::steady_clock::now();
    try { result["answer"] = explain(result, settings); }
    catch (const std::runtime_error &error) { result["error"] = error.what(); }
    result["model_ms"] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return result;
}


int main(int argc, char **argv)
{
    try
    {
        if (argc == 1 || (argc == 2 && std::string(argv[1]) == "--help")) { help(); return 0; }
        if (std::string(argv[1]) != "analyze") { throw std::runtime_error("Неизвестная команда. Используйте analyze или --help."); }
        std::string path, root, build_dir, group, out;
        bool ask = false;
        std::string format = "text";
        std::string config;
        std::set<std::string> seen;
        for (int i = 2; i < argc; i++)
        {
            const std::string option = argv[i];
            if (option == "--help") { help(); return 0; }
            if (!seen.insert(option).second) { throw std::runtime_error("Повторный параметр: " + option); }
            if (option == "--explain") { ask = true; continue; }
            if (i + 1 == argc || std::string(argv[i + 1]).compare(0, 2, "--") == 0)
            {
                throw std::runtime_error("Нужно значение для " + option);
            }
            const std::string value = argv[++i];
            if (value.empty()) { throw std::runtime_error("Пустое значение для " + option); }
            if (option == "--log") { path = value; }
            else if (option == "--format") { format = value; }
            else if (option == "--config") { config = value; }
            else if (option == "--root") { root = value; }
            else if (option == "--build-dir") { build_dir = value; }
            else if (option == "--group") { group = value; }
            else if (option == "--out") { out = value; }
            else { throw std::runtime_error("Неизвестный параметр: " + option); }
        }
        if (path.empty()) { throw std::runtime_error("Укажите --log FILE."); }
        if (format != "text" && format != "json") { throw std::runtime_error("Формат должен быть text или json."); }
        if (root.empty() && (ask || !build_dir.empty() || !group.empty()))
            throw std::runtime_error("Укажите --root DIR.");
        if (!out.empty() && std::filesystem::exists(out))
            throw std::runtime_error("Каталог уже существует. Выберите новый путь для --out.");
        const Settings settings = config.empty() ? Settings{} : read_config(config);
        const auto &limits = settings.limits;
        const auto started = std::chrono::steady_clock::now();
        const auto log = parse_log(read_log(path, limits), limits);
        const double elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        const std::string status = log.groups.empty() ? (log.unparsed.empty() ? "empty" : "unrecognized")
                                                     : (log.unparsed.empty() ? "parsed" : "partial");
        auto result = report(log, status, elapsed);
        if (!root.empty() && (!log.groups.empty() || !group.empty()))
            result["selection"] = analyze(log, group, root, build_dir, ask, settings);
        if (!out.empty()) { save(result, out); }
        if (format == "json") { std::cout << result.dump(2) << '\n'; }
        else { std::cout << render(result, false); }
        if (status == "unrecognized")
        {
            std::cerr << "Диагностики не распознаны. Нужен текстовый лог GCC 13 на английском языке.\n";
        }
        else if (status == "partial") { std::cerr << "Разбор неполный: часть строк не интерпретирована.\n"; }
        if (!std::cout) { throw std::runtime_error("Не удалось записать результат в stdout."); }
        if (status == "unrecognized") { return 2; }
        if (ask && (!result.contains("selection") || !result["selection"].contains("answer")))
        {
            std::cerr << "Объяснение не получено. Проверьте диагностики и контекст.\n";
            return 3;
        }
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
