#pragma once
#include <string>
#include <vector>

struct LogEntry {
    int line_number = 0;
    std::string timestamp;
    std::string level;
    std::string component;
    std::string message;
    std::string raw_line;
};

struct ErrorGroup {
    std::string level;
    std::string component;
    std::string message;
    int count = 0;
    int first_line = 0;
    std::string first_timestamp;
    std::string last_timestamp;
    std::vector<LogEntry> context;
};

class LogParser {
public:
    static int levelPriority(const std::string& level);
    std::vector<LogEntry> parseFile(const std::string& filepath, std::vector<std::string>& all_raw_lines) const;
    std::vector<ErrorGroup> groupErrors(
        const std::vector<LogEntry>& entries,
        const std::string& min_level,
        const std::string& time_from,
        const std::string& time_to,
        int context_radius,
        int max_groups
    ) const;
};
