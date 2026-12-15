#include "study.hpp"
#include <regex>

namespace sc {
namespace {
// После слабого разделителя нужно новое действие. «Код и отчёт» — перечень.
bool startsAction(const string &tail) {
  static const std::regex verb(
      R"(^(?:(?:затем|также|дополнительно|после этого) )?(?:(?:[^ ,;]+ ){0,2}(?:должен|должны|должна|обязан|обязана|нужно|необходимо|можно) |[^ ,;]+(?:ать|ять|ить|еть|ыть|уть|сти|зти|чь|йте|ите|ьте)(?: |$)))");
  // Срок в начале поручения: «до 20.12.2026 загрузить код».
  static const std::regex before(
      R"(^(?:до|До|не позднее) (?:\d{1,2}\.\d{1,2}\.\d{4}|понедельника|вторника|среды|четверга|пятницы|субботы|воскресенья) )");
  return std::regex_search(std::regex_replace(tail, before, ""), verb);
}
} // namespace

std::vector<string> splitTasks(const string &line) {
  // Точка внутри даты не отделена пробелом от следующей цифры.
  static const std::regex boundary(
      R"(;[ \t]*|[.!?][ \t]+|,[ \t]*(?:(?:а также|а|и|затем|но)[ \t]+)?|[ \t]+(?:а также|и|затем)[ \t]+)");
  std::vector<string> result;
  size_t start = 0;
  for (std::sregex_iterator it(line.begin(), line.end(), boundary), end;
       it != end; ++it) {
    const auto pos = static_cast<size_t>(it->position());
    const auto next = pos + it->length();
    if (next >= line.size() || pos <= start)
      continue;
    if (line[pos] != ';' && !startsAction(line.substr(next)))
      continue;
    const auto last = line.find_last_not_of(" \t", pos - 1);
    if (last == string::npos || last < start)
      continue;
    result.push_back(line.substr(start, last - start + 1));
    start = next;
  }
  result.push_back(line.substr(start));
  return result;
}
} // namespace sc
