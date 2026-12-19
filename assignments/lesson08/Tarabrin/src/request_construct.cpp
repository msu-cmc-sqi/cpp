#include <fstream>
#include <iostream>
#include <string>

#include <nlohmann/json.hpp>

#include "config.h"
#include "request_construct.h"

using json = nlohmann::json;
using std::string;
using std::vector;
using std::cout;
using std::cin;


json request_construct_1(const string& text, const int N){
	json j;
    j["model"] = cfg.model_name;
    j["messages"] = json::array({
        {{"role", "system"}, {"content", cfg.system_prompt_1}},
        {{"role", "user"},   {"content",
            "Текст:\n" + text + "\n\nN = " + std::to_string(N)}}
    });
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
                                {"question", {{"type", "string"}}},
                                {"answer",   {{"type", "string"}}},
                                {"source",   {{"type", "string"}}}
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