#include "LogParser.hpp"
#include <algorithm>
#include <fstream>
#include <regex>
#include <stdexcept>
#include <unordered_map>

int LogParser::levelPriority(const std::string& level) {
    if (level == "DEBUG") return 0;
    if (level == "INFO") return 1;
    if (level == "WARN" || level == "WARNING") return 2;
    if (level == "ERROR") return 3;
    if (level == "FATAL" || level == "CRITICAL") return 4;
    return -1;
}

std::vector<LogEntry> LogParser::parseFile(const std::string& filepath, std::vector<std::string>& all_raw_lines) const {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        throw std::runtime_error("Не удалось открыть файл лога: " + filepath);
    }

    std::vector<LogEntry> entries;
    all_raw_lines.clear();
    // Ожидаемый формат строки: 2026-12-15 14:12:41 [ERROR] [DB] Connection refused
    std::regex line_re(R"(^(\d{4}-\d{2}-\d{2}\s+\d{2}:\d{2}:\d{2})\s+\[([A-Z]+)\]\s+\[([^\]]+)\]\s+(.*)$)");

    std::string line;
    int line_num = 0;
    while (std::getline(file, line)) {
        line_num++;
        all_raw_lines.push_back(line);
        std::smatch match;
        if (std::regex_match(line, match, line_re)) {
            LogEntry entry;
            entry.line_number = line_num;
            entry.timestamp = match[1].str();
            entry.level = match[2].str();
            entry.component = match[3].str();
            entry.message = match[4].str();
            entry.raw_line = line;
            entries.push_back(std::move(entry));
        }
    }
    return entries;
}

std::vector<ErrorGroup> LogParser::groupErrors(
    const std::vector<LogEntry>& entries,
    const std::string& min_level,
    const std::string& time_from,
    const std::string& time_to,
    int context_radius,
    int max_groups
) const {
    int min_prio = levelPriority(min_level);
    std::unordered_map<std::string, size_t> key_to_idx;
    std::vector<ErrorGroup> groups;

    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (levelPriority(e.level) < min_prio) continue;
        if (!time_from.empty() && e.timestamp < time_from) continue;
        if (!time_to.empty() && e.timestamp > time_to) continue;

        std::string key = e.level + "|" + e.component + "|" + e.message;
        auto it = key_to_idx.find(key);
        if (it == key_to_idx.end()) {
            ErrorGroup g;
            g.level = e.level;
            g.component = e.component;
            g.message = e.message;
            g.count = 1;
            g.first_line = e.line_number;
            g.first_timestamp = e.timestamp;
            g.last_timestamp = e.timestamp;

            size_t start = (i > static_cast<size_t>(context_radius)) ? i - context_radius : 0;
            size_t end = std::min(entries.size() - 1, i + static_cast<size_t>(context_radius));
            for (size_t j = start; j <= end; ++j) {
                g.context.push_back(entries[j]);
            }

            key_to_idx[key] = groups.size();
            groups.push_back(std::move(g));
        } else {
            groups[it->second].count++;
            groups[it->second].last_timestamp = e.timestamp;
        }
    }

    std::sort(groups.begin(), groups.end(), [](const ErrorGroup& a, const ErrorGroup& b) {
        int pa = levelPriority(a.level);
        int pb = levelPriority(b.level);
        if (pa != pb) return pa > pb;
        return a.first_line < b.first_line;
    });

    if (static_cast<int>(groups.size()) > max_groups) {
        groups.resize(max_groups);
    }
    return groups;
}
