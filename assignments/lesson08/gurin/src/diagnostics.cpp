#include "diagnostics.hpp"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string_view>


static std::string_view trim(std::string_view text)
{
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) { return {}; }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}


static bool digits(std::string_view text)
{
    return !text.empty() && text.find_first_not_of("0123456789") == std::string_view::npos;
}


static bool number(std::string_view text, int &value, bool allow_zero = false)
{
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() && (value > 0 || (allow_zero && value == 0));
}


static bool location(std::string_view text, Location &result)
{
    text = trim(text);
    const auto last = text.rfind(':');
    if (last == std::string_view::npos || last == 0) { return false; }
    int tail = 0;
    const auto previous = text.rfind(':', last - 1);
    if (previous != std::string_view::npos && digits(text.substr(previous + 1, last - previous - 1)))
    {
        int line = 0;
        if (previous == 0 || !number(text.substr(previous + 1, last - previous - 1), line) ||
            !number(text.substr(last + 1), tail, true)) { return false; }
        result = {std::string(text.substr(0, previous)), line, tail};
    }
    else
    {
        if (!number(text.substr(last + 1), tail)) { return false; }
        result = {std::string(text.substr(0, last)), tail, 0};
    }
    return true;
}


static bool driver(std::string_view text)
{
    const auto slash = text.rfind('/');
    if (slash != std::string_view::npos) { text.remove_prefix(slash + 1); }
    for (const std::string_view name : {"g++", "gcc", "c++", "cc1plus", "cc1"})
    {
        if (text == name) { return true; }
        if (text.size() > name.size() + 1 && text.substr(0, name.size() + 1) == std::string(name) + "-")
        {
            if (text.substr(name.size() + 1).find_first_not_of("0123456789.") == std::string_view::npos) { return true; }
        }
    }
    return false;
}


static bool diagnostic(const std::string &line, Diagnostic &result)
{
    for (const std::string kind : {"fatal error", "error", "warning", "note"})
    {
        const std::string separator = ": " + kind + ": ";
        std::size_t begin = 0;
        while (true)
        {
            const auto at = line.find(separator, begin);
            if (at == std::string::npos) { break; }
            Location position;
            const std::string_view prefix(line.data(), at);
            if (at + separator.size() < line.size() && (location(prefix, position) || driver(prefix)))
            {
                result.kind = kind;
                result.message = line.substr(at + separator.size());
                result.location = position;
                return true;
            }
            begin = at + separator.size();
        }
    }
    return false;
}


static bool context(const std::string &line, Location &position)
{
    std::string_view text = trim(line);
    for (const std::string_view prefix : {"In file included from ", "from "})
    {
        if (text.substr(0, prefix.size()) == prefix)
        {
            text.remove_prefix(prefix.size());
            if (!text.empty() && (text.back() == ':' || text.back() == ',')) { text.remove_suffix(1); }
            location(text, position);
            return true;
        }
    }
    for (const std::string_view prefix : {": In function ", ": In member function ", ": In static member function ", ": In constructor ",
                                         ": In destructor ", ": In lambda function", ": In instantiation of ",
                                         ": In substitution of ", ": At global scope:"})
    {
        if (text.find(prefix) != std::string_view::npos) { return true; }
    }
    std::size_t begin = 0;
    while (true)
    {
        const auto at = text.find(": ", begin);
        if (at == std::string_view::npos) { return false; }
        const auto message = trim(text.substr(at + 2));
        if ((message.substr(0, 13) == "required from" || message.substr(0, 25) == "recursively required from") &&
            location(text.substr(0, at), position)) { return true; }
        begin = at + 2;
    }
}


static bool decoration(std::string_view line)
{
    line = trim(line);
    if (line.empty() || line == "compilation terminated.") { return true; }
    if (line[0] == '|') { return true; }
    const auto end = line.find_first_not_of("0123456789");
    return end != 0 && end != std::string_view::npos && trim(line.substr(end)).substr(0, 1) == "|";
}


static std::string plain(const std::string &line)
{
    std::string result;
    for (std::size_t i = 0; i < line.size();)
    {
        const auto byte = static_cast<unsigned char>(line[i]);
        if (byte == 27 && i + 1 < line.size() && line[i + 1] == '[')
        {
            i += 2;
            bool closed = false;
            while (i < line.size())
            {
                const auto end = static_cast<unsigned char>(line[i++]);
                if (end >= 0x40 && end <= 0x7e) { closed = true; break; }
            }
            if (!closed) { throw std::runtime_error("Оборванная ANSI-последовательность в логе."); }
        }
        else if (byte == 27 && i + 1 < line.size() && line[i + 1] == ']')
        {
            i += 2;
            bool closed = false;
            while (i < line.size())
            {
                if (line[i] == '\a') { i++; closed = true; break; }
                if (line[i] == '\x1b' && i + 1 < line.size() && line[i + 1] == '\\') { i += 2; closed = true; break; }
                i++;
            }
            if (!closed) { throw std::runtime_error("Оборванная OSC-последовательность в логе."); }
        }
        else
        {
            if (byte == 27) { throw std::runtime_error("Неподдерживаемая escape-последовательность в логе."); }
            if (byte >= 32 || byte == '\t') { result += line[i]; }
            i++;
        }
    }
    return result;
}


