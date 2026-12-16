#include "model.hpp"
#include "protocol.hpp"
#include "storage.hpp"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <nlohmann/json.hpp>

namespace {
using nlohmann::json;

json read_json(const char* path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error(std::string("Не удалось открыть JSON-файл: ") + path);
    }
    return json::parse(input);
}

void protect_input(const char* destination, const char* input) {
    if (std::filesystem::exists(destination) && std::filesystem::equivalent(destination, input)) {
        throw std::runtime_error("Выходной файл совпадает с входным");
    }
}

void patch_record(json& draft, std::string_view raw_id, const json& patch) {
    int id{};
    auto [end, error] = std::from_chars(raw_id.data(), raw_id.data() + raw_id.size(), id);
    if (error != std::errc{} || end != raw_id.data() + raw_id.size() || id <= 0) {
        throw std::runtime_error("Укажите положительный номер записи");
    }
    if (!patch.is_object() || patch.empty()) {
        throw std::runtime_error("Правка должна быть непустым JSON-объектом");
    }
    auto& records = draft.at("records");
    if (!records.is_array()) throw std::runtime_error("Поле records должно быть массивом");
    auto item = std::find_if(records.begin(), records.end(), [id](const json& record) {
        return record.at("id") == id;
    });
    if (item == records.end()) throw std::runtime_error("Запись с таким номером не найдена");

    constexpr std::string_view fields[] = {
        "text", "references", "status", "replaced_by", "assignee", "due",
        "assignee_reference", "due_reference", "status_reference"
    };
    for (const auto& [key, value] : patch.items()) {
        if (std::find(std::begin(fields), std::end(fields), key) == std::end(fields)) {
            throw std::runtime_error("Поле недоступно для правки: " + key);
        }
        (*item)[key] = value;
    }
    if (patch.contains("assignee") && !patch.contains("assignee_reference")) {
        (*item)["assignee_reference"] = nullptr;
    }
    if (patch.contains("due") && !patch.contains("due_reference")) {
        (*item)["due_reference"] = nullptr;
    }
    if ((patch.contains("status") || patch.contains("replaced_by")) && !patch.contains("status_reference")) {
        (*item)["status_reference"] = nullptr;
    }
}

void output(std::string_view value, const char* destination) {
    if (destination) {
        write_atomically(destination, value);
    } else {
        std::cout << value << std::flush;
        if (!std::cout) throw std::runtime_error("Ошибка вывода");
    }
}
}

int main(int argc, char** argv) {
    constexpr std::string_view help =
        "minutes extract <стенограмма.txt> [--config config.json] [--output черновик.json]\n"
        "  По умолчанию: 127.0.0.1:8080, minutes-model, таймаут 120 с.\n"
        "minutes check   <стенограмма.txt> <черновик.json>\n"
        "minutes review  <стенограмма.txt> <черновик.json>\n"
        "minutes edit    <стенограмма.txt> <черновик.json> <номер записи> <правка.json>\n"
        "minutes export  <стенограмма.txt> <черновик.json> [--output протокол.md]\n";
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        std::cout << help;
        return 0;
    }
    const std::string_view command = argv[1];
    const bool extract = command == "extract";
    const bool export_protocol = command == "export";
    const char* destination = nullptr;
    const char* config_path = nullptr;
    bool valid_arguments = command == "edit" ? argc == 6 :
        (command == "check" || command == "review") && argc == 4;
    if (extract || export_protocol) {
        const int first_option = extract ? 3 : 4;
        valid_arguments = argc >= first_option;
        for (int i = first_option; valid_arguments && i < argc; i += 2) {
            const std::string_view flag = argv[i];
            if (i + 1 == argc || std::string_view(argv[i + 1]).starts_with("--")) {
                valid_arguments = false;
            } else if (flag == "--output" && !destination) {
                destination = argv[i + 1];
            } else if (extract && flag == "--config" && !config_path) {
                config_path = argv[i + 1];
            } else {
                valid_arguments = false;
            }
        }
    }
    if (!valid_arguments) {
        std::cerr << help;
        return 2;
    }
    try {
        std::ifstream input(argv[2]);
        if (!input) throw std::runtime_error("Не удалось открыть стенограмму");
        auto transcript = read_transcript(input);
        const char* json_path = extract ? config_path : argv[3];
        auto data = !json_path
            ? json{{"port", 8080}, {"model", "minutes-model"}, {"timeout_seconds", 120}}
            : read_json(json_path);

        if (destination) {
            protect_input(destination, argv[2]);
            if (json_path) protect_input(destination, json_path);
        }
        if (extract) {
            data = extract_draft(transcript, data);
        } else if (command == "edit") {
            protect_input(argv[3], argv[2]);
            protect_input(argv[3], argv[5]);
            patch_record(data, argv[4], read_json(argv[5]));
        }

        auto draft = validate_draft(transcript, data);
        if (export_protocol) {
            output(render_protocol(transcript, draft), destination);
        } else if (command == "review") {
            output(review_draft(transcript, draft), nullptr);
        } else if (command == "extract" || command == "edit") {
            output(data.dump(2) + '\n', command == "edit" ? argv[3] : destination);
        } else {
            output("Черновик прошёл проверку\n", nullptr);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
