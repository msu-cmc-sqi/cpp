#include "study.hpp"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <map>
#include <regex>
#include <set>
#include <sstream>
namespace sc {
std::vector<bool> conflicts(const State &s) {
  std::vector<bool> flags(s.tasks.size());
  std::map<string, std::set<string>> dates;
  std::vector<Deadline> parsed;
  for (const auto &t : s.tasks) {
    auto d = deadline(t.sourceText(), s.base, s.asof, t.hint);
    if (!d.date.empty() && !t.ignored)
      dates[d.key].insert(d.date);
    parsed.push_back(d);
  }
  for (size_t i = 0; i < parsed.size(); ++i)
    flags[i] = !s.tasks[i].ignored && !parsed[i].date.empty() &&
               dates[parsed[i].key].size() > 1;
  return flags;
}
string render(const State &s, const string &mode, int id) {
  std::ostringstream out;
  out << "# StudyCheck · " << s.source
      << "\n\nДата защиты: " << (s.base.empty() ? "не задана" : s.base)
      << "\n\n";
  if (!s.asof.empty())
    out << "Дата отсчёта: " << s.asof << "\n\n";
  auto flags = conflicts(s);
  int total = 0, done = 0, shown = 0;
  std::vector<std::pair<string, size_t>> order;
  for (size_t i = 0; i < s.tasks.size(); ++i) {
    auto &t = s.tasks[i];
    if (!t.ignored && t.kind == "required") {
      ++total;
      if (t.done)
        ++done;
    }
    auto date = deadline(t.sourceText(), s.base, s.asof, t.hint).date;
    order.emplace_back(date.empty() ? "~"
                                    : date.substr(6) + date.substr(3, 2) +
                                          date.substr(0, 2),
                       i);
  }
  if (mode == "deadlines")
    std::sort(order.begin(), order.end());
  for (auto &[key, i] : order) {
    auto &t = s.tasks[i];
    if (mode == "progress" || (mode == "conflicts" && !flags[i]) ||
        (id && int(i) + 1 != id))
      continue;
    if (t.ignored && mode != "list" && mode != "explain" && mode != "export")
      continue;
    ++shown;
    auto d = deadline(t.sourceText(), s.base, s.asof, t.hint);
    out << "- [" << (t.done ? "x" : " ") << "] " << i + 1 << ". "
        << (t.ignored ? "[исключено] " : "")
        << (t.action.empty() ? "[проверить действие] " + t.sourceText()
                             : t.action)
        << " · " << (t.kind == "optional" ? "дополнительно" : "обязательно")
        << " · " << (d.date.empty() ? d.note : d.date)
        << (flags[i] ? " · КОНФЛИКТ" : "") << "  \n";
    if (mode == "explain" || mode == "export") {
      if (!t.fragment.empty())
        out << "  Фрагмент: " << t.fragment << "  \n";
      if (!d.detail.empty())
        out << "  Срок: " << d.detail << "  \n";
      out << "  Ответственный: " << (t.actor.empty() ? "не определён" : t.actor)
          << " · Документ: "
          << (t.document.empty() ? "не определён" : t.document)
          << "  \n  Строка " << t.line << ": " << t.quote << "\n\n";
    }
  }
  if (!shown && mode != "progress")
    out << (mode == "conflicts" ? "Конфликтов не найдено" : "Нет пунктов")
        << "\n";
  out << "\nВыполнено обязательных: " << done << "/" << total;
  if (total)
    out << " (" << 100 * done / total << "%)";
  return out.str() + "\n";
}
} // namespace sc
