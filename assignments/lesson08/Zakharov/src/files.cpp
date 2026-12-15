// Всё, что связано с входными файлами, представлением отчёта и его сохранением.
#include "files.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace blackbox {
// Эти функции служебные. Внешнему коду достаточно интерфейса из files.hpp.
namespace {

// fs — сокращение для std::filesystem. Далее fs::path означает тип пути.
namespace fs = std::filesystem;
using nlohmann::json;

// Общая проверка для лога и конфига. У каждого файла свой предел размера.
// path передаём по ссылке (&), чтобы не копировать. const запрещает менять его через эту ссылку.
// limit — максимальный размер в байтах. uintmax_t вмещает значения, возвращаемые file_size.
// Результат — уже открытый поток чтения, которым дальше владеет вызывающая функция.
std::ifstream open_input(const fs::path& path, std::uintmax_t limit) {
    // ! означает «нет». throw прерывает функцию, если путь не ведёт к обычному файлу.
    if (!fs::is_regular_file(path)) throw std::runtime_error("input file not found: " + path.u8string());
    // Размер проверяем до чтения. u8string() превращает путь в UTF-8 для сообщения об ошибке.
    if (fs::file_size(path) > limit) throw std::runtime_error("input file is too large: " + path.u8string());
    // Бинарный режим оставляет байты как есть. Обработку BOM и CRLF выполняет парсер.
    std::ifstream input(path, std::ios::binary);
    // Поток может быть в состоянии ошибки, например если у процесса нет доступа на чтение.
    if (!input) throw std::runtime_error("cannot open: " + path.u8string());
    // Возвращаем поток, а не содержимое файла. Поток закроется при уничтожении его владельца.
    return input;
}

// Извлекаем целое число в диапазоне от 1 до maximum.
int config_int(const json& config, const char* field, int maximum) {
    // field — имя настройки как C-строка. at ищет ключ и бросает исключение, если его нет.
    // auto выводит тип из результата at. const auto& даёт ссылку на существующее значение JSON.
    const auto& value = config.at(field);
    // JSON различает знаковые и беззнаковые числа. Сначала проверяем широкий тип, затем приводим к int.
    if (value.is_number_unsigned()) {
        // get<T>() извлекает значение в типе T. uint64_t хранит целые числа без знака.
        const auto number = value.get<std::uint64_t>();
        // && требует выполнения обоих условий. static_cast<int> безопасен после проверки предела.
        if (number > 0 && number <= static_cast<std::uint64_t>(maximum)) return static_cast<int>(number);
    } else if (value.is_number_integer()) {
        // int64_t умеет хранить отрицательные числа. В следующем условии они отсеиваются.
        const auto number = value.get<std::int64_t>();
        if (number > 0 && number <= maximum) return static_cast<int>(number);
    }
    // Сюда попадут дроби, строки, ноль и числа вне диапазона. to_string превращает предел в текст.
    throw std::runtime_error(std::string(field) + " must be an integer in 1.." + std::to_string(maximum));
}

// Служебные символы Markdown оставляем видимым текстом, добавляя обратный слеш.
std::string escape_markdown(const std::string& value) {
    std::string escaped;
    // Цикл «для каждого»: c по очереди получает один байт исходной строки.
    for (const char c : value) {
        if (std::string_view("\\`*_{}[]<>()#+-.!|&~").find(c) != std::string_view::npos) {
            // find возвращает npos, если байта нет в наборе. Иначе добавляем перед ним слеш.
            // В литерале C++ '\\' два записанных слеша обозначают один символ.
            escaped += '\\';
        }
        // Сам символ сохраняем в любом случае. += дописывает его в конец результата.
        escaped += c;
    }
    return escaped;
}

// Для адреса ссылки нужно URL-кодирование. Например, пробел в имени становится %20.
std::string encode_link(const std::string& path) {
    // Массив из 16 нужных цифр и завершающего нуля. Индекс 10 соответствует 'A'.
    const char hex[] = "0123456789ABCDEF";
    std::string encoded;
    // unsigned char воспринимает любой байт пути как число от 0 до 255.
    for (const unsigned char c : path) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '/' || c == '.' || c == '_' || c == '-') {
            // Обычные символы URL, включая / между папками, переносим как есть.
            encoded += static_cast<char>(c);
        } else {
            // Две шестнадцатеричные цифры кодируют один байт, в том числе байт UTF-8.
            encoded += '%';
            // Деление на 16 даёт старшую цифру, остаток % 16 — младшую. Для пробела это %20.
            encoded += hex[c / 16];
            encoded += hex[c % 16];
        }
    }
    return encoded;
}

}  // namespace

