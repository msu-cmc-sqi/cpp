#pragma once

#include <cstddef>
#include <string>

// Ограничения на размер карточки (в символах Unicode).
constexpr std::size_t MAX_QUESTION_CHARS    = 160;
constexpr std::size_t MAX_ANSWER_SENTENCES = 3;
constexpr std::size_t MAX_ANSWER_CHARS     = 300;

// Нормализует текст для сравнения карточек:
// нижний регистр, без знаков препинания, пробелы схлопываются.
std::string normalizeText(const std::string& text);

// Ограничивает текст числом предложений и символов (с сохранением UTF-8).
// Если текст обрезан, добавляет многоточие.
std::string limitText(const std::string& text,
                      std::size_t max_sentences,
                      std::size_t max_chars);

// Проверяет, дублируют ли две карточки друг друга по смыслу
// (сравнение без учёта регистра, пробелов и пунктуации).
bool contentsDuplicate(const std::string& question1,
                       const std::string& answer1,
                       const std::string& source1,
                       const std::string& question2,
                       const std::string& answer2,
                       const std::string& source2);
