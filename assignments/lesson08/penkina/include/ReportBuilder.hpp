#pragma once
#include "LlmClient.hpp"
#include "LogParser.hpp"
#include <string>
#include <vector>

class ReportBuilder {
public:
    static std::string buildMarkdown(
        const std::string& input_filename,
        const std::vector<std::string>& raw_lines,
        const std::vector<ErrorGroup>& groups,
        const AnalysisResult& analysis
    );
};