// Принимает путь к файлу. Возвращает ModelConfig с портом, псевдонимом и тайм-аутом.
ModelConfig load_config(const fs::path& path) {
    try {
        // Ожидаем небольшой объект из трёх настроек, без произвольных полей.
        auto input = open_input(path, 16384);
        // parse читает открытый поток и строит объект JSON. Сломанный синтаксис вызывает исключение.
        const auto config = json::parse(input);
        // || означает «или». После проверки формы доступ к каждому обязательному ключу идёт через at.
        if (!config.is_object() || config.size() != 3) {
            throw std::runtime_error("expected port, model and timeout_seconds");
        }
        // Псевдоним модели ограничен буквами ASCII, цифрами, точкой, дефисом и подчёркиванием.
        const auto model = config.at("model").get<std::string>();
        // find_first_not_of ищет первый символ вне разрешённого набора. npos означает, что таких нет.
        if (model.empty() || model.size() > 64 ||
            model.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") !=
                std::string::npos) {
            throw std::runtime_error("model must be a 1-64 character ASCII alias");
        }
        // Фигурные скобки инициализируют поля ModelConfig в порядке объявления.
        return {config_int(config, "port", 65535), model, config_int(config, "timeout_seconds", 120)};
    // catch перехватывает стандартные ошибки чтения, разбора и проверок из блока try.
    } catch (const std::exception& error) {
        // По приставке invalid config видно, что проблема возникла до анализа лога.
        throw std::runtime_error(std::string("invalid config: ") + error.what());
    }
}

// Принимает путь. Возвращает vector<Event>, то есть список разобранных записей в порядке файла.
std::vector<Event> load_log(const fs::path& path) {
    // Сначала проверяем предел в 4 МиБ, затем читаем записи по правилам log.cpp.
    auto input = open_input(path, 4 * 1024 * 1024);
    return parse_log(input);
}

