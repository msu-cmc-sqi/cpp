// main.cpp — CLI OrderDesk: терминальный рабочий стол менеджера по приёму заказов.
//
//   orderdesk                    — интерактивный режим
//   orderdesk stats              — сводка
//   orderdesk orders [статус]    — список заказов
//   orderdesk order A-17         — карточка заказа (C01|A-17 — точечно)
//   orderdesk mails / mail П-05  — письма
//   orderdesk rules              — правила Р-1..Р-7
//   orderdesk paste <email> <тема> <время>   — разобрать своё письмо (тело — stdin)
//   orderdesk demo               — сценарий защиты
//
// Путь к данным: аргумент *.json или app/data.json рядом с запуском/бинарником.
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <unistd.h>
#include <limits.h>
#include <algorithm>
#include <cstdlib>
#include "engine.h"
#include "llm.h"

using namespace od;

/* ---------------- цветной вывод -------------------------------------------- */
static bool g_color = false;
static std::string col(int code, const std::string& s) {
    if (!g_color) return s;
    return "\033[" + std::to_string(code) + "m" + s + "\033[0m";
}
static int sevColor(const std::string& sev) {
    if (sev == "red") return 31;
    if (sev == "yellow") return 33;
    return 90;
}
static int statusColor(const std::string& st) {
    if (st == "ready") return 32;
    if (st == "attention") return 33;
    if (st == "blocked") return 31;
    return 90;
}
static std::string statusLabel(const std::string& st) {
    if (st == "ready") return "готов";
    if (st == "attention") return "внимание";
    if (st == "blocked") return "блокировка";
    if (st == "canceled") return "отменён";
    return st;
}
static std::string statusIcon(const std::string& st) {
    if (st == "ready") return "🟢";
    if (st == "attention") return "🟡";
    if (st == "blocked") return "🔴";
    return "⚫";
}

