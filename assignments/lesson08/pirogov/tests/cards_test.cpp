#include "cards.hpp"

#include <iostream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void rejects(const std::string& reply, const std::vector<std::string>& lines) {
    try {
        parse_cards(reply, lines, "notes.md", 100);
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error("Bad model answer was accepted");
}

int main() {
    try {
        auto lines = split_note("# Heading\r\n\r\n  A triangle has three sides.\r\n");
        check(lines.size() == 3 && lines[1].empty(), "Original line numbers");
        auto cards = parse_cards(R"({"cards":[{"line":3,"question":"How many sides?"}]})",
                                 lines, "notes.md", 100);
        check(cards.size() == 1 && cards[0].line == 3, "Source link");
        Card card = cards[0];
        check(card.answer == "A triangle has three sides." && card.answer == card.quote,
              "Answer comes from the source");
        card.answer = "three";
        check(valid_card(card), "Supported edit");
        card.answer = "four";
        check(!valid_card(card), "Unsupported edit");
        check(duplicate(cards, card), "Exact duplicate");

        rejects("not JSON", lines);
        rejects(R"({"cards":[{"line":0,"question":"What?"}]})", lines);
        rejects(R"({"cards":[{"line":18446744073709551615,"question":"What?"}]})", lines);
        rejects(R"({"cards":[{"line":1,"question":"What?"}]})", lines);
        rejects(R"({"cards":[{"line":2,"question":"What?"}]})", lines);
        rejects(R"({"cards":[{"line":"3","question":"What?"}]})", lines);
        rejects(R"({"cards":[{"line":3,"question":42}]})", lines);
        rejects(R"({"cards":[{"line":3,"question":"  "}]})", lines);
        rejects(R"({"cards":[{"line":3,"question":"What?","answer":"Made up"}]})", lines);
        rejects(R"({"cards":[{"line":3,"question":"Valid?"},{"line":4,"question":"Bad?"}]})", lines);
        check(parse_cards(R"({"cards":[]})", lines, "notes.md", 100).empty(), "No facts");

        grade(cards[0], 1, 100);
        check(cards[0].due == 101 && cards[0].reviews == 1, "Grade 1");
        grade(cards[0], 2, 101);
        check(cards[0].due == 104 && cards[0].last_grade == 2, "Grade 2");
        grade(cards[0], 3, 104);
        check(cards[0].due == 111 && cards[0].reviews == 3, "Grade 3");
        std::cout << "All checks passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
