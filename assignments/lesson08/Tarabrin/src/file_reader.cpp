#include <fstream>
#include <iostream>
#include <string>

#include "file_reader.h"
#include "config.h"

std::string loadTextFile(const std::string& filepath) {

    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "Не удалось открыть файл: " << filepath << std::endl;
        return "Не удалось открыть файл";
    }


	std::size_t max_len = cfg.max_text_len;
    std::string line;
	std::size_t file_len = 0;
	std::string text;
    while (std::getline(file, line)) {
		
		file_len += line.size() + 1;
		if(file_len > max_len){
			std::cout << "Текст слишком большой, считаны первые" << file_len << "символов" << std::endl;
			break;
		}
        text += line + '\n';
    }
	return text;
}