// llm.cpp — HTTP-клиент к локальному llama-server и проверка ответа модели.
//
// Только стандартная библиотека + POSIX-сокеты (Linux). Внешних зависимостей
// у приложения нет: модель общается по OpenAI-совместимому
// /v1/chat/completions, ответ ограничен JSON-схемой.
#include "llm.h"
#include "engine.h"
#include "json.h"
#include "text.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <netdb.h>
#include <poll.h>
#include <set>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace od {

using namespace odtext;

LlmConfig defaultLlmConfig() { return LlmConfig{}; }

/* ================= конфигурация ============================================ */

static bool readJsonFile(const std::string& path, odjson::Value& out, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) { err = "не удалось открыть " + path; return false; }
    std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try { out = odjson::parse(src); }
    catch (const std::exception& e) { err = path + ": " + e.what(); return false; }
    return true;
}

bool loadLlmConfig(const std::string& path, LlmConfig& out, std::string& err) {
    odjson::Value root;
    if (!readJsonFile(path, root, err)) return false;
    const odjson::Value* llm = root.find("llm");
    if (!llm) llm = &root; // допускаем плоский файл
    if (llm->type != odjson::Value::Obj) {
        err = path + ": ожидался объект \"llm\"";
        return false;
    }
    if (const auto* v = llm->find("enabled")) {
        if (v->type != odjson::Value::Bool) { err = "llm.enabled: ожидался bool"; return false; }
        out.enabled = v->b;
    }
    if (const auto* v = llm->find("baseUrl")) {
        if (v->type != odjson::Value::Str) { err = "llm.baseUrl: ожидалась строка"; return false; }
        out.baseUrl = v->str;
    }
    if (const auto* v = llm->find("model")) {
        if (v->type != odjson::Value::Str) { err = "llm.model: ожидалась строка"; return false; }
        out.model = v->str;
    }
    if (const auto* v = llm->find("timeoutMs")) {
        if (v->type != odjson::Value::Num || v->num < 100 || v->num > 600000) {
            err = "llm.timeoutMs: число 100..600000"; return false;
        }
        out.timeoutMs = (int)v->num;
    }
    if (const auto* v = llm->find("maxTokens")) {
        if (v->type != odjson::Value::Num || v->num < 8 || v->num > 4096) {
            err = "llm.maxTokens: число 8..4096"; return false;
        }
        out.maxTokens = (int)v->num;
    }
    if (const auto* v = llm->find("minConfidence")) {
        if (v->type != odjson::Value::Num || v->num < 0 || v->num > 1) {
            err = "llm.minConfidence: число 0..1"; return false;
        }
        out.minConfidence = v->num;
    }
    return true;
}

/* ================= HTTP/1.1 (POSIX) ======================================== */

static bool splitUrl(const std::string& url, std::string& host, int& port, std::string& path) {
    std::string s = url;
    if (s.rfind("http://", 0) == 0) s = s.substr(7);
    else if (s.rfind("https://", 0) == 0) return false; // TLS не поддерживаем
    size_t slash = s.find('/');
    std::string hp = (slash == std::string::npos) ? s : s.substr(0, slash);
    path = (slash == std::string::npos) ? "" : s.substr(slash);
    if (path == "/") path.clear();
    while (!path.empty() && path.back() == '/') path.pop_back();
    size_t colon = hp.rfind(':');
    if (colon == std::string::npos) { host = hp; port = 80; }
    else {
        host = hp.substr(0, colon);
        try { port = std::stoi(hp.substr(colon + 1)); }
        catch (...) { return false; }
        if (port <= 0 || port > 65535) return false;
    }
    if (host.empty()) return false;
    if (path.size() > 3 && path.substr(path.size() - 3) == "/v1")
        path += "/chat/completions";
    else if (path.empty())
        path = "/v1/chat/completions";
    return true;
}

