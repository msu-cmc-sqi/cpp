#include "model.hpp"
#include "protocol.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>

int main(int argc, char** argv) {
    constexpr std::string_view help =
        "minutes extract <стенограмма.txt> <config.json> > черновик.json\n"
        "minutes check <стенограмма.txt> <черновик.json>\n"
        "minutes export <стенограмма.txt> <черновик.json> > протокол.md\n";
    if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "--help")) {
        std::cout << help;
        return 0;
    }
    const std::string_view command = argv[1];
    if (argc != 4 || (command != "check" && command != "export" && command != "extract")) {
        std::cerr << help;
        return 2;
    }
    try {
        std::ifstream input(argv[2]);
        std::ifstream json_file(argv[3]);
        if (!input || !json_file) {
            throw std::runtime_error("Не удалось открыть стенограмму или JSON-файл");
        }
        auto transcript = read_transcript(input);
        auto data = nlohmann::json::parse(json_file);
        auto draft = command == "extract" ? extract_draft(transcript, data) : std::move(data);
        auto protocol = render_protocol(transcript, draft);
        if (command == "export") {
            std::cout << protocol;
        } else if (command == "extract") {
            std::cout << draft.dump(2) << '\n';
        } else {
            std::cout << "Черновик прошёл проверку\n";
        }
        std::cout.flush();
        if (!std::cout) {
            throw std::runtime_error("Ошибка вывода");
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
