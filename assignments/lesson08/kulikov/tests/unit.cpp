#include "box.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace std;

void check(bool ok) {
    if (!ok)
        throw runtime_error("test failed");
}
template <class F> void rejects(F run) {
    try {
        run();
    } catch (const exception &) {
        return;
    }
    throw runtime_error("expected rejection");
}
int main() {
    check(parse_time("23:59:59") == 86399);
    for (string t : {"1:02:03", "00:60:00", "24:00:00", "01:00:60", "ab:00:00"})
        rejects([&] { parse_time(t); });
    istringstream input(
        "00:01:01 ERROR fail\r\n00:00:00 WARN old\n00:00:01 WARN warn\n00:01:02 ERROR fail\n");
    auto events = select_events(input, 0, 100, "WARN");
    check(events.size() == 2 && events[0].line == 3 && events[1].count == 2 && events[1].line == 1);
    auto a = validate(R"({"line":1,"hypothesis":"maybe","check":"look"})", events);
    check(report(events, "a.txt", a).find("[L1](a.txt#L1)") != string::npos);
    for (string s : {"bad", "{}", R"({"line":2,"hypothesis":"test","check":"look"})",
                     R"({"line":1,"hypothesis":" ","check":"look"})",
                     R"({"line":1,"hypothesis":"ok","check":4})"})
        rejects([&] { validate(s, events); });
    istringstream config(R"({"port":65536,"timeout_seconds":10})");
    rejects([&] { configure(config); });
    istringstream empty;
    rejects([&] { select_events(empty, 0, 10, "WARN"); });
    rejects([&] { select_events(empty, 10, 0, "WARN"); });
}
