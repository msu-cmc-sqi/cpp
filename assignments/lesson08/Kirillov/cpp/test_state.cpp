// test_state.cpp — сохранение подтверждений между запусками (без сети).
#include <iostream>
#include <fstream>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <unistd.h>
#include "engine.h"

using namespace od;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, msg)                                                        \
    do {                                                                        \
        if (cond) { ++g_pass; std::cout << "  ✓ " << (msg) << "\n"; }           \
        else      { ++g_fail; std::cout << "  ✗ " << (msg) << "\n"; }           \
    } while (0)

int main(int argc, char** argv) {
    std::string dataPath = argc > 1 ? argv[1] : "app/data.json";
    CaseData data;
    try { data = loadData(dataPath); }
    catch (const std::exception& e) {
        std::cerr << "ошибка чтения данных: " << e.what() << "\n";
        return 2;
    }

    std::string path = "/tmp/orderdesk-state-test-" + std::to_string(getpid()) + ".txt";
    std::remove(path.c_str());

    std::cout << "== пустое состояние и сохранение ==\n";
    {
        Engine eng(data);
        eng.statePath = path;
        std::string warn;
        CHECK(eng.loadState(&warn) && warn.empty() && eng.confirmed.empty(),
              "отсутствующий файл — пустое состояние без предупреждения");
        eng.confirm("C01|A-17");
        std::string err;
        CHECK(eng.saveState(&err) && err.empty(), "подтверждение сохраняется в файл");
    }
    {
        std::ifstream in(path);
        std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(all.find("C01|A-17") != std::string::npos, "в файле есть ключ C01|A-17");
        CHECK(all.find("#") != std::string::npos, "в файле есть строка-комментарий");
    }

    std::cout << "\n== загрузка между запусками ==\n";
    {
        Engine eng(data);
        eng.statePath = path;
        CHECK(eng.loadState() && eng.confirmed.count("C01|A-17") == 1,
              "новый Engine видит подтверждение");
        Stats s = eng.stats();
        CHECK(s.confirmed == 1, "stats считает подтверждённый заказ");
        CHECK(s.ready == 6 && s.attention == 12 && s.blocked == 6 && s.canceled == 1,
              "статусы остальных заказов не изменились");
        CHECK(std::abs(s.total - 83393.0) < 0.5,
              "сумма активных не уменьшилась после подтверждения");
    }

    std::cout << "\n== неизвестные строки и снятие ==\n";
    {
        std::ofstream out(path, std::ios::app);
        out << "C99|ZZZ\n";
    }
    {
        Engine eng(data);
        eng.statePath = path;
        std::string warn;
        eng.loadState(&warn);
        CHECK(warn.find("C99|ZZZ") != std::string::npos,
              "неизвестный поток пропущен с предупреждением");
        CHECK(eng.confirmed.count("C01|A-17") == 1,
              "валидное подтверждение загружено вместе с предупреждением");
        CHECK(eng.unconfirm("C01|A-17") && !eng.unconfirm("C01|A-17"),
              "unconfirm идемпотентен по результату");
        std::string err;
        CHECK(eng.saveState(&err), "состояние без подтверждений сохраняется");
    }

    std::cout << "\n== ошибка записи ==\n";
    {
        Engine eng(data);
        eng.statePath = "/nonexistent-orderdesk-dir/state.txt";
        std::string err;
        CHECK(!eng.saveState(&err) && !err.empty(), "недоступный путь даёт ошибку, а не молчание");
    }

    std::remove(path.c_str());
    std::cout << "\n  " << g_pass << " прошло, " << g_fail << " упало\n";
    return g_fail ? 1 : 0;
}
