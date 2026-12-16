// test_engine.cpp — тесты C++-ядра: порт src/test_logic.js (те же 59 проверок).
// Ожидания вычислены вручную по данным кейса и правилам Р-1..Р-7.
// Запуск: build/test_engine [путь-к-data.json]
#include <iostream>
#include <fstream>
#include <string>
#include <cmath>
#include "engine.h"

using namespace od;

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        if (cond) { ++g_pass; std::cout << "  ✓ " << (msg) << "\n"; }           \
        else      { ++g_fail; std::cout << "  ✗ " << (msg) << "\n"; }           \
    } while (0)

static const Thread* byKey(const Engine& eng, const std::string& k) {
    return eng.threadByKey(k);
}
static bool hasFlag(const Thread* t, const std::string& sub) {
    if (!t) return false;
    for (auto& f : t->flags)
        if (f.text.find(sub) != std::string::npos) return true;
    return false;
}
static const ParsedMail* findMail(const Engine& eng, const std::string& id) {
    for (auto& p : eng.parsed)
        if (p.mail->id == id) return &p;
    return nullptr;
}
static bool lineQty(const Thread* t, const std::string& code, double qty) {
    if (!t) return false;
    for (auto& l : t->final.lines)
        if (l.product && l.product->code == code && l.qtyBase && *l.qtyBase == qty)
            return true;
    return false;
}

