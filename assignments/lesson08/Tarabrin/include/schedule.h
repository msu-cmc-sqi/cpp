#pragma once

#include <string>

// Расписание повторений: плохо (1-2) — завтра, хорошо (3-5) — через несколько дней.
constexpr int BAD_SCORE_INTERVAL_DAYS  = 1;
constexpr int GOOD_SCORE_INTERVAL_DAYS = 3;

// Текущая локальная дата в формате YYYY-MM-DD.
std::string todayDate();

// Дата через days дней от сегодняшней (локальное время).
std::string dateAfterDays(int days);

// Проверяет формат и корректность даты YYYY-MM-DD (с учётом високосных лет).
bool isValidDate(const std::string& date);

// Прибавляет days дней к дате YYYY-MM-DD. Для некорректной даты возвращает "".
std::string addDaysToDate(const std::string& date, int days);

// Пора ли показывать карточку в день today.
// Пустая/некорректная дата считается «пора повторять».
bool isDueOn(const std::string& next_review, const std::string& today);

// Интервал до следующего показа по оценке 1-5.
int intervalDaysForScore(int score);

// Дата следующего показа по оценке и дате текущего дня.
std::string nextReviewForScore(int score, const std::string& today);
