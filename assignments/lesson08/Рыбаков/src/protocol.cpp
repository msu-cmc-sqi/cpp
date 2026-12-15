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

namespace {
RecordType read_type(const json& value) {
    if (value == "decision") return RecordType::decision;
    if (value == "task") return RecordType::task;
    if (value == "question") return RecordType::question;
    throw std::runtime_error("Неизвестный тип записи");
}

Status read_status(const json& value) {
    if (value == "active") return Status::active;
    if (value == "replaced") return Status::replaced;
    if (value == "cancelled") return Status::cancelled;
    if (value == "conflict") return Status::conflict;
    throw std::runtime_error("Неизвестный статус записи");
}

int read_reference(const Transcript& transcript, const json& value) {
    int number = positive_integer(value);
    if (!transcript.contains(number)) {
        throw std::runtime_error("Некорректная ссылка на реплику " + std::to_string(number));
    }
    return number;
}

std::optional<int> field_reference(const Transcript& transcript, const json& raw,
                                  const char* field, bool applicable) {
    if (!raw.contains(field) || raw.at(field).is_null()) {
        return std::nullopt;
    }
    if (!applicable) {
        throw std::runtime_error(std::string("Ссылка без соответствующего значения: ") + field);
    }
    return read_reference(transcript, raw.at(field));
}

Record read_record(const Transcript& transcript, const std::set<std::string>& participants,
                   int id, const json& raw) {
    Record record{};
    record.id = id;
    record.type = read_type(raw.at("type"));
    record.status = read_status(raw.at("status"));
    record.text = required_text(raw.at("text"));
    if (record.status != Status::active && record.type != RecordType::decision) {
        throw std::runtime_error("Статус изменения допустим только для решения");
    }
    const auto& replacement = raw.at("replaced_by");
    if (record.status == Status::replaced) {
        if (replacement.is_null()) {
            throw std::runtime_error("Для заменённого решения укажите номер нового решения");
        }
        record.replaced_by = positive_integer(replacement);
    } else if (!replacement.is_null()) {
        throw std::runtime_error("Ссылка на замену допустима только для заменённого решения");
    }
    const auto& references = raw.at("references");
    if (!references.is_array() || references.empty()) {
        throw std::runtime_error("У каждой записи должны быть ссылки на реплики");
    }
    std::set<int> seen;
    for (const auto& reference : references) {
        int number = read_reference(transcript, reference);
        if (!seen.insert(number).second) {
            throw std::runtime_error("Повтор ссылки на реплику " + std::to_string(number));
        }
        record.references.push_back(number);
    }
    if (record.type == RecordType::task) {
        if (!raw.at("assignee").is_null()) {
            record.assignee = required_text(raw.at("assignee"));
            if (!participants.contains(*record.assignee)) {
                throw std::runtime_error("Исполнитель отсутствует в списке участников");
            }
        }
        if (!raw.at("due").is_null()) {
            record.due = required_text(raw.at("due"));
        }
    }
    record.assignee_reference = field_reference(transcript, raw, "assignee_reference", record.assignee.has_value());
    record.due_reference = field_reference(transcript, raw, "due_reference", record.due.has_value());
    record.status_reference = field_reference(transcript, raw, "status_reference", record.status != Status::active);
    return record;
}

std::string status_label(const Record& record) {
    switch (record.status) {
        case Status::active: return {};
        case Status::replaced: return "заменено решением № " + std::to_string(record.replaced_by.value());
        case Status::cancelled: return "отменено";
        case Status::conflict: return "противоречие";
    }
    throw std::logic_error("Неизвестный статус");
}

void markdown_reference(std::ostream& out, int number) {
    out << " [реплика " << number << "](#turn-" << number << ')';
}

void markdown_evidence(std::ostream& out, std::optional<int> reference) {
    if (reference) {
        markdown_reference(out, *reference);
    } else {
        out << " (без отдельной ссылки)";
    }
}

void quote(std::ostream& out, const Transcript& transcript, std::string_view label, int number) {
    const auto& turn = transcript.at(number);
    out << "  " << label << " [" << number << "] " << turn.speaker << ": " << turn.text << '\n';
}
}

