#include "LlmClient.hpp"
#include "LogParser.hpp"
#include "ReportBuilder.hpp"
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

void printHelp() {
    std::cout << "Использование: blackbox --input <file.log> [опции]\n\n"
              << "Опции:\n"
              << "  --help                 Показать эту справку\n"
              << "  --config <path>        Путь к JSON-конфигурации (по умолчанию config.example.json)\n"
              << "  --input <path>         Путь к входному файлу лога (обязательно)\n"
              << "  --output <path>        Путь для сохранения Markdown-отчёта (по умолчанию report.md)\n"
              << "  --min-level <LEVEL>    Минимальный уровень: INFO, WARN, ERROR, FATAL\n"
              << "  --from <YYYY-MM-DD HH:MM:SS>  Начало временного фильтра\n"
              << "  --to <YYYY-MM-DD HH:MM:SS>    Конец временного фильтра\n";
}

int main(int argc, char* argv[]) {
    std::string config_path = "config.example.json";
    std::string input_path;
    std::string output_path = "report.md";
    std::string cli_min_level;
    std::string time_from;
    std::string time_to;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printHelp();
            return 0;
        } else if (arg == "--config" && i + 1 < argc) {
            config_path = argv[++i];
        } else if (arg == "--input" && i + 1 < argc) {
            input_path = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            output_path = argv[++i];
        } else if (arg == "--min-level" && i + 1 < argc) {
            cli_min_level = argv[++i];
        } else if (arg == "--from" && i + 1 < argc) {
            time_from = argv[++i];
        } else if (arg == "--to" && i + 1 < argc) {
            time_to = argv[++i];
        } else {
            std::cerr << "Неизвестный или неполный аргумент: " << arg << "\n";
            printHelp();
            return 1;
        }
    }

    if (input_path.empty()) {
        std::cerr << "Ошибка: не указан входной файл (--input)\n";
        printHelp();
        return 1;
    }

    std::string host = "127.0.0.1";
    int port = 8080;
    int timeout_sec = 60;
    std::string min_level = "WARN";
    int max_groups = 5;
    int context_lines = 1;

    std::ifstream cfg_file(config_path);
    if (cfg_file.is_open()) {
        try {
            nlohmann::json cfg = nlohmann::json::parse(cfg_file);
            host = cfg.value("llm_host", host);
            port = cfg.value("llm_port", port);
            timeout_sec = cfg.value("timeout_sec", timeout_sec);
            min_level = cfg.value("min_level", min_level);
            max_groups = cfg.value("max_groups", max_groups);
            context_lines = cfg.value("context_lines", context_lines);
        } catch (const std::exception& ex) {
            std::cerr << "Ошибка чтения конфига " << config_path << ": " << ex.what() << "\n";
            return 1;
        }
    }
    if (!cli_min_level.empty()) {
        min_level = cli_min_level;
    }

    try {
        LogParser parser;
        std::vector<std::string> raw_lines;
        auto entries = parser.parseFile(input_path, raw_lines);
        auto groups = parser.groupErrors(entries, min_level, time_from, time_to, context_lines, max_groups);

        LlmClient client(host, port, timeout_sec);
        auto analysis = client.analyzeGroups(groups, static_cast<int>(raw_lines.size()));

        std::string md = ReportBuilder::buildMarkdown(input_path, raw_lines, groups, analysis);
        std::ofstream out(output_path);
        if (!out.is_open()) {
            std::cerr << "Не удалось записать отчёт в " << output_path << "\n";
            return 1;
        }
        out << md;
        std::cout << "Отчёт успешно сохранён в " << output_path << "\n";
    } catch (const std::exception& ex) {
        std::cerr << "Критическая ошибка: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}

