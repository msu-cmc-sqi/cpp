#pragma once
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
namespace sc {
using J = nlohmann::json;
using std::string;
namespace fs = std::filesystem;

// Предложение модели. Числа и привязка сверяются с цитатой в C++.
struct DateHint {
  string original; // Дословная формулировка срока.
  string type;     // absolute, relative, weekday, unknown или none.
  int value = 0; // Количество единиц или номер дня недели (понедельник = 1).
  string unit;   // days, weeks или none.
  string reference; // defense, asof или none.
  NLOHMANN_DEFINE_TYPE_INTRUSIVE(DateHint, original, type, value, unit,
                                 reference)
};

// Одна строка может дать несколько заданий с общей цитатой.
struct Task {
  int line = 0; // Номер строки в документе, начиная с 1.
  string quote; // Исходная строка целиком.
  string kind; // required — обязательно, optional — по желанию, info — пропуск.
  string action; // Что сделать, например «сдать отчёт».
  string actor; // Кто выполняет задание, например «Студент».
  string document; // Что нужно предоставить, например «отчёт».
  bool done = false; // Пользователь отметил задание выполненным.
  bool ignored = false; // Пункт исключён из расчётов, но его можно вернуть.

  DateHint hint; // Подсказка для разбора нестандартного срока.
  string fragment; // Свой фрагмент строки. Пустой для старых и одиночных задач.
  const string &sourceText() const {
    return fragment.empty() ? quote : fragment;
  }

  // Этот макрос задаёт поля для записи структуры в JSON и чтения из него.
  NLOHMANN_DEFINE_TYPE_INTRUSIVE(Task, line, quote, kind, action, actor,
                                 document, done, ignored, hint, fragment)
};

// Состояние списка между запусками программы.
struct State {
  string source; // Имя исходного файла.
  string base; // Дата защиты для расчёта сроков. Пустая, пока не задана.
  std::vector<Task> tasks; // Задания в порядке появления в документе.

  string asof; // Дата отсчёта для «до пятницы» и «через неделю».
  NLOHMANN_DEFINE_TYPE_INTRUSIVE(State, source, base, tasks, asof)
};

// Настройки клиента и локального хранилища.
struct Config {
  int port;            // Порт llama-server на 127.0.0.1.
  int timeout_seconds; // Лимит времени одного HTTP-запроса в секундах.
  string model; // Псевдоним модели на сервере, например «study».
  string state; // Имя файла с прогрессом, например state.json.

  NLOHMANN_DEFINE_TYPE_INTRUSIVE(Config, port, timeout_seconds, model, state)
};

// Результат определения срока для одного задания.
struct Deadline {
  string date; // Срок в формате ДД.ММ.ГГГГ или пустая строка.
  string note; // Пояснение, почему срок не удалось определить.
  string detail; // Как проверена формулировка срока.
  string key; // Текст до указания срока для поиска конфликтов.
};

string addDays(const string &, int);
Deadline deadline(const string &, const string &, const string &asof = {},
                  const DateHint &hint = {});
DateHint predictDate(const Config &, const string &);
DateHint decodeDate(const J &, const string &);
string dateCandidate(const string &);
std::vector<string> splitTasks(const string &line);
std::vector<bool> conflicts(const State &);
string render(const State &, const string &mode = "list", int id = 0);
J predict(const Config &, const string &);
Task decode(const J &, int, const string &);
State analyze(const Config &, const fs::path &);
State load(const fs::path &);
Config settings(const fs::path &);
void save(const fs::path &, const string &);
} // namespace sc
