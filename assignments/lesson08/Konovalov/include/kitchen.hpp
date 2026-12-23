#pragma once

#include <string>
#include <vector>
#include <map>
#include <nlohmann/json.hpp>

namespace kitchen {

struct Ingredient {
    std::string name;
    int amount_g = 0;
    int price_rub = 0;
};

struct Recipe {
    std::string id;
    std::string title;
    std::string category;
    int cook_minutes = 0;
    int portions = 1;
    std::vector<Ingredient> ingredients;
};

struct UserConstraints {
    int budget_rub = 500;
    int max_minutes = 60;
    std::vector<std::string> preferred_ingredients;
    std::vector<std::string> excluded_ingredients;
    std::string meal_type;
};

struct RecipeEvaluation {
    Recipe recipe;
    int total_cost_rub = 0;
    int missing_cost_rub = 0;
    int matched_preferred = 0;
    std::vector<Ingredient> to_buy;
};

std::vector<Recipe> load_recipes(const std::string& filepath);
std::map<std::string, int> load_pantry(const std::string& filepath);

UserConstraints parse_constraints_from_llm_json(const std::string& raw_response, int default_budget);

std::vector<RecipeEvaluation> evaluate_and_select(
    const std::vector<Recipe>& recipes,
    const std::map<std::string, int>& pantry,
    const UserConstraints& constraints
);

std::string render_markdown_report(
    const UserConstraints& constraints,
    const std::vector<RecipeEvaluation>& selected,
    const std::string& llm_chef_note
);

std::string query_llama_server(
    const std::string& endpoint_url,
    const std::string& system_prompt,
    const std::string& user_prompt,
    int max_tokens = 300
);

} // namespace kitchen
