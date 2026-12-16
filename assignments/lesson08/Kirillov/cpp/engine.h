// engine.h — ядро OrderDesk (порт app/logic.js, без внешних зависимостей).
//
// Пайплайн:
//   письмо -> нормализация -> клиент -> номер заказа -> отмена?
//          -> товар(ы) + количество -> доставка -> адрес -> подозрительные инструкции
//   письма -> потоки (клиент + номер заказа) -> версии по времени
//   поток  -> валидация по правилам Р-1..Р-7 -> флаги + вопросы клиенту
#pragma once
#include <string>
#include <vector>
#include <map>
#include <set>
#include <optional>
#include "text.h"
#include "data.h"

namespace od {

class TailResolver; // llm.h

/* ---------------- даты (в данных кейса всё 16.11.2026, понедельник) ------- */
struct Date { int y = 2026, m = 11, d = 16; };

Date  shiftDate(int days);            // от базовой даты 16.11.2026
std::string fmtDate(const Date& d);   // 16.11.2026
std::string fmtDateWD(const Date& d); // 16.11.2026 (пн)
int   cmpDate(const Date& a, const Date& b);
int   mailMinutes(const std::string& t); // "16.11 10:00" -> 600
std::string fmtMoney(double x);       // 83393 -> "83 393 ₽"
std::string numStr(double x);         // 22 -> "22", 2.5 -> "2.5" (как ${x} в JS)

/* ---------------- результат разбора одного письма ------------------------- */
struct Delivery {
    bool noDate = false;   // «дату сообщим позднее»
    bool hasDate = false;
    Date  date;
};
struct Address {
    std::string kind = "card"; // "new" | "card"
    std::string text;
    bool silent = false;
};
struct Part {
    std::string raw;              // "2 коробки"
    double value = 0;
    std::string rawUnit;          // коробки
    std::optional<double> base;   // базовые единицы (null у «не найдено»)
    double factor = 1;
};
struct Line {
    const Product* product = nullptr;   // nullptr -> товар не найден в каталоге
    std::string evidence;               // как распознан: "бумага A4 80"
    std::string ambiguous;              // неустранимая неоднозначность ("" = нет)
    std::string unknownName;            // для product == nullptr
    std::optional<double> qtyBase;      // сумма базовых единиц (null у «не найдено»)
    bool fractional = false;            // нецелое количество (Р-2)
    std::vector<Part> parts;
    // аудит локальной модели (пусто = модель не участвовала)
    bool llmChecked = false;            // модель спросили про эту строку
    std::string resolvedBy;             // "llm" при успешном сопоставлении
    std::string llmNote;                // объяснение/отказ/ошибка
};
struct ParsedMail {
    const Mail* mail = nullptr;
    const Client* client = nullptr;
    std::string senderSoftFlag;         // "" = нет
    bool unknownSender = false;
    const Client* claimedClient = nullptr;
    std::string orderNo;                // "" = нет
    bool noMismatch = false;
    std::string noMismatchSubject, noMismatchBody;
    bool cancel = false;
    bool hasLines = false;
    std::vector<Line> lines;
    Delivery delivery;
    Address address;
    bool discountRequest = false;
    bool injection = false;
    std::string effect = "info";        // new | version | amend | cancel
    std::string llmError;               // сбой локальной модели (fallback выполнен)
};

/* ---------------- состояние потока и шаги --------------------------------- */
struct State {
    bool hasLines = false;
    std::vector<Line> lines;
    bool hasDelivery = false;
    Delivery delivery;
    bool hasAddress = false;
    Address address;
    bool canceled = false;
    std::string deliveryBy;             // время письма, задавшего доставку
};
struct Step {
    ParsedMail* p = nullptr;
    State before, after;
};

/* ---------------- поток (заказ) и валидация -------------------------------- */
struct Flag { std::string sev, text, rule; }; // sev: red | yellow | info
struct Thread {
    std::string key;                    // "C01|A-17"
    const Client* client = nullptr;
    std::string orderNo;                // "" = NEW
    std::vector<ParsedMail*> mails;
    std::vector<Step> steps;
    State final;
    std::vector<Flag> flags;
    std::vector<std::string> questions; // готовые вопросы клиенту
    std::string status;                 // ready | attention | blocked | canceled
    double total = 0, afterDiscount = 0;
};

struct Stats {
    int ready = 0, attention = 0, blocked = 0, canceled = 0, confirmed = 0;
    double total = 0;
};

/* ---------------- движок --------------------------------------------------- */
class Engine {
public:
    const CaseData* data = nullptr;
    TailResolver* llm = nullptr;         // nullptr / disabled -> только детерминизм
    std::vector<ParsedMail> parsed;
    std::vector<Thread> threads;
    std::set<std::string> confirmed;

    explicit Engine(const CaseData& d, TailResolver* resolver = nullptr);

    Stats stats() const;
    void confirm(const std::string& key) { confirmed.insert(key); }
    bool unconfirm(const std::string& key) { return confirmed.erase(key) > 0; }

    // Состояние менеджера: подтверждённые заказы. Формат — текстовый файл,
    // по одному ключу «клиент|номер» на строку; '#' — комментарий.
    std::string statePath = "orderdesk-state.txt";
    bool loadState(std::string* warning = nullptr);
    bool saveState(std::string* error = nullptr) const;

    const Thread* threadByKey(const std::string& key) const;
    const Thread* threadByOrder(const std::string& clientCode, const std::string& orderNo) const;

    static std::vector<std::string> describeStep(const Step& s);
};

/* ---------------- публичные куски разбора (для тестов) ---------------------- */
std::vector<Line> parseLines(const std::string& body, const CaseData& data);
std::string normTextStr(const std::string& s);
std::vector<std::string> tokensStr(const std::string& s);

// коэффициент «упаковка -> базовые единицы» (коробка/ящик); общий для
// детерминированного парсера и подстановки товара локальной моделью.
double unitFactor(const std::string& rawUnit, const Product* p);

} // namespace od