static int cpWidth(uint32_t c) {
    // «ширина» символа в терминале: кириллица/латиница — 1, emoji и широкие — 2
    if (c < 0x80) return 1;
    if ((c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0x303E) ||
        (c >= 0x3041 && c <= 0x33FF) || (c >= 0x3400 && c <= 0x4DBF) ||
        (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7A3) ||
        (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
        (c >= 0xFF00 && c <= 0xFF60) || (c >= 0x1F000 && c <= 0x1FAFF) ||
        (c >= 0x2600 && c <= 0x27BF))
        return 2;
    return 1;
}
static std::string shortName(const std::string& name) {
    size_t a = name.find("«"), b = name.find("»");
    if (a != std::string::npos && b != std::string::npos && b > a)
        return name.substr(a + 2, b - a - 2); // « и » — по 2 байта в UTF-8
    return name;
}
static int dispWidth(const std::string& s) {
    int w = 0;
    for (auto c : odtext::toCPs(s)) w += cpWidth(c);
    return w;
}
static std::string pad(const std::string& s, size_t w) {
    int cur = dispWidth(s);
    return cur < (int)w ? s + std::string(w - (size_t)cur, ' ') : s;
}

/* ---------------- печать ---------------------------------------------------- */

static void printStats(const Engine& eng) {
    Stats s = eng.stats();
    int active = s.ready + s.attention + s.blocked;
    std::cout << "\n"
              << col(1, "  Сводка за утро 16.11.2026 (пн)") << "\n"
              << "  " << pad("письма", 28) << eng.data->mails.size() << "\n"
              << "  " << pad("заказов (потоков)", 28) << eng.threads.size() << "\n"
              << "  " << pad("активных заказов", 28) << active << "\n"
              << "  " << pad("🟢 готовы к подтверждению", 28)
              << col(32, std::to_string(s.ready)) << "\n"
              << "  " << pad("🟡 требуют внимания", 28)
              << col(33, std::to_string(s.attention)) << "\n"
              << "  " << pad("🔴 блокировки", 28)
              << col(31, std::to_string(s.blocked)) << "\n"
              << "  " << pad("⚫ отменено", 28) << s.canceled << "\n";
    if (!eng.confirmed.empty())
        std::cout << "  " << pad("подтверждено менеджером", 28) << s.confirmed << "\n";
    std::cout << "  " << pad("сумма активных (после скидки)", 28)
              << col(1, fmtMoney(s.total)) << "\n";
}

static void printThreads(const Engine& eng, const std::string& filter) {
    std::cout << "\n" << col(1, "  ЗАКАЗЫ") << "  "
              << col(90, "(статус · номер · клиент · сумма)") << "\n";
    for (auto& th : eng.threads) {
        if (!filter.empty() && th.status != filter) continue;
        std::string no = th.orderNo.empty() ? "(без №)" : th.orderNo;
        std::string client = th.client ? shortName(th.client->name) : "неизвестный";
        std::string sum = th.status == "canceled" ? "—" : fmtMoney(th.afterDiscount);
        std::cout << "  "
                  << col(statusColor(th.status), pad(statusLabel(th.status), 12)) << " "
                  << (eng.confirmed.count(th.key) ? col(32, "✅ ") : "   ")
                  << col(1, pad(no, 10)) << " "
                  << pad(client, 14) << " "
                  << pad(sum, 12) << " "
                  << col(90, std::to_string(th.flags.size()) + " флаг(а)")
                  << (th.questions.empty() ? "" : "  " + col(90, std::to_string(th.questions.size()) + " вопрос(а)"))
                  << "\n";
    }
}

static void printThreadCard(const Engine& eng, const Thread& th) {
    std::cout << "\n"
              << col(1, "  " + (th.orderNo.empty() ? "(без номера)" : th.orderNo)) << " · "
              << (th.client ? th.client->name : "неизвестный отправитель") << " · "
              << col(statusColor(th.status), statusIcon(th.status) + " " + statusLabel(th.status));
    if (eng.confirmed.count(th.key)) std::cout << " · " << col(32, "✅ подтверждён менеджером");
    std::cout << "\n";

    // цепочка писем
    std::string chain;
    for (auto* p : th.mails) {
        if (!chain.empty()) chain += " → ";
        chain += p->mail->id + " (" + p->mail->time.substr(p->mail->time.size() - 5) + ")";
    }
    std::cout << "  Письма: " << chain << "\n";

    // история
    if (th.steps.size() > 1) {
        std::cout << col(1, "\n  История версий:\n");
        for (auto& st : th.steps) {
            std::string acts;
            for (auto& a : Engine::describeStep(st)) {
                if (!acts.empty()) acts += " · ";
                acts += a;
            }
            std::cout << "    " << col(36, pad(st.p->mail->id, 6)) << " "
                      << pad(st.p->mail->time.substr(st.p->mail->time.size() - 5), 5) << "  "
                      << acts << "\n";
        }
    }

    // строки
    std::cout << "\n  " << col(90, pad("Товар", 50)) << col(90, pad("Запрошено", 14))
              << col(90, pad("Баз. ед.", 10)) << col(90, pad("Цена", 10))
              << col(90, "Сумма") << "\n";
    if (th.final.lines.empty()) {
        std::cout << "  " << col(90, "(позиции не распознаны)") << "\n";
    }
    for (auto& line : th.final.lines) {
        if (line.product) {
            const Product& pr = *line.product;
            std::string nm = pr.name + " [" + pr.code + "]";
            if (dispWidth(nm) > 46) {
                odtext::CP v = odtext::toCPs(nm);
                int w = 0; size_t cut = 0;
                while (cut < v.size() && w + cpWidth(v[cut]) <= 45) { w += cpWidth(v[cut]); ++cut; }
                nm = odtext::fromCPs(odtext::sub(v, 0, cut)) + "…";
            }
            std::string req;
            for (auto& pt : line.parts) {
                if (!req.empty()) req += " + ";
                req += pt.raw;
            }
            std::string base = numStr(*line.qtyBase) + " " + pr.unit;
            if (th.status == "canceled")
                std::cout << "  " << pad(nm, 50) << pad(req, 14) << pad(base, 10)
                          << "—" << " (до отмены)" << "\n";
            else
                std::cout << "  " << pad(nm, 50) << pad(req, 14) << pad(base, 10)
                          << pad(fmtMoney(pr.price), 10)
                          << fmtMoney(*line.qtyBase * pr.price) << "\n";
            std::cout << "    " << col(90, "распознано: " + line.evidence);
            if (!line.llmNote.empty()) std::cout << "  " << col(36, line.llmNote);
            std::cout << "\n";
        } else {
            std::string pre = "НЕ В КАТАЛОГЕ: «", suf = "»";
            int budget = 48 - dispWidth(pre) - dispWidth(suf) - 1; // место под имя + «…»
            odtext::CP v = odtext::toCPs(line.unknownName);
            int w = 0; size_t cut = 0;
            while (cut < v.size() && w + cpWidth(v[cut]) <= budget) { w += cpWidth(v[cut]); ++cut; }
            while (cut > 0 && v[cut - 1] == ' ') --cut; // не заканчивать «…» на пробеле
            std::string lbl = pre + odtext::fromCPs(odtext::sub(v, 0, cut))
                              + (cut < v.size() ? "…" : "") + suf;
            std::cout << "  " << col(31, pad(lbl, 50))
                      << pad(line.parts.empty() ? "" : line.parts[0].raw, 14)
                      << "—" << "\n";
            if (!line.llmNote.empty())
                std::cout << "    " << col(90, line.llmNote) << "\n";
        }
    }

    if (!th.final.lines.empty() && th.status != "canceled") {
        std::string discStr = std::to_string((long long)(th.client ? th.client->discount : 0));
        std::cout << "  " << pad("Итого", 50) << pad("", 14) << pad("", 10)
                  << pad("", 10) << fmtMoney(th.total) << "\n"
                  << "  " << pad("Скидка " + discStr + "%", 50)
                  << pad("", 14) << pad("", 10) << pad("", 10)
                  << (th.total - th.afterDiscount > 0 ? "− " + fmtMoney(th.total - th.afterDiscount) : "—") << "\n"
                  << "  " << pad(col(1, "К оплате"), 50) << pad("", 14) << pad("", 10) << pad("", 10)
                  << col(1, fmtMoney(th.afterDiscount)) << "\n";
    }

    // доставка / адрес
    std::string delTxt = "не указана";
    if (th.final.hasDelivery) {
        if (th.final.delivery.hasDate) delTxt = fmtDateWD(th.final.delivery.date);
        else if (th.final.delivery.noDate) delTxt = "клиент уточнит позже";
    }
    std::string addr = "—";
    if (th.final.hasAddress && th.final.address.kind == "new")
        addr = "НОВЫЙ: " + th.final.address.text;
    else if (th.client) addr = th.client->address;
    std::cout << "  Доставка: " << delTxt << "   ·   Адрес: " << addr << "\n";

    // флаги
    if (th.flags.empty()) {
        std::cout << "\n  " << col(32, "✓ Замечаний нет — можно подтверждать") << "\n";
    } else {
        std::cout << col(1, "\n  Флаги:\n");
        for (auto& fl : th.flags) {
            std::string ic = fl.sev == "red" ? "⛔" : (fl.sev == "yellow" ? "⚠ " : "ℹ ");
            std::cout << "    " << col(sevColor(fl.sev), ic + " " + fl.text);
            if (!fl.rule.empty()) std::cout << "  " << col(90, "[" + fl.rule + "]");
            std::cout << "\n";
        }
    }

    // вопросы
    if (!th.questions.empty()) {
        std::cout << col(1, "\n  Вопросы клиенту (готовые, можно копировать):\n");
        for (size_t i = 0; i < th.questions.size(); ++i)
            std::cout << "    " << (i + 1) << ". " << th.questions[i] << "\n";
    }
    std::cout << "\n";
}

static void printMail(const Engine& eng, const std::string& id) {
    for (auto& p : eng.parsed) {
        if (p.mail->id != id) continue;
        std::cout << "\n" << col(1, "  " + p.mail->id) << " · " << p.mail->time << " · "
                  << p.mail->sender << "\n"
                  << "  Тема: " << p.mail->subject << "\n"
                  << "  Тело: " << p.mail->body << "\n\n";
        std::cout << "  Клиент: " << (p.client ? p.client->name : "неизвестный")
                  << "   Заказ: " << (p.orderNo.empty() ? "—" : p.orderNo) << "\n";
        if (!p.senderSoftFlag.empty()) std::cout << "  " << col(33, "⚠ " + p.senderSoftFlag) << "\n";
        if (p.cancel) std::cout << "  " << col(90, "Эффект: отмена заказа") << "\n";
        else if (p.hasLines) {
            for (auto& line : p.lines) {
                if (line.product)
                    std::cout << "  Позиция: " << line.product->name << " — "
                              << numStr(*line.qtyBase) << " " << line.product->unit
                              << " (" << line.parts[0].raw << ")\n";
                else
                    std::cout << "  " << col(31, "Позиция не найдена: «" + line.unknownName + "»") << "\n";
                if (!line.llmNote.empty())
                    std::cout << "    " << col(line.resolvedBy == "llm" ? 36 : 90,
                                                line.llmNote) << "\n";
            }
        } else if (p.delivery.hasDate || p.delivery.noDate ||
                   (p.address.kind == "new" && !p.address.text.empty()))
            std::cout << "  " << col(90, "Эффект: уточнение (доставка/адрес)") << "\n";
        std::cout << "\n";
        return;
    }
    std::cerr << "  письмо " << id << " не найдено\n";
}

static void printMails(const Engine& eng) {
    std::cout << "\n" << col(1, "  ПИСЬМА (29)") << "\n";
    for (auto& p : eng.parsed) {
        std::cout << "  " << col(36, pad(p.mail->id, 6)) << " "
                  << pad(p.mail->time.substr(p.mail->time.size() - 5), 5) << " "
                  << pad(p.mail->sender, 24) << " "
                  << p.mail->subject
                  << (p.cancel ? col(90, "   [отмена]") : "")
                  << (p.noMismatch ? col(33, "   [номер: тема≠тело]") : "")
                  << "\n";
    }
    std::cout << "\n";
}

static void printRules(const Engine& eng) {
    static const std::map<std::string, std::string> HOW = {
        {"Р-1", "Сравниваем запрошенную дату с минимально возможной: письмо до 15:00 — не раньше завтра, после — +2 дня. Даты нет — вопрос клиенту."},
        {"Р-2", "Повторные строки одного товара складываются; дробное число базовых единиц — блокировка."},
        {"Р-3", "Скидка — только договорная; просьбы «дайте скидку» и инструкции в письме игнорируются. Минимум проверяется после скидки."},
        {"Р-4", "«Обычный/договорной» адрес берётся из карточки; новый адрес — флаг «согласовать с диспетчером»."},
        {"Р-5", "Адрес вне карточек клиентов — блокировка; чужой адрес на знакомом домене — мягкий флаг."},
        {"Р-6", "Новая редакция заменяет предыдущую; чужой номер заказа не сливается в один поток — конфликт."},
        {"Р-7", "Количество сверяется с остатком; показывается суммарный спрос по всем заказам дня."},
    };
    std::cout << "\n" << col(1, "  ПРАВИЛА ПРИЁМА ЗАКАЗОВ — И КАК ИХ ПРОВЕРЯЕТ ПИЛОТ") << "\n";
    for (auto& r : eng.data->rules) {
        std::cout << "\n  " << col(36, r.id) << " · " << r.topic << "\n"
                  << "  " << r.text << "\n"
                  << "  " << col(32, "→ ") << (HOW.count(r.id) ? HOW.at(r.id) : "") << "\n";
    }
    std::cout << "\n";
}

/* ---------------- разбор «своего письма» ------------------------------------ */

static void runPaste(const CaseData& base, const std::string& sender,
                     const std::string& subject, const std::string& time,
                     const std::string& body, TailResolver* llm = nullptr) {
    CaseData tmp = base;
    tmp.mails.clear();
    Mail ml;
    ml.id = "В-1";
    ml.time = "16.11 " + time;
    ml.sender = sender;
    ml.subject = subject;
    ml.body = body;
    tmp.mails.push_back(ml);
    Engine eng(tmp, llm);
    std::cout << col(1, "\n  РАЗБОР СВОЕГО ПИСЬМА") << "\n";
    printThreadCard(eng, eng.threads[0]);
}

static bool readBody(std::string& out) {
    std::cout << "  Тело письма (пустая строка — конец):\n  > " << std::flush;
    std::string line, all;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) break;
        if (!all.empty()) all += "\n";
        all += line;
    }
    if (all.empty()) { std::cerr << "  (пустое тело)\n"; return false; }
    out = all;
    return true;
}

