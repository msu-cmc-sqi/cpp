#include "box.hpp"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
using namespace std;

int parse_time(const string &s) {
    if (s.size() != 8 || s[2] != ':' || s[5] != ':' ||
        s.find_first_not_of("0123456789:") != string::npos || count(s.begin(), s.end(), ':') != 2)
        throw runtime_error("expected HH:MM:SS");
    int h = stoi(s.substr(0, 2)), m = stoi(s.substr(3, 2)), sec = stoi(s.substr(6));
    if (h > 23 || m > 59 || sec > 59)
        throw runtime_error("invalid time");
    return h * 3600 + m * 60 + sec;
}

static int rank_of(const string &level) {
    if (level == "INFO")
        return 0;
    if (level == "WARN")
        return 1;
    if (level == "ERROR")
        return 2;
    throw runtime_error("expected INFO, WARN or ERROR");
}

vector<Event> select_events(istream &input, int from, int to, string level) {
    if (from > to)
        throw runtime_error("reversed interval");
    int threshold = rank_of(level), line = 0;
    vector<Event> rows;
    string s;
    while (getline(input, s)) {
        ++line;
        if (!s.empty() && s.back() == '\r')
            s.pop_back();
        auto end = s.find(' ', 9);
        if (s.size() < 10 || s[8] != ' ' || end == string::npos ||
            s.find_first_not_of(' ', end + 1) == string::npos || s.size() - end - 1 > 160 ||
            any_of(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c > 126; }))
            throw runtime_error("invalid log line " + to_string(line));
        Event e{parse_time(s.substr(0, 8)), line, s.substr(9, end - 9), s.substr(end + 1)};
        if (rank_of(e.level) >= threshold && e.time >= from && e.time <= to)
            rows.push_back(e);
    }
    if (input.bad() || !line)
        throw runtime_error("empty or unreadable log");
    stable_sort(rows.begin(), rows.end(), [](auto &a, auto &b) { return a.time < b.time; });
    auto failure = find_if(rows.begin(), rows.end(), [](auto &e) { return e.level == "ERROR"; });
    if (failure == rows.end())
        return {};

    // Group by exact message and level, preserving chronological order.
    vector<Event> groups;
    map<pair<string, string>, size_t> first;
    for (auto &e : rows) {
        if (abs(e.time - failure->time) > 60 || (e.level != "ERROR" && e.time > failure->time))
            continue;
        auto [it, inserted] = first.emplace(make_pair(e.level, e.message), groups.size());
        if (inserted)
            groups.push_back(e);
        else
            ++groups[it->second].count;
    }

    // Reserve room for errors even in a noisy log.
    int warnings = 0, infos = 0, errors = 0;
    for (auto &g : groups) {
        if (g.level == "WARN")
            ++warnings;
        if (g.level == "INFO")
            ++infos;
    }
    vector<Event> selected;
    for (auto &g : groups) {
        if (g.level == "WARN" && warnings-- > 2)
            continue;
        if (g.level == "INFO" && infos-- > 1)
            continue;
        if (g.level == "ERROR" && ++errors > 3)
            continue;
        selected.push_back(g);
    }
    return selected;
}

static string escape_md(const string &s) {
    string out;
    for (unsigned char c : s) {
        if (string_view(R"(\\`*_{}[]<>()#!|~&)").find(c) != string_view::npos)
            out += '\\';
        out += c;
    }
    return out;
}

string report(const vector<Event> &events, const string &path, const Advice &a) {
    ostringstream out;
    out << "# Incident report\n\n";
    if (events.empty())
        return out.str() + "No ERROR in selection. Insufficient evidence.\n";
    auto link = [&](int n) {
        return "[L" + to_string(n) + "](" + path + "#L" + to_string(n) + ")";
    };
    out << "## Observed events (first occurrence, count)\n\n" << setfill('0');
    for (auto &e : events)
        out << "- " << setw(2) << e.time / 3600 << ':' << setw(2) << e.time / 60 % 60 << ':'
            << setw(2) << e.time % 60 << " " << e.level << " " << escape_md(e.message) << " (x"
            << e.count << ") " << link(e.line) << "\n";
    out << "\n## Model hypothesis (unverified) " << link(a.line) << "\n\n"
        << escape_md(a.hypothesis) << "\n\nFirst check: " << escape_md(a.check) << "\n";
    return out.str();
}
