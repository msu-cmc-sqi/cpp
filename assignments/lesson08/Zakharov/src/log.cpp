// Здесь разбираем текст лога и выбираем контекст. Сетевых вызовов в этом модуле нет.
#include "log.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <stdexcept>
#include <tuple>

#include <nlohmann/json.hpp>

namespace blackbox {
// Константы и вспомогательные функции доступны только в этом .cpp.
namespace {

// События того же компонента ищем в пределах двух минут от якоря.
// constexpr даёт константу со значением, известным при компиляции.
constexpr int time_window_seconds = 120;
// В запрос к модели и в хронологию отчёта попадает до десяти групп.
constexpr std::size_t context_limit = 10;

// Годы, кратные 100, високосные только при делимости на 400.
// Получаем номер года. Возвращаем bool: true для високосного и false для остальных.
bool leap_year(int year) {
    // % — остаток от деления. Например, 2000 делится на 400, а 1900 — только на 100.
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

// Читаем число из поля фиксированной длины, например месяц из двух цифр.
// start — индекс первого символа с нуля, length — количество цифр. Результат имеет тип int.
int digits_at(const std::string& text, std::size_t start, std::size_t length) {
    int value = 0;
    // Перебираем индексы от start до start + length - 1. Длину входа уже проверил parse_time.
    for (auto i = start; i < start + length; ++i) {
        if (text[i] < '0' || text[i] > '9') {
            throw std::runtime_error("invalid digits in timestamp");
        }
        // Сдвигаем уже прочитанное число на разряд и прибавляем новую цифру.
        // У символов цифр соседние коды: '7' - '0' даёт число 7. Так '1', затем '2' дают 12.
        value = 10 * value + (text[i] - '0');
    }
    return value;
}

// Время не входит в ключ. Одинаковые сообщения могут появиться в разные секунды.
using GroupKey = std::tuple<Level, std::string, std::string>;

// tuple хранит несколько значений в одном ключе. По нему map различает группы.
GroupKey key(const Event& event) {
    // В фигурных скобках перечисляем три части ключа в порядке его типов.
    return {event.level, event.component, event.message};
}

}  // namespace

// В логах и в аргументах CLI принимаются одни и те же четыре уровня.
Level parse_level(const std::string& text) {
    // == сравнивает содержимое строки с литералом. Успешная ветка сразу завершает функцию.
    if (text == "DEBUG") return Level::debug;
    if (text == "INFO") return Level::info;
    if (text == "WARN") return Level::warn;
    if (text == "ERROR") return Level::error;
    throw std::runtime_error("expected level DEBUG, INFO, WARN or ERROR");
}

// Печатаем уровень так же, как он был записан в логе.
const char* level_name(Level level) {
    // switch выбирает ветку case по текущему значению перечисления Level.
    switch (level) {
        case Level::debug: return "DEBUG";
        case Level::info: return "INFO";
        case Level::warn: return "WARN";
        case Level::error: return "ERROR";
    }
    // До этой строки можно дойти только с неожиданным для программы значением Level.
    throw std::logic_error("unknown level");
}

// Принимаем одну UTC-метку. Выдаём число секунд от 1 января 1 года или ошибку формата.
std::int64_t parse_time(const std::string& text) {
    // Сначала проверяем длину и разделители. После этого можно читать по индексам.
    if (text.size() != 20 || text[4] != '-' || text[7] != '-' ||
        text[10] != 'T' || text[13] != ':' || text[16] != ':' || text[19] != 'Z') {
        throw std::runtime_error("expected timestamp YYYY-MM-DDTHH:MM:SSZ");
    }
    // Например, year берём из первых четырёх символов, month — из двух после первого дефиса.
    const int year = digits_at(text, 0, 4);
    const int month = digits_at(text, 5, 2);
    const int day = digits_at(text, 8, 2);
    const int hour = digits_at(text, 11, 2);
    const int minute = digits_at(text, 14, 2);
    const int second = digits_at(text, 17, 2);
    // Длительность февраля зависит от года. Остальные месяцы имеют фиксированную длину.
    // static_cast<int> превращает false/true в 0/1. К февралю прибавляется день только в високосный год.
    const int month_days[]{31, 28 + static_cast<int>(leap_year(year)), 31, 30, 31, 30,
                           31, 31, 30, 31, 30, 31};
    // Месяц проверяется раньше обращения к массиву. При неверном месяце || пропускает индекс.
    if (year < 1 || month < 1 || month > 12 || day < 1 ||
        day > month_days[month - 1] || hour > 23 || minute > 59 || second > 59) {
        throw std::runtime_error("timestamp is outside the calendar");
    }
    // Полные годы по 365 дней плюс високосные дни. Затем добавляем месяцы и дни этого года.
    const std::int64_t y = year - 1;
    // Деление целых отбрасывает дробь. day - 1 нужен, чтобы первый день месяца давал смещение 0.
    std::int64_t days = 365 * y + y / 4 - y / 100 + y / 400 + day - 1;
    // Январь стоит под индексом 0. Суммируем только месяцы, которые уже прошли к этой дате.
    for (int i = 0; i < month - 1; ++i) days += month_days[i];
    // Целое число секунд удобно вычитать даже для событий по разные стороны полуночи.
    // Приводим всё к секундам: в сутках 86400, в часе 3600, в минуте 60.
    return days * 86400 + hour * 3600 + minute * 60 + second;
}

// Вход — читаемый поток. Возвращаем список событий. У ошибки разбора будет номер строки.
std::vector<Event> parse_log(std::istream& input) {
    std::vector<Event> events;
    std::string row;
    int line = 0;
    // getline записывает очередную строку в row. while повторяет чтение, пока оно успешно.
    while (std::getline(input, row)) {
        // Считаем физические строки до пропуска пустых, чтобы ссылки вели в исходный файл.
        ++line;
        if (line > 20000) throw std::runtime_error("log exceeds 20000 lines");
        // Некоторые редакторы добавляют BOM в начало UTF-8 файла, а Windows использует CRLF.
        // compare возвращает 0 при совпадении. erase(0, 3) удаляет три байта BOM с начала строки.
        if (line == 1 && row.compare(0, 3, "\xEF\xBB\xBF") == 0) row.erase(0, 3);
        // getline снимает символ новой строки. Если перед ним остался '\r', удаляем его из конца.
        if (!row.empty() && row.back() == '\r') row.pop_back();
        // npos означает «не найдено». continue сразу переходит к следующей строке лога.
        if (row.find_first_not_of(" \t") == std::string::npos) continue;

        try {
            // Служебные байты в середине строки считаем ошибкой формата. Табуляцию допускаем.
            for (const unsigned char c : row) {
                if (c < 32 && c != '\t') throw std::runtime_error("unexpected control byte");
            }
            // dump() проверяет UTF-8. Пробную сериализацию отбрасываем, она нужна для проверки.
            // (void) явно отбрасывает результат сериализации. Важно, выбросит ли она ошибку.
            (void)nlohmann::json(row).dump();
            // Оборачиваем строку в поток, чтобы читать отдельные слова оператором >>.
            std::istringstream fields(row);
            // {} создаёт пустую запись с начальными значениями, затем заполняем её поля.
            Event event{};
            std::string level;
            // Каждое >> читает одно поле до пробела. Если какое-либо поле отсутствует, поток сообщит о сбое.
            if (!(fields >> event.timestamp >> level >> event.component)) {
                throw std::runtime_error("expected timestamp, level, component and message");
            }
            // Первые три поля разделены пробелами. Остаток читаем целиком как сообщение.
            // std::ws убирает пробелы перед сообщением. getline оставляет внутренние пробелы текста.
            std::getline(fields >> std::ws, event.message);
            if (event.component.size() > 32 ||
                event.component.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") !=
                    std::string::npos) {
                throw std::runtime_error("invalid component (use 1-32 ASCII identifier characters)");
            }
            // Последний значимый байт определяет длину сообщения без пробелов в конце.
            const auto last = event.message.find_last_not_of(" \t");
            if (last == std::string::npos || last >= 320) {
                throw std::runtime_error("message must contain 1-320 UTF-8 bytes");
            }
            // erase с одним индексом обрезает строку от этой позиции до конца.
            event.message.erase(last + 1);
            // В Event оставляем исходное время для печати и секунды для сортировки.
            event.level = parse_level(level);
            event.seconds = parse_time(event.timestamp);
            event.line = line;
            // В список попадают только записи, у которых все поля успешно проверены.
            events.push_back(event);
        } catch (const std::exception& error) {
            // Добавляем номер строки к любой ошибке разбора, чтобы её можно было найти в файле.
            throw std::runtime_error("log line " + std::to_string(line) + ": " + error.what());
        }
    }
    // Отличаем сбой чтения от нормального конца файла.
    if (input.bad()) throw std::runtime_error("cannot read log");
    if (events.empty()) throw std::runtime_error("log has no events");
    return events;
}

// Принимаем готовые события и ограничения пользователя. Возвращаем якорь, причину и группы.
Selection select_events(const std::vector<Event>& events, const Filter& filter) {
    // Сначала отбрасываем записи вне условий. Счётчик группы учитывает только прошедшие фильтр.
    std::vector<Event> matched;
    // map связывает ключ группы со счётчиком одинаковых событий.
    std::map<GroupKey, int> counts;
    for (const auto& event : events) {
        if (event.level < filter.min_level) continue;
        // optional сначала проверяется на наличие. * извлекает секунды только при заданной границе.
        // Сравнения строгие (< и >), поэтому события ровно на границе остаются.
        if (filter.from && event.seconds < *filter.from) continue;
        if (filter.to && event.seconds > *filter.to) continue;
        matched.push_back(event);
        // Если ключ встретился впервые, [] создаёт счётчик 0. ++ сразу делает его равным 1.
        ++counts[key(event)];
    }
    // Для одинакового времени порядок определяет номер строки. Входной лог может быть не отсортирован.
    // Лямбда — функция прямо внутри другой функции. Пустые [] означают, что ей не нужны внешние переменные.
    const auto earlier = [](const Event& a, const Event& b) {
        // tie собирает поля в кортеж. Сначала сравнивается время, при совпадении — номер строки.
        return std::tie(a.seconds, a.line) < std::tie(b.seconds, b.line);
    };
    // begin() и end() задают диапазон списка. earlier подсказывает sort, кто должен идти раньше.
    std::sort(matched.begin(), matched.end(), earlier);
    Selection result;
    result.matched = matched.size();

    // Якорь — последняя ERROR. Если ошибок нет, берём последнюю WARN.
    // Более позднее предупреждение не вытесняет уже найденную ошибку.
    for (const auto& event : matched) {
        if (event.level < Level::warn) continue;
        // Идём от ранних записей к поздним. При одинаковом уровне заменяем якорь на более поздний.
        if (!result.anchor || event.level >= result.anchor->level) result.anchor = event;
    }
    // В INFO и DEBUG нет инцидента для модели. Число найденных записей всё равно сохраняем.
    if (!result.anchor) return result;
    // После проверки наличия можно достать Event из optional. & оставляет ссылку на него.
    const auto& anchor = *result.anchor;
    // Проверяем сам якорь, затем ближайшую предыдущую ERROR того же компонента.
    // При совпадающем времени номер строки помогает исключить запись после якоря.
    // it — итератор. rbegin/rend задают обратный проход. ++it двигает его к более ранней записи.
    // it->field читает поле текущей записи, а *it даёт всю запись.
    for (auto it = matched.rbegin(); it != matched.rend(); ++it) {
        // break заканчивает цикл. Всё, что лежит дальше в обратном проходе, ещё старше.
        if (it->seconds < anchor.seconds - time_window_seconds) break;
        if (earlier(anchor, *it) || it->component != anchor.component ||
            it->level != Level::error) continue;

        // Проверяем первые семь символов, включая пробел. После маркера должен быть текст причины.
        if (it->message.compare(0, 7, "CAUSE: ") == 0 && it->message.size() > 7) {
            result.explicit_cause = *it;
            break;
        }
        // Сам якорь может описывать симптом. Более ранняя ERROR уже отделяет другой сбой.
        if (it->line != anchor.line) break;
    }

    // Представителем группы становится первая запись, которую добавили в выборку.
    // Счётчик при этом относится ко всей группе в отфильтрованном логе.
    // [&] захватывает result и counts по ссылке. Эта лямбда дописывает группу прямо в result.
    auto add_group = [&](const Event& event) {
        const auto group = key(event);
        for (const auto& selected : result.events) {
            // return выходит из лямбды add_group. Весь алгоритм отбора при этом продолжает работу.
            if (key(selected.event) == group) return;
        }
        // В SelectedEvent записываем представителя и полный счётчик группы после фильтра.
        result.events.push_back({event, counts.at(group)});
    };
    // Резервируем место для якоря и явной причины до добавления остальных событий.
    add_group(anchor);
    if (result.explicit_cause) add_group(*result.explicit_cause);

    // Для своего компонента подходят события в окне ±120 секунд.
    // От других компонентов берём только WARN и ERROR в пределах ±10 секунд.
    std::vector<Event> candidates;
    for (const auto& event : matched) {
        // delta отрицательна для события до якоря и положительна после него.
        const auto delta = event.seconds - anchor.seconds;
        if (delta < -time_window_seconds || delta > time_window_seconds) continue;
        if (event.component == anchor.component ||
            (event.level >= Level::warn && delta >= -10 && delta <= 10)) {
            candidates.push_back(event);
        }
    }
    // Вычисляем неотрицательное расстояние через условный оператор. Сторона от якоря здесь не важна.
    const auto distance = [&](const Event& event) {
        return event.seconds > anchor.seconds ? event.seconds - anchor.seconds
                                              : anchor.seconds - event.seconds;
    };
    // Сначала важность, затем близость к якорю. При равенстве сравниваем время и строку.
    std::sort(candidates.begin(), candidates.end(), [&](const Event& a, const Event& b) {
        if (a.level != b.level) return a.level > b.level;
        if (distance(a) != distance(b)) return distance(a) < distance(b);
        return earlier(a, b);
    });
    for (const auto& event : candidates) {
        // Ограничиваем число уже добавленных групп. Повторный кандидат сам по себе места не занимает.
        if (result.events.size() == context_limit) break;
        add_group(event);
    }
    // Приоритет нужен для отбора. В готовом отчёте восстанавливаем порядок времени.
    std::sort(result.events.begin(), result.events.end(),
              [&](const SelectedEvent& a, const SelectedEvent& b) {
                  return earlier(a.event, b.event);
              });
    return result;
}

}  // namespace blackbox