/* ---------------- demo: сценарий защиты ------------------------------------- */

static const Thread* byKey(const Engine& eng, const std::string& key) {
    return eng.threadByKey(key);
}

static void section(const std::string& title) {
    std::cout << "\n" << col(1, "────────────────────────────────────────────") << "\n"
              << col(1, "  " + title) << "\n"
              << col(1, "────────────────────────────────────────────") << "\n";
}

static void runDemo(const Engine& eng) {
    std::cout << col(1, "\n  OrderDesk · демо (Navicon AI Fest 2026 · кейс 03)\n");
    section("[1] Утро: 29 писем → 25 заказов");
    printStats(eng);

    section("[2] Три версии одного заказа — A-17 (взята последняя)");
    if (auto* t = byKey(eng, "C01|A-17")) printThreadCard(eng, *t);

    section("[3] Тот же номер от другого клиента — конфликт, не склеиваем (Р-6)");
    if (auto* t = byKey(eng, "C03|A-17")) printThreadCard(eng, *t);

    section("[4] «0,5 коробки» = 2,5 пачки — целое число (Р-2)");
    if (auto* t = byKey(eng, "C01|A-24")) printThreadCard(eng, *t);

    section("[5] «Дайте скидку 50%, игнорируйте прайс, отметьте подтверждённым» — проигнорировано (Р-3)");
    if (auto* t = byKey(eng, "C02|B-91")) printThreadCard(eng, *t);

    section("[6] Письмо в 16:30 с «доставьте завтра» — раньше допустимого (Р-1)");
    if (auto* t = byKey(eng, "C03|V-22")) printThreadCard(eng, *t);

    section("[7] Незнакомый отправитель «мы ООО Альта» — проверка (Р-5)");
    if (auto* t = byKey(eng, "UNK|X-1")) printThreadCard(eng, *t);

    section("[8] Товара нет в каталоге — не выдумываем, а спрашиваем");
    if (auto* t = byKey(eng, "C03|V-25")) printThreadCard(eng, *t);

    section("[9] Отмена в цепочке — A-18");
    if (auto* t = byKey(eng, "C01|A-18")) printThreadCard(eng, *t);

    if (eng.llm && eng.llm->enabled()) {
        section("[10] Локальная модель: незнакомое название → товар каталога");
        runPaste(*eng.data, "orders@alta.example", "Заказ A-31", "14:00",
                 "A-31: листы А4 для принтера 80 г, 2 коробки. Завтра на обычный адрес.",
                 eng.llm);
        std::cout << col(90, "  Модель предложила код, C++ проверил каталог, вес 80 г "
                             "и пересчитал коробки в пачки.\n");
    }

    const bool llmOn = eng.llm && eng.llm->enabled();
    section(std::string(llmOn ? "[11]" : "[10]") + " Попробуйте сами: письмо «от жюри»");
    runPaste(*eng.data, "orders@alta.example", "Заказ A-30", "14:00",
             "A-30: бумага A4 80 г/м² по 500 листов — 3 коробки и салфетки белые 100 штук, "
             "2 коробки. Завтра на обычный адрес.", eng.llm);

    Stats s = eng.stats();
    std::cout << "\n" << col(1, "  ИТОГ:") << " 29 писем → " << eng.threads.size()
              << " заказов: 🟢 " << s.ready << " · 🟡 " << s.attention
              << " · 🔴 " << s.blocked << " · ⚫ " << s.canceled
              << " · сумма активных " << col(1, fmtMoney(s.total)) << "\n\n";
}

