#include "kitchen.hpp"
#include <iostream>
#include <fstream>
#include <stdexcept>

void print_help() {
    std::cout << "Использование: student_kitchen [опции]\n\n"
              << "Опции:\n"
              << "  --help                 Показать эту справку\n"
              << "  --query <текст>        Запрос на естественном языке (обязательно)\n"
              << "  --budget <руб>         Бюджет по умолчанию (по умолчанию: 300)\n"
              << "  --recipes <путь>       Путь к JSON с рецептами (по умолчанию: examples/recipes.json)\n"
              << "  --pantry <путь>        Путь к JSON с запасами (по умолчанию: examples/pantry.json)\n"
              << "  --out <путь>           Куда сохранить отчёт (по умолчанию: plan.md)\n"
              << "  --url <адрес>          URL локального сервера llama-server\n";
}

int main(int argc, char* argv[]) {
    std::string query;
    int default_budget = 300;
    std::string recipes_path = "examples/recipes.json";
    std::string pantry_path = "examples/pantry.json";
    std::string out_path = "plan.md";
    std::string server_url = "http://127.0.0.1:8080" "/v1/chat/completions";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_help();
            return 0;
        } else if (arg == "--query" && i + 1 < argc) {
            query = argv[++i];
        } else if (arg == "--budget" && i + 1 < argc) {
            try {
                default_budget = std::stoi(argv[++i]);
            } catch (...) {
                std::cerr << "Ошибка: некорректное число в --budget\n";
                return 1;
            }
        } else if (arg == "--recipes" && i + 1 < argc) {
            recipes_path = argv[++i];
        } else if (arg == "--pantry" && i + 1 < argc) {
            pantry_path = argv[++i];
        } else if (arg == "--out" && i + 1 < argc) {
            out_path = argv[++i];
        } else if (arg == "--url" && i + 1 < argc) {
            server_url = argv[++i];
        } else {
            std::cerr << "Неизвестный или неполный аргумент: " << arg << "\n";
            print_help();
            return 1;
        }
    }

    if (query.empty()) {
        std::cerr << "Ошибка: необходимо указать запрос через --query \"...\"\n";
        return 1;
    }

    try {
        std::cout << "[1/4] Загрузка рецептов и запасов...\n";
        auto recipes = kitchen::load_recipes(recipes_path);
        auto pantry = kitchen::load_pantry(pantry_path);

        std::cout << "[2/4] Извлечение параметров запроса через локальную LLM...\n";
        const std::string extract_system_prompt =
            "Ты парсер кулинарного запроса. Верни ТОЛЬКО валидный JSON без пояснений и markdown-разметки. "
            "Схема: {\"budget_rub\": int или null, \"max_minutes\": int или null, "
            "\"meal_type\": \"завтрак\"|\"обед\"|\"ужин\"|\"\", "
            "\"preferred\": [\"продукт1\"], \"excluded\": [\"продукт2\"]}. "
            "Названия продуктов пиши в именительном падеже в нижнем регистре (например: лук, яйца, рис).";

        std::string llm_json_raw = kitchen::query_llama_server(server_url, extract_system_prompt, query, 200);
        auto constraints = kitchen::parse_constraints_from_llm_json(llm_json_raw, default_budget);

        std::cout << "[3/4] Подбор блюд и расчёт бюджета на C++...\n";
        auto selected = kitchen::evaluate_and_select(recipes, pantry, constraints);

        std::string chef_note;
        if (!selected.empty()) {
            std::cout << "[4/4] Генерация краткого совета по готовке от ИИ-повара...\n";
            std::string dishes_list;
            for (const auto& s : selected) {
                dishes_list += "- " + s.recipe.title + "\n";
            }
            const std::string chef_system_prompt =
                "Ты экономный студенческий повар. Дай 2-3 коротких практичных совета на русском языке, "
                "как быстро и вкусно приготовить выбранные блюда и сэкономить продукты. Не выдумывай цены и новые блюда.";
            chef_note = kitchen::query_llama_server(
                server_url, chef_system_prompt, "Выбранные блюда:\n" + dishes_list, 250
            );
        }

        std::string report = kitchen::render_markdown_report(constraints, selected, chef_note);

        std::ofstream out(out_path);
        if (!out.is_open()) {
            throw std::runtime_error("Не удалось записать файл отчёта: " + out_path);
        }
        out << report;

        std::cout << "\nГотово! Подобрано блюд: " << selected.size()
                  << ". Отчёт сохранён в: " << out_path << "\n\n";
        std::cout << report;

    } catch (const std::exception& e) {
        std::cerr << "Ошибка выполнения: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
