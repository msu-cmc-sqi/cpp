// test_llm.cpp — проверки «хвостового парсера» без сети и без модели.
//
// Здесь проверяется именно то, что защищает данные: разбор ответа модели,
// проверка кода каталога, порога уверенности и ключевых параметров.
// Сам HTTP-вызов проверяется отдельным сценарием scripts/test_llm_live.sh.
#include <iostream>
#include <string>
#include <cmath>
#include "engine.h"
#include "llm.h"

using namespace od;

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        if (cond) { ++g_pass; std::cout << "  ✓ " << (msg) << "\n"; }           \
        else      { ++g_fail; std::cout << "  ✗ " << (msg) << "\n"; }           \
    } while (0)

static std::string resp(const std::string& code, double conf = 0.9,
                        const std::string& reason = "тест") {
    std::string c = code.empty() ? "null" : ("\"" + code + "\"");
    return "{\"product_code\":" + c + ",\"confidence\":" +
           std::to_string(conf) + ",\"reason\":\"" + reason + "\"}";
}

static LlmDecision check(const CaseData& d, const std::string& code,
                         const std::string& segment, double conf = 0.9) {
    return TailResolver::validateResponse(resp(code, conf), segment, d, 0.55);
}

int main(int argc, char** argv) {
    std::string dataPath = argc > 1 ? argv[1] : "app/data.json";
    CaseData data;
    try { data = loadData(dataPath); }
    catch (const std::exception& e) {
        std::cerr << "ошибка чтения данных: " << e.what() << "\n";
        return 2;
    }

    std::cout << "== ответы модели: принятые сопоставления ==\n";
    {
        auto d = check(data, "P05", "мешки для мусора 60 литров");
        CHECK(d.resolved && d.code == "P05", "P05 принят: мешки 60 л");
    }
    {
        auto d = check(data, "P06", "мешки для мусора 120 литров");
        CHECK(d.resolved && d.code == "P06", "P06 принят: мешки 120 л");
    }
    {
        auto d = check(data, "P01", "листы А4 для принтера 80 г");
        CHECK(d.resolved && d.code == "P01", "P01 принят: листы А4 80 г");
    }
    {
        auto d = check(data, "P04", "бумажные полотенца 4 рулона");
        CHECK(d.resolved && d.code == "P04", "P04 принят: полотенца 4 рулона");
    }
    {
        auto d = check(data, "P08", "мыло 0,5 литра");
        CHECK(d.resolved && d.code == "P08", "P08 принят: мыло 0,5 л");
    }
    {
        auto d = check(data, "P09", "нитриловые перчатки M");
        CHECK(d.resolved && d.code == "P09", "P09 принят: перчатки M");
    }
    {
        auto d = check(data, "P11", "скотч 48 мм");
        CHECK(d.resolved && d.code == "P11", "P11 принят: скотч 48 мм");
    }
    {
        auto d = check(data, "P12", "салфетки");
        CHECK(d.resolved && d.code == "P12", "P12 принят: салфетки (единственная категория)");
    }
    {
        auto d = check(data, "P05", "**мешки для мусора 60 литров**");
        CHECK(d.resolved, "P05 принят, даже если модель добавила markdown вокруг позиции");
    }
    {
        LlmDecision d = TailResolver::validateResponse(
            "```json\n" + resp("P05") + "\n```", "мешки для мусора 60 литров", data, 0.55);
        CHECK(d.resolved, "JSON в markdown-блоке разбирается");
    }

    std::cout << "\n== отказы: неверная версия, код, уверенность ==\n";
    {
        auto d = check(data, "P05", "мешки для мусора 120 литров");
        CHECK(!d.resolved && !d.error.empty(), "P05 отклонён: 120 л не равны 60 л");
    }
    {
        auto d = check(data, "P02", "листы А4 для принтера 80 г");
        CHECK(!d.resolved && !d.error.empty(), "P02 отклонён: 75 г не равны 80 г");
    }
    {
        auto d = check(data, "P03", "бумажные полотенца 4 рулона");
        CHECK(!d.resolved && !d.error.empty(), "P03 отклонён: 2 рулона не равны 4");
    }
    {
        auto d = check(data, "P07", "мыло 0,5 литра");
        CHECK(!d.resolved && !d.error.empty(), "P07 отклонён: 5 л не равны 0,5 л");
    }
    {
        auto d = check(data, "P10", "нитриловые перчатки M");
        CHECK(!d.resolved && !d.error.empty(), "P10 отклонён: размер L не M");
    }
    {
        auto d = check(data, "P07", "средство для мытья пола Лимон 1 л");
        CHECK(!d.resolved && !d.error.empty(), "похожий товар не подставлен: средство для пола ≠ мыло");
    }
    {
        auto d = check(data, "P99", "мешки для мусора 60 литров");
        CHECK(!d.resolved && !d.error.empty(), "код вне каталога отклонён");
    }
    {
        auto d = check(data, "P05", "мешки для мусора 60 литров", 0.2);
        CHECK(!d.resolved && !d.error.empty(), "низкая уверенность 0,2 отклонена");
    }
    {
        auto d = check(data, "P05", "мешки");
        CHECK(!d.resolved && !d.error.empty(), "без объёма версия не выбирается");
    }
    {
        auto d = check(data, "P03", "полотенца");
        CHECK(!d.resolved && !d.error.empty(), "без числа рулонов версия не выбирается");
    }
    {
        auto d = check(data, "P01", "бумага");
        CHECK(!d.resolved && !d.error.empty(), "без плотности бумага не выбирается");
    }
    {
        auto d = check(data, "P11", "скотч 100 мм");
        CHECK(!d.resolved && !d.error.empty(), "скотч 100 мм отклонён: в каталоге 48 мм");
    }

    std::cout << "\n== null и битые ответы ==\n";
    {
        auto d = check(data, "", "средство для мытья пола Лимон 1 л");
        CHECK(d.responded && !d.resolved && d.code.empty() && d.error.empty(),
              "null принят как «нет в каталоге»");
    }
    {
        auto d = TailResolver::validateResponse("{not json", "мешки 60 л", data, 0.55);
        CHECK(!d.resolved && !d.error.empty(), "битый JSON отклонён");
    }
    {
        auto d = TailResolver::validateResponse("{\"product_code\":5,\"confidence\":1,\"reason\":\"x\"}",
                                                "мешки 60 л", data, 0.55);
        CHECK(!d.resolved && !d.error.empty(), "product_code не строка/null отклонён");
    }
    {
        auto d = TailResolver::validateResponse("{\"confidence\":1,\"reason\":\"x\"}",
                                                "мешки 60 л", data, 0.55);
        CHECK(!d.resolved && !d.error.empty(), "ответ без product_code отклонён");
    }

    std::cout << "\n== пересчёт упаковок (unitFactor) ==\n";
    {
        const Product* p01 = data.productByCode("P01");
        const Product* p09 = data.productByCode("P09");
        CHECK(p01 && std::fabs(unitFactor("коробки", p01) - 5) < 1e-9,
              "P01: коробка = 5 пачек");
        CHECK(p09 && std::fabs(unitFactor("коробки", p09) - 1) < 1e-9,
              "P09: коробка — базовая единица (1)");
        CHECK(p09 && std::fabs(unitFactor("ящик", p09) - 10) < 1e-9,
              "P09: ящик = 10 коробок");
        CHECK(p01 && std::fabs(unitFactor("пачек", p01) - 1) < 1e-9,
              "P01: пачка = 1");
    }

    std::cout << "\n== промпт ==\n";
    {
        std::string sp = TailResolver::systemPrompt(data);
        CHECK(sp.find("P01") != std::string::npos && sp.find("P12") != std::string::npos,
              "в системный промпт попадает весь каталог");
        CHECK(sp.find("средство для мытья пола") != std::string::npos,
              "в промпте есть пример «нет в каталоге»");
    }

    std::cout << "\n  " << g_pass << " прошло, " << g_fail << " упало\n";
    return g_fail ? 1 : 0;
}
