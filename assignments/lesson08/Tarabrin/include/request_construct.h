#pragma once

#include <string>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

//Формирует json запрос для модели по данному тексту для данного числа карточек
json request_construct_1(const std::string& text, const int N);

//Из ответа модели достает json карточки 
json content_get_1(const json& j);


json request_construct_2(const std::string& text);
json content_get_2(const json& j);