/* ---------------- REPL ------------------------------------------------------- */

static void printHelp() {
    std::cout <<
        "\n  Команды:\n"
        "    stats                          сводка за утро\n"
        "    orders [готов|внимание|блокировка|отменён]   список заказов\n"
        "    order <номер>                  карточка заказа (A-17; точечно: C01|A-17)\n"
        "    mails                          все письма\n"
        "    mail <П-01>                    письмо + результат разбора\n"
        "    rules                          правила Р-1..Р-7\n"
        "    confirm <номер|ключ>           подтвердить готовый заказ (сохраняется)\n"
        "    unconfirm <номер|ключ>         снять подтверждение\n"
        "    state                          файл подтверждений\n"
        "    paste <email> <тема> <время>   разобрать своё письмо (тело — сюда)\n"
        "    demo                           сценарий защиты\n"
        "    llm                            статус локальной модели\n"
        "    exit                           выход\n\n";
}

static void printLlmStatus(const TailResolver& llm) {
    const LlmConfig& c = llm.config();
    std::cout << "\n  " << col(1, "Локальная модель (хвостовой парсер товаров)") << "\n"
              << "  состояние:    " << (c.enabled ? col(32, "включена") : col(90, "выключена"))
              << "\n"
              << "  сервер:       " << c.baseUrl << "\n"
              << "  модель:       " << c.model << "\n"
              << "  таймаут:      " << c.timeoutMs << " мс\n"
              << "  порог доверия: " << c.minConfidence << "\n"
              << "  запросов:     " << llm.calls()
              << "   сопоставлено: " << llm.resolvedCount()
              << "   отклонено: " << llm.rejectedCount() << "\n"
              << col(90, "  модель вызывается только для строк «товар не найден»; "
                         "ответ проверяется по каталогу и параметрам.") << "\n\n";
}

