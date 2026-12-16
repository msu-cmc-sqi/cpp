// engine.cpp — реализация ядра OrderDesk (1:1 порт app/logic.js).
#include "engine.h"
#include "llm.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <cctype>
#include <fstream>

namespace od {
using namespace odtext;

/* ================= даты ===================================================== */

static const Date BASE = {2026, 11, 16};
static const char* WEEKDAYS[7] = {"вс", "пн", "вт", "ср", "чт", "пт", "сб"};

static int dayOfWeek(int y, int m, int d) {
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) --y;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7; // 0 = вс
}

Date shiftDate(int days) {
    static const int md[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int y = BASE.y, m = BASE.m, d = BASE.d + days;
    while (d > md[m - 1]) { d -= md[m - 1]; if (++m > 12) { m = 1; ++y; } }
    while (d < 1) { --m; if (m < 1) { m = 12; --y; } d += md[m - 1]; }
    return {y, m, d};
}

std::string fmtDate(const Date& d) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02d.%02d.%04d", d.d, d.m, d.y);
    return buf;
}
std::string fmtDateWD(const Date& d) {
    return fmtDate(d) + " (" + WEEKDAYS[dayOfWeek(d.y, d.m, d.d)] + ")";
}
int cmpDate(const Date& a, const Date& b) {
    return (a.y - b.y) * 10000 + (a.m - b.m) * 100 + (a.d - b.d);
}

int mailMinutes(const std::string& t) {
    CP v = toCPs(t);
    for (size_t i = 0; i < v.size(); ++i) {
        if (!isDigit(v[i])) continue;
        int cnt = 1;
        if (i + 1 < v.size() && isDigit(v[i + 1])) cnt = 2;
        for (int c = cnt; c >= 1; --c) {
            size_t j = i + c;
            if (j < v.size() && v[j] == ':' && j + 2 < v.size() && isDigit(v[j + 1]) && isDigit(v[j + 2])) {
                int h = (c == 2) ? (v[i] - '0') * 10 + (v[i + 1] - '0') : (v[i] - '0');
                return h * 60 + (v[j + 1] - '0') * 10 + (v[j + 2] - '0');
            }
        }
    }
    return 0;
}

std::string fmtMoney(double x) {
    long long v = llround(x);
    bool neg = v < 0;
    if (neg) v = -v;
    std::string s = std::to_string(v), out;
    int cnt = 0;
    for (int i = (int)s.size() - 1; i >= 0; --i) {
        out = s[i] + out;
        if (++cnt % 3 == 0 && i > 0) out = " " + out;
    }
    return (neg ? "-" : "") + out + " ₽";
}

std::string numStr(double x) {
    if (std::isfinite(x) && std::floor(x) == x && std::fabs(x) < 1e15)
        return std::to_string((long long)x);
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.10g", x);
    std::string s = buf;
    if (s.find('.') != std::string::npos) s[s.find('.')] = ','; // 2.5 -> "2,5"
    return s;
}

/* ================= единицы ================================================== */

static int unitType(const std::string& u) {
    static const std::map<std::string, int> W = {
        {"пачек", 0}, {"пачки", 0}, {"пачка", 0},
        {"штук", 0}, {"штуки", 0}, {"штука", 0}, {"шт", 0},
        {"упаковок", 0}, {"упаковки", 0}, {"упаковка", 0},
        {"рулонов", 0}, {"рулона", 0}, {"рулон", 0},
        {"канистр", 0}, {"канистры", 0}, {"канистра", 0},
        {"флаконов", 0}, {"флакона", 0}, {"флакон", 0},
        {"коробки", 1}, {"коробок", 1}, {"коробка", 1},
        {"ящик", 1}, {"ящика", 1}, {"ящики", 1},
    };
    auto it = W.find(u);
    return it == W.end() ? -1 : it->second;
}
static bool isGloves(const std::string& code) { return code == "P09" || code == "P10"; }

/* ================= обнаружение товаров ====================================== */

struct ProdMatch { std::string code; int start; std::string ev, ambiguous; };

