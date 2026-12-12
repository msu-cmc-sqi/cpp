#pragma once

#include <filesystem>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using Json = nlohmann::json;

struct Card {
    std::string question;
    std::string answer;
    std::string source;
    std::string quote;
    int line;
    int due;
    int reviews = 0;
    int last_grade = 0;
};

struct Config {
    int port;
    std::string model;
    int timeout;
    fs::path deck;
};

std::string trim(const std::string& text);
int number(const Json& value, int minimum, int maximum);
std::vector<std::string> split_note(const std::string& note);
std::vector<Card> parse_cards(const std::string& reply,
    const std::vector<std::string>& lines, const std::string& source, int today);
bool valid_card(const Card& card);
bool duplicate(const std::vector<Card>& deck, const Card& candidate);
void grade(Card& card, int score, int today);

std::string read_text(const fs::path& path, int limit);
Config load_config(const fs::path& path);
std::vector<Card> load_deck(const fs::path& path);
void save_deck(const fs::path& path, const std::vector<Card>& deck);
void export_deck(const fs::path& path, const std::vector<Card>& deck);
std::string ask_model(const Config& config, const std::vector<std::string>& lines);
