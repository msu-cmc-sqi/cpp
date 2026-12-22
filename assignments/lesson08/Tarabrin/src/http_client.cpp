#include <iostream>
#include <string>
#include <stdexcept>
#include <curl/curl.h>

// Вспомогательная функция: libcurl отдает ответ кусками, мы их склеиваем в строку.
static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t totalSize = size * nmemb;
    std::string* response = static_cast<std::string*>(userp);
    response->append(static_cast<char*>(contents), totalSize);
    return totalSize;
}

std::string sendHttpRequest(const std::string& url, const std::string& json_payload) {
    CURL* curl = curl_easy_init();
    if (!curl) {
        throw std::runtime_error("ERROR: Не удалось инициализировать libcurl");
    }

    std::string response_string;
    struct curl_slist* headers = nullptr;

    // 1. Заголовки
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, "Accept: application/json");

    // 2. Настройка запроса
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json_payload.c_str());
    
    // ВАЖНО: явно передаем размер, чтобы libcurl не обрезал JSON, если внутри встретится \0
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)json_payload.size());
    
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    
    // 3. Куда писать ответ
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response_string);

    // 4. Таймауты (увеличены, так как генерация JSON-схемы может занять время)
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 600L);       // 10 минут на всё
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L); // 10 секунд на подключение к 127.0.0.1

    // 5. Выполнение запроса
    CURLcode res = curl_easy_perform(curl);

    // 6. Обработка транспортных ошибок
    if (res != CURLE_OK) {
        std::string error_msg = curl_easy_strerror(res);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        throw std::runtime_error("Ошибка сети: " + error_msg);
    }

    // 7. Проверка HTTP-статуса
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (http_code != 200) {
        throw std::runtime_error("Сервер вернул код " + std::to_string(http_code) + ".\nОтвет: " + response_string);
    }

    return response_string;
}