// Принимает пути, настройки фильтра, выборку, ответ модели и длительность её вызова.
// Возвращает обычную строку с целым Markdown-отчётом. На диск пишет отдельная функция.
std::string render_report(const fs::path& input, const fs::path& output, const Filter& filter,
                          const Selection& selection,
                          const std::optional<Explanation>& explanation, long long model_ms) {
    // Ссылка открывается из каталога отчёта. Относительный путь считаем от этого каталога.
    const auto parent = fs::absolute(output).parent_path();
    // relative запишет сюда ошибку, если относительный путь получить нельзя.
    std::error_code error;
    const auto relative = fs::relative(fs::absolute(input), parent, error);
    // Условный оператор читается как «условие ? значение при успехе условия : значение иначе».
    // Здесь условие истинно при ошибке или пустом пути, поэтому тогда берём абсолютный путь.
    const std::string path = error || relative.empty()
        ? fs::absolute(input).generic_u8string() : relative.generic_u8string();
    const std::string url = encode_link(path);
    // Текст ссылки показывает путь и физический номер. Фрагмент #L ведёт к строке, если просмотрщик умеет.
    // link — локальная функция (лямбда). [&] даёт ей доступ по ссылке к path, url и другим локальным данным.
    const auto link = [&](int line) {
        const auto number = std::to_string(line);
        const std::string label = "[" + escape_markdown(path) + ":" + number + "]";
        // Для файлов на разных дисках Windows относительного пути нет. Оставляем путь текстом.
        return relative.empty() || error ? escape_markdown(path) + ":" + number
                                         : label + "(" + url + "#L" + number + ")";
    };

    // Шапка отчёта показывает, какие ограничения действовали и сколько данных прошло отбор.
    // Поток складывает текст в памяти. Через << можно подряд записывать строки и числа.
    std::ostringstream report;
    report << "# Application black box\n\n"
           << "- Input: " << escape_markdown(path) << "\n"
           << "- Minimum level: " << level_name(filter.min_level) << "\n"
           << "- Time bounds: " << (filter.from ? "from set" : "no lower bound")
           << ", " << (filter.to ? "to set" : "no upper bound") << "\n"
           << "- Matching events: " << selection.matched << "\n"
           << "- Selected groups: " << selection.events.size() << "\n\n";

    // anchor — optional<Event>. В условии !anchor означает, что внутри нет Event.
    if (!selection.anchor) {
        // Сценарий без инцидента заканчивается здесь. Пояснение от модели не требуется.
        report << "**Status: no incident.** No WARN or ERROR after filtering.\n";
        return report.str();
    }
    if (!explanation) throw std::logic_error("incident report has no explanation");
    // После проверки наличия события -> обращается к его полям внутри optional.
    report << "**Incident:** " << link(selection.anchor->line) << " — "
           << escape_markdown(selection.anchor->message) << "\n\n";
    // Статус берём из результата отбора C++. Текст модели не определяет, указана ли причина в логе.
    if (selection.explicit_cause) {
        // Пропускаем первые семь символов CAUSE: вместе с пробелом перед пояснением.
        report << "**Status: cause stated by the log.** "
               << escape_markdown(selection.explicit_cause->message.substr(7)) << " ("
               << link(selection.explicit_cause->line) << ").\n\n";
    } else {
        report << "**Status: hypothesis only.** No explicit cause recorded in the selected window.\n\n";
    }
    // Показываем интерпретацию отдельно от записей лога и от статуса причины.
    report << "## Model interpretation\n\n"
           << escape_markdown(explanation->summary) << "\n\n"
           << "**First check:** " << escape_markdown(explanation->first_check) << "\n\n"
           << "**Evidence cited by the model:**";
    // Модель вернула только номера. Каждую ссылку с путём строим здесь в C++.
    for (const int line : explanation->lines) report << " " << link(line);
    report << "\n\nModel request: " << model_ms << " ms.\n\n"
           << "## Selected timeline (UTC)\n\n";
    // Одна строка отчёта на группу. Сохраняем число повторов и ссылку на представителя.
    for (const auto& selected : selection.events) {
        // Берём представителя группы по ссылке. selected.count хранит число повторов.
        const auto& event = selected.event;
        report << "- " << event.timestamp << " " << level_name(event.level) << " "
               << escape_markdown(event.component) << " — " << escape_markdown(event.message)
               << " (x" << selected.count << "; " << link(event.line) << ")\n";
    }
    // str() выдаёт накопленный в потоке текст как std::string.
    return report.str();
}

// Получает целевой путь и готовый текст. void означает, что функция ничего не возвращает.
// При ошибке она бросает исключение. При успехе отчёт появляется по пути output.
void save_report(const fs::path& output, const std::string& report) {
    // Проверяем имя ещё раз в самом модуле сохранения на случай вызова вне CLI.
    if (output.extension() != ".md") throw std::runtime_error("output must end with .md");
    // symlink_status проверяет сам объект по этому имени, в том числе символическую ссылку.
    if (fs::exists(fs::symlink_status(output))) throw std::runtime_error("output already exists");
    // Временная папка рядом с целью позволяет записать весь файл до публикации.
    auto temporary = output;
    temporary += ".tmp";
    // create_directory возвращает false, если такая папка уже есть. Чужую папку не переиспользуем.
    if (!fs::create_directory(temporary)) throw std::runtime_error("temporary output directory exists");
    // Для fs::path оператор / присоединяет имя файла к пути, как разделитель каталога.
    const auto data = temporary / "report.md";
    try {
        // ofstream — поток записи в файл. file << report переносит в него весь текст.
        std::ofstream file(data, std::ios::binary);
        file << report;
        file.close();
        // Закрытие сбрасывает оставшиеся данные. Ошибка записи останавливает публикацию.
        if (!file) throw std::runtime_error("cannot write report");
        // Жёсткая ссылка даёт готовому файлу второе имя. Если цель уже есть, операция завершится ошибкой.
        fs::create_hard_link(data, output);
    // Многоточие ловит любую ошибку записи или публикации, даже если её тип неизвестен.
    } catch (...) {
        // При сбое убираем временные данные. Ошибка уборки не должна скрыть исходную ошибку.
        std::error_code ignored;
        fs::remove(data, ignored);
        fs::remove(temporary, ignored);
        // throw без аргумента передаёт исходное исключение дальше, до обработчика CLI.
        throw;
    }
    // После публикации убираем временное имя. Опубликованный отчёт остаётся доступен.
    std::error_code ignored;
    fs::remove(data, ignored);
    fs::remove(temporary, ignored);
}

}  // namespace blackbox
