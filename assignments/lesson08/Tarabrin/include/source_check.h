#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

// Разбивает исходный текст на предложения.
std::vector<std::string> splitSentences(const std::string& text);

// Формирует пронумерованный текст для отправки модели:
// "1. первое предложение\n2. второе предложение\n..."
std::string formatNumberedSentences(const std::vector<std::string>& sentences);

// Проверяет, что source — целое число в диапазоне [1, sentences.size()],
// и возвращает в quote предложение с этим номером.
// Возвращает false, если ссылка неверная.
bool resolveSentenceSource(const nlohmann::json& source,
                           const std::vector<std::string>& sentences,
                           std::string& quote);