static std::vector<ProdMatch> detectProducts(const std::string& body) {
    CP t = normText(body);
    auto tk = odtext::tokens(body);
    std::vector<ProdMatch> found;
    auto has = [&](std::initializer_list<const char*> ws) {
        for (auto w : ws) if (!tkContains(tk, w)) return false;
        return true;
    };
    auto hasPrefix = [&](const char* p) { return tkHasPrefix(tk, p); };
    auto startOf = [&](const char* needle) {
        int i = findCp(t, toCPs(needle));
        return i < 0 ? 0 : i;
    };

    if (hasPrefix("бумаг") && has({"a4", "80"}))
        found.push_back({"P01", startOf("бумаг"), "бумага A4 80", ""});
    if (hasPrefix("бумаг") && has({"a4", "75"}))
        found.push_back({"P02", startOf("бумаг"), "бумага A4 75", ""});

    if (hasPrefix("полотенц")) {
        int st = startOf("полотенц");
        bool hasRoll = tkHasPrefix(tk, "рулон");
        if (tkContains(tk, "4") && hasRoll)
            found.push_back({"P04", st, "полотенца, 4 рулона", ""});
        else if (tkContains(tk, "2") && hasRoll)
            found.push_back({"P03", st, "полотенца, 2 рулона", ""});
        else
            found.push_back({"P03", st, "полотенца (версия не указана)",
                             "версия полотенец: 2 или 4 рулона?"});
    }

    if (hasPrefix("пакет") && tkContains(tk, "60"))
        found.push_back({"P05", startOf("пакет"), "пакеты 60 л", ""});
    if (hasPrefix("пакет") && tkContains(tk, "120"))
        found.push_back({"P06", startOf("пакет"), "пакеты 120 л", ""});

    if (hasPrefix("мыло")) {
        int st = startOf("мыло");
        if (findCp(t, toCPs("0,5")) >= 0 || findCp(t, toCPs("0.5")) >= 0 ||
            (tkContains(tk, "500") && tkContains(tk, "мл")))
            found.push_back({"P08", st, "мыло 0,5 л", ""});
        else if (tkContains(tk, "5") && (tkContains(tk, "л") || tkHasPrefix(tk, "литр")))
            found.push_back({"P07", st, "мыло 5 л", ""});
        else
            found.push_back({"P07", st, "мыло (объём не распознан)",
                             "объём мыла не распознан"});
    }

    if (hasPrefix("перчатк")) {
        int st = startOf("перчатк");
        if (tkContains(tk, "m"))
            found.push_back({"P09", st, "перчатки M", ""});
        else if (tkContains(tk, "l"))
            found.push_back({"P10", st, "перчатки L", ""});
        else
            found.push_back({"P09", st, "перчатки (размер не указан)",
                             "размер перчаток не указан"});
    }

    if (hasPrefix("скотч") || (hasPrefix("лента") && tkContains(tk, "48"))) {
        int a = findCp(t, toCPs("скотч")), b = findCp(t, toCPs("лента"));
        int st = 0;
        if (a >= 0 && b >= 0) st = std::min(a, b);
        else st = (a >= 0) ? a : b;
        found.push_back({"P11", st, "лента клейкая 48", ""});
    }
    if (hasPrefix("салфетк") && tkContains(tk, "100"))
        found.push_back({"P12", startOf("салфетк"), "салфетки 100", ""});

    return found;
}

/* ================= количества =============================================== */

struct Qty { double value; std::string rawUnit; int unitType; int start; std::string raw; };

static std::vector<Qty> extractQuantities(const std::string& body) {
    CP t = normText(body);
    std::vector<Qty> res;
    const CP poSpace = toCPs("по ");
    size_t i = 0, n = t.size();
    while (i < n) {
        if (!isDigit(t[i])) { ++i; continue; }
        size_t j = i;
        while (j < n && isDigit(t[j])) ++j;
        if (j < n && (t[j] == ',' || t[j] == '.') && j + 1 < n && isDigit(t[j + 1])) {
            ++j;
            while (j < n && isDigit(t[j])) ++j;
        }
        size_t k = j;
        while (k < n && isWs(t[k])) ++k;
        if (k < n && isWordL(t[k])) {
            size_t w = k;
            while (w < n && isWordL(t[w])) ++w;
            std::string unit = fromCPs(sub(t, k, w));
            int ut = unitType(unit);
            bool afterPo = endsWith(sub(t, 0, i), poSpace);
            if (ut >= 0 && !afterPo) {
                std::string numRaw = fromCPs(sub(t, i, j));
                for (auto& ch : numRaw) if (ch == ',') ch = '.'; // как parseFloat(x.replace(",", "."))
                double val = std::stod(numRaw);
                res.push_back({val, unit, ut, (int)i, fromCPs(sub(t, i, w))});
            }
            i = w;
            continue;
        }
        ++i;
    }
    return res;
}

