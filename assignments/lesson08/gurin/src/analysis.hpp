#pragma once

#include "diagnostics.hpp"
#include <nlohmann/json.hpp>

using nlohmann::json;

struct Settings
{
    Limits limits;
    long port = 18081;
    long timeout_seconds = 90;
};

json sources(const ParsedLog &log, const Group &group, const std::string &root,
             const std::string &build_dir);
json explain(const json &selection, const Settings &settings);
json report(const ParsedLog &log, const std::string &status, double elapsed);
std::string render(const json &result, bool markdown);
void save(const json &result, const std::string &directory);
