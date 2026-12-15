#include "protocol.hpp"

#include <algorithm>
#include <charconv>
#include <istream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <nlohmann/json.hpp>

namespace {
using nlohmann::json;

std::string_view trim(std::string_view value) {
    auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

int positive_integer(const json& value) {
    if (!value.is_number_integer() || value < 1 || value > 2147483647) {
        throw std::runtime_error("Ожидался положительный целый номер");
    }
    return value.get<int>();
}

std::string required_text(const json& value) {
    auto result = value.get<std::string>();
    if (trim(result).empty()) {
        throw std::runtime_error("Текстовое поле должно быть заполнено");
    }
    return result;
}

std::string optional_text(const json& value) {
    return value.is_null() ? "не указано" : required_text(value);
}

std::string inline_text(std::string value) {
    std::replace(value.begin(), value.end(), '\n', ' ');
    std::replace(value.begin(), value.end(), '\r', ' ');
    constexpr std::string_view punctuation = "\\`*_{}[]<>!|&";
    std::string escaped;
    for (char c : value) {
        if (punctuation.find(c) != std::string_view::npos) {
            escaped += '\\';
        }
        escaped += c;
    }
    return escaped;
}
}

Transcript read_transcript(std::istream& input) {
    Transcript result;
    std::string line;
    int line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        std::string_view row = trim(line);
        if (row.empty()) {
            continue;
        }
        auto dot = row.find('.');
        auto colon = row.find(':');
        if (dot == row.npos || colon == row.npos || colon <= dot) {
            throw std::runtime_error("Неверный формат строки " + std::to_string(line_number));
        }
        int number = 0;
        auto [end, error] = std::from_chars(row.data(), row.data() + dot, number);
        auto speaker = trim(row.substr(dot + 1, colon - dot - 1));
        auto message = trim(row.substr(colon + 1));
        if (error != std::errc{} || end != row.data() + dot || number <= 0 ||
            speaker.empty() || message.empty()) {
            throw std::runtime_error("Неверный формат строки " + std::to_string(line_number));
        }
        if (!result.emplace(number, Turn{std::string(speaker), std::string(message)}).second) {
            throw std::runtime_error("Повтор номера реплики " + std::to_string(number));
        }
    }
    if (input.bad() || result.empty()) {
        throw std::runtime_error("Не удалось прочитать стенограмму с репликами");
    }
    return result;
}

std::string render_protocol(const Transcript& transcript, const json& draft) {
    const auto& records = draft.at("records");
    if (!records.is_array()) {
        throw std::runtime_error("Поле records должно быть массивом");
    }
    std::set<std::string> participants;
    for (const auto& [number, turn] : transcript) {
        participants.insert(turn.speaker);
    }
    std::map<int, const json*> by_id;
    for (const auto& record : records) {
        int id = positive_integer(record.at("id"));
        if (!by_id.emplace(id, &record).second) {
            throw std::runtime_error("Повтор номера записи " + std::to_string(id));
        }
    }

    std::map<std::string, std::ostringstream> sections;
    for (const auto& record : records) {
        auto type = required_text(record.at("type"));
        auto status = required_text(record.at("status"));
        auto id = positive_integer(record.at("id"));
        const auto& references = record.at("references");
        if (!references.is_array() || references.empty()) {
            throw std::runtime_error("У каждой записи должны быть ссылки на реплики");
        }
        if (type != "decision" && type != "task" && type != "question") {
            throw std::runtime_error("Неизвестный тип записи: " + type);
        }
        const auto& replacement = record.at("replaced_by");
        std::string status_label;
        if (status == "replaced" && type == "decision") {
            int target = positive_integer(replacement);
            auto it = by_id.find(target);
            if (target == id || it == by_id.end() || it->second->at("type") != "decision") {
                throw std::runtime_error("Замена должна ссылаться на другое решение");
            }
            status_label = "заменено решением № " + std::to_string(target);
        } else {
            if (!replacement.is_null()) {
                throw std::runtime_error("Ссылка на замену допустима только для заменённого решения");
            }
            if (type == "decision" && status == "cancelled") {
                status_label = "отменено";
            } else if (type == "decision" && status == "conflict") {
                status_label = "противоречие";
            } else if (status != "active") {
                throw std::runtime_error("Недопустимый статус записи: " + status);
            }
        }

        auto& section = sections[type];
        section << "- № " << id << ". " << inline_text(required_text(record.at("text")));
        if (!status_label.empty()) {
            section << " (" << status_label << ')';
        }
        if (type == "task") {
            const auto& assignee = record.at("assignee");
            if (!assignee.is_null() && !participants.contains(required_text(assignee))) {
                throw std::runtime_error("Исполнитель отсутствует в списке участников");
            }
            section << ". Исполнитель — " << inline_text(optional_text(assignee))
                    << ". Срок — " << inline_text(optional_text(record.at("due")));
        }
        std::set<int> seen;
        for (const auto& reference : references) {
            int number = positive_integer(reference);
            if (!transcript.contains(number) || !seen.insert(number).second) {
                throw std::runtime_error("Некорректная ссылка на реплику " + std::to_string(number));
            }
            section << " [реплика " << number << "](#turn-" << number << ')';
        }
        section << '\n';
    }

    for (const auto& [id, record] : by_id) {
        std::set<int> visited{id};
        auto current = record;
        while (current->at("status") == "replaced") {
            int target = positive_integer(current->at("replaced_by"));
            if (!visited.insert(target).second) {
                throw std::runtime_error("Обнаружен цикл замен решений");
            }
            current = by_id.at(target);
        }
    }

    std::ostringstream result;
    result << "# Протокол встречи\n\n"
           << "## Решения\n\n" << sections["decision"].str()
           << "\n## Задачи\n\n" << sections["task"].str()
           << "\n## Открытые вопросы\n\n" << sections["question"].str()
           << "\n## Исходные реплики\n\n";
    for (const auto& [number, turn] : transcript) {
        result << "<a id=\"turn-" << number << "\"></a>\n\n"
               << "**Реплика " << number << " · " << inline_text(turn.speaker) << "** "
               << inline_text(turn.text) << "\n\n";
    }
    return result.str();
}