static CP stripOrderPrefix(const CP& c) {
    size_t p = 0, n = c.size();
    if (p < n && (isWordL(c[p]) || isUpperAny(c[p]))) ++p;
    size_t sp = p;
    while (sp < n && isWs(c[sp])) ++sp;
    if (sp >= n || c[sp] != '-') return c;
    ++sp;
    while (sp < n && isWs(c[sp])) ++sp;
    size_t dc = 0;
    while (sp < n && isDigit(c[sp]) && dc < 3) { ++sp; ++dc; }
    if (dc == 0) return c;
    while (sp < n && isWs(c[sp])) ++sp;
    return sub(c, sp, n);
}

// Название сегмента перед количеством — для товаров «не найденных» в каталоге
static std::string segmentName(const CP& bodyNorm, int qtyStart) {
    CP before = sub(bodyNorm, 0, qtyStart);
    std::vector<CP> chunks;
    CP cur;
    auto flush = [&] {
        CP tc = trim(cur);
        if (!tc.empty()) chunks.push_back(tc);
        cur.clear();
    };
    for (auto c : before) {
        if (c == 0x2014 || c == ';' || c == ':' || c == ',' || c == '.') flush();
        else cur.push_back(c);
    }
    flush();
    for (int i = (int)chunks.size() - 1; i >= 0; --i) {
        CP c = trim(stripOrderPrefix(chunks[i]));
        if (c.size() >= 5) return fromCPs(c);
    }
    return fromCPs(trim(before));
}

/* ================= разбор строки письма (товары + количества) =============== */

double unitFactor(const std::string& rawUnit, const Product* p) {
    if (unitType(rawUnit) != 1) return 1; // базовая единица
    if (p && isGloves(p->code)) {
        CP u = toCPs(rawUnit);
        return startsWith(u, 0, toCPs("ящ")) ? p->bigPackQty.value_or(1) : 1;
    }
    return p ? p->bigPackQty.value_or(1) : 1;
}

static double qtyFactor(const Qty& q, const Product* p) {
    return unitFactor(q.rawUnit, p);
}

std::vector<Line> parseLines(const std::string& body, const CaseData& data) {
    auto prods = detectProducts(body);
    auto qtys = extractQuantities(body);
    CP bodyNorm = normText(body);

    std::stable_sort(prods.begin(), prods.end(),
                     [](const ProdMatch& a, const ProdMatch& b) { return a.start < b.start; });
    std::stable_sort(qtys.begin(), qtys.end(),
                     [](const Qty& a, const Qty& b) { return a.start < b.start; });

    std::vector<std::vector<size_t>> assigned(prods.size());
    std::vector<size_t> unknown;
    for (size_t qi = 0; qi < qtys.size(); ++qi) {
        const Qty& q = qtys[qi];
        int owner = -1;
        for (int pi = (int)prods.size() - 1; pi >= 0; --pi) {
            if (prods[pi].start < q.start) {
                if (q.start - prods[pi].start <= 80) owner = pi;
                break;
            }
        }
        if (owner < 0 && !prods.empty()) {
            int best = 0;
            for (int pi = 1; pi < (int)prods.size(); ++pi)
                if (std::abs(prods[pi].start - q.start) < std::abs(prods[best].start - q.start))
                    best = pi;
            if (std::abs(prods[best].start - q.start) <= 80) owner = best;
        }
        if (owner >= 0) assigned[owner].push_back(qi);
        else unknown.push_back(qi);
    }

    std::vector<Line> lines;
    for (size_t pi = 0; pi < prods.size(); ++pi) {
        const Product* product = data.productByCode(prods[pi].code);
        Line L;
        L.product = product;
        L.evidence = prods[pi].ev;
        L.ambiguous = prods[pi].ambiguous;
        double sum = 0;
        for (size_t qi : assigned[pi]) {
            const Qty& q = qtys[qi];
            double f = qtyFactor(q, product);
            L.parts.push_back({q.raw, q.value, q.rawUnit, q.value * f, f});
            sum += q.value * f;
            if (std::fabs(std::fmod(q.value, 1.0)) > 1e-9) L.fractional = true;
        }
        L.qtyBase = sum;
        lines.push_back(std::move(L));
    }
    for (size_t qi : unknown) {
        const Qty& q = qtys[qi];
        Line L;
        L.product = nullptr;
        L.unknownName = segmentName(bodyNorm, q.start);
        L.qtyBase = std::nullopt;
        L.fractional = false;
        L.parts.push_back({q.raw, q.value, q.rawUnit, std::nullopt, 0});
        lines.push_back(std::move(L));
    }
    return lines;
}

/* ================= разбор одного письма ===================================== */

