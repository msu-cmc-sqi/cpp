#include "study.hpp"
#include <iostream>
using namespace sc;
namespace {
int count = 0;
void check(bool ok, const char *name) {
  if (!ok)
    throw std::runtime_error(name);
  ++count;
}
template <class F> void rejects(F call, const char *name) {
  try {
    call();
  } catch (const std::exception &) {
    check(true, name);
    return;
  }
  throw std::runtime_error(name);
}
} // namespace
int main() try {
  check(addDays("28.02.2028", 1) == "29.02.2028", "leap");
  check(addDays("31.12.2026", 1) == "01.01.2027", "new year");
  rejects([] { addDays("29.02.2026", 0); }, "bad leap");
  rejects([] { addDays("2.3.26", 0); }, "bad format");
  rejects([] { addDays("31.12.9999", 1); }, "overflow");
  check(deadline("Отчёт до 5 марта 2027 года.", "").date == "05.03.2027",
        "month");
  check(deadline("Сдать до 31.02.2026.", "").note.starts_with("некорректная"),
        "impossible");
  check(deadline("Явиться через 3 дня после защиты", "").date.empty(),
        "no base");
  check(deadline("Явиться через 3 дня после защиты", "30.12.2026").date ==
            "02.01.2027",
        "relative");
  check(deadline("Сдать в течение 1 дня после защиты", "31.01.2026").date ==
            "01.02.2026",
        "within");
  check(deadline("Сдать через 3 дня после семинара", "30.12.2026").date.empty(),
        "unknown base");
  check(deadline("До 1.1.2027 или до 3.1.2027", "").date.empty(), "ambiguous");
  J row = {{"kind", "required"},
           {"action", "Сдать"},
           {"actor", "Сидоров"},
           {"document", "отчёт"}};
  Task t = decode(row, 4, "Сдать отчёт до 1.1.2027");
  check(t.actor.empty() && t.document == "отчёт" && t.action == "Сдать",
        "grounding");
  rejects([] { decode(J::object(), 1, "x"); }, "missing");
  row["kind"] = "other";
  rejects([&] { decode(row, 1, "x"); }, "unknown kind");
  row["kind"] = "info";
  row["action"] = false;
  rejects([&] { decode(row, 1, "x"); }, "wrong type");
  State s{"test.txt", "", {t, t}};
  check(!conflicts(s)[0], "duplicate");
  s.tasks.push_back(t);
  s.tasks[2].quote = "Сдать отчёт до 2.1.2027";
  check(conflicts(s) == std::vector<bool>({true, true, true}), "all conflicts");
  s.tasks[2].ignored = true;
  check(!conflicts(s)[1], "ignored");
  s.tasks[1].kind = "optional";
  s.tasks[0].done = true;
  check(render(s, "progress").find("1/1 (100%)") != string::npos, "progress");
  check(render(s, "export").find("Строка 4: Сдать") != string::npos, "source");
  check(J(s).get<State>().tasks.at(2).ignored, "state");
  const string asof = "15.12.2026", base = "10.12.2026";
  auto due = [&](const string &text) {
    return deadline("Сдать " + text, base, asof).date;
  };
  check(due("через две недели после защиты") == "24.12.2026", "defense weeks");
  check(due("через неделю") == "22.12.2026", "asof week");
  check(due("в течение двух недель после защиты") == "24.12.2026",
        "within weeks");
  check(due("через три дня") == "18.12.2026", "word days");
  check(due("до пятницы") == "18.12.2026", "weekday");
  check(due("до понедельника") == "21.12.2026", "weekday rollover");
  check(due("до следующей пятницы") == "25.12.2026", "next week");
  check(due("до конца следующей недели") == "27.12.2026", "next sunday");
  check(due("до конца недели") == "20.12.2026", "sunday");
  check(due("до двадцатого декабря") == "20.12.2026", "implicit year");
  check(due("до 20 декабря") == "20.12.2026", "numeric implicit year");
  check(due("до пятого марта две тысячи двадцать седьмого года.") ==
            "05.03.2027",
        "written date");
  check(due("до тридцать первого февраля 2027 года").empty(),
        "bad written date");
  check(deadline("Сдать до пятницы", base).date.empty(), "no asof");
  check(deadline("Сдать до 5 марта", base).date.empty(), "no year");
  check(deadline("Сдать через неделю после защиты", "", asof).date.empty(),
        "no defense");
  check(deadline("Сдать до пятницы", "", "18.12.2026").date == "18.12.2026",
        "same day");
  check(deadline("Сдать через неделю", "", "27.12.2026").date == "03.01.2027",
        "year rollover");
  check(due("через две недели после экзамена").empty(), "unrelated event");
  check(due("до пятницы или до субботы").empty(), "two weekdays");
  check(due("через 9999 недель").empty(), "interval overflow");
  const string quote = "Сдать через две недели после защиты.";
  check(dateCandidate(quote) == "через две недели после защиты", "model input");
  J reply = {{"original", dateCandidate(quote)},
             {"type", "relative"},
             {"value", 2},
             {"unit", "weeks"},
             {"reference", "defense"}};
  auto hint = decodeDate(reply, quote);
  check(deadline(quote, base, asof, hint).detail.find("согласны") !=
            string::npos,
        "accepted hint");
  hint.value = 3;
  auto fallback = deadline(quote, base, asof, hint);
  check(fallback.date == "24.12.2026" &&
            fallback.detail.find("отклонена") != string::npos,
        "reject wrong number");
  check(decodeDate(reply, "Иной текст").type == "unknown", "invented phrase");
  reply["value"] = -1;
  rejects([&] { decodeDate(reply, quote); }, "bad value");
  reply["value"] = 2;
  reply["unit"] = "years";
  rejects([&] { decodeDate(reply, quote); }, "bad unit");
  s.asof = asof;
  s.tasks[0].hint = hint;
  auto copy = J(s).get<State>();
  check(copy.asof == asof && copy.tasks[0].hint.value == 3,
        "persist date hint");
  const string multi =
      "Студент должен сдать отчёт до 18.12.2026 и загрузить код до 20.12.2026.";
  auto parts = splitTasks(multi);
  check(parts.size() == 2, "two actions");
  check(due(parts[0]) == "18.12.2026" && due(parts[1]) == "20.12.2026",
        "dates in order");
  auto mix = splitTasks(
      "Сдать отчёт до пятницы; загрузить код через две недели после защиты.");
  check(mix.size() == 2 && due(mix[0]) == "18.12.2026" &&
            due(mix[1]) == "24.12.2026",
        "two anchors");
  auto three = splitTasks(
      "Написать текст, снять видео до 17.12.2026 и сдать код до 16.12.2026.");
  check(three.size() == 3 && due(three[0]).empty() &&
            due(three[1]) == "17.12.2026" && due(three[2]) == "16.12.2026",
        "no leakage or sorting");
  check(splitTasks("Сдать отчёт и презентацию до пятницы.").size() == 1,
        "list of nouns");
  check(splitTasks("Сдать отчёт до пятницы или до субботы.").size() == 1,
        "ambiguous single action");
  check(splitTasks("Сдать отчёт до 18.12.2026. Загрузить код до 19.12.2026.")
                .size() == 2,
        "sentences");
  check(splitTasks(
            "Студент должен сдать отчёт, а преподаватель должен проверить его.")
                .size() == 2,
        "different actors");
  auto leading =
      splitTasks("До 18.12.2026 сдать отчёт и до пятницы загрузить код.");
  check(leading.size() == 2 &&
            deadline(leading[0], base, asof).date == "18.12.2026" &&
            deadline(leading[1], base, asof).date == "18.12.2026",
        "leading dates");
  Task first, second;
  first.line = second.line = 2;
  first.quote = second.quote = multi;
  first.kind = second.kind = "required";
  first.fragment = parts[0];
  second.fragment = parts[1];
  second.done = true;
  State batch{"multi.md", base, {first, second}, asof};
  auto saved = J(batch).get<State>();
  check(saved.tasks[0].quote == multi &&
            saved.tasks[1].sourceText() == parts[1],
        "fragment persistence");
  check(render(saved, "progress").find("1/2") != string::npos,
        "separate progress");
  check(render(saved, "explain", 2).find("Фрагмент: " + parts[1]) !=
            string::npos,
        "source fragment");
  check(!conflicts(saved)[0], "distinct actions");
  auto repeated =
      splitTasks("Сдать код до 18.12.2026; Сдать код до 20.12.2026.");
  for (size_t i = 0; i < 2; ++i)
    saved.tasks[i].fragment = repeated.at(i);
  check(conflicts(saved) == std::vector<bool>({true, true}),
        "same action two deadlines");
  std::cout << count << " checks passed\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what();
  return 1;
}
