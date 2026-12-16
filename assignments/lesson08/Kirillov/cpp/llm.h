// llm.h — локальная модель как «хвостовой парсер» товаров.
//
// Идея: детерминированное ядро работает как раньше. Только для строк, где
// товар не найден в каталоге, C++ спрашивает локальный llama-server:
// «какой код каталога соответствует этой позиции?». Модель возвращает строгий
// JSON (product_code, confidence, reason), а C++ проверяет:
//   * код существует в каталоге;
//   * уверенность не ниже порога;
//   * ключевые параметры (объём, вес, размер, число рулонов) совпадают.
// При любой ошибке, таймауте или недоступном сервере остаётся прежнее
// поведение «товар не найден» — данные не портятся молча.
#pragma once
#include <string>
#include <vector>
#include <map>
#include "data.h"

namespace od {

struct Line; // engine.h

struct LlmConfig {
    bool enabled = false;
    std::string baseUrl = "http://127.0.0.1:8080";
    std::string model = "qwen2.5-1.5b-instruct-q4_k_m";
    int timeoutMs = 45000;
    int maxTokens = 96;
    double minConfidence = 0.55;
};

LlmConfig defaultLlmConfig();

// config.json: { "llm": { "enabled": true, "baseUrl": ..., ... } }
// Возвращает false и текст ошибки, если файл не читается/неверный тип.
bool loadLlmConfig(const std::string& path, LlmConfig& out, std::string& err);

struct LlmDecision {
    bool responded = false;   // модель вернула разбираемый JSON
    bool resolved = false;    // код принят и проверен
    bool transport = false;   // сбой связи, а не ответ модели
    std::string code;         // "" = модель сказала «нет в каталоге»
    double confidence = 0;
    std::string reason;
    std::string error;        // транспорт/схема/проверка
};

class TailResolver {
public:
    TailResolver(const LlmConfig& cfg, const CaseData& data);

    bool enabled() const { return cfg_.enabled; }
    const LlmConfig& config() const { return cfg_; }

    // Разрешает только Line с product == nullptr. Возвращает число
    // фактически сопоставленных строк. error заполняется при сбое сервера.
    int resolve(std::vector<Line>& lines, std::string* error = nullptr);

    // Диагностика для CLI/тестов.
    int calls() const { return calls_; }
    int resolvedCount() const { return resolved_; }
    int rejectedCount() const { return rejected_; }

    // Чистая проверка ответа модели (без сети) — используется в тестах.
    static LlmDecision validateResponse(const std::string& content,
                                        const std::string& segment,
                                        const CaseData& data,
                                        double minConfidence);

    // Проверка согласованности позиции и товара по ключевым параметрам.
    // Публичная, чтобы тесты могли проверить её отдельно.
    static bool consistent(const std::string& segment, const Product& p,
                           const CaseData& data, std::string* why = nullptr);

    static std::string systemPrompt(const CaseData& data);

private:
    LlmDecision classify(const std::string& segment, const std::string& qty);
    bool httpContent(const std::string& user, bool withSchema,
                     std::string& content, std::string& err);

    LlmConfig cfg_;
    const CaseData* data_;
    std::string system_;
    std::map<std::string, LlmDecision> cache_;
    int calls_ = 0, resolved_ = 0, rejected_ = 0;
    bool transportDown_ = false;
};

} // namespace od
