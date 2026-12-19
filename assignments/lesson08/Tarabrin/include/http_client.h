#pragma once

#include <string>

// Объявление функции отправки HTTP-запроса.
// Она принимает URL и тело запроса (JSON), а возвращает ответ сервера (тоже JSON).
std::string sendHttpRequest(const std::string& url, const std::string& json_payload);