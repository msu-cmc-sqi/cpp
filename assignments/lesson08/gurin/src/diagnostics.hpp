#pragma once

#include <cstddef>
#include <string>
#include <vector>


struct Limits
{
    std::size_t max_log_bytes = 10 * 1024 * 1024;
    std::size_t max_line_bytes = 64 * 1024;
    std::size_t max_lines = 100000;
    std::size_t max_diagnostics = 2000;
    std::size_t max_context_lines = 128;
};

struct Location
{
    std::string file;
    int line = 0;
    int column = 0;
};

struct Diagnostic
{
    std::string id;
    std::string kind;
    std::string message;
    Location location;
    std::size_t log_line = 0;
};

struct Context
{
    std::string id;
    std::string text;
    Location location;
    std::size_t log_line = 0;
};

struct Group
{
    std::string id;
    Diagnostic primary;
    std::vector<Diagnostic> notes;
    std::vector<std::size_t> context_indices;
};

struct UnparsedLine
{
    std::size_t log_line;
    std::string text;
};

struct ParsedLog
{
    std::vector<Group> groups;
    std::vector<Context> contexts;
    std::vector<UnparsedLine> unparsed;
    std::vector<std::string> lines;
};

std::string read_log(const std::string &path, const Limits &limits);
ParsedLog parse_log(const std::string &text, const Limits &limits = {});
void check_utf8(const std::string &text);
