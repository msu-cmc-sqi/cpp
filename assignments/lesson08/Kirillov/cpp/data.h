// data.h — структуры данных кейса 03 + загрузка из app/data.json (odjson).
#pragma once
#include <string>
#include <vector>
#include <optional>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include "json.h"

namespace od {

struct Mail {
    std::string id;      // П-01
    std::string time;    // "16.11 10:00"
    std::string sender;  // orders@alta.example
    std::string subject;
    std::string body;
    std::optional<std::string> orderNo; // из XLSX (справочно; ядро пересчитывает само)
};

struct Product {
    std::string code;    // P01
    std::string name;
    std::string unit;    // пач
    std::vector<std::string> aliases;
    double price = 0;
    double stock = 0;
    std::optional<std::string> bigPack;   // коробка / ящик
    std::optional<double> bigPackQty;     // 5 / 10 / ...
};

struct Client {
    std::string code;    // C01
    std::string name;    // ООО «Альта»
    std::string email;
    std::string address;
    double minOrder = 0;
    double discount = 0; // проценты
    std::vector<std::string> accepted;
};

struct Rule {
    std::string id;    // Р-1
    std::string topic;
    std::string text;
};

struct CaseData {
    std::vector<Mail> mails;
    std::vector<Product> products;
    std::vector<Client> clients;
    std::vector<Rule> rules;

    const Product* productByCode(const std::string& code) const {
        for (auto& p : products) if (p.code == code) return &p;
        return nullptr;
    }
    const Client* clientByCode(const std::string& code) const {
        for (auto& c : clients) if (c.code == code) return &c;
        return nullptr;
    }
};

inline std::optional<std::string> optStr(const odjson::Value* v) {
    if (!v || v->type != odjson::Value::Str) return std::nullopt;
    return v->str;
}
inline std::optional<double> optNum(const odjson::Value* v) {
    if (!v || v->type != odjson::Value::Num) return std::nullopt;
    return v->num;
}

inline CaseData loadData(const std::string& jsonPath) {
    std::ifstream in(jsonPath, std::ios::binary);
    if (!in) throw std::runtime_error("не удалось открыть " + jsonPath);
    std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    odjson::Value root = odjson::parse(src);
    CaseData d;

    if (const auto* m = root.find("mails"))
        for (auto& e : m->arr) {
            Mail ml;
            ml.id = e.find("id") ? e.find("id")->asStr() : "";
            ml.time = e.find("time") ? e.find("time")->asStr() : "";
            ml.sender = e.find("sender") ? e.find("sender")->asStr() : "";
            ml.subject = e.find("subject") ? e.find("subject")->asStr() : "";
            ml.body = e.find("body") ? e.find("body")->asStr() : "";
            ml.orderNo = optStr(e.find("orderNo"));
            d.mails.push_back(std::move(ml));
        }

    if (const auto* p = root.find("products"))
        for (auto& e : p->arr) {
            Product pr;
            pr.code = e.find("code") ? e.find("code")->asStr() : "";
            pr.name = e.find("name") ? e.find("name")->asStr() : "";
            pr.unit = e.find("unit") ? e.find("unit")->asStr() : "";
            if (const auto* al = e.find("aliases"))
                for (auto& a : al->arr) pr.aliases.push_back(a.asStr());
            pr.price = e.find("price") ? e.find("price")->asNum() : 0;
            pr.stock = e.find("stock") ? e.find("stock")->asNum() : 0;
            pr.bigPack = optStr(e.find("bigPack"));
            pr.bigPackQty = optNum(e.find("bigPackQty"));
            d.products.push_back(std::move(pr));
        }

    if (const auto* c = root.find("clients"))
        for (auto& e : c->arr) {
            Client cl;
            cl.code = e.find("code") ? e.find("code")->asStr() : "";
            cl.name = e.find("name") ? e.find("name")->asStr() : "";
            cl.email = e.find("email") ? e.find("email")->asStr() : "";
            cl.address = e.find("address") ? e.find("address")->asStr() : "";
            cl.minOrder = e.find("minOrder") ? e.find("minOrder")->asNum() : 0;
            cl.discount = e.find("discount") ? e.find("discount")->asNum() : 0;
            if (const auto* ac = e.find("accepted"))
                for (auto& a : ac->arr) cl.accepted.push_back(a.asStr());
            d.clients.push_back(std::move(cl));
        }

    if (const auto* r = root.find("rules"))
        for (auto& e : r->arr) {
            Rule ru;
            ru.id = e.find("id") ? e.find("id")->asStr() : "";
            ru.topic = e.find("topic") ? e.find("topic")->asStr() : "";
            ru.text = e.find("text") ? e.find("text")->asStr() : "";
            d.rules.push_back(std::move(ru));
        }
    return d;
}

} // namespace od
