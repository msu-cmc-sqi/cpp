#include "cards.hpp"

#include <chrono>
#include <ctime>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <windows.h>
#endif

void help() {
    std::cout << "note_cards <config.json> import <конспект.txt|md>\n"
              << "note_cards <config.json> study\n"
              << "note_cards <config.json> list\n"
              << "note_cards <config.json> export <новый-файл.txt>\n";
}

void import_note(const Config& config, const fs::path& path,
                 std::vector<Card>& deck, int today) {
    if (path.extension() != ".txt" && path.extension() != ".md") {
        throw std::runtime_error("Поддерживаются только файлы .txt и .md в UTF-8.");
    }
    auto lines = split_note(read_text(path, 8500));
    auto start = std::chrono::steady_clock::now();
    std::string reply = ask_model(config, lines);
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "Ответ модели: " << seconds << " с\n";
    auto cards = parse_cards(reply, lines, path.u8string(), today);

    int added = 0;
    for (Card card : cards) {
        std::cout << "\nВопрос: " << card.question << "\nОтвет: " << card.answer
                  << "\nИсточник " << card.source << ':' << card.line << "\n";
        std::cout << "1 — добавить, 2 — изменить, Enter — пропустить: ";
        std::string choice;
        if (!std::getline(std::cin, choice)) {
            break;
        }
        if (choice == "2") {
            std::cout << "Новый вопрос: ";
            if (!std::getline(std::cin, card.question)) {
                break;
            }
            card.question = trim(card.question);
            std::cout << "Новый ответ (фрагмент цитаты на экране): ";
            if (!std::getline(std::cin, card.answer)) {
                break;
            }
            card.answer = trim(card.answer);
            if (!valid_card(card)) {
                std::cout << "Правка некорректна, карточка пропущена.\n";
                continue;
            }
            // Проверяем, что исправленный текст можно сохранить в UTF-8 JSON.
            Json({card.question, card.answer}).dump();
            std::cout << "Введите 1 для сохранения правки: ";
            if (!std::getline(std::cin, choice)) {
                break;
            }
        }
        if (choice == "1") {
            if (duplicate(deck, card)) {
                std::cout << "Дубликат: карточка пропущена.\n";
            } else {
                deck.push_back(card);
                added++;
            }
        }
    }
    if (added > 0) {
        save_deck(config.deck, deck);
    }
    std::cout << "Добавлено: " << added << "\n";
}

void study(const Config& config, std::vector<Card>& deck, int today) {
    int reviewed = 0;
    for (Card& card : deck) {
        if (card.due > today) {
            continue;
        }
        std::cout << "\n" << card.question << "\nEnter — показать ответ, q — выйти: ";
        std::string input;
        if (!std::getline(std::cin, input) || input == "q") {
            break;
        }
        std::cout << card.answer << "\nИсточник: " << card.source << ':' << card.line
                  << "\n1 — трудно, 2 — нормально, 3 — легко, Enter — пропустить: ";
        if (!std::getline(std::cin, input) || input == "q") {
            break;
        }
        if (input == "1" || input == "2" || input == "3") {
            grade(card, input[0] - '0', today);
            save_deck(config.deck, deck);
            reviewed++;
        } else if (!input.empty()) {
            std::cout << "Неизвестная оценка. Карточка пропущена.\n";
        }
    }
    std::cout << "Оценено карточек: " << reviewed << "\n";
}

#ifdef _WIN32
int wmain(int argc, wchar_t* argv[]) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#else
int main(int argc, char* argv[]) {
#endif
    if (argc == 2 && fs::path(argv[1]) == "--help") {
        help();
        return 0;
    }
    fs::path command = argc > 2 ? fs::path(argv[2]) : fs::path();
    bool needs_file = command == "import" || command == "export";
    if ((needs_file && argc != 4) ||
        (!needs_file && (argc != 3 || (command != "study" && command != "list")))) {
        help();
        return 1;
    }

    try {
        Config config = load_config(fs::path(argv[1]));
        auto deck = load_deck(config.deck);
        // День UTC: число полных суток с 1 января 1970 года.
        int today = static_cast<int>(std::time(nullptr) / 86400);
        if (command == "import") {
            import_note(config, fs::path(argv[3]), deck, today);
        } else if (command == "study") {
            study(config, deck, today);
        } else if (command == "list") {
            std::cout << "Карточек: " << deck.size() << "\n";
            for (const Card& card : deck) {
                int left = card.due - today;
                std::cout << card.question << " | " << card.source << ':' << card.line
                          << " | повторений: " << card.reviews
                          << " | последняя оценка: " << card.last_grade
                          << " | до повтора дней: " << (left > 0 ? left : 0) << '\n';
            }
        } else {
            export_deck(fs::path(argv[3]), deck);
            std::cout << "Экспортировано: " << deck.size() << "\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