Draft validate_draft(const Transcript& transcript, const json& draft) {
    const auto& records = draft.at("records");
    if (!records.is_array()) {
        throw std::runtime_error("Поле records должно быть массивом");
    }
    std::set<std::string> participants;
    for (const auto& [number, turn] : transcript) {
        participants.insert(turn.speaker);
    }
    Draft result;
    std::map<int, size_t> by_id;
    for (const auto& raw : records) {
        int id = positive_integer(raw.at("id"));
        if (!by_id.emplace(id, result.size()).second) {
            throw std::runtime_error("Повтор номера записи " + std::to_string(id));
        }
        try {
            result.push_back(read_record(transcript, participants, id, raw));
        } catch (const std::exception& error) {
            throw std::runtime_error("Запись № " + std::to_string(id) + ": " + error.what());
        }
    }
    for (const auto& record : result) {
        if (record.replaced_by) {
            auto target = by_id.find(*record.replaced_by);
            if (target == by_id.end() || *record.replaced_by == record.id ||
                result[target->second].type != RecordType::decision) {
                throw std::runtime_error("Запись № " + std::to_string(record.id) +
                                         ": замена должна ссылаться на другое решение");
            }
        }
    }
    for (const auto& record : result) {
        std::set<int> visited{record.id};
        const auto* current = &record;
        while (current->replaced_by) {
            int target = *current->replaced_by;
            if (!visited.insert(target).second) {
                throw std::runtime_error("Обнаружен цикл замен решений в записи № " + std::to_string(record.id));
            }
            current = &result.at(by_id.at(target));
        }
    }
    return result;
}

std::string render_protocol(const Transcript& transcript, const Draft& draft) {
    std::map<RecordType, std::ostringstream> sections;
    for (const auto& record : draft) {
        auto& section = sections[record.type];
        section << "- № " << record.id << ". " << inline_text(record.text);
        for (int reference : record.references) {
            markdown_reference(section, reference);
        }
        auto label = status_label(record);
        if (!label.empty()) {
            section << " · " << label;
            markdown_evidence(section, record.status_reference);
        }
        if (record.type == RecordType::task) {
            section << " · Исполнитель — " << inline_text(record.assignee.value_or("не указано"));
            if (record.assignee) markdown_evidence(section, record.assignee_reference);
            section << " · Срок — " << inline_text(record.due.value_or("не указано"));
            if (record.due) markdown_evidence(section, record.due_reference);
        }
        section << '\n';
    }
    std::ostringstream result;
    result << "# Протокол встречи\n\n"
           << "## Решения\n\n" << sections[RecordType::decision].str()
           << "\n## Задачи\n\n" << sections[RecordType::task].str()
           << "\n## Открытые вопросы\n\n" << sections[RecordType::question].str()
           << "\n## Исходные реплики\n\n";
    for (const auto& [number, turn] : transcript) {
        result << "<a id=\"turn-" << number << "\"></a>\n\n"
               << "**Реплика " << number << " · " << inline_text(turn.speaker) << "** "
               << inline_text(turn.text) << "\n\n";
    }
    return result.str();
}

std::string review_draft(const Transcript& transcript, const Draft& draft) {
    std::ostringstream result;
    if (draft.empty()) result << "Черновик пуст\n";
    for (const auto& record : draft) {
        auto type = record.type == RecordType::decision ? "Решение" :
                    record.type == RecordType::task ? "Задача" : "Открытый вопрос";
        result << "№ " << record.id << " · " << type << " · " << record.text << '\n';
        for (int reference : record.references) quote(result, transcript, "Текст", reference);
        auto label = status_label(record);
        if (!label.empty()) {
            result << "  Статус — " << label << '\n';
            if (record.status_reference) quote(result, transcript, "Основание статуса", *record.status_reference);
            else result << "  Основание статуса: отдельной ссылки нет\n";
        }
        if (record.type == RecordType::task) {
            result << "  Исполнитель — " << record.assignee.value_or("не указано") << '\n';
            if (record.assignee_reference) quote(result, transcript, "Назначение", *record.assignee_reference);
            else if (record.assignee) result << "  Назначение: отдельной ссылки нет\n";
            result << "  Срок — " << record.due.value_or("не указано") << '\n';
            if (record.due_reference) quote(result, transcript, "Срок", *record.due_reference);
            else if (record.due) result << "  Срок: отдельной ссылки нет\n";
        }
        result << '\n';
    }
    return result.str();
}