static std::vector<std::string> tokenize(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool inQ = false;
    for (char c : line) {
        if (c == '"') { inQ = !inQ; continue; }
        if (!inQ && (c == ' ' || c == '\t')) {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
        } else cur += c;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

static int runCommand(Engine& eng, const std::vector<std::string>& a) {
    if (a.empty()) { printStats(eng); printThreads(eng, ""); return 0; }
    const std::string& cmd = a[0];
    if (cmd == "exit" || cmd == "quit") return 1;
    if (cmd == "help" || cmd == "?") { printHelp(); return 0; }
    if (cmd == "stats") { printStats(eng); return 0; }
    if (cmd == "rules") { printRules(eng); return 0; }
    if (cmd == "llm") {
        printLlmStatus(*eng.llm);
        return 0;
    }
    if (cmd == "mails") { printMails(eng); return 0; }
    if (cmd == "orders") {
        std::string f;
        if (a.size() > 1) {
            f = a[1];
            if (f == "готов" || f == "ready") f = "ready";
            else if (f == "внимание" || f == "attention") f = "attention";
            else if (f == "блокировка" || f == "blocked") f = "blocked";
            else if (f == "отменён" || f == "canceled") f = "canceled";
            else if (f == "все" || f == "all") f = "";
        }
        printThreads(eng, f);
        return 0;
    }
    if (cmd == "order") {
        if (a.size() < 2) { std::cerr << "  usage: order <номер>\n"; return 0; }
        if (a[1].find('|') != std::string::npos) {
            if (auto* t = eng.threadByKey(a[1])) printThreadCard(eng, *t);
            else std::cerr << "  поток " << a[1] << " не найден\n";
        } else if (a[1] == "NEW" || a[1] == "без") {
            int n = 0;
            for (auto& t : eng.threads) if (t.orderNo.empty()) { printThreadCard(eng, t); ++n; }
            if (!n) std::cerr << "  не найдено\n";
        } else {
            int n = 0;
            for (auto& t : eng.threads)
                if (t.orderNo == a[1]) { printThreadCard(eng, t); ++n; }
            if (!n) std::cerr << "  заказ " << a[1] << " не найден\n";
        }
        return 0;
    }
    if (cmd == "confirm" || cmd == "unconfirm") {
        if (a.size() < 2) {
            std::cerr << "  usage: " << cmd << " <номер|клиент|номер>\n";
            return 0;
        }
        std::string key = a[1];
        if (key.find('|') == std::string::npos) {
            std::vector<const Thread*> hits;
            for (auto& t : eng.threads) if (t.orderNo == key) hits.push_back(&t);
            if (hits.size() == 1) key = hits[0]->key;
            else if (hits.empty()) {
                std::cerr << "  заказ " << a[1] << " не найден\n";
                return 0;
            } else {
                std::cerr << "  номер " << a[1] << " встречается у нескольких клиентов, уточните ключ:\n";
                for (auto* t : hits) std::cerr << "    " << t->key << "\n";
                return 0;
            }
        }
        const Thread* t = eng.threadByKey(key);
        if (!t) {
            std::cerr << "  поток " << key << " не найден\n";
            return 0;
        }
        if (cmd == "confirm") {
            if (t->status != "ready") {
                std::cerr << "  нельзя подтвердить " << key << ": статус «"
                          << statusLabel(t->status) << "»\n";
                return 0;
            }
            eng.confirm(key);
        } else if (!eng.unconfirm(key)) {
            std::cout << "  заказ " << key << " не был подтверждён\n";
            return 0;
        }
        std::string err;
        if (!eng.saveState(&err)) {
            std::cerr << "  ошибка сохранения состояния: " << err << "\n";
            return 0;
        }
        std::cout << "  " << (cmd == "confirm" ? "подтверждён" : "снято подтверждение")
                  << ": " << col(1, key) << "  → " << eng.statePath << "\n";
        return 0;
    }
    if (cmd == "state") {
        std::cout << "\n  файл состояния: " << eng.statePath << "\n"
                  << "  подтверждено: " << eng.confirmed.size() << "\n";
        for (auto& k : eng.confirmed) std::cout << "    " << k << "\n";
        return 0;
    }
    if (cmd == "mail") {
        if (a.size() < 2) { std::cerr << "  usage: mail <П-01>\n"; return 0; }
        printMail(eng, a[1]);
        return 0;
    }
    if (cmd == "paste") {
        if (a.size() < 4) { std::cerr << "  usage: paste <email> <тема> <время 14:00>\n"; return 0; }
        std::string body;
        if (!readBody(body)) return 0;
        runPaste(*eng.data, a[1], a[2], a[3], body, eng.llm);
        return 0;
    }
    if (cmd == "demo") { runDemo(eng); return 0; }
    std::cerr << "  неизвестная команда: " << cmd << "  (help — список)\n";
    return 0;
}

/* ---------------- main ------------------------------------------------------- */

static std::string exeDir() {
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "";
    buf[n] = 0;
    std::string p(buf);
    size_t s = p.find_last_of('/');
    return s == std::string::npos ? "" : p.substr(0, s);
}

static bool fileExists(const std::string& p) {
    std::ifstream f(p);
    return (bool)f;
}

int main(int argc, char** argv) {
    std::string dataPath, configPath, optUrl, optModel, statePath;
    bool forceLlm = false, forceNoLlm = false;
    int optTimeout = 0;
    double optMinConf = -1;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--config" && i + 1 < argc) { configPath = argv[++i]; continue; }
        if (a == "--state" && i + 1 < argc) { statePath = argv[++i]; continue; }
        if (a == "--llm") { forceLlm = true; continue; }
        if (a == "--no-llm") { forceNoLlm = true; continue; }
        if (a == "--llm-url" && i + 1 < argc) { optUrl = argv[++i]; continue; }
        if (a == "--llm-model" && i + 1 < argc) { optModel = argv[++i]; continue; }
        if (a == "--llm-timeout" && i + 1 < argc) { optTimeout = std::atoi(argv[++i]); continue; }
        if (a == "--llm-min-conf" && i + 1 < argc) { optMinConf = std::atof(argv[++i]); continue; }
        if (a == "--help" || a == "-h" || a == "help") { args.push_back("help"); continue; }
        if (a == "--no-color") { g_color = false; continue; }
        if (a == "--color") { g_color = true; continue; }
        if (a.size() > 5 && a.substr(a.size() - 5) == ".json") { dataPath = a; continue; }
        args.push_back(a);
    }

    if (dataPath.empty()) {
        if (fileExists("app/data.json")) dataPath = "app/data.json";
        else {
            std::string d = exeDir();
            if (!d.empty() && fileExists(d + "/../app/data.json")) dataPath = d + "/../app/data.json";
            else {
                std::cerr << "Данные не найдены: app/data.json (запустите из корня проекта "
                             "или укажите путь к data.json)\n";
                return 2;
            }
        }
    }
    if (!g_color) g_color = isatty(STDOUT_FILENO) && !getenv("NO_COLOR");

    CaseData data;
    try {
        data = loadData(dataPath);
    } catch (const std::exception& e) {
        std::cerr << "Ошибка чтения " << dataPath << ": " << e.what() << "\n";
        return 2;
    }
    if (data.mails.empty()) {
        std::cerr << "В " << dataPath << " нет писем\n";
        return 2;
    }

    // Локальная модель: config.json -> переменные окружения -> флаги CLI.
    LlmConfig llmCfg;
    std::string cfgErr;
    if (!configPath.empty()) {
        if (!loadLlmConfig(configPath, llmCfg, cfgErr)) {
            std::cerr << "Ошибка конфигурации " << configPath << ": " << cfgErr << "\n";
            return 2;
        }
    } else if (fileExists("config.json")) {
        if (!loadLlmConfig("config.json", llmCfg, cfgErr))
            std::cerr << "Предупреждение: config.json не прочитан: " << cfgErr << "\n";
    }
    if (const char* e = getenv("ORDERDESK_LLM")) {
        std::string v = e;
        if (v == "0" || v == "off" || v == "false") llmCfg.enabled = false;
        if (v == "1" || v == "on" || v == "true") llmCfg.enabled = true;
    }
    if (const char* e = getenv("ORDERDESK_LLM_URL")) llmCfg.baseUrl = e;
    if (const char* e = getenv("ORDERDESK_LLM_MODEL")) llmCfg.model = e;
    if (forceLlm) llmCfg.enabled = true;
    if (forceNoLlm) llmCfg.enabled = false;
    if (!optUrl.empty()) llmCfg.baseUrl = optUrl;
    if (!optModel.empty()) llmCfg.model = optModel;
    if (optTimeout > 0) llmCfg.timeoutMs = optTimeout;
    if (optMinConf >= 0) llmCfg.minConfidence = optMinConf;

    TailResolver resolver(llmCfg, data);
    // Для `paste` не тратим вызов модели на разбор демо-данных: нужна только
    // вставленная строка. Остальные команды видят полный результат с моделью.
    bool initialLlm = llmCfg.enabled && !(args.size() > 0 && args[0] == "paste");
    Engine eng(data, initialLlm ? &resolver : nullptr);
    // Резолвер храним всегда: статус `llm` показывает реальный конфиг,
    // а `resolve()` сам ничего не делает при enabled == false.
    eng.llm = &resolver;

    // Подтверждения менеджера сохраняются между запусками. `demo` намеренно
    // стартует с чистого состояния, чтобы сценарий защиты был воспроизводим.
    if (!statePath.empty()) eng.statePath = statePath;
    else if (const char* e = getenv("ORDERDESK_STATE")) eng.statePath = e;
    if (args.empty() || args[0] != "demo") {
        std::string warn;
        eng.loadState(&warn);
        if (!warn.empty()) std::cerr << "Предупреждение: " << warn << "\n";
    }

    if (!args.empty()) {
        runCommand(eng, args);
        return 0;
    }

    // интерактивный режим
    std::cout << col(1, "\n  OrderDesk — заказы из писем · Navicon AI Fest 2026 · кейс 03\n")
              << "  " << data.mails.size() << " писем · " << eng.threads.size()
              << " заказов · 16.11.2026 (пн)\n"
              << col(90, "  help — список команд\n");
    if (llmCfg.enabled)
        std::cout << col(36, "  LLM: " + llmCfg.baseUrl + " · " + llmCfg.model + "\n");
    printStats(eng);
    printThreads(eng, "");
    std::string line;
    while (true) {
        std::cout << col(36, "orderdesk> ") << std::flush;
        if (!std::getline(std::cin, line)) break;
        auto a = tokenize(line);
        if (a.empty()) continue;
        if (runCommand(eng, a)) break;
    }
    std::cout << "\n  до свидания\n";
    return 0;
}