static bool sendAll(int fd, const std::string& data) {
    size_t off = 0;
    while (off < data.size()) {
        ssize_t n = ::send(fd, data.data() + off, data.size() - off, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (n == 0) return false;
        off += (size_t)n;
    }
    return true;
}

static std::string toLowerAscii(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

static std::string dechunk(const std::string& body) {
    std::string out;
    size_t i = 0;
    while (i < body.size()) {
        size_t e = body.find("\r\n", i);
        if (e == std::string::npos) break;
        std::string hex = body.substr(i, e - i);
        size_t semi = hex.find(';');
        if (semi != std::string::npos) hex = hex.substr(0, semi);
        unsigned long n = 0;
        try { n = std::stoul(hex, nullptr, 16); } catch (...) { break; }
        i = e + 2;
        if (n == 0) break;
        if (i + n > body.size()) n = body.size() - i;
        out.append(body, i, n);
        i += n;
        if (i + 1 < body.size() && body[i] == '\r' && body[i + 1] == '\n') i += 2;
    }
    return out;
}

// Возвращает HTTP-статус (0 = сетевая ошибка) и тело ответа.
static int httpPost(const std::string& baseUrl, const std::string& reqBody,
                    int timeoutMs, std::string& respBody, std::string& err) {
    std::string host, path;
    int port = 80;
    if (!splitUrl(baseUrl, host, port, path)) {
        err = "некорректный baseUrl (нужен http://host:port)"; return 0;
    }
    struct addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    std::string ps = std::to_string(port);
    int gai = getaddrinfo(host.c_str(), ps.c_str(), &hints, &res);
    if (gai != 0 || !res) { err = std::string("getaddrinfo: ") + gai_strerror(gai); return 0; }

    int fd = -1;
    for (auto* ai = res; ai; ai = ai->ai_next) {
        fd = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int rc = ::connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc < 0 && errno != EINPROGRESS) { ::close(fd); fd = -1; continue; }
        if (rc < 0) {
            struct pollfd pfd{fd, POLLOUT, 0};
            int pr = ::poll(&pfd, 1, std::max(500, timeoutMs / 4));
            if (pr <= 0) { ::close(fd); fd = -1; continue; }
            int soerr = 0; socklen_t sl = sizeof soerr;
            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl) < 0 || soerr != 0) {
                ::close(fd); fd = -1; continue;
            }
        }
        fcntl(fd, F_SETFL, flags);
        break;
    }
    freeaddrinfo(res);
    if (fd < 0) { err = "не удалось подключиться к " + host + ":" + ps; return 0; }

    struct timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    std::string req = "POST " + path + " HTTP/1.1\r\n"
                      "Host: " + host + ":" + ps + "\r\n"
                      "Content-Type: application/json; charset=utf-8\r\n"
                      "Accept: application/json\r\n"
                      "Content-Length: " + std::to_string(reqBody.size()) + "\r\n"
                      "Connection: close\r\n\r\n" + reqBody;
    if (!sendAll(fd, req)) {
        err = "ошибка отправки запроса"; ::close(fd); return 0;
    }

    std::string raw;
    char buf[8192];
    while (true) {
        ssize_t n = ::recv(fd, buf, sizeof buf, 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) { err = "таймаут ответа модели"; break; }
            err = std::string("recv: ") + std::strerror(errno); break;
        }
        if (n == 0) break;
        raw.append(buf, (size_t)n);
        if (raw.size() > 8u * 1024 * 1024) { err = "ответ модели слишком большой"; break; }

        // Не ждём закрытия keep-alive соединения: тело ответа уже пришло.
        size_t hdr = raw.find("\r\n\r\n");
        if (hdr != std::string::npos) {
            std::string head = toLowerAscii(raw.substr(0, hdr));
            if (head.find("transfer-encoding: chunked") != std::string::npos) {
                if (raw.find("\r\n0\r\n\r\n", hdr + 4) != std::string::npos) break;
            } else {
                size_t cl = head.find("content-length:");
                if (cl != std::string::npos) {
                    size_t e = head.find("\r\n", cl);
                    std::string num = head.substr(cl + 15, e == std::string::npos ? std::string::npos : e - cl - 15);
                    try {
                        size_t want = (size_t)std::stoul(num);
                        if (raw.size() >= hdr + 4 + want) break;
                    } catch (...) {}
                }
            }
        }
    }
    ::close(fd);
    // Таймаут/ошибка чтения важнее частичного тела: это сбой связи, а не ответ.
    if (!err.empty()) return 0;
    if (raw.empty()) {
        err = "пустой ответ модели";
        return 0;
    }

    size_t hdr = raw.find("\r\n\r\n");
    if (hdr == std::string::npos) { err = "некорректный HTTP-ответ"; return 0; }
    std::string head = raw.substr(0, hdr), body = raw.substr(hdr + 4);
    int status = 0;
    if (head.rfind("HTTP/", 0) == 0) {
        size_t sp = head.find(' ');
        if (sp != std::string::npos) status = std::atoi(head.c_str() + sp + 1);
    }
    std::string hlow = toLowerAscii(head);
    if (hlow.find("transfer-encoding: chunked") != std::string::npos) body = dechunk(body);
    respBody = body;
    if (status != 200 && err.empty()) err = "HTTP " + std::to_string(status) + ": " + body.substr(0, 300);
    return status;
}