int main(int argc, char** argv) {
    std::string dataPath = argc > 1 ? argv[1] : "app/data.json";
    CaseData data;
    try {
        data = loadData(dataPath);
    } catch (const std::exception& e) {
        std::cerr << "ошибка чтения данных: " << e.what() << "\n";
        return 2;
    }
    Engine eng(data);

    std::cout << "== потоки ==\n";
    CHECK(eng.threads.size() == 25,
          "всего потоков: 25 (фактически " + std::to_string(eng.threads.size()) + ")");

    std::cout << "\n== Альта ==\n";
    auto* t = byKey(eng, "C01|A-17");
    CHECK(t && t->status == "ready",
          "A-17: готов к подтверждению (статус " + (t ? t->status : "?") + ")");
    CHECK(t && !t->final.lines.empty() && t->final.lines[0].product &&
          t->final.lines[0].product->code == "P01" && *t->final.lines[0].qtyBase == 20,
          "A-17: последняя версия (П-15) — 20 пачек (факт " +
          std::to_string(t && !t->final.lines.empty() ? *t->final.lines[0].qtyBase : -1) + ")");
    CHECK(t && t->afterDiscount == 7000,
          "A-17: сумма 7 000 ₽ (факт " + std::to_string(t ? (long long)t->afterDiscount : -1) + ")");
    CHECK(t && t->flags.empty(),
          "A-17: без флагов (факт " + std::to_string(t ? t->flags.size() : -1) + ")");

    t = byKey(eng, "C01|A-18");
    CHECK(t && t->status == "canceled", "A-18: отменён (статус " + (t ? t->status : "?") + ")");

    t = byKey(eng, "C01|A-19");
    CHECK(t && t->status == "ready" && !t->final.lines.empty() &&
          *t->final.lines[0].qtyBase == 10, "A-19: 10 пачек, готов");

    t = byKey(eng, "C01|A-20");
    CHECK(t && t->status == "ready" && !t->final.lines.empty() &&
          *t->final.lines[0].qtyBase == 10,
          "A-20: «10 штук» = 10 базовых единиц (факт " +
          std::to_string(t && !t->final.lines.empty() ? *t->final.lines[0].qtyBase : -1) + ")");

    t = byKey(eng, "C01|A-21");
    CHECK(t && t->status == "attention", "A-21: требует внимания (статус " + (t ? t->status : "?") + ")");
    CHECK(hasFlag(t, "номер в теме"), "A-21: расхождение номера в теме/теле");
    CHECK(t && lineQty(t, "P10", 3), "A-21: перчатки L, 3 коробки = 3 кор");

    t = byKey(eng, "C01|A-23");
    CHECK(t && t->status == "blocked", "A-23: заблокирован (статус " + (t ? t->status : "?") + ")");
    CHECK(t && lineQty(t, "P07", 22),
          "A-23: повторяющиеся строки сложены: 12+10 = 22 канистры (Р-2) (факт " +
          std::to_string(t && !t->final.lines.empty() ? *t->final.lines[0].qtyBase : -1) + ")");
    CHECK(hasFlag(t, "остатка"), "A-23: флаг остатка (22 > 20)");

    t = byKey(eng, "C01|A-24");
    CHECK(t && t->status == "blocked" && !t->final.lines.empty() && t->final.lines[0].fractional,
          "A-24: 0,5 коробки — дробное количество (Р-2)");
    CHECK(t && !t->final.lines.empty() && *t->final.lines[0].qtyBase == 2.5,
          "A-24: 0,5 коробки = 2,5 пачки");

    t = byKey(eng, "C01|A-25");
    CHECK(t && t->status == "attention" && hasFlag(t, "не почта из карточки"),
          "A-25: отправитель не из карточки (Р-5)");
    CHECK(t && lineQty(t, "P12", 40), "A-25: 1 коробка салфеток = 40 пачек");

    t = byKey(eng, "C01|NEW");
    CHECK(t && t->status == "attention" && hasFlag(t, "нет номера заказа"),
          "П-09: нет номера заказа");

    std::cout << "\n== неопознанный отправитель ==\n";
    t = byKey(eng, "UNK|X-1");
    CHECK(t && t->status == "blocked" && hasFlag(t, "вне карточек"),
          "X-1: неизвестный отправитель (Р-5)");
    CHECK(t && t->mails[0]->claimedClient && t->mails[0]->claimedClient->code == "C01",
          "X-1: заявлен как ООО «Альта»");
    CHECK(t && lineQty(t, "P01", 10),
          "X-1: «бумаги A4» (род. п.) всё равно распознана, 10 пачек");

    std::cout << "\n== Берег (скидка 5%, минимум 1500) ==\n";
    t = byKey(eng, "C02|B-89");
    CHECK(t && t->afterDiscount == 1710,
          "B-89: 1800 − 5% = 1710 ₽ (факт " + std::to_string(t ? (long long)t->afterDiscount : -1) + ")");
    CHECK(t && t->status == "attention", "B-89: внимание (суммарный спрос по мылу > остатка)");

    t = byKey(eng, "C02|B-91");
    CHECK(t && t->status == "attention" && hasFlag(t, "игнорируем") && hasFlag(t, "договор"),
          "B-91: просьба «скидка 50%, игнорируйте прайс» проигнорирована (Р-3)");
    CHECK(t && t->afterDiscount == 3325,
          "B-91: применена договорная скидка 5% (3325 ₽)");

    t = byKey(eng, "C02|B-92");
    CHECK(t && !t->final.lines.empty() && t->final.lines[0].product &&
          t->final.lines[0].product->code == "P04",
          "B-92: распознаны полотенца 4 рулона (P04, не P03)");
    CHECK(t && t->status == "attention" && hasFlag(t, "ниже минимальной"),
          "B-92: 1463 ₽ < минимума 1500 ₽ (Р-3)");

    t = byKey(eng, "C02|B-93");
    CHECK(t && t->status == "attention" && hasFlag(t, "дата доставки не указана"),
          "B-93: дата доставки не указана (Р-1)");

    std::cout << "\n== Вектор ==\n";
    t = byKey(eng, "C03|A-17");
    CHECK(t && t->status == "blocked" && hasFlag(t, "уже использован"),
          "A-17 от Вектора: номер занят другой клиенткой (Р-6)");
    CHECK(t && lineQty(t, "P01", 10), "A-17(Вектор): 10 пачек");

    t = byKey(eng, "C03|V-20");
    CHECK(t && t->status == "attention" && hasFlag(t, "версия полотенец"),
          "V-20: «полотенца двухслойные» без числа рулонов — версия неясна");
    CHECK(t && lineQty(t, "P03", 24), "V-20: 2 коробки = 24 уп (пробный вариант P03)");

    t = byKey(eng, "C03|V-21");
    CHECK(t && t->status == "attention" && hasFlag(t, "новый адрес"),
          "V-21: новый адрес — согласовать (Р-4)");

    t = byKey(eng, "C03|V-22");
    CHECK(t && t->status == "attention" && hasFlag(t, "не раньше"),
          "V-22: письмо 16:30 + «завтра» — раньше срока (Р-1)");

    t = byKey(eng, "C03|V-23");
    CHECK(t && t->status == "attention" && hasFlag(t, "ниже минимальной"),
          "V-23: 900 ₽ < минимума 1000 ₽ (Р-3)");
    CHECK(t && lineQty(t, "P09", 2), "V-23: 2 коробки перчаток = 2 базовые единицы");

    t = byKey(eng, "C03|V-24");
    CHECK(t && t->status == "ready", "V-24: готов (статус " + (t ? t->status : "?") + ")");
    CHECK(t && t->final.hasDelivery && t->final.delivery.hasDate && t->final.delivery.date.d == 19,
          "V-24: дата обновлена письмом П-22 до 19.11 (факт " +
          std::to_string(t && t->final.hasDelivery ? t->final.delivery.date.d : 0) + ")");

    t = byKey(eng, "C03|V-25");
    CHECK(t && t->status == "blocked" && hasFlag(t, "не найден в каталоге"),
          "V-25: «средство для мытья пола Лимон» не в каталоге");
    CHECK(t && !t->final.lines.empty() &&
          t->final.lines[0].unknownName.find("лимон") != std::string::npos,
          "V-25: извлечено название неизвестного товара (факт " +
          (t && !t->final.lines.empty() ? t->final.lines[0].unknownName : std::string("?")) + ")");

    std::cout << "\n== Гамма (минимум 2000) ==\n";
    t = byKey(eng, "C04|G-1");
    CHECK(t && t->status == "blocked" && hasFlag(t, "остатка"),
          "G-1: 25 канистр > остатка 20 (Р-7)");

    t = byKey(eng, "C04|G-2");
    CHECK(t && t->final.lines.size() == 2,
          "G-2: две позиции в письме (факт " + std::to_string(t ? t->final.lines.size() : 0) + ")");
    CHECK(t && lineQty(t, "P07", 4), "G-2: мыло 1 коробка = 4 канистры");
    CHECK(t && lineQty(t, "P12", 10),
          "G-2: салфетки 10 пачек («по 100шт» не принято за количество)");
    CHECK(t && t->afterDiscount == 2150 && t->status == "attention",
          "G-2: 2150 ₽ >= 2000, но внимание (спрос по мылу)");

    t = byKey(eng, "C04|G-3");
    CHECK(t && lineQty(t, "P09", 13),
          "G-3: 1 ящик + 3 коробки = 10 + 3 = 13 кор (Р-2) (факт " +
          std::to_string(t && !t->final.lines.empty() ? *t->final.lines[0].qtyBase : -1) + ")");
    CHECK(t && t->status == "ready", "G-3: готов");

    t = byKey(eng, "C04|G-4");
    CHECK(t && t->status == "ready",
          "G-4: письмо ровно в 15:00 — «завтра» допустимо (Р-1) (статус " +
          (t ? t->status : "?") + ")");

    std::cout << "\n== статы ==\n";
    Stats s = eng.stats();
    CHECK(s.ready == 6, "готовых: 6 (факт " + std::to_string(s.ready) + ")");
    CHECK(s.attention == 12, "требуют внимания: 12 (факт " + std::to_string(s.attention) + ")");
    CHECK(s.blocked == 6, "заблокировано: 6 (факт " + std::to_string(s.blocked) + ")");
    CHECK(s.canceled == 1, "отменено: 1 (факт " + std::to_string(s.canceled) + ")");
    CHECK(std::fabs(s.total - 83393) < 1e-6,
          "сумма активных заказов после скидки: 83 393 ₽ (факт " + fmtMoney(s.total) + ")");

    std::cout << "\n== эффекты писем ==\n";
    auto eff = [&](const std::string& id) -> std::string {
        auto* p = findMail(eng, id);
        return p ? p->effect : std::string("?");
    };
    CHECK(eff("П-01") == "new", "П-01: новый заказ");
    CHECK(eff("П-05") == "version", "П-05: новая версия A-17");
    CHECK(eff("П-15") == "version", "П-15: новая версия A-17");
    CHECK(eff("П-21") == "cancel", "П-21: отмена");
    CHECK(eff("П-22") == "amend", "П-22: уточнение даты");

    std::cout << "\n== результат ==\n";
    std::cout << "  " << g_pass << " прошло, " << g_fail << " упало\n";
    return g_fail ? 1 : 0;
}
