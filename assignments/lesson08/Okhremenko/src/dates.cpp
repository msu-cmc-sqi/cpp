#include "study.hpp"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
namespace sc {
using namespace std::chrono;
string addDays(const string &s, int offset) {
  static const std::regex pattern(R"((\d{1,2})\.(\d{1,2})\.(\d{4}))");
  std::smatch m;
  if (!std::regex_match(s, m, pattern))
    throw std::invalid_argument("Нужна дата ДД.ММ.ГГГГ");
  year_month_day start =
      year{std::stoi(m[3])} / std::stoi(m[2]) / std::stoi(m[1]);
  if (!start.ok() || int(start.year()) < 1 || offset < 0 || offset > 3650)
    throw std::invalid_argument("Неверная дата или интервал");
  year_month_day end{sys_days{start} + days{offset}};
  if (int(end.year()) > 9999)
    throw std::invalid_argument("Дата вне диапазона");
  std::ostringstream out;
  out << std::setfill('0') << std::setw(2) << unsigned(end.day()) << '.'
      << std::setw(2) << unsigned(end.month()) << '.' << std::setw(4)
      << int(end.year());
  return out.str();
}

namespace {
const std::vector<string> months = {"января",   "февраля", "марта",  "апреля",
                                    "мая",      "июня",    "июля",   "августа",
                                    "сентября", "октября", "ноября", "декабря"};
const std::vector<string> weekdays = {"понедельника", "вторника", "среды",
                                      "четверга",     "пятницы",  "субботы",
                                      "воскресенья"};
const std::vector<string> ordinal = {"первого",
                                     "второго",
                                     "третьего",
                                     "четвёртого",
                                     "пятого",
                                     "шестого",
                                     "седьмого",
                                     "восьмого",
                                     "девятого",
                                     "десятого",
                                     "одиннадцатого",
                                     "двенадцатого",
                                     "тринадцатого",
                                     "четырнадцатого",
                                     "пятнадцатого",
                                     "шестнадцатого",
                                     "семнадцатого",
                                     "восемнадцатого",
                                     "девятнадцатого",
                                     "двадцатого",
                                     "двадцать первого",
                                     "двадцать второго",
                                     "двадцать третьего",
                                     "двадцать четвёртого",
                                     "двадцать пятого",
                                     "двадцать шестого",
                                     "двадцать седьмого",
                                     "двадцать восьмого",
                                     "двадцать девятого",
                                     "тридцатого",
                                     "тридцать первого"};
int indexOf(const std::vector<string> &words, const string &s) {
  auto it = std::find(words.begin(), words.end(), s);
  return it == words.end() ? 0 : static_cast<int>(it - words.begin()) + 1;
}
int quantity(const string &s) {
  static const std::map<string, int> values = {
      {"", 1},        {"один", 1},    {"одну", 1},
      {"одной", 1},   {"одного", 1},  {"два", 2},
      {"две", 2},     {"двух", 2},    {"три", 3},
      {"трёх", 3},    {"трех", 3},    {"четыре", 4},
      {"четырёх", 4}, {"пять", 5},    {"пяти", 5},
      {"шесть", 6},   {"семь", 7},    {"восемь", 8},
      {"девять", 9},  {"десять", 10}, {"четырнадцать", 14}};
  static const std::regex digits(R"(\d{1,4})");
  if (std::regex_match(s, digits))
    return std::stoi(s);
  auto it = values.find(s);
  return it == values.end() ? -1 : it->second;
}
int isoDay(const string &date) {
  auto d = addDays(date, 0);
  year_month_day ymd = year{std::stoi(d.substr(6))} /
                       std::stoi(d.substr(3, 2)) / std::stoi(d.substr(0, 2));
  return int(weekday{sys_days{ymd}}.iso_encoding());
}
// Один маркер срока на поручение. Сохраняем оригинал для explain.
const std::regex marker(
    R"((?:^| )(?:до|До|не позднее|срок:|Срок:|через|Через|в течение|В течение) )");
string trimEnd(string text) {
  auto pos = text.find_last_not_of(" \t.,;!?");
  if (pos == string::npos)
    return {};
  text.resize(pos + 1);
  return text;
}
struct Rule {
  DateHint expected;
  string date;
  bool nextWeek = false;
};
Rule parsePhrase(const string &phrase) {
  static const std::regex relative(
      R"(^(?:через|Через|в течение|В течение) (?:([^ ]+) )?(день|дня|дней|неделю|недели|недель)( после защиты)?$)");
  static const std::regex prefix(R"(^(?:до|До|не позднее|срок:|Срок:) )");
  static const std::regex numeric(R"(^(\d{1,2})\.(\d{1,2})(?:\.(\d{4}))?$)");
  static const std::regex yearDigits(R"(\d{4})");
  std::smatch m;
  if (std::regex_match(phrase, m, relative)) {
    int n = quantity(m[1].str());
    if (n < 0)
      return {};
    return {{phrase, "relative", n,
             m[2].str().starts_with("нед") ? "weeks" : "days",
             m[3].matched ? "defense" : "asof"}};
  }
  auto body = std::regex_replace(phrase, prefix, "");
  if (body == phrase)
    return {};
  bool next = body.starts_with("следующей ") ||
              body.starts_with("следующего ") ||
              body == "конца следующей недели";
  if (next)
    body = body.substr(body.find(' ') + 1);
  int dow = (body == "следующей недели" || body == "конца недели")
                ? 7
                : indexOf(weekdays, body);
  if (dow)
    return {{phrase, "weekday", dow, "none", "asof"}, {}, next};
  string day, month, yr;
  if (std::regex_match(body, m, numeric)) {
    day = m[1];
    month = m[2];
    yr = m[3];
  } else {
    if (body.ends_with(" года"))
      body.resize(body.size() - string(" года").size());
    for (size_t i = 0; i < months.size(); ++i) {
      auto pos = body.find(" " + months[i]);
      if (pos == string::npos)
        continue;
      auto end = pos + 1 + months[i].size();
      if (end < body.size() && body[end] != ' ')
        continue;
      month = std::to_string(i + 1);
      day = body.substr(0, pos);
      if (day.find_first_not_of("0123456789") != string::npos) {
        int n = indexOf(ordinal, day);
        if (!n)
          return {};
        day = std::to_string(n);
      }
      if (end < body.size()) {
        yr = body.substr(end + 1);
        const string thousands = "две тысячи ";
        if (yr.starts_with(thousands)) {
          int n = indexOf(ordinal, yr.substr(thousands.size()));
          if (!n)
            return {};
          yr = std::to_string(2000 + n);
        }
        if (!std::regex_match(yr, yearDigits))
          return {};
      }
      break;
    }
    if (month.empty())
      return {};
  }
  return {{phrase, "absolute", 0, "none", "none"},
          day + "." + month + "." + yr};
}
// Для календарного расчёта переносим начальный срок за действие.
// Номер строки и цитата в Task остаются неизменными.
string trailingDate(const string &text) {
  static const std::regex leading(
      R"(^((?:до|До|не позднее) (?:\d{1,2}\.\d{1,2}\.\d{4}|понедельника|вторника|среды|четверга|пятницы|субботы|воскресенья)) (.+)$)");
  std::smatch m;
  if (std::regex_match(text, m, leading))
    return trimEnd(m[2].str()) + " " + m[1].str();
  return text;
}
} // namespace
string dateCandidate(const string &source) {
  const auto line = trailingDate(source);
  static const std::regex simple(
      R"((?:^| )(?:до|До|не позднее|срок:|Срок:) \d{1,2}\.\d{1,2}\.\d{4}[.!]?$|(?:^| )(?:через|Через|в течение|В течение) \d{1,4} (?:день|дня|дней) после защиты[.!]?$)");
  std::smatch m;
  if (!std::regex_search(line, m, marker) || std::regex_search(line, simple) ||
      std::regex_search(m.suffix().str(), marker))
    return {};
  return trimEnd(line.substr(line.find_first_not_of(' ', m.position())));
}
Deadline deadline(const string &source, const string &base, const string &asof,
                  const DateHint &hint) {
  const auto text = trailingDate(source);
  Deadline d{"", "срок не распознан", "", text};
  std::smatch m;
  if (!std::regex_search(text, m, marker))
    return d;
  if (std::regex_search(m.suffix().str(), marker)) {
    d.note = "несколько сроков, разделите строку";
    return d;
  }
  auto start = text.find_first_not_of(' ', m.position());
  auto phrase = trimEnd(text.substr(start));
  if (!m.prefix().str().empty())
    d.key = m.prefix().str();
  // A shorter quote can isolate a date followed by an explanatory clause.
  if (!hint.original.empty() && phrase.starts_with(hint.original) &&
      hint.original.size() < phrase.size() &&
      phrase[hint.original.size()] == ',')
    phrase = hint.original;
  auto rule = parsePhrase(phrase);
  const auto &expected = rule.expected;
  if (expected.type.empty()) {
    d.detail = "уточните формулировку «" + phrase + "»";
    return d;
  }
  bool verified = trimEnd(hint.original) == expected.original &&
                  hint.type == expected.type && hint.unit == expected.unit &&
                  hint.value == expected.value &&
                  hint.reference == expected.reference;
  d.detail = "«" + phrase + "» · " +
             (verified            ? "модель и C++ согласны"
              : hint.type.empty() ? "разбор C++"
                                  : "подсказка отклонена, разбор C++");
  const auto &spec = verified ? hint : expected;
  try {
    if (spec.type == "absolute") {
      if (rule.date.ends_with(".")) {
        if (asof.empty()) {
          d.note = "нужен год (asof ДД.ММ.ГГГГ)";
          return d;
        }
        rule.date += addDays(asof, 0).substr(6);
        d.detail += " · год из asof";
      }
      d.date = addDays(rule.date, 0);
    } else {
      bool defense = spec.reference == "defense";
      const auto &anchor = defense ? base : asof;
      if (anchor.empty()) {
        d.note = defense ? "нужна дата защиты (base)"
                         : "нужна дата отсчёта (asof ДД.ММ.ГГГГ)";
        return d;
      }
      int daysToAdd = spec.value * (spec.unit == "weeks" ? 7 : 1);
      if (spec.type == "weekday") {
        int diff = spec.value - isoDay(anchor);
        daysToAdd = rule.nextWeek ? 7 + diff : (7 + diff) % 7;
      }
      d.date = addDays(anchor, daysToAdd);
    }
    d.note.clear();
  } catch (const std::invalid_argument &) {
    d.note = "некорректная дата или интервал";
  }
  return d;
}
} // namespace sc
