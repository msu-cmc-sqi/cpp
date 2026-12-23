#include "kitchen.hpp"
#include <fstream>
#include <stdexcept>
#include <algorithm>
#include <sstream>

namespace kitchen {

namespace {

std::string to_lower_utf8(std::string s) {
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 'A' && c <= 'Z') {
            s[i] = static_cast<char>(c + 32);
        } else if (c == 0xD0 && i + 1 < s.size()) {
            unsigned char c2 = static_cast<unsigned char>(s[i + 1]);
            if (c2 >= 0x90 && c2 <= 0x9F) {
                s[i + 1] = static_cast<char>(c2 + 0x20);
            } else if (c2 >= 0xA0 && c2 <= 0xAF) {
                s[i] = static_cast<char>(0xD1);
                s[i + 1] = static_cast<char>(c2 - 0x20);
            } else if (c2 == 0x81) {
                s[i] = static_cast<char>(0xD1);
                s[i + 1] = static_cast<char>(0x91);
            }
            ++i;
        }
    }
    return s;
}

std::string extract_json_block(const std::string& text) {
    size_t start = text.find('{');
    size_t end = text.rfind('}');
    if (start == std::string::npos || end == std::string::npos || end < start) {
        throw std::runtime_error("LLM не вернула JSON-объект в ответе");
    }
    return text.substr(start, end - start + 1);
}

} // namespace

std::vector<Recipe> load_recipes(const std::string& filepath) {
    std::ifstream in(filepath);
    if (!in.is_open()) {
        throw std::runtime_error("Не удалось открыть файл рецептов: " + filepath);
    }

    nlohmann::json j;
    try {
        in >> j;
    } catch (const nlohmann::json::parse_error& e) {
        throw std::runtime_error("Ошибка парсинга JSON рецептов: " + std::string(e.what()));
    }

    if (!j.is_array()) {
        throw std::runtime_error("Файл рецептов должен содержать JSON-массив");
    }

    std::vector<Recipe> result;
    for (const auto& item : j) {
        if (!item.is_object() || !item.contains("title") || !item.contains("ingredients")) {
            throw std::runtime_error("Некорректная структура рецепта в JSON");
        }
        Recipe r;
        r.id = item.value("id", "unknown");
        r.title = item.at("title").get<std::string>();
        r.category = item.value("category", "любое");
        r.cook_minutes = item.value("cook_minutes", 30);
        r.portions = item.value("portions", 1);

        for (const auto& ing : item.at("ingredients")) {
            Ingredient i;
            i.name = to_lower_utf8(ing.at("name").get<std::string>());
            i.amount_g = ing.at("amount_g").get<int>();
            i.price_rub = ing.at("price_rub").get<int>();
            if (i.amount_g <= 0 || i.price_rub < 0) {
                throw std::runtime_error("Некорректные значения граммов или цены в рецепте: " + r.title);
            }
            r.ingredients.push_back(i);
        }
        result.push_back(std::move(r));
    }
    return result;
}

std::map<std::string, int> load_pantry(const std::string& filepath) {
    std::ifstream in(filepath);
    if (!in.is_open()) {
        throw std::runtime_error("Не удалось открыть файл запасов: " + filepath);
    }

    nlohmann::json j;
    try {
        in >> j;
    } catch (const nlohmann::json::parse_error& e) {
        throw std::runtime_error("Ошибка парсинга JSON запасов: " + std::string(e.what()));
    }

    if (!j.is_object()) {
        throw std::runtime_error("Файл запасов должен быть JSON-объектом {продукт: граммы}");
    }

    std::map<std::string, int> pantry;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!it.value().is_number_integer() || it.value().get<int>() < 0) {
            throw std::runtime_error("Некорректное количество продукта в запасах: " + it.key());
        }
        pantry[to_lower_utf8(it.key())] = it.value().get<int>();
    }
    return pantry;
}

UserConstraints parse_constraints_from_llm_json(const std::string& raw_response, int default_budget) {
    std::string json_str = extract_json_block(raw_response);
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(json_str);
    } catch (const nlohmann::json::parse_error& e) {
        throw std::runtime_error("Невалидный JSON в ответе LLM: " + std::string(e.what()));
    }

    if (!j.is_object()) {
        throw std::runtime_error("Ответ LLM должен быть JSON-объектом");
    }

    UserConstraints c;
    c.budget_rub = default_budget;
    if (j.contains("budget_rub") && j["budget_rub"].is_number_integer()) {
        int b = j["budget_rub"].get<int>();
        if (b > 0) c.budget_rub = b;
    }

    if (j.contains("max_minutes") && j["max_minutes"].is_number_integer()) {
        int m = j["max_minutes"].get<int>();
        if (m > 0) c.max_minutes = m;
    }

    if (j.contains("meal_type") && j["meal_type"].is_string()) {
        c.meal_type = to_lower_utf8(j["meal_type"].get<std::string>());
    }

    if (j.contains("preferred") && j["preferred"].is_array()) {
        for (const auto& item : j["preferred"]) {
            if (item.is_string()) {
                c.preferred_ingredients.push_back(to_lower_utf8(item.get<std::string>()));
            }
        }
    }

    if (j.contains("excluded") && j["excluded"].is_array()) {
        for (const auto& item : j["excluded"]) {
            if (item.is_string()) {
                c.excluded_ingredients.push_back(to_lower_utf8(item.get<std::string>()));
            }
        }
    }

    return c;
}

