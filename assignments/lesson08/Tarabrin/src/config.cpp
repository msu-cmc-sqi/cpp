#include <nlohmann/json.hpp>
#include <fstream>
#include <string>

#include "config.h"

Config cfg;

using json = nlohmann::json;

void loadConfig(const std::string& filepath = "../config.json") {
    std::ifstream file(filepath);
    json j;
    file >> j;

    cfg.server_url    = j.value("server_url",    "http://127.0.0.1:8080");
    cfg.model_name    = j.value("model_name",    "local-model");
	cfg.temperature   = j.value("temperature",   0.8);
    cfg.system_prompt_1 = j.value("system_prompt_1", "You are a useful assistant. Answer briefly.");
    cfg.system_prompt_2 = j.value("system_prompt_2", "You are a useful assistant. Answer briefly.");
	cfg.max_text_len  = j.value("max_text_len",   4096);
    return;
}
