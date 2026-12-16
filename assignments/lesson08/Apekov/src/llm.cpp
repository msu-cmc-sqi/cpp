#include "llm.hpp"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>

using json = nlohmann::json;

namespace askfolder {
namespace {

std::size_t write_cb(char* ptr, std::size_t size, std::size_t nmemb, void* data) {
    static_cast<std::string*>(data)->append(ptr, size * nmemb);
    return size * nmemb;
}

} // namespace

LlmClient::LlmClient(AppConfig config) : config_(std::move(config)) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

LlmClient::~LlmClient() {
    curl_global_cleanup();
}

std::string LlmClient::post_json(const std::string& endpoint, const std::string& payload) const {
    CURL* curl = curl_easy_init();
    if (!curl) throw std::runtime_error("Ошибка инициализации libcurl");

    std::string url = config_.server_url;
    while (!url.empty() && url.back() == '/') url.pop_back();
    url += endpoint;

    struct curl_slist* headers = curl_slist_append(nullptr, "Content-Type: application/json");
    std::string response;

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(payload.size()));
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, config_.timeout_sec);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        throw std::runtime_error(std::string("Ошибка соединения с LLM: ") + curl_easy_strerror(res));
    }
    if (code < 200 || code >= 300) {
        throw std::runtime_error("Сервер LLM вернул HTTP " + std::to_string(code));
    }
    return response;
}

VerifiedAnswer LlmClient::ask(
    const std::string& question,
    const std::vector<SearchHit>& hits
) const {
    if (hits.empty()) {
        return VerifiedAnswer{false, "В источниках не найдено.", {}};
    }

    std::ostringstream prompt;
    prompt << "Фрагменты документов:\n";
    for (std::size_t i = 0; i < hits.size(); ++i) {
        const auto& c = hits[i].chunk;
        prompt << "[" << (i + 1) << "] (" << c.file_path
               << ":" << c.start_line << "-" << c.end_line << ")\n"
               << c.content << "\n\n";
    }
    prompt << "Вопрос: " << question;

    const std::string sys =
        "Отвечай на русском языке ТОЛЬКО по приведённым фрагментам [1], [2], ...\n"
        "Верни СТРОГО JSON без текста снаружи:\n"
        "{\"found\": true, \"answer\": \"ответ\", \"sources\": [1]}\n"
        "Если ответа в фрагментах нет:\n"
        "{\"found\": false, \"answer\": \"В источниках не найдено.\", \"sources\": []}";

    json req = {
        {"model", config_.model},
        {"temperature", config_.temperature},
        {"max_tokens", config_.max_tokens},
        {"stream", false},
        {"messages", json::array({
            {{"role", "system"}, {"content", sys}},
            {{"role", "user"}, {"content", prompt.str()}}
        })}
    };

    json resp;
    try {
        resp = json::parse(post_json("/v1/chat/completions", req.dump()));
    } catch (const json::parse_error& e) {
        throw std::runtime_error(std::string("Невалидный JSON от сервера: ") + e.what());
    }

    if (!resp.contains("choices") || !resp["choices"].is_array() || resp["choices"].empty() ||
        !resp["choices"][0].contains("message") ||
        !resp["choices"][0]["message"].contains("content") ||
        !resp["choices"][0]["message"]["content"].is_string()) {
        throw std::runtime_error("Неожиданная структура ответа llama-server");
    }

    return verify_model_answer(resp["choices"][0]["message"]["content"].get<std::string>(), hits);
}

} // namespace askfolder