/* ================= признаки товара и проверка ============================== */

struct Feat {
    std::map<std::string, double> m;
    bool has(const std::string& k) const { return m.count(k) > 0; }
    double get(const std::string& k) const { auto it = m.find(k); return it == m.end() ? 0 : it->second; }
};

static std::string lowerUtf8(const std::string& s) {
    CP v = toCPs(s);
    for (auto& c : v) { c = lowerCp(c); if (c == 0x451) c = 0x443; }
    return fromCPs(v);
}

// Нормализованный текст: строчные, ё->е, «5л» -> «5 л».
static CP norm(const std::string& s) { return normText(s); }

static void addFeature(Feat& f, const std::string& unit, double v) {
    if (unit == "л" || unit == "литр" || unit == "литра" || unit == "литров" || unit == "литре")
        f.m["volume"] = v * 1000.0;
    else if (unit == "мл" || unit == "миллилитр" || unit == "миллилитра" || unit == "миллилитров")
        f.m["volume"] = v;
    else if (unit == "г" || unit == "гр" || unit == "грамм" || unit == "грамма" || unit == "граммов")
        f.m["weight"] = v;
    else if (unit == "мм" || unit == "миллиметр" || unit == "миллиметра" || unit == "миллиметров")
        f.m["lengthMm"] = v;
    else if (unit.rfind("рулон", 0) == 0 || unit == "рул")
        f.m["rolls"] = v;
    else if (unit.rfind("сло", 0) == 0)
        f.m["layers"] = v;
    else if (unit == "шт" || unit.rfind("штук", 0) == 0)
        f.m["pieces"] = v;
}

static Feat extractFeatures(const std::string& text) {
    Feat f;
    CP v = norm(text);
    for (size_t i = 0; i < v.size(); ++i) {
        if (!isDigit(v[i])) continue;
        size_t j = i;
        while (j < v.size() && isDigit(v[j])) ++j;
        if (j < v.size() && (v[j] == ',' || v[j] == '.') && j + 1 < v.size() && isDigit(v[j + 1])) {
            ++j;
            while (j < v.size() && isDigit(v[j])) ++j;
        }
        std::string num = fromCPs(sub(v, i, j));
        for (auto& c : num) if (c == ',') c = '.';
        double val = 0;
        try { val = std::stod(num); } catch (...) { i = j; continue; }
        size_t k = j;
        while (k < v.size() && (isWs(v[k]) || v[k] == '.')) ++k;
        size_t w = k;
        while (w < v.size() && isWordL(v[w])) ++w;
        std::string unit = fromCPs(sub(v, k, w));
        if (!unit.empty()) addFeature(f, unit, val);
        i = j;
    }
    // размер перчаток: отдельный латинский токен m/l
    for (auto& t : tokens(text)) {
        if (t == "m") f.m["size"] = 1;
        else if (t == "l") f.m["size"] = 2;
    }
    return f;
}

static std::string familyOf(const Product& p) {
    auto t = tokens(p.name);
    return t.empty() ? lowerUtf8(p.name) : t[0];
}

static bool sameNum(double a, double b) {
    return std::fabs(a - b) <= 1e-6 * std::max(1.0, std::fabs(a));
}

static const std::set<std::string>& strongTypes() {
    static const std::set<std::string> s = {"volume", "weight", "rolls", "layers", "size", "lengthMm"};
    return s;
}

