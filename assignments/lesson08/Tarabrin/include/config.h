#pragma once

#include <string>

struct Config {
    std::string server_url;
    std::string model_name;
	double temperature;
    std::string system_prompt_1;
    std::string system_prompt_2;
	std::size_t max_text_len;
};

extern Config cfg;

// устанавливает cfg
void loadConfig(const std::string& filepath);