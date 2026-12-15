// Точка входа CLI. Здесь связываем чтение файлов, отбор событий, модель и отчёт.
#include "files.hpp"

#include <chrono>
#include <iostream>
#include <stdexcept>

// Windows API нужен для UTF-8 вывода в консоль. NOMINMAX убирает конфликтующие макросы min/max.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

// Безымянное пространство имён скрывает вспомогательные функции от других .cpp.
namespace {

// Справка показывает обязательные пути, необязательные параметры и формат входа.
// void — возвращаемого значения нет. Эффект функции — текст в терминале.
void print_help() {
    // cout — стандартный вывод. Операторы << отправляют фрагменты подряд, \n переносит строку.
    std::cout << "Usage: blackbox INPUT.txt OUTPUT.md [options]\n"
              << "Options:\n"
              << "  --config PATH       JSON settings (default config.json)\n"
              << "  --min-level LEVEL   DEBUG, INFO, WARN or ERROR (default DEBUG)\n"
              << "  --from UTC          Inclusive lower bound, YYYY-MM-DDTHH:MM:SSZ\n"
              << "  --to UTC            Inclusive upper bound, same format\n"
              << "  --help              Show this screen\n"
              << "Log format: YYYY-MM-DDTHH:MM:SSZ LEVEL component message\n"
              << "Output must be a new .md file in an existing directory.\n";
}

// args — список аргументов без имени программы. const& позволяет читать его без копирования.
// Возвращаем код 0 при успехе. Ошибки бросаем исключениями, их код установит main.
int run(const std::vector<std::string>& args) {
    namespace fs = std::filesystem;
    using namespace blackbox;
    // Для справки файлы и запущенный сервер не нужны.
    // Индексы начинаются с нуля. && не читает args[0], если первая проверка ложна.
    if (args.size() == 1 && args[0] == "--help") {
        print_help();
        return 0;
    }
    // Первые два аргумента — лог и путь для Markdown. Имя программы сюда не входит.
    if (args.size() < 2) throw std::runtime_error("provide an input and output path; see --help");
    // Из строки UTF-8 получаем системный путь. Это важно для имён с кириллицей в Windows.
    const auto input = fs::u8path(args[0]);
    const auto output = fs::u8path(args[1]);
    fs::path config_path = "config.json";
    // У Filter уже есть значения по умолчанию: уровень DEBUG и пустые границы времени.
    Filter filter;
    // Остальные аргументы идут парами, например --min-level WARN.
    // i = 2 пропускает два обязательных пути. Шаг 2 перескакивает на имя следующей опции.
    for (std::size_t i = 2; i < args.size(); i += 2) {
        const auto& name = args[i];
        // Перед доступом к i + 1 убеждаемся, что справа от имени параметра есть значение.
        if (i + 1 == args.size()) throw std::runtime_error("missing value for " + name);
        const auto& value = args[i + 1];
        // В цепочке if / else if выполняется только подходящая ветка. Неизвестное имя — ошибка.
        if (name == "--config") config_path = fs::u8path(value);
        else if (name == "--min-level") filter.min_level = parse_level(value);
        else if (name == "--from") filter.from = parse_time(value);
        else if (name == "--to") filter.to = parse_time(value);
        else throw std::runtime_error("unknown option: " + name);
    }
    // Сначала проверяем, что обе границы заданы. Затем * извлекает значения из optional.
    if (filter.from && filter.to && *filter.from > *filter.to) {
        throw std::runtime_error("--from must not be later than --to");
    }
    // Проверяем путь отчёта до вызова модели, чтобы зря не ждать генерацию.
    // Через || соединены три причины отказа. parent_path() берёт каталог будущего файла.
    if (output.extension() != ".md" || fs::exists(fs::symlink_status(output)) ||
        !fs::is_directory(fs::absolute(output).parent_path())) {
        throw std::runtime_error("output must be a new .md file in an existing directory");
    }
    // Сначала загружаем настройки и входные данные. Только затем отбираем события.
    const auto config = load_config(config_path);
    const auto events = load_log(input);
    const auto selection = select_events(events, filter);

    // optional сначала пуст. После успешного запроса он будет содержать один Explanation.
    std::optional<Explanation> explanation;
    long long model_ms = 0;
    // Без WARN или ERROR модель пропускаем. Отчёт о том, что инцидента нет, всё равно сохраняем.
    if (selection.anchor) {
        // steady_clock подходит для измерения длительности, даже если изменится системное время.
        const auto start = std::chrono::steady_clock::now();
        explanation = ask_model(config, selection);
        // Из разницы двух отметок времени получаем длительность, а count() даёт число миллисекунд.
        model_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
    }
    // К этому моменту ответ уже проверен. В файл записываем полностью собранный Markdown.
    // Сначала выполняется внутренняя render_report. Её строку сразу передаём в save_report.
    save_report(output, render_report(input, output, filter, selection, explanation, model_ms));
    // Сообщаем об успехе после сохранения. До этого момента исключение прервало бы run.
    std::cout << "Saved: " << output.u8string() << "\n"
              << "Selected " << selection.events.size() << " groups from "
              << selection.matched << " matching events; model_ms=" << model_ms << "\n";
    return 0;
}

}  // namespace

// Windows принимает Unicode-пути через wmain. Остальной код получает аргументы в одном формате.
#ifdef _WIN32
// argc — количество аргументов, argv — массив строк. В wmain каждая строка имеет тип wchar_t*.
int wmain(int argc, wchar_t* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
#else
// Вне Windows используется обычный main. Аргументы здесь представлены строками char*.
int main(int argc, char* argv[]) {
#endif
    try {
        // argv[0] — имя запущенной программы, поэтому начинаем с argv[1].
        std::vector<std::string> args;
        // ++i увеличивает индекс на единицу. push_back добавляет очередной аргумент в конец списка.
        for (int i = 1; i < argc; ++i) args.push_back(std::filesystem::path(argv[i]).u8string());
        return run(args);
    } catch (const std::exception& error) {
        // Единая точка вывода ошибок. Код 1 виден оболочке и тестам.
        // cerr — отдельный поток диагностики. what() возвращает сообщение исключения.
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
