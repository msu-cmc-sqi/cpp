#include "study.hpp"
#include <fstream>
#include <iostream>
namespace sc {
namespace {
string read(const fs::path &path) {
  if (!fs::is_regular_file(path) || fs::file_size(path) > 4 * 1024 * 1024)
    throw std::runtime_error("Нет файла или больше 4 МиБ: " + path.string());
  std::ifstream in(path, std::ios::binary);
  string bytes((std::istreambuf_iterator<char>(in)), {});
  if (!in || in.bad())
    throw std::runtime_error("Ошибка чтения");
  if (bytes.starts_with("\xef\xbb\xbf"))
    bytes.erase(0, 3);
  return bytes;
}
} // namespace
Config settings(const fs::path &p) {
  auto cfg = J::parse(read(p)).get<Config>();
  fs::path path(cfg.state);
  if (cfg.port < 1 || cfg.port > 65535 || cfg.timeout_seconds < 1 ||
      cfg.timeout_seconds > 300 || cfg.model.empty() ||
      path.has_parent_path() || path.extension() != ".json" ||
      cfg.state == "config.json" || cfg.state == "config.example.json")
    throw std::runtime_error(
        "Проверьте port, timeout_seconds, model и имя файла state");
  return cfg;
}
State load(const fs::path &p) {
  auto json = J::parse(read(p));
  // Совместимость с сохранениями до появления подсказок о сроках.
  if (!json.contains("asof"))
    json["asof"] = "";
  for (auto &task : json.at("tasks")) {
    if (!task.contains("fragment"))
      task["fragment"] = "";
    if (!task.contains("hint"))
      task["hint"] = DateHint{};
  }
  auto s = json.get<State>();
  if (!s.asof.empty())
    addDays(s.asof, 0);
  if (!s.base.empty())
    addDays(s.base, 0);
  for (auto &t : s.tasks) {
    if (t.quote.find(t.fragment) == string::npos ||
        t.sourceText().find(t.hint.original) == string::npos || t.line < 1 ||
        t.quote.empty() || (t.kind != "optional" && t.kind != "required") ||
        t.sourceText().find(t.action) == string::npos ||
        t.quote.find(t.actor) == string::npos ||
        t.sourceText().find(t.document) == string::npos)
      throw std::runtime_error("Повреждён список задач");
  }
  return s;
}
void save(const fs::path &p, const string &bytes) {
  auto temp = p;
  temp += ".tmp";
  if (fs::exists(temp))
    throw std::runtime_error("Остался временный файл, проверьте его: " +
                             temp.string());
  std::ofstream out(temp, std::ios::binary);
  out << bytes;
  out.close();
  if (!out)
    throw std::runtime_error("Ошибка записи, исходный файл сохранён");
  fs::rename(temp, p);
}
State analyze(const Config &cfg, const fs::path &p) {
  if (p.extension() != ".txt" && p.extension() != ".md")
    throw std::runtime_error("Ожидается .txt или .md");
  std::istringstream input(read(p));
  auto filename = p.filename().u8string();
  State s{string(filename.begin(), filename.end()), {}, {}};
  int num = 0, requests = 0;
  string line;
  while (std::getline(input, line)) {
    ++num;
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (line.find_first_not_of(" \t") == string::npos || line.starts_with("#"))
      continue;
    if (line.size() > 2048 || line.find('\0') != string::npos)
      throw std::runtime_error("До 2048 байт UTF-8 на строку без NUL");
    const auto parts = splitTasks(line);
    for (const auto &part : parts) {
      if (++requests > 200)
        throw std::runtime_error("До 200 фрагментов в документе");
      auto t = decode(predict(cfg, part), num, part);
      if (t.kind != "info") {
        if (parts.size() > 1) {
          t.fragment = part;
          t.quote = line;
        }
        if (auto candidate = dateCandidate(part); !candidate.empty())
          t.hint = predictDate(cfg, candidate);
        s.tasks.push_back(t);
      } else
        std::cerr << "Пропуск (info), строка " << num << ": " << part << "\n";
    }
  }
  if (!requests)
    throw std::runtime_error("Нет текста для анализа");
  return s;
}
} // namespace sc