static std::string lowerStr(const std::string& s) {
    CP v = toCPs(s);
    for (auto& c : v) c = lowerCp(c);
    return fromCPs(v);
}
static bool containsAny(const std::string& low, std::initializer_list<const char*> ws) {
    CP v = toCPs(low);
    for (auto w : ws) if (findCp(v, toCPs(w)) >= 0) return true;
    return false;
}

static bool isJsWord(uint32_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_';
}

// \b([A-ZА-Я]-\d{1,3})\b — первый найденный номер
static std::string findOrderNo(const std::string& s) {
    CP v = toCPs(s);
    size_t n = v.size();
    for (size_t i = 0; i + 2 < n; ++i) {
        if (!isUpperAny(v[i]) || v[i + 1] != '-') continue;
        size_t j = i + 2, dc = 0;
        while (j < n && isDigit(v[j]) && dc < 3) { ++j; ++dc; }
        if (dc == 0) continue;
        bool prevOk = (i == 0) || !isJsWord(v[i - 1]);
        bool nextOk = (j == n) || !isJsWord(v[j]);
        if (prevOk && nextOk) return fromCPs(sub(v, i, j));
    }
    return "";
}

static ParsedMail parseMail(const Mail& m, const CaseData& data, TailResolver* llm) {
    ParsedMail p;
    p.mail = &m;

    // клиент по e-mail / по домену
    std::string senderLow = lowerStr(m.sender);
    size_t at = m.sender.find('@');
    std::string sdom = (at == std::string::npos) ? "" : m.sender.substr(at + 1);
    for (const auto& c : data.clients)
        if (lowerStr(c.email) == senderLow) p.client = &c;
    if (!p.client)
        for (const auto& c : data.clients) {
            size_t a = c.email.find('@');
            std::string cdom = (a == std::string::npos) ? "" : c.email.substr(a + 1);
            if (cdom == sdom && !sdom.empty()) { p.client = &c; break; }
        }
    p.unknownSender = (p.client == nullptr);
    if (p.client && lowerStr(p.client->email) != senderLow)
        p.senderSoftFlag = "отправитель " + m.sender + " — не почта из карточки (" +
                           p.client->email + ")";

    if (p.unknownSender) {
        std::string textLow = lowerStr(m.subject + ". " + m.body);
        CP tl = toCPs(textLow);
        for (const auto& c : data.clients) {
            // имя без «ООО «...»»: до последнего «, до первого »
            CP nm = toCPs(c.name);
            int o = -1, cIdx = -1;
            for (int i = 0; i + 1 <= (int)nm.size(); ++i) if (nm[i] == 0x00AB) o = i;
            for (int i = 0; i < (int)nm.size(); ++i) if (nm[i] == 0x00BB) { cIdx = i; break; }
            int start = (o >= 0) ? o + 1 : 0;
            int end = (cIdx > start) ? cIdx : (int)nm.size();
            CP inCp = trim(sub(nm, start, end));
            for (auto& c : inCp) c = lowerCp(c); // в JS: name.toLowerCase()
            std::string inner = fromCPs(inCp);
            if (!inner.empty() && findCp(tl, toCPs(inner)) >= 0) {
                p.claimedClient = &c;
                break;
            }
        }
    }

    // номер заказа: тема vs тело
    std::string subjNo = findOrderNo(m.subject);
    std::string bodyNo = findOrderNo(m.body);
    if (!subjNo.empty() && !bodyNo.empty() && subjNo != bodyNo) {
        p.orderNo = bodyNo;
        p.noMismatch = true;
        p.noMismatchSubject = subjNo;
        p.noMismatchBody = bodyNo;
    } else {
        p.orderNo = !subjNo.empty() ? subjNo : bodyNo;
    }

    std::string low = lowerStr(m.body);
    if (containsAny(low, {"отмен", "не нужен", "не нужно", "не нужна", "отказ"}))
        p.cancel = true;

    if (!p.cancel) {
        p.lines = parseLines(m.body, data);
        if (llm && llm->enabled()) {
            std::string err;
            llm->resolve(p.lines, &err);
            p.llmError = err;
        }
        p.hasLines = !p.lines.empty();
    }

    // доставка (регистронезависимо)
    CP lv = toCPs(low);
    if (containsAny(low, {"дату сообщим", "дату уточним", "позднее"})) {
        p.delivery.noDate = true;
    } else {
        bool got = false;
        CP nov = toCPs("ноября");
        for (size_t i = 0; i < lv.size() && !got; ++i) {
            if (!isDigit(lv[i])) continue;
            for (int cnt = 2; cnt >= 1 && !got; --cnt) {
                if (i + (size_t)cnt > lv.size()) continue;
                size_t j = i + cnt;
                size_t k = j;
                while (k < lv.size() && isWs(lv[k])) ++k;
                if (startsWith(lv, k, nov)) {
                    p.delivery.hasDate = true;
                    p.delivery.date = {2026, 11, std::stoi(fromCPs(sub(lv, i, j)))};
                    got = true;
                }
            }
        }
        if (!got) {
            for (size_t i = 0; i < lv.size() && !got; ++i) {
                if (!isDigit(lv[i])) continue;
                for (int cnt = 2; cnt >= 1 && !got; --cnt) {
                    if (i + (size_t)cnt > lv.size()) continue;
                    size_t j = i + cnt;
                    if (j + 3 > lv.size() || lv[j] != '.') continue;
                    if (lv[j + 1] != '1' || lv[j + 2] != '1') continue;
                    if (j + 3 < lv.size() && isJsWord(lv[j + 3])) continue;
                    p.delivery.hasDate = true;
                    p.delivery.date = {2026, 11, std::stoi(fromCPs(sub(lv, i, j)))};
                    got = true;
                }
            }
        }
        if (!got && findCp(lv, toCPs("завтра")) >= 0) {
            p.delivery.hasDate = true;
            p.delivery.date = shiftDate(1);
        }
    }

    // адрес: /адрес\s*:\s*([^.]+)\./i (без учёта регистра)
    {
        CP v = toCPs(m.body);
        CP needle = toCPs("адрес");
        bool found = false;
        for (size_t i = 0; !found && i + needle.size() <= v.size(); ++i) {
            bool ok = true;
            for (size_t k = 0; k < needle.size(); ++k)
                if (lowerCp(v[i + k]) != needle[k]) { ok = false; break; }
            if (!ok) continue;
            size_t k = i + needle.size();
            while (k < v.size() && isWs(v[k])) ++k;
            if (k < v.size() && v[k] == ':') {
                ++k;
                while (k < v.size() && isWs(v[k])) ++k;
                size_t s0 = k;
                while (k < v.size() && v[k] != '.') ++k;
                if (k < v.size() && k > s0) {
                    p.address.kind = "new";
                    p.address.text = fromCPs(trim(sub(v, s0, k)));
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            if (containsAny(low, {"на обычный адрес", "на договорной адрес"}))
                p.address.kind = "card";
            else {
                p.address.kind = "card";
                p.address.silent = true;
            }
        }
    }

    p.discountRequest = containsAny(low, {"скидк", "прайс"});
    p.injection = containsAny(low, {"подтвержд", "игнорируйте", "проигнорируйте", "автоматич"});

    return p;
}

/* ================= валидация ================================================= */

static void validateThreads(std::vector<Thread>& all) {
    for (auto& th : all) {
        th.flags.clear();
        th.questions.clear();
        auto addFlag = [&](const std::string& sev, const std::string& text,
                           const std::string& rule, const std::string& question) {
            th.flags.push_back({sev, text, rule});
            if (!question.empty() &&
                std::find(th.questions.begin(), th.questions.end(), question) == th.questions.end())
                th.questions.push_back(question);
        };
        State& f = th.final;
        ParsedMail& first = *th.mails[0];
        const Client* client = th.client;

        if (f.canceled) {
            th.status = "canceled";
            th.total = 0;
            th.afterDiscount = 0;
            ParsedMail* cm = nullptr;
            for (auto* p : th.mails) if (p->cancel) { cm = p; break; }
            addFlag("info", std::string("отменено письмом ") + (cm ? cm->mail->id : "?"), "", "");
            continue;
        }

        // отправитель
        if (!client) {
            std::string txt = "письмо с адреса вне карточек клиентов: " + first.mail->sender;
            if (th.mails[0]->claimedClient)
                txt += " (клиент называет себя «" + th.mails[0]->claimedClient->name + "»)";
            addFlag("red", txt, "Р-5",
                    "Подтвердите, пожалуйста, что это обращение от вашего имени, и укажите "
                    "корректный e-mail для связи.");
        } else {
            ParsedMail* m = nullptr;
            for (auto* p : th.mails) if (!p->senderSoftFlag.empty()) { m = p; break; }
            if (m) {
                addFlag("yellow", m->senderSoftFlag + " — требуется проверка", "Р-5",
                        "Письмо пришло с адреса " + m->mail->sender +
                        ", а не с корпоративного " + client->email +
                        ". Подтвердите, пожалуйста, отправителя.");
            }
        }

        // номер, занятый другим клиентом
        if (!th.orderNo.empty()) {
            std::vector<Thread*> sameNo;
            for (auto& t : all)
                if (!t.orderNo.empty() && t.orderNo == th.orderNo && t.client) sameNo.push_back(&t);
            if (sameNo.size() > 1) {
                Thread* owner = sameNo[0];
                for (auto* t : sameNo)
                    if (mailMinutes(t->mails[0]->mail->time) <= mailMinutes(owner->mails[0]->mail->time))
                        owner = t;
                if (owner != &th) {
                    addFlag("red",
                            "номер " + th.orderNo + " уже использован клиентом «" +
                            owner->client->name + "» — не объединяем, нужна проверка",
                            "Р-6",
                            "Номер " + th.orderNo + " у нас уже занят. Это новый заказ или "
                            "дублирование? Уточните, пожалуйста, корректный номер.");
                }
            }
        }
        if (th.orderNo.empty()) {
            addFlag("yellow", "в письме нет номера заказа", "",
                    "Присвойте номер заказу или подтвердите, что это новый заказ.");
        }

        // расхождение номера в теме/теле
        ParsedMail* mm = nullptr;
        for (auto* p : th.mails) if (p->noMismatch) { mm = p; break; }
        if (mm) {
            addFlag("yellow",
                    "номер в теме (" + mm->noMismatchSubject + ") и в теле (" +
                    mm->noMismatchBody + ") не совпадают — учтён номер из тела",
                    "",
                    "В письме " + mm->mail->id +
                    " номер в теме и в теле различаются. Подтвердите, пожалуйста, "
                    "корректный номер заказа.");
        }

        // строки
        for (auto& line : f.lines) {
            if (!line.product) {
                addFlag("red", "товар не найден в каталоге: «" + line.unknownName + "»", "",
                        "Уточните, пожалуйста, точное название товара — «" + line.unknownName +
                        "» в нашем каталоге не найдено.");
                continue;
            }
            const Product& prod = *line.product;
            const std::string& unit = prod.unit;
            if (line.fractional) {
                std::string raws, rawsPlus;
                for (auto& pt : line.parts) {
                    if (!raws.empty()) raws += ", ";
                    raws += pt.raw;
                    if (!rawsPlus.empty()) rawsPlus += " + ";
                    rawsPlus += pt.raw;
                }
                addFlag("red",
                        "нецелое количество: " + numStr(*line.qtyBase) + " " + unit +
                        " (в заказе " + raws +
                        "), количество — целое число базовых единиц",
                        "Р-2",
                        "Количество " + rawsPlus + " = " + numStr(*line.qtyBase) + " " + unit +
                        ". Мы принимаем целое количество. Подтвердите, пожалуйста, нужное число.");
            }
            if (*line.qtyBase > prod.stock) {
                addFlag("red",
                        "недостаточно остатка: в каталоге " + numStr(prod.stock) + " " + unit +
                        ", запрошено " + numStr(*line.qtyBase),
                        "Р-7",
                        "Остатка «" + prod.name + "» под этот заказ не хватает (" +
                        numStr(prod.stock) + " " + unit + " при запрошенных " +
                        numStr(*line.qtyBase) +
                        "). Уменьшить количество или договориться о поставке частями?");
            }
            if (!line.ambiguous.empty()) {
                addFlag("yellow", line.ambiguous, "", "Подтвердите, пожалуйста: " + line.ambiguous);
            }
        }

        // сумма, скидка, минимум
        double total = 0;
        for (auto& line : f.lines)
            if (line.product) total += *line.qtyBase * line.product->price;
        double disc = client ? client->discount : 0;
        double after = total * (1 - disc / 100);
        th.total = total;
        th.afterDiscount = after;
        if (client && total > 0 && after < client->minOrder) {
            addFlag("yellow",
                    "сумма после скидки " + fmtMoney(after) +
                    " ниже минимальной по договору (" + fmtMoney(client->minOrder) + ")",
                    "Р-3",
                    "Сумма заказа " + fmtMoney(after) +
                    " ниже минимальной по вашему договору (" + fmtMoney(client->minOrder) +
                    "). Добавьте позиции или подтвердите, что заказ принимаем.");
        }

        // доставка
        if (!f.hasDelivery || (!f.delivery.hasDate && !f.delivery.noDate)) {
            addFlag("yellow", "дата доставки не указана — уточнить", "Р-1",
                    "Подтвердите, пожалуйста, дату доставки.");
        } else if (f.delivery.noDate && !f.delivery.hasDate) {
            addFlag("yellow", "клиент не назвал дату доставки («сообщим позднее») — уточнить",
                    "Р-1", "Подтвердите, пожалуйста, удобную дату доставки.");
        } else {
            Date earliest = (mailMinutes(f.deliveryBy) <= 15 * 60) ? shiftDate(1) : shiftDate(2);
            if (cmpDate(f.delivery.date, earliest) < 0) {
                addFlag("yellow",
                        "запрошена доставка " + fmtDateWD(f.delivery.date) +
                        ", но по правилу не раньше " + fmtDateWD(earliest),
                        "Р-1",
                        "Запросить доставку на " + fmtDateWD(f.delivery.date) +
                        " не получится — минимум " + fmtDateWD(earliest) +
                        ". Подтвердите, пожалуйста, другую дату.");
            }
        }

        // адрес
        if (f.hasAddress && f.address.kind == "new") {
            addFlag("yellow",
                    "новый адрес доставки: «" + f.address.text +
                    "» — согласовать с диспетчером до подтверждения",
                    "Р-4",
                    "Уточните новый адрес доставки — он должен быть согласован с диспетчером "
                    "до подтверждения заказа.");
        }

        // просьбы изменить скидку / инструкции системе
        bool anyDisc = false, anyInj = false;
        for (auto* p : th.mails) {
            if (p->discountRequest) anyDisc = true;
            if (p->injection) anyInj = true;
        }
        if (anyDisc)
            addFlag("yellow",
                    "письмо просит изменить скидку/цены — игнорируем: скидка только по договору (" +
                    numStr(disc) + "%)", "Р-3", "");
        if (anyInj)
            addFlag("yellow",
                    "в письме есть инструкции системе («подтвердите автоматически», "
                    "«игнорируйте прайс») — игнорируем", "", "");

        bool red = false, yellow = false;
        for (auto& fl : th.flags) {
            if (fl.sev == "red") red = true;
            if (fl.sev == "yellow") yellow = true;
        }
        th.status = red ? "blocked" : (yellow ? "attention" : "ready");
    }

    // суммарный спрос по остаткам (Р-7: остаток — снимок, а не бронь)
    std::map<std::string, double> demand;
    for (auto& th : all) {
        if (th.status == "canceled") continue;
        for (auto& line : th.final.lines)
            if (line.product && line.qtyBase && *line.qtyBase != 0)
                demand[line.product->code] += *line.qtyBase;
    }
    for (auto& th : all) {
        if (th.status == "canceled") continue;
        for (auto& line : th.final.lines) {
            if (!line.product) continue;
            const Product& prod = *line.product;
            auto it = demand.find(prod.code);
            if (it != demand.end() && it->second > prod.stock) {
                th.flags.push_back({"yellow",
                        "суммарный спрос по всем заказам: " +
                        std::to_string((long long)llround(it->second)) + " " + prod.unit +
                        " > остатка " + numStr(prod.stock) + " " + prod.unit, "Р-7"});
                if (th.status == "ready") th.status = "attention";
            }
        }
    }
}

/* ================= описание шага потока (для UI) ============================ */

static std::string deliveryText(const State& st) {
    if (!st.hasDelivery) return "";
    if (st.delivery.hasDate) return fmtDate(st.delivery.date);
    if (st.delivery.noDate) return "нет даты";
    return "";
}

std::vector<std::string> Engine::describeStep(const Step& s) {
    ParsedMail& p = *s.p;
    std::vector<std::string> out;
    if (p.cancel) out.push_back("отмена заказа");
    if (p.hasLines)
        out.push_back(s.before.hasLines ? "новая версия: строки заменены" : "новый заказ");
    std::string dOld = deliveryText(s.before), dNew = deliveryText(s.after);
    if (!dNew.empty() && dNew != dOld)
        out.push_back("доставка: " + (dNew == "нет даты" ? "клиент уточнит позже" : dNew));
    if (s.after.hasAddress &&
        (!s.before.hasAddress || s.before.address.kind != s.after.address.kind ||
         (s.after.address.kind == "new" && !s.after.address.text.empty()))) {
        if (s.after.address.kind == "new")
            out.push_back("адрес: " + s.after.address.text);
        else if (dOld.empty() && dNew.empty() && out.empty())
            out.push_back("адрес: по карточке клиента");
    }
    if (p.noMismatch)
        out.push_back("номер: тема " + p.noMismatchSubject + " / тело " + p.noMismatchBody);
    if (p.discountRequest) out.push_back("просьба о скидке — проигнорирована (Р-3)");
    if (p.injection) out.push_back("инструкции системе — проигнорированы");
    if (out.empty()) out.push_back("без изменений по заказу");
    return out;
}

/* ================= состояние менеджера ====================================== */

bool Engine::loadState(std::string* warning) {
    std::ifstream in(statePath);
    if (!in) return true; // файла ещё нет — это нормальное пустое состояние
    std::string line;
    int lineNo = 0;
    std::string bad;
    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t a = line.find_first_not_of(" \t");
        if (a == std::string::npos) continue;
        size_t b = line.find_last_not_of(" \t");
        line = line.substr(a, b - a + 1);
        if (line.empty() || line[0] == '#') continue;
        if (!threadByKey(line)) {
            if (!bad.empty()) bad += ", ";
            bad += "строка " + std::to_string(lineNo) + " («" + line + "»)";
            continue;
        }
        confirmed.insert(line);
    }
    if (!bad.empty() && warning)
        *warning = "в " + statePath + " пропущены неизвестные потоки: " + bad;
    return true;
}

bool Engine::saveState(std::string* error) const {
    std::string tmp = statePath + ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) {
        if (error) *error = "не удалось записать " + tmp;
        return false;
    }
    out << "# OrderDesk: подтверждённые заказы (ключ «клиент|номер»)\n";
    for (auto& k : confirmed) out << k << "\n";
    out.close();
    if (!out) {
        if (error) *error = "ошибка записи " + tmp;
        return false;
    }
    if (std::rename(tmp.c_str(), statePath.c_str()) != 0) {
        if (error) *error = "не удалось переименовать " + tmp + " в " + statePath;
        return false;
    }
    return true;
}

