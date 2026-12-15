#pragma once

#include <iosfwd>
#include <map>
#include <string>
#include <nlohmann/json_fwd.hpp>

struct Turn {
    std::string speaker;
    std::string text;
};

using Transcript = std::map<int, Turn>;

Transcript read_transcript(std::istream& input);
std::string render_protocol(const Transcript& transcript, const nlohmann::json& draft);
