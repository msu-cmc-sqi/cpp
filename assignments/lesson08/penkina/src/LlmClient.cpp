#include "LlmClient.hpp"
#include <chrono>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <sstream>

using json = nlohmann::json;

LlmClient::LlmClient(std::string host, int port, int timeout_sec)
    : host_(std::move(host)), port_(port), timeout_sec_(timeout_sec) {}

AnalysisResult LlmClient::parseAndValidateJson(const std::string& raw_response, int total_file_lines) {
    AnalysisResult res;
    try {
        size_t first_brace = raw_response.find('{');
        size_t last_brace = raw_response.rfind('}');
        if (first_brace == std::string::npos || last_brace == std::string::npos || last_brace < first_brace) {
            res.error_message = "Ответ модели не содержит JSON-объект";
            return res;
        }
        std::string clean_json = raw_response.substr(first_brace, last_brace - first_brace + 1);
        json parsed = json::parse(clean_json);

        if (!parsed.contains("what_broke") || !parsed["what_broke"].is_string() ||
            !parsed.contains("confidence") || !parsed["confidence"].is_string() ||
            !parsed.contains("first_check") || !parsed["first_check"].is_string() ||
            !parsed.contains("evidence_lines") || !parsed["evidence_lines"].is_array()) {
            res.error_message = "JSON не соответствует обязательной схеме полей";
            return res;
        }

        std::string conf = parsed["confidence"].get<std::string>();
        if (conf != "confirmed_fact" && conf != "hypothesis") {
            res.error_message = "Недопустимое значение confidence: " + conf;
            return res;
        }

        std::vector<int> valid_lines;
        for (const auto& item : parsed["evidence_lines"]) {
            if (!item.is_number_integer()) {
                res.error_message = "Номер строки в evidence_lines не является целым числом";
                return res;
            }
            int line_num = item.get<int>();
            if (line_num < 1 || line_num > total_file_lines) {
                res.error_message = "Модель сослалась на несуществующую строку: " + std::to_string(line_num);
                return res;
            }
            valid_lines.push_back(line_num);
        }

        res.success = true;
        res.what_broke = parsed["what_broke"].get<std::string>();
        res.confidence = conf;
        res.evidence_lines = std::move(valid_lines);
        res.first_check = parsed["first_check"].get<std::string>();
    } catch (const std::exception& ex) {
        res.error_message = std::string("Ошибка парсинга JSON: ") + ex.what();
    }
    return res;
}

AnalysisResult LlmClient::analyzeGroups(const std::vector<ErrorGroup>& groups, int total_file_lines) const {
    AnalysisResult res;
    if (groups.empty()) {
        res.success = true;
        res.confidence = "insufficient_data";
        res.what_broke = "В логе не обнаружено предупреждений или ошибок (WARN/ERROR/FATAL). Данных для вывода о сбое недостаточно.";
        res.first_check = "Убедитесь, что выбран верный файл лога или снизьте порог фильтрации.";
        return res;
    }

    std::ostringstream prompt_ss;
    prompt_ss << "Проанализируй сводку ошибок из лога приложения и верни ТОЛЬКО валидный JSON без пояснений.\n"
              << "Формат JSON:\n"
              << "{\"what_broke\": \"краткое описание причины\", "
              << "\"confidence\": \"confirmed_fact или hypothesis\", "
              << "\"evidence_lines\": [номера_строк], "
              << "\"first_check\": \"что проверить в первую очередь\"}\n\n"
              << "События из лога:\n";

    for (const auto& g : groups) {
        prompt_ss << "- [Строка " << g.first_line << "] [" << g.level << "] [" << g.component
                  << "] (повторов: " << g.count << "): " << g.message << "\n";
        for (const auto& ctx : g.context) {
            prompt_ss << "    контекст строка " << ctx.line_number << ": " << ctx.raw_line << "\n";
        }
    }

    json body = {
        {"messages", {
            {{"role", "system"}, {"content", "Ты помощник по диагностике сбоев. Отвечай строго одним JSON-объектом."}},
            {{"role", "user"}, {"content", prompt_ss.str()}}
        }},
        {"temperature", 0.1},
        {"max_tokens", 256}
    };

    httplib::Client cli(host_, port_);
    cli.set_connection_timeout(timeout_sec_, 0);
    cli.set_read_timeout(timeout_sec_, 0);

    auto t0 = std::chrono::steady_clock::now();
    auto http_res = cli.Post("/v1/chat/completions", body.dump(), "application/json");
    auto t1 = std::chrono::steady_clock::now();
    res.elapsed_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    if (!http_res) {
        res.error_message = "Не удалось подключиться к локальному llama-server (" + host_ + ":" + std::to_string(port_) + ")";
        return res;
    }
    if (http_res->status != 200) {
        res.error_message = "llama-server вернул HTTP код: " + std::to_string(http_res->status);
        return res;
    }

    try {
        json outer = json::parse(http_res->body);
        std::string content = outer.at("choices").at(0).at("message").at("content").get<std::string>();
        AnalysisResult validated = parseAndValidateJson(content, total_file_lines);
        validated.elapsed_ms = res.elapsed_ms;
        return validated;
    } catch (const std::exception& ex) {
        res.error_message = std::string("Некорректный формат ответа llama-server: ") + ex.what();
        return res;
    }
}