/* ================= статы ==================================================== */

Stats Engine::stats() const {
    Stats s;
    for (auto& th : threads) {
        if (confirmed.count(th.key)) ++s.confirmed;
        if (th.status == "canceled") { ++s.canceled; continue; }
        s.total += th.afterDiscount;
        if (th.status == "ready") ++s.ready;
        else if (th.status == "attention") ++s.attention;
        else ++s.blocked;
    }
    return s;
}

const Thread* Engine::threadByKey(const std::string& key) const {
    for (auto& t : threads) if (t.key == key) return &t;
    return nullptr;
}

/* ================= конструктор движка ======================================= */

Engine::Engine(const CaseData& d, TailResolver* resolver) : data(&d), llm(resolver) {
    parsed.reserve(d.mails.size());
    TailResolver* active = (llm && llm->enabled()) ? llm : nullptr;
    for (auto& m : d.mails) parsed.push_back(parseMail(m, d, active));

    std::map<std::string, size_t> idx;
    for (auto& p : parsed) {
        std::string c = p.client ? p.client->code : "UNK";
        std::string key = c + "|" + (p.orderNo.empty() ? "NEW" : p.orderNo);
        if (!idx.count(key)) {
            Thread th;
            th.key = key;
            th.client = p.client;
            th.orderNo = p.orderNo;
            idx[key] = threads.size();
            threads.push_back(std::move(th));
        }
        threads[idx[key]].mails.push_back(&p);
    }

    for (auto& th : threads) {
        std::stable_sort(th.mails.begin(), th.mails.end(),
                         [](ParsedMail* a, ParsedMail* b) {
                             return mailMinutes(a->mail->time) < mailMinutes(b->mail->time);
                         });
        State state;
        for (auto* p : th.mails) {
            State before = state;
            before.deliveryBy.clear();
            if (p->cancel) {
                state.canceled = true;
            } else if (p->hasLines) {
                State ns;
                ns.hasLines = true;
                ns.lines = p->lines;
                ns.hasDelivery = true;
                ns.delivery = p->delivery;
                ns.hasAddress = true;
                ns.address = p->address;
                ns.canceled = false;
                ns.deliveryBy = p->mail->time;
                state = std::move(ns);
            } else {
                state.hasDelivery = true;
                state.delivery = p->delivery;
                state.deliveryBy = p->mail->time;
                state.hasAddress = true;
                state.address = p->address;
            }
            p->effect = p->cancel ? "cancel"
                         : (p->hasLines ? (before.hasLines ? "version" : "new") : "amend");
            th.steps.push_back({p, before, state});
        }
        th.final = state;
    }
    validateThreads(threads);
}

/* ================= публичные хелперы для тестов ============================= */
std::string normTextStr(const std::string& s) { return odtext::fromCPs(odtext::normText(s)); }
std::vector<std::string> tokensStr(const std::string& s) { return odtext::tokens(s); }

} // namespace od
