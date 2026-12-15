#pragma once

#include <iosfwd>
#include <map>
#include <string>
#include <optional>
#include <vector>
#include <nlohmann/json_fwd.hpp>

struct Turn {
    std::string speaker;
    std::string text;
};

using Transcript = std::map<int, Turn>;

enum class RecordType { decision, task, question };
enum class Status { active, replaced, cancelled, conflict };

struct Record {
    int id;
    RecordType type;
    Status status;
    std::string text;
    std::vector<int> references;
    std::optional<int> replaced_by;
    std::optional<std::string> assignee;
    std::optional<std::string> due;
    std::optional<int> assignee_reference;
    std::optional<int> due_reference;
    std::optional<int> status_reference;
};

using Draft = std::vector<Record>;

Transcript read_transcript(std::istream& input);
Draft validate_draft(const Transcript& transcript, const nlohmann::json& draft);
std::string render_protocol(const Transcript& transcript, const Draft& draft);
std::string review_draft(const Transcript& transcript, const Draft& draft);
