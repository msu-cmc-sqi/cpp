#include "kitchen.hpp"
#include <cassert>
#include <iostream>

void test_budget_and_pantry_math() {
    kitchen::Recipe r;
    r.id = "test_rice";
    r.title = "Рис с яйцом";
    r.category = "ужин";
    r.cook_minutes = 20;
    r.portions = 2;
    r.ingredients = {
        {"рис", 200, 30},
        {"яйца", 120, 40}
    };

    std::map<std::string, int> pantry = {
        {"рис", 200},
        {"яйца", 60}
    };

    kitchen::UserConstraints c;
    c.budget_rub = 50;
    c.max_minutes = 30;

    auto res = kitchen::evaluate_and_select({r}, pantry, c);
    assert(res.size() == 1);
    assert(res[0].total_cost_rub == 70);
    assert(res[0].missing_cost_rub == 20);
    assert(res[0].to_buy.size() == 1);
    assert(res[0].to_buy[0].name == "яйца");
    assert(res[0].to_buy[0].amount_g == 60);
    assert(res[0].to_buy[0].price_rub == 20);
}

void test_excluded_ingredient() {
    kitchen::Recipe r;
    r.title = "Гречка с луком";
    r.cook_minutes = 20;
    r.ingredients = {{"гречка", 200, 25}, {"лук", 100, 10}};

    kitchen::UserConstraints c;
    c.budget_rub = 500;
    c.excluded_ingredients = {"лук"};

    auto res = kitchen::evaluate_and_select({r}, {}, c);
    assert(res.empty());
}

void test_llm_json_parsing_valid() {
    std::string raw = "Вот ваш JSON:\n```json\n{\"budget_rub\": 250, \"max_minutes\": 20, \"excluded\": [\"Лук\"]}\n```";
    auto c = kitchen::parse_constraints_from_llm_json(raw, 300);
    assert(c.budget_rub == 250);
    assert(c.max_minutes == 20);
    assert(c.excluded_ingredients.size() == 1);
    assert(c.excluded_ingredients[0] == "лук");
}

void test_llm_json_parsing_invalid() {
    bool thrown = false;
    try {
        kitchen::parse_constraints_from_llm_json("Извините, я не понял запрос", 300);
    } catch (const std::exception&) {
        thrown = true;
    }
    assert(thrown);
}

int main() {
    test_budget_and_pantry_math();
    test_excluded_ingredient();
    test_llm_json_parsing_valid();
    test_llm_json_parsing_invalid();
    std::cout << "Все юнит-тесты успешно пройдены!\n";
    return 0;
}
