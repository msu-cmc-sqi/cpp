#include "LlmClient.hpp"
#include "LogParser.hpp"
#include <cassert>
#include <iostream>

int main() {
    LogParser parser;
    std::vector<LogEntry> entries = {
        {1, "2026-12-15 10:00:01", "INFO", "Net", "Ping ok", "line1"},
        {2, "2026-12-15 10:00:02", "ERROR", "DB", "Timeout", "line2"},
        {3, "2026-12-15 10:00:03", "ERROR", "DB", "Timeout", "line3"}
    };
    auto groups = parser.groupErrors(entries, "WARN", "", "", 1, 5);
    assert(groups.size() == 1);
    assert(groups.at(0).count == 2);
    assert(groups.at(0).first_line == 2);

    std::string ok_json = R"({"what_broke":"DB down","confidence":"confirmed_fact","evidence_lines":[2],"first_check":"Restart DB"})";
    auto r1 = LlmClient::parseAndValidateJson(ok_json, 3);
    assert(r1.success);
    assert(r1.evidence_lines.size() == 1 && r1.evidence_lines.at(0) == 2);

    std::string bad_line_json = R"({"what_broke":"DB down","confidence":"confirmed_fact","evidence_lines":[99],"first_check":"Restart DB"})";
    auto r2 = LlmClient::parseAndValidateJson(bad_line_json, 3);
    assert(!r2.success);

    std::string bad_conf_json = R"({"what_broke":"DB down","confidence":"maybe","evidence_lines":[2],"first_check":"Restart DB"})";
    auto r3 = LlmClient::parseAndValidateJson(bad_conf_json, 3);
    assert(!r3.success);

    std::cout << "All unit tests passed!\n";
    return 0;
}