static std::string typeName(const std::string& k) {
    if (k == "volume") return "объём";
    if (k == "weight") return "вес/плотность";
    if (k == "rolls") return "число рулонов";
    if (k == "layers") return "число слоёв";
    if (k == "size") return "размер";
    if (k == "lengthMm") return "размер в мм";
    if (k == "pieces") return "фасовка";
    return k;
}

bool TailResolver::consistent(const std::string& segment, const Product& p,
                              const CaseData& data, std::string* why) {
    Feat tf = extractFeatures(segment);
    Feat pf = extractFeatures(p.name);
    for (auto& a : p.aliases) {
        Feat af = extractFeatures(a);
        for (auto& kv : af.m) if (!pf.has(kv.first)) pf.m[kv.first] = kv.second;
    }
    std::string fam = familyOf(p);

    // 1. Ключевой параметр в позиции не должен противоречить товару.
    for (auto& kv : tf.m) {
        const std::string& type = kv.first;
        bool strong = strongTypes().count(type) > 0;
        if (!strong) continue;
        if (!pf.has(type)) {
            if (why) *why = "в позиции указан " + typeName(type) + ", а у товара его нет";
            return false;
        }
        if (!sameNum(kv.second, pf.get(type))) {
            if (why) *why = "не совпадает " + typeName(type);
            return false;
        }
    }
    // pieces сравниваем, только если товар его задаёт.
    if (tf.has("pieces") && pf.has("pieces") && !sameNum(tf.get("pieces"), pf.get("pieces"))) {
        if (why) *why = "не совпадает фасовка";
        return false;
    }

    // 2. Если в семействе несколько товаров, позиция должна содержать
    //    различающий параметр (иначе выбор версии — угадывание).
    std::set<std::string> required;
    for (auto& peer : data.products) {
        if (peer.code == p.code || familyOf(peer) != fam) continue;
        Feat qf = extractFeatures(peer.name);
        for (auto& a : peer.aliases) {
            Feat af = extractFeatures(a);
            for (auto& kv : af.m) if (!qf.has(kv.first)) qf.m[kv.first] = kv.second;
        }
        std::set<std::string> types;
        for (auto& kv : pf.m) types.insert(kv.first);
        for (auto& kv : qf.m) types.insert(kv.first);
        for (auto& t : types) {
            if (!strongTypes().count(t)) continue;
            double a = pf.has(t) ? pf.get(t) : 1e300;
            double b = qf.has(t) ? qf.get(t) : 1e300;
            if (a != b) required.insert(t);
        }
    }
    for (auto& t : required) {
        if (!tf.has(t)) {
            if (why) *why = "не указан " + typeName(t) + " — нельзя выбрать версию";
            return false;
        }
    }
    return true;
}

/* ================= JSON-схема и разбор ответа ============================== */

static std::string jesc(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 16);
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b;
                } else o += (char)c;
        }
    }
    return o;
}

static std::string schemaJson(const CaseData& data) {
    std::string codes;
    for (auto& p : data.products) {
        if (!codes.empty()) codes += ",";
        codes += "\"" + jesc(p.code) + "\"";
    }
    return std::string("{\"type\":\"json_schema\",\"json_schema\":{\"name\":\"orderdesk_tail\","
        "\"strict\":true,\"schema\":{\"type\":\"object\",\"properties\":{"
        "\"product_code\":{\"type\":[\"string\",\"null\"],\"enum\":[") + codes + ",null]},"
        "\"confidence\":{\"type\":\"number\"},"
        "\"reason\":{\"type\":\"string\"}},"
        "\"required\":[\"product_code\",\"confidence\",\"reason\"],"
        "\"additionalProperties\":false}}}";
}

static std::string stripFences(const std::string& s) {
    size_t a = s.find('{');
    size_t b = s.rfind('}');
    if (a == std::string::npos || b == std::string::npos || b < a) return s;
    return s.substr(a, b - a + 1);
}

