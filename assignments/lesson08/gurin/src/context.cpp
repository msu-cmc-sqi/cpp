#include "analysis.hpp"

#include <filesystem>
#include <fcntl.h>
#include <linux/openat2.h>
#include <map>
#include <set>
#include <sstream>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace fs = std::filesystem;

struct File
{
    int fd;
    ~File() { if (fd >= 0) { close(fd); } }
};

// Ядро проверяет границу каталога при самом открытии, в том числе для ссылок.
static std::string read_source(int root, const fs::path &relative)
{
    open_how how{};
    how.flags = O_RDONLY | O_NONBLOCK | O_CLOEXEC;
    how.resolve = RESOLVE_BENEATH | RESOLVE_NO_MAGICLINKS;
    File file{int(syscall(SYS_openat2, root, relative.c_str(), &how, sizeof(how)))};
    struct stat info{};
    if (file.fd < 0 || fstat(file.fd, &info) || !S_ISREG(info.st_mode))
    {
        throw std::runtime_error("Не удалось открыть обычный файл в корне проекта.");
    }
    std::string text;
    char buffer[8192];
    while (true)
    {
        auto n = read(file.fd, buffer, sizeof(buffer));
        if (n < 0) { throw std::runtime_error("Ошибка чтения исходника."); }
        if (!n) { break; }
        text.append(buffer, n);
        if (text.size() > 1024 * 1024) { throw std::runtime_error("Исходник больше 1 МиБ."); }
    }
    try { check_utf8(text); }
    catch (const std::runtime_error &) { throw std::runtime_error("Нужен исходник в UTF-8 без NUL."); }
    for (unsigned char c : text)
    {
        if ((c < 32 && c != '\r' && c != '\n' && c != '\t') || c == 127)
            throw std::runtime_error("Управляющий символ в исходнике.");
    }
    return text;
}


static json snippet(const std::string &text, int target)
{
    std::istringstream input(text);
    std::string line;
    json lines = json::array();
    int number = 0;
    while (std::getline(input, line))
    {
        ++number;
        if (number - target > 4) { break; }
        if (number - target < -4) { continue; }
        if (!line.empty() && line.back() == '\r') { line.pop_back(); }
        if (line.find('\r') != std::string::npos || line.size() > 2048)
            throw std::runtime_error("Недопустимый CR или строка длиннее 2048 байт.");
        lines.push_back({{"number", number}, {"text", line}});
    }
    if (number < target) { throw std::runtime_error("Строки нет в текущем файле."); }
    return lines;
}


json sources(const ParsedLog &log, const Group &group, const std::string &root,
             const std::string &build_dir)
{
    const auto base = fs::canonical(root);
    const auto cwd = build_dir.empty() ? base : fs::canonical(build_dir);
    if (!fs::is_directory(cwd)) { throw std::runtime_error("Неверный каталог сборки."); }
    File directory{open(base.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC)};
    if (directory.fd < 0) { throw std::runtime_error("Не удалось открыть каталог исходников."); }

    json result = {{"group", group.id}, {"snippets", json::array()}, {"skipped", json::array()}};
    std::map<fs::path, std::string> files;
    int attempts = 0;
    auto add = [&](const std::string &id, const Location &where, const std::string &message)
    {
        auto &items = result["snippets"];
        try
        {
            if (where.file.empty() || where.file.front() == '<')
                throw std::runtime_error("Нет позиции в исходнике.");
            if (items.size() >= 6) { throw std::runtime_error("Уже выбрано шесть фрагментов."); }
            std::error_code error;
            auto path = fs::canonical(cwd / where.file, error);
            if (error) { throw std::runtime_error("Файл не найден или недоступен."); }
            auto relative = path.lexically_relative(base);
            if (relative.empty() || *relative.begin() == "..")
                throw std::runtime_error("За пределами разрешённого каталога.");
            static const std::set<std::string> extensions = {
                ".c", ".cc", ".cpp", ".cxx", ".C", ".h", ".hh", ".hpp", ".hxx", ".ipp", ".tpp", ".inl"
            };
            if (!extensions.count(relative.extension().string()))
                throw std::runtime_error("Неизвестное расширение исходника.");
            if (!files.count(relative))
            {
                if (++attempts > 12) { throw std::runtime_error("Достигнут предел файлов."); }
                files.emplace(relative, read_source(directory.fd, relative));
            }
            items.push_back({{"id", "S" + std::to_string(items.size()+1)}, {"origin", id},
                             {"file", where.file}, {"line", where.line}, {"message", message},
                             {"lines", snippet(files.at(relative), where.line)}});
        }
        catch (const std::runtime_error &error)
        {
            result["skipped"].push_back({{"origin", id}, {"reason", error.what()}});
        }
    };
    add(group.primary.id, group.primary.location, group.primary.message);
    for (auto index : group.context_indices)
    {
        const auto &frame = log.contexts.at(index);
        if (frame.text.find("required from") != std::string::npos && !frame.location.file.empty())
            add(frame.id, frame.location, "required from");
    }
    for (const auto &note : group.notes) { add(note.id, note.location, note.message); }
    return result;
}
