// Подключаем заголовок один раз на единицу компиляции.
#pragma once

// Типы из model.hpp нужны для настроек и пояснения в отчёте.
#include "model.hpp"

// std::filesystem::path представляет путь в подходящем для текущей ОС виде.
#include <filesystem>

namespace blackbox {

// Читаем JSON настроек и проверяем обязательные поля.
// Принимаем путь по const&. Возвращаем заполненную структуру ModelConfig.
ModelConfig load_config(const std::filesystem::path& path);
// Открываем файл лога и передаём поток парсеру из log.cpp.
// Неудачное открытие или неправильная строка лога прервут вызов исключением.
std::vector<Event> load_log(const std::filesystem::path& path);

// Собираем Markdown в памяти. Путь вывода нужен для расчёта относительных ссылок.
// Если инцидента нет, explanation остаётся пустым, а model_ms равен нулю.
// input нужен для ссылок, filter и selection — для шапки и хронологии.
// explanation содержит результат модели, model_ms — время её вызова в миллисекундах.
std::string render_report(const std::filesystem::path& input, const std::filesystem::path& output,
                          const Filter& filter, const Selection& selection,
                          const std::optional<Explanation>& explanation, long long model_ms);
// Публикуем готовый отчёт. Существующий файл сохраняем.
// report — готовая строка из render_report. void означает, что результатом служит записанный файл.
void save_report(const std::filesystem::path& output, const std::string& report);

}  // namespace blackbox
