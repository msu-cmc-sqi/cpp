#include <fstream>
#include <iostream>
#include <string>

#include <nlohmann/json.hpp>

#include "config.h"
#include "request_construct.h"
#include "source_check.h"
#include "text_utils.h"

using json = nlohmann::json;
using std::string;
using std::vector;
using std::cout;
using std::cin;


json request_construct_1(const string& text, const int N){
    vector<string> sentences = splitSentences(text);
    string numbered_text = formatNumberedSentences(sentences);

	json j;
    j["model"] = cfg.model_name;
    j["messages"] = json::array({
        {{"role", "system"}, {"content", cfg.system_prompt_1}},
        {{"role", "user"},   {"content",
            "Текст (предложения пронумерованы):\n" + numbered_text +
            "\nN = " + std::to_string(N)}}
    });

    json source_schema = {
        {"type", "integer"},
        {"minimum", 1}
    };
    if (!sentences.empty()) {
        source_schema["maximum"] = sentences.size();
    }
    json question_schema = {
        {"type", "string"},
        {"maxLength", static_cast<int>(MAX_QUESTION_CHARS)}
    };
    json answer_schema = {
        {"type", "string"},
        {"maxLength", static_cast<int>(MAX_ANSWER_CHARS)}
    };
    j["response_format"] = {
        {"type", "json_schema"},
        {"json_schema", {
            {"name", "flashcards"},
            {"schema", {
                {"type", "object"},
                {"properties", {
                    {"cards", {
                        {"type", "array"},
                        {"minItems", N},
                        {"maxItems", N},
                        {"items", {
                            {"type", "object"},
                            {"properties", {
                                {"question", question_schema},
                                {"answer",   answer_schema},
                                {"source",   source_schema}
                            }},
                            {"required", json::array({"question", "answer", "source"})},
                            {"additionalProperties", false}
                        }}
                    }}
                }},
                {"required", json::array({"cards"})},
                {"additionalProperties", false}
            }}
        }}
    };
    j["temperature"] = cfg.temperature;
    j["max_tokens"]  = N*200;   
    return j;
} 

json content_get_1(const json& j){
	std::string inner = j.at("choices").at(0).at("message").at("content").get<std::string>();
    return json::parse(inner);   // вот здесь второй парсинг
}

//=====================================================================================================

json request_construct_2(const string& text) {
    json j;
    j["model"] = cfg.model_name;
    j["messages"] = json::array({
        {{"role", "system"}, {"content", cfg.system_prompt_2}},
        {{"role", "user"},   {"content", "Текст:\n" + text}}
    });
    j["response_format"] = {
        {"type", "json_schema"},
        {"json_schema", {
            {"name", "title"},
            {"schema", {
                {"type", "object"},
                {"properties", {
                    {"title", {{"type", "string"}}}
                }},
                {"required", json::array({"title"})},
                {"additionalProperties", false}
            }}
        }}
    };
    j["temperature"] = cfg.temperature;
    j["max_tokens"]  = 100;
    return j;
}

json content_get_2(const json& j){
    std::string inner = j.at("choices").at(0).at("message").at("content").get<std::string>();
    return json::parse(inner);   // вернёт { "title": "..." }
}