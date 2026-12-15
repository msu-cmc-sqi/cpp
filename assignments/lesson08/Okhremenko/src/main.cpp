#include "study.hpp"
#include <charconv>
#include <chrono>
#include <iostream>
#ifdef _WIN32
#include <windows.h>

#include <psapi.h>
#endif
using namespace sc;
int main(int argc, char **argv) try {
#ifdef _WIN32
  SetConsoleOutputCP(CP_UTF8);
#endif
  string cmd = argc > 1 ? argv[1] : "help";
  if (cmd == "help" || cmd == "--help" || cmd == "-h") {
    std::cout << R"(StudyCheck · учебные требования
 analyze FILE [--replace]   разобрать UTF-8 .txt или .md, можно несколько задач в строке
 list | deadlines | conflicts | progress   список, сроки, конфликты, прогресс
 explain ID                 источник и поля
 ignore ID | restore ID     исключить ложное требование или вернуть его
 done ID | undo ID          изменить отметку
 base ДД.ММ.ГГГГ            задать дату защиты
 asof ДД.ММ.ГГГГ            дата отсчёта для дней недели и сроков без события
 export FILE.md             новый отчёт Markdown
 Конфигурация: config.json или config.example.json в текущей папке.
)";
    return 0;
  }
  auto cfg = settings(fs::exists("config.json") ? "config.json"
                                                : "config.example.json");
  State s;
  bool write = false;
  if (cmd == "analyze") {
    if (argc != 3 && !(argc == 4 && string(argv[3]) == "--replace"))
      throw std::runtime_error("analyze FILE [--replace]");
    if (fs::exists(cfg.state) && argc != 4)
      throw std::runtime_error(
          "Уже есть список. Для сброса отметок укажите --replace");
    auto start = std::chrono::steady_clock::now();
    s = analyze(cfg, argv[2]);
    std::cout << "Анализ, мс: "
              << std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - start)
                     .count()
              << "\n";
    write = true;
  } else {
    s = load(cfg.state);
    if (argc == 3 && (cmd == "done" || cmd == "undo" || cmd == "ignore" ||
                      cmd == "restore" || cmd == "explain")) {
      string arg = argv[2];
      int id = 0;
      auto [ptr, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), id);
      if (ec != std::errc{} || ptr != arg.data() + arg.size() || id < 1 ||
          size_t(id) > s.tasks.size())
        throw std::runtime_error("Нет такого номера");
      if (cmd == "explain") {
        std::cout << render(s, cmd, id);
        return 0;
      }
      if (cmd == "ignore" || cmd == "restore")
        s.tasks[id - 1].ignored = cmd == "ignore";
      else
        s.tasks[id - 1].done = cmd == "done";
      write = true;
    } else if ((cmd == "base" || cmd == "asof") && argc == 3) {
      (cmd == "base" ? s.base : s.asof) = addDays(argv[2], 0);
      write = true;
    } else if (cmd == "export" && argc == 3) {
      fs::path path = argv[2];
      if (path.extension() != ".md" || fs::exists(path))
        throw std::runtime_error("Укажите новое имя .md");
      save(path, render(s, "export"));
      std::cout << "Сохранено: " << argv[2] << "\n";
      return 0;
    } else if (argc != 2 || (cmd != "list" && cmd != "progress" &&
                             cmd != "deadlines" && cmd != "conflicts"))
      throw std::runtime_error("Проверьте команду: studycheck help");
  }
  if (write)
    save(cfg.state, J(s).dump(2));
  std::cout << render(s, cmd);
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS counters{};
  if (cmd == "analyze" &&
      GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
    std::cout << "Пик клиента, КиБ: " << counters.PeakWorkingSetSize / 1024
              << "\n";
#endif
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Ошибка: " << e.what() << "\n";
  return 1;
}
