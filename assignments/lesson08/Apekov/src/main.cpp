#include "llm.hpp"
#include "search.hpp"
#include "storage.hpp"

#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace {

void print_help(const char* prog) {
    std::cout
        << "Использование:\n"
        << "  " << prog << " index <папка> [--index <index.json>] [--config <config.json>]\n"
        << "  " << prog << " ask \"<вопрос>\" [--index <index.json>] [--config <config.json>]\n"
        << "  " << prog << " --help\n";
}

askfolder::AppConfig resolve_config(const std::string& path) {
    if (!path.empty()) return askfolder::load_config(path);
    if (fs::exists("config.json")) return askfolder::load_config("config.json");
    if (fs::exists("config.example.json")) return askfolder::load_config("config.example.json");
    return askfolder::AppConfig{};
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc < 2) {
            print_help(argv[0]);
            return 1;
        }
        std::string cmd = argv[1];
        if (cmd == "--help" || cmd == "-h") {
            print_help(argv[0]);
            return 0;
        }

        std::string index_path = "index.json";
        std::string config_path;
        std::string arg_val;

        for (int i = 2; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "--index" && i + 1 < argc) {
                index_path = argv[++i];
            } else if (a == "--config" && i + 1 < argc) {
                config_path = argv[++i];
            } else if (arg_val.empty()) {
                arg_val = a;
            } else {
                std::cerr << "Ошибка: лишний аргумент '" << a << "'\n";
                return 1;
            }
        }

        auto cfg = resolve_config(config_path);

        if (cmd == "index") {
            if (arg_val.empty()) {
                std::cerr << "Ошибка: укажите путь к папке с документами.\n";
                return 1;
            }
            auto st = askfolder::update_index(arg_val, index_path, cfg.max_chunk_lines);
            std::cout << "Индекс обновлён (" << index_path << "): "
                      << "добавлено=" << st.added
                      << ", обновлено=" << st.updated
                      << ", без изменений=" << st.unchanged
                      << ", удалено=" << st.removed
                      << ", всего фрагментов=" << st.total_chunks << "\n";
            return 0;
        }

        if (cmd == "ask") {
            if (arg_val.empty()) {
                std::cerr << "Ошибка: укажите вопрос.\n";
                return 1;
            }
            auto idx = askfolder::load_index(index_path);
            auto hits = askfolder::search_chunks(idx, arg_val, cfg.top_k, cfg.min_score);
            if (hits.empty()) {
                std::cout << "Ответ: В источниках не найдено.\n";
                return 0;
            }

            askfolder::LlmClient llm(cfg);
            auto res = llm.ask(arg_val, hits);

            std::cout << "Ответ: " << res.answer << "\n";
            if (res.found && !res.sources.empty()) {
                std::cout << "Источники:\n";
                for (const auto& s : res.sources) {
                    std::cout << "- " << s.chunk.file_path
                              << ":" << s.chunk.start_line << "-" << s.chunk.end_line << "\n"
                              << "  «" << s.chunk.content << "»\n";
                }
            }
            return 0;
        }

        std::cerr << "Неизвестная команда '" << cmd << "'. Запустите с --help.\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << "\n";
        return 1;
    }
}