LlmDecision TailResolver::validateResponse(const std::string& content,
                                           const std::string& segment,
                                           const CaseData& data,
                                           double minConfidence) {
    LlmDecision d;
    d.responded = true;
    odjson::Value root;
    try { root = odjson::parse(stripFences(content)); }
    catch (const std::exception& e) { d.error = std::string("неверный JSON: ") + e.what(); return d; }
    if (root.type != odjson::Value::Obj) { d.error = "ответ не объект JSON"; return d; }

    const odjson::Value* code = root.find("product_code");
    const odjson::Value* conf = root.find("confidence");
    const odjson::Value* reason = root.find("reason");
    if (!code) { d.error = "нет product_code"; return d; }
    d.confidence = conf && conf->type == odjson::Value::Num ? conf->num : 0;
    d.reason = reason && reason->type == odjson::Value::Str ? reason->str : "";
    if (code->isNull()) { d.code.clear(); return d; }
    if (code->type != odjson::Value::Str) { d.error = "product_code не строка/null"; return d; }
    const Product* p = data.productByCode(code->str);
    if (!p) { d.error = "код вне каталога: " + code->str; return d; }
    if (d.confidence < minConfidence) {
        d.reason = "низкая уверенность модели";
        d.error = d.reason;
        return d;
    }
    std::string why;
    if (!consistent(segment, *p, data, &why)) {
        d.error = "проверка не пройдена: " + why;
        d.reason = why;
        return d;
    }
    d.code = p->code;
    d.resolved = true;
    return d;
}

/* ================= промпт ================================================== */

std::string TailResolver::systemPrompt(const CaseData& data) {
    std::ostringstream o;
    o << "Ты — классификатор товаров оптового поставщика. Выбери из каталога товар, "
         "который лучше всего соответствует позиции заказа.\n"
         "Правила:\n"
         "1. Сопоставляй по категории и ключевому параметру. Синонимы: «мешки для мусора» "
         "= «пакеты мусорные», «скотч» = «лента клейкая», «листы А4» = «бумага A4», "
         "«бумажные полотенца» = «полотенца бумажные».\n"
         "2. Если в позиции указан ключевой параметр (объём, размер, вес, число рулонов, "
         "фасовка), он должен совпадать с товаром. При противоречии верни null.\n"
         "3. Если категория товара есть в каталоге, верни лучший код, даже если "
         "формулировка отличается.\n"
         "4. null — только если ни один товар каталога не относится к этой категории.\n"
         "5. confidence — от 0 до 1; reason — кратко по-русски.\n"
         "Верни только JSON по схеме.\n\n"
         "Примеры:\n"
         "«мешки для мусора 60 литров» → P05\n"
         "«мешки для мусора 120 литров» → P06\n"
         "«бумажные полотенца 4 рулона» → P04\n"
         "«листы А4 80 г» → P01\n"
         "«скотч 48 мм» → P11\n"
         "«мыло 0,5 литра» → P08\n"
         "«салфетки» → P12\n"
         "«средство для мытья пола Лимон 1 л» → null\n\n"
         "Каталог:\n";
    for (auto& p : data.products) {
        o << p.code << " — " << p.name << " (" << p.unit;
        if (!p.aliases.empty()) {
            o << "; ";
            for (size_t i = 0; i < p.aliases.size(); ++i) {
                if (i) o << ", ";
                o << p.aliases[i];
            }
        }
        o << ")\n";
    }
    return o.str();
}

/* ================= запрос к llama-server ==================================== */

TailResolver::TailResolver(const LlmConfig& cfg, const CaseData& data)
    : cfg_(cfg), data_(&data) {
    if (cfg_.enabled) system_ = systemPrompt(data);
}

