// Подключаем заголовок один раз на единицу компиляции.
#pragma once

// Описание выборки из лога и тип для сборки JSON-запроса.
#include "log.hpp"

#include <nlohmann/json.hpp>

namespace blackbox {

// Настройки HTTP-клиента. Адрес 127.0.0.1 задан в реализации.
// Имена и типы полей задаются здесь. Конкретные значения читает load_config.
struct ModelConfig {
    // TCP-порт запущенного llama-server.
    int port;
    // Псевдоним модели, который передаём серверу в поле model.
    std::string model;
    // Ограничение времени запроса в секундах.
    int timeout_seconds;
};

// Данные модели после проверки формата и ссылок в C++.
struct Explanation {
    // Краткое описание симптома от модели.
    std::string summary;
    // Подсказка, что проверить первым. Программа только печатает её.
    std::string first_check;
    // Номера исходных строк, присутствующие в переданной выборке.
    // vector<int> — список целых чисел произвольной длины. Здесь валидатор ограничивает её до четырёх.
    std::vector<int> lines;
};

// Собираем запрос отдельно от сети, чтобы проверить его в тесте.
// Два параметра передаются по ссылке для чтения. Результат — новый объект JSON.
nlohmann::json make_request(const ModelConfig& config, const Selection& selection);
// Разбираем HTTP-тело и сверяем номера строк с исходной выборкой.
// response_body — весь текст ответа сервера. selection нужна для проверки допустимых номеров.
Explanation parse_explanation(const std::string& response_body, const Selection& selection);
// Отправляем запрос локальному серверу и возвращаем проверенный ответ.
// При ошибке соединения или неправильном ответе эта функция бросает исключение.
Explanation ask_model(const ModelConfig& config, const Selection& selection);

}  // namespace blackbox