void check_utf8(const std::string &text)
{
    for (std::size_t i = 0; i < text.size();)
    {
        unsigned value = static_cast<unsigned char>(text[i++]);
        if (value == 0) { throw std::runtime_error("В логе есть нулевые байты; нужен текст UTF-8."); }
        if (value < 128) { continue; }
        unsigned count = 0;
        unsigned minimum = 0;
        if (value >= 0xc2 && value <= 0xdf) { count = 1; minimum = 0x80; value &= 0x1f; }
        else if (value >= 0xe0 && value <= 0xef) { count = 2; minimum = 0x800; value &= 0x0f; }
        else if (value >= 0xf0 && value <= 0xf4) { count = 3; minimum = 0x10000; value &= 0x07; }
        else { throw std::runtime_error("Лог должен быть в UTF-8."); }
        if (text.size() - i < count) { throw std::runtime_error("Оборванный символ UTF-8 в логе."); }
        for (unsigned j = 0; j < count; j++)
        {
            const auto next = static_cast<unsigned char>(text[i++]);
            if ((next & 0xc0) != 0x80) { throw std::runtime_error("Лог должен быть в UTF-8."); }
            value = (value << 6) | (next & 0x3f);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
        {
            throw std::runtime_error("Недопустимый символ UTF-8 в логе.");
        }
    }
}


std::string read_log(const std::string &path, const Limits &limits)
{
    if (!std::filesystem::is_regular_file(path)) { throw std::runtime_error("Нет обычного файла лога: " + path); }
    std::ifstream input(path, std::ios::binary);
    if (!input) { throw std::runtime_error("Не удалось открыть лог: " + path); }
    std::string text;
    char buffer[8192];
    while (input.read(buffer, sizeof(buffer)) || input.gcount() > 0)
    {
        const auto count = static_cast<std::size_t>(input.gcount());
        if (text.size() > limits.max_log_bytes || count > limits.max_log_bytes - text.size())
        {
            throw std::runtime_error("Лог превышает max_log_bytes.");
        }
        text.append(buffer, count);
    }
    if (input.bad()) { throw std::runtime_error("Ошибка чтения лога: " + path); }
    return text;
}


ParsedLog parse_log(const std::string &text, const Limits &limits)
{
    if (text.size() > limits.max_log_bytes) { throw std::runtime_error("Лог превышает max_log_bytes."); }
    check_utf8(text);
    ParsedLog result;
    std::vector<std::size_t> pending;
    std::vector<std::size_t> active;
    bool attach_note = false;
    std::size_t count = 0;
    std::istringstream input(text);
    std::string line;
    auto flush_pending = [&]
    {
        for (const auto index : pending)
        {
            const auto &item = result.contexts[index];
            result.unparsed.push_back({item.log_line, item.text});
        }
        pending.clear();
    };
    while (std::getline(input, line))
    {
        if (result.lines.size() >= limits.max_lines) { throw std::runtime_error("Слишком много строк в логе."); }
        if (line.size() > limits.max_line_bytes) { throw std::runtime_error("Строка лога превышает max_line_bytes."); }
        if (result.lines.empty() && line.compare(0, 3, "\xef\xbb\xbf") == 0) { line.erase(0, 3); }
        line = plain(line);
        result.lines.push_back(line);
        const auto number = result.lines.size();
        if (trim(line).empty()) { continue; }
        if (decoration(line))
        {
            if (result.groups.empty() || !pending.empty())
            {
                flush_pending();
                active.clear();
                attach_note = false;
                result.unparsed.push_back({number, line});
            }
            continue;
        }
        Diagnostic item;
        if (diagnostic(line, item))
        {
            if (++count > limits.max_diagnostics) { throw std::runtime_error("Слишком много диагностик в логе."); }
            item.id = "D" + std::to_string(count);
            item.log_line = number;
            if (item.kind == "note" && attach_note)
            {
                auto &group = result.groups.back();
                if (group.context_indices.size() + pending.size() > limits.max_context_lines)
                {
                    throw std::runtime_error("Слишком длинный контекст диагностики.");
                }
                group.notes.push_back(item);
                group.context_indices.insert(group.context_indices.end(), pending.begin(), pending.end());
            }
            else
            {
                if (!pending.empty()) { active = pending; }
                else if (!result.groups.empty() && result.groups.back().primary.location.file != item.location.file)
                {
                    active.clear();
                }
                Group group;
                group.id = "G" + std::to_string(result.groups.size() + 1);
                group.primary = item;
                group.context_indices = active;
                result.groups.push_back(group);
                attach_note = item.kind != "note";
            }
            pending.clear();
        }
        else
        {
            Location position;
            if (context(line, position))
            {
                if (pending.size() >= limits.max_context_lines) { throw std::runtime_error("Слишком длинный контекст диагностики."); }
                const auto index = result.contexts.size();
                result.contexts.push_back({"C" + std::to_string(index + 1), line, position, number});
                pending.push_back(index);
            }
            else
            {
                flush_pending();
                active.clear();
                attach_note = false;
                result.unparsed.push_back({number, line});
            }
        }
    }
    flush_pending();
    std::sort(result.unparsed.begin(), result.unparsed.end(), [](const auto &a, const auto &b)
    {
        return a.log_line < b.log_line;
    });
    return result;
}
