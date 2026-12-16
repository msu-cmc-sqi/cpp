#include "analysis.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

static json position(const Location &where)
{
    if (where.file.empty()) { return nullptr; }
    return {{"file", where.file}, {"line", where.line},
            {"column", where.column == 0 ? json(nullptr) : json(where.column)}};
}


static json message(const Diagnostic &item)
{
    return {{"id", item.id}, {"kind", item.kind}, {"message", item.message},
            {"location", position(item.location)}, {"log_line", item.log_line}};
}


json report(const ParsedLog &log, const std::string &status, double elapsed)
{
    json result = {{"schema_version", 2}, {"status", status}, {"read_and_parse_ms", elapsed},
                   {"groups", json::array()}, {"contexts", json::array()},
                   {"unparsed", json::array()}, {"log_lines", log.lines}};
    for (const auto &group : log.groups)
    {
        json notes = json::array();
        json contexts = json::array();
        for (const auto &note : group.notes) { notes.push_back(message(note)); }
        for (const auto index : group.context_indices) { contexts.push_back(log.contexts.at(index).id); }
        result["groups"].push_back({{"id", group.id}, {"primary", message(group.primary)},
                                    {"notes", notes}, {"context_ids", contexts}});
    }
    for (const auto &item : log.contexts)
    {
        result["contexts"].push_back({{"id", item.id}, {"text", item.text},
                                      {"location", position(item.location)}, {"log_line", item.log_line}});
    }
    for (const auto &line : log.unparsed)
    {
        result["unparsed"].push_back({{"log_line", line.log_line}, {"text", line.text}});
    }
    return result;
}


static void print_message(std::ostream &out, const json &item)
{
    out << '[' << item.at("id").get<std::string>() << "] " << item.at("kind").get<std::string>();
    const auto &pos = item.at("location");
    if (!pos.is_null())
    {
        out << " — " << pos.at("file").get<std::string>() << ':' << pos.at("line");
        if (!pos.at("column").is_null()) { out << ':' << pos.at("column"); }
    }
    out << "\n  " << item.at("message").get<std::string>() << '\n';
}


static void print_selection(std::ostream &out, const json &selected)
{
    out << "\nКод для " << selected.at("group").get<std::string>() << "\n";
    std::set<std::pair<std::string, int>> shown;
    for (const auto &item : selected.at("snippets"))
    {
        out << "\n[" << item.at("id").get<std::string>() << " ← " << item.at("origin").get<std::string>()
            << "] " << item.at("file").get<std::string>() << ':' << item.at("line") << '\n';
        auto file = item.at("file").get<std::string>();
        bool repeated = shown.count({file, item.at("line").get<int>()});
        for (const auto &line : item.at("lines"))
        {
            if (repeated && line.at("number") != item.at("line")) { continue; }
            shown.emplace(file, line.at("number").get<int>());
            out << (line.at("number") == item.at("line") ? "> " : "  ")
                << line.at("number") << " | " << line.at("text").get<std::string>() << '\n';
        }
    }
    if (selected.contains("check"))
        out << "\nПроверка по предупреждению GCC\n" << selected.at("check").get<std::string>() << "\n";
    for (const auto &item : selected.at("skipped"))
        out << item.at("origin").get<std::string>() << " — " << item.at("reason").get<std::string>() << '\n';
    if (selected.contains("error")) { out << selected.at("error").get<std::string>() << '\n'; }
    if (!selected.contains("answer")) { return; }
    const auto &answer = selected.at("answer");
    out << "\nОбъяснение модели";
    for (const auto &id : answer.at("evidence_ids")) { out << " [" << id.get<std::string>() << "]"; }
    out << "\n" << answer.at("explanation").get<std::string>()
        << "\n\nКак исправить\n" << answer.at("suggestion").get<std::string>()
        << '\n';
    if (answer.at("missing_context") != "Нет")
        out << "\nУточнение — " << answer.at("missing_context").get<std::string>() << '\n';
    out << "\nПроверьте совет вручную и повторите сборку. Файлы не изменены.\n";
}


std::string render(const json &result, bool markdown)
{
    std::ostringstream out;
    out << "Групп диагностик: " << result.at("groups").size() << ". Позиции взяты из лога.\n";
    std::map<std::string, std::string> contexts;
    for (const auto &item : result.at("contexts"))
        contexts[item.at("id").get<std::string>()] = item.at("text").get<std::string>();
    for (const auto &group : result.at("groups"))
    {
        out << '\n' << group.at("id").get<std::string>() << ": ";
        print_message(out, group.at("primary"));
        if (result.contains("selection") && result.at("selection").at("group") != group.at("id"))
        {
            out << "  Подробнее с --group " << group.at("id").get<std::string>() << "\n";
            continue;
        }
        if (group.at("primary").at("kind") == "note") { out << "  Примечание без основной диагностики.\n"; }
        for (const auto &ref : group.at("context_ids"))
        {
            auto id = ref.get<std::string>();
            out << "  [" << id << "] " << contexts.at(id) << '\n';
            contexts.at(id).clear();
        }
        for (const auto &note : group.at("notes")) { print_message(out, note); }
    }
    if (result.contains("selection")) { print_selection(out, result.at("selection")); }
    const auto &unknown = result.at("unparsed");
    if (!unknown.empty())
    {
        out << "\nНе распознано строк: " << unknown.size() << ". Полный список в JSON.\n";
        for (size_t i = 0; i < unknown.size() && i < 10; ++i)
            out << "  лог:" << unknown[i].at("log_line") << ": " << unknown[i].at("text").get<std::string>() << '\n';
    }
    if (!markdown) { return out.str(); }
    // Отступ защищает Markdown от разметки внутри исходников и ответа модели.
    std::istringstream input(out.str());
    std::ostringstream md;
    md << "# Разбор диагностик GCC\n\n";
    std::string line;
    while (std::getline(input, line)) { md << "    " << line << '\n'; }
    return md.str();
}


void save(const json &result, const std::string &directory)
{
    namespace fs = std::filesystem;
    if (!fs::create_directories(directory))
        throw std::runtime_error("Каталог уже существует. Выберите новый путь для --out.");
    auto write = [&](const char *name, const std::string &content)
    {
        std::ofstream file;
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(fs::path(directory) / name);
        file << content;
        file.close();
    };
    write("report.json", result.dump(2) + "\n");
    write("report.md", render(result, true));
}
