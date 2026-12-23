#include "kitchen.hpp"
#include <curl/curl.h>
#include <stdexcept>
#include <memory>

namespace kitchen {

namespace {

size_t write_callback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    if (!userdata) return 0;
    const size_t total = size * nmemb;
    try {
        auto* out = static_cast<std::string*>(userdata);
        out->append(ptr, total);
        return total;
    } catch (...) {
        return 0;
    }
}

struct CurlGlobalGuard {
    CurlGlobalGuard() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlGlobalGuard() { curl_global_cleanup(); }
};

} // namespace

std::string query_llama_server(
    const std::string& endpoint_url,
    const std::string& system_prompt,
    const std::string& user_prompt,
    int max_tokens
) {
    static CurlGlobalGuard global_guard;

    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), &curl_easy_cleanup);
    if (!curl) {
        throw std::runtime_error("Не удалось инициализировать libcurl");
    }

    nlohmann::json payload = {
        {"model", "local-model"},
        {"messages", nlohmann::json::array({
            {{"role", "system"}, {"content", system_prompt}},
            {{"role", "user"}, {"content", user_prompt}}
        })},
        {"temperature", 0.2},
        {"max_tokens", max_tokens},
        {"stream", false}
    };

    const std::string body = payload.dump();
    std::string response_body;

    struct curl_slist* raw_headers = nullptr;
    raw_headers = curl_slist_append(raw_headers, "Content-Type: application/json");
    std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers(raw_headers, &curl_slist_free_all);

    curl_easy_setopt(curl.get(), CURLOPT_URL, endpoint_url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
    curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response_body);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 120L);

    CURLcode res = curl_easy_perform(curl.get());
    if (res != CURLE_OK) {
        throw std::runtime_error(std::string("Ошибка соединения с llama-server: ") + curl_easy_strerror(res));
    }

    long http_code = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &http_code);
    if (http_code != 200) {
        throw std::runtime_error("llama-server вернул HTTP статус " + std::to_string(http_code));
    }

    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(response_body);
    } catch (const nlohmann::json::parse_error& e) {
        throw std::runtime_error(std::string("Некорректный JSON от сервера: ") + e.what());
    }

    if (!parsed.contains("choices") || !parsed["choices"].is_array() || parsed["choices"].empty()) {
        throw std::runtime_error("В ответе сервера отсутствует массив choices");
    }
    const auto& msg = parsed["choices"][0]["message"];
    if (!msg.is_object() || !msg.contains("content") || !msg["content"].is_string()) {
        throw std::runtime_error("В ответе сервера отсутствует поле message.content");
    }

    return msg["content"].get<std::string>();
}

} // namespace kitchen