bool TailResolver::httpContent(const std::string& user, bool withSchema,
                               std::string& content, std::string& err) {
    std::string u = user;
    if (!withSchema) u += "\nВерни только JSON без пояснений и без markdown.";
    std::ostringstream body;
    body << "{\"model\":\"" << jesc(cfg_.model) << "\","
         << "\"temperature\":0,\"max_tokens\":" << cfg_.maxTokens << ",\"stream\":false,";
    if (withSchema) body << "\"response_format\":" << schemaJson(*data_) << ",";
    body << "\"messages\":[{\"role\":\"system\",\"content\":\"" << jesc(system_) << "\"},"
         << "{\"role\":\"user\",\"content\":\"" << jesc(u) << "\"}]}";

    std::string resp;
    int status = httpPost(cfg_.baseUrl, body.str(), cfg_.timeoutMs, resp, err);
    if (status == 0) return false;
    if (status != 200) {
        if (status == 400 && withSchema) {
            err.clear();
            return httpContent(user, false, content, err); // сервер без json_schema
        }
        if (err.empty()) err = "HTTP " + std::to_string(status);
        return false;
    }
    odjson::Value root;
    try { root = odjson::parse(resp); }
    catch (const std::exception& e) { err = std::string("ответ сервера не JSON: ") + e.what(); return false; }
    const odjson::Value* choices = root.find("choices");
    const odjson::Value* first = choices ? choices->at(0) : nullptr;
    const odjson::Value* msg = first ? first->find("message") : nullptr;
    const odjson::Value* cont = msg ? msg->find("content") : nullptr;
    if (!cont || cont->type != odjson::Value::Str) {
        const odjson::Value* e = root.find("error");
        err = e ? ("ошибка сервера: " + (e->find("message") ? e->find("message")->asStr() : e->asStr()))
                : "в ответе нет choices[0].message.content";
        return false;
    }
    content = cont->str;
    return true;
}

LlmDecision TailResolver::classify(const std::string& segment, const std::string& qty) {
    std::string user = "Позиция: «" + segment + "»";
    if (!qty.empty()) user += "\nКоличество: " + qty;
    LlmDecision d;
    std::string content, err;
    if (!httpContent(user, true, content, err)) {
        d.transport = true;
        d.error = err.empty() ? "нет ответа локальной модели" : err;
        return d;
    }
    ++calls_;
    d = validateResponse(content, segment, *data_, cfg_.minConfidence);
    if (!d.responded && d.error.empty()) d.error = "не удалось разобрать ответ модели";
    return d;
}

/* ================= применение к строкам заказа ============================= */

int TailResolver::resolve(std::vector<Line>& lines, std::string* error) {
    if (!enabled()) return 0;
    int n = 0;
    for (auto& line : lines) {
        if (line.product || line.unknownName.empty()) continue;
        std::string qty;
        for (auto& p : line.parts) {
            if (!qty.empty()) qty += " + ";
            qty += p.raw;
        }
        std::string key = line.unknownName + "\x1f" + qty;
        auto it = cache_.find(key);
        LlmDecision d;
        if (it != cache_.end()) {
            d = it->second;
        } else if (transportDown_) {
            line.llmChecked = true;
            line.llmNote = "LLM недоступна, оставлен детерминированный разбор";
            if (error) *error = "локальная модель недоступна";
            continue;
        } else {
            d = classify(line.unknownName, qty);
            if (!d.responded && d.transport) {
                transportDown_ = true;
                line.llmChecked = true;
                line.llmNote = "LLM: " + d.error;
                if (error) *error = d.error;
                continue;
            }
            cache_[key] = d;
        }

        line.llmChecked = true;
        if (d.resolved && !d.code.empty()) {
            const Product* p = data_->productByCode(d.code);
            if (p) {
                line.product = p;
                double sum = 0;
                bool frac = false;
                for (auto& part : line.parts) {
                    double f = unitFactor(part.rawUnit, p);
                    part.factor = f;
                    part.base = part.value * f;
                    sum += part.value * f;
                    if (std::fabs(std::fmod(part.value, 1.0)) > 1e-9) frac = true;
                }
                line.qtyBase = sum;
                line.fractional = frac;
                line.evidence = "LLM → " + p->name;
                line.resolvedBy = "llm";
                line.llmNote = "LLM: " + std::to_string(d.confidence).substr(0, 4) +
                               (d.reason.empty() ? "" : " · " + d.reason);
                ++resolved_;
                ++n;
                continue;
            }
        }
        if (!d.code.empty() && !d.error.empty()) {
            ++rejected_;
            line.llmNote = "LLM предложила " + d.code + ", отклонено: " + d.error;
        } else if (d.code.empty() && d.error.empty()) {
            line.llmNote = "LLM: нет в каталоге" + (d.reason.empty() ? "" : " (" + d.reason + ")");
        } else if (!d.error.empty()) {
            ++rejected_;
            line.llmNote = "LLM: " + d.error;
        }
    }
    return n;
}

} // namespace od
