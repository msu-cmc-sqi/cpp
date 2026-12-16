#pragma once
#include <istream>
#include <string>
#include <vector>

struct Event {
    int time, line;
    std::string level, message;
    int count = 1;
};
struct Config {
    int port, timeout;
};
struct Advice {
    int line;
    std::string hypothesis, check;
};

int parse_time(const std::string &value);
std::vector<Event> select_events(std::istream &input, int from, int to, std::string level);
std::string report(const std::vector<Event> &events, const std::string &path, const Advice &advice);
Config configure(std::istream &input);
std::string post(Config config, const std::string &body);
Advice validate(const std::string &answer, const std::vector<Event> &events);
Advice analyze(Config config, const std::vector<Event> &events);