std::vector<RecipeEvaluation> evaluate_and_select(
    const std::vector<Recipe>& recipes,
    const std::map<std::string, int>& pantry,
    const UserConstraints& constraints
) {
    std::vector<RecipeEvaluation> candidates;

    for (const auto& r : recipes) {
        if (r.cook_minutes > constraints.max_minutes) continue;
        if (!constraints.meal_type.empty() && constraints.meal_type != "любое" &&
            to_lower_utf8(r.category) != constraints.meal_type) {
            continue;
        }

        bool has_excluded = false;
        for (const auto& ing : r.ingredients) {
            for (const auto& ex : constraints.excluded_ingredients) {
                if (!ex.empty() && ing.name.find(ex) != std::string::npos) {
                    has_excluded = true;
                    break;
                }
            }
            if (has_excluded) break;
        }
        if (has_excluded) continue;

        RecipeEvaluation eval;
        eval.recipe = r;

        for (const auto& ing : r.ingredients) {
            eval.total_cost_rub += ing.price_rub;
            for (const auto& pref : constraints.preferred_ingredients) {
                if (!pref.empty() && ing.name.find(pref) != std::string::npos) {
                    eval.matched_preferred++;
                }
            }

            int have_g = 0;
            auto it = pantry.find(ing.name);
            if (it != pantry.end()) have_g = it->second;

            if (have_g < ing.amount_g) {
                int missing_g = ing.amount_g - have_g;
                int cost = (ing.price_rub * missing_g + ing.amount_g - 1) / ing.amount_g;
                eval.missing_cost_rub += cost;
                eval.to_buy.push_back({ing.name, missing_g, cost});
            }
        }

        if (eval.missing_cost_rub <= constraints.budget_rub) {
            candidates.push_back(std::move(eval));
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const RecipeEvaluation& a, const RecipeEvaluation& b) {
        if (a.matched_preferred != b.matched_preferred) {
            return a.matched_preferred > b.matched_preferred;
        }
        return a.missing_cost_rub < b.missing_cost_rub;
    });

    std::vector<RecipeEvaluation> selected;
    int spent = 0;
    for (auto& cand : candidates) {
        if (spent + cand.missing_cost_rub <= constraints.budget_rub) {
            spent += cand.missing_cost_rub;
            selected.push_back(std::move(cand));
        }
    }
    return selected;
}

std::string render_markdown_report(
    const UserConstraints& constraints,
    const std::vector<RecipeEvaluation>& selected,
    const std::string& llm_chef_note
) {
    std::ostringstream out;
    out << "# Студенческое меню и список покупок\n\n";
    out << "## Параметры подбора\n";
    out << "- **Бюджет на докупку:** " << constraints.budget_rub << " руб.\n";
    out << "- **Макс. время готовки:** " << constraints.max_minutes << " мин.\n";
    if (!constraints.excluded_ingredients.empty()) {
        out << "- **Исключено:** ";
        for (size_t i = 0; i < constraints.excluded_ingredients.size(); ++i) {
            out << constraints.excluded_ingredients[i] << (i + 1 < constraints.excluded_ingredients.size() ? ", " : "");
        }
        out << "\n";
    }
    out << "\n";

    if (selected.empty()) {
        out << "## Результат\nПодходящих блюд под заданный бюджет и ограничения не найдено.\n";
        return out.str();
    }

    out << "## Подобранные блюда (" << selected.size() << ")\n\n";
    int total_to_spend = 0;
    std::map<std::string, std::pair<int, int>> shopping_agg;

    for (size_t i = 0; i < selected.size(); ++i) {
        const auto& ev = selected[i];
        total_to_spend += ev.missing_cost_rub;
        out << "### " << (i + 1) << ". " << ev.recipe.title << "\n";
        out << "- Категория: " << ev.recipe.category << " | Время: " << ev.recipe.cook_minutes
            << " мин | Порций: " << ev.recipe.portions << "\n";
        out << "- Полная себестоимость: " << ev.total_cost_rub << " руб. | **Нужно докупить на: "
            << ev.missing_cost_rub << " руб.**\n";
        if (ev.to_buy.empty()) {
            out << "- Все продукты уже есть дома!\n\n";
        } else {
            out << "- Докупить: ";
            for (size_t j = 0; j < ev.to_buy.size(); ++j) {
                const auto& b = ev.to_buy[j];
                out << b.name << " (" << b.amount_g << " г — ~" << b.price_rub << " руб.)"
                    << (j + 1 < ev.to_buy.size() ? ", " : "");
                shopping_agg[b.name].first += b.amount_g;
                shopping_agg[b.name].second += b.price_rub;
            }
            out << "\n\n";
        }
    }

    out << "## Итоговый список покупок\n\n";
    if (shopping_agg.empty()) {
        out << "Покупать ничего не нужно — всё есть в запасах.\n\n";
    } else {
        for (const auto& [name, info] : shopping_agg) {
            out << "- [ ] **" << name << "** — " << info.first << " г (~" << info.second << " руб.)\n";
        }
        out << "\n**Итого к оплате на кассе:** " << total_to_spend << " руб. (остаток бюджета: "
            << (constraints.budget_rub - total_to_spend) << " руб.)\n\n";
    }

    if (!llm_chef_note.empty()) {
        out << "## Совет от ИИ-повара\n\n" << llm_chef_note << "\n";
    }

    return out.str();
}

} // namespace kitchen
