#pragma once
#include "LogParser.hpp"
#include <string>
#include <vector>

struct AnalysisResult {
    bool success = false;
    std::string error_message;
    std::string what_broke;
    std::string confidence;
    std::vector<int> evidence_lines;
    std::string first_check;
    double elapsed_ms = 0.0;
};

class LlmClient {
public:
    LlmClient(std::string host, int port, int timeout_sec);
    AnalysisResult analyzeGroups(const std::vector<ErrorGroup>& groups, int total_file_lines) const;
    static AnalysisResult parseAndValidateJson(const std::string& raw_response, int total_file_lines);

private:
    std::string host_;
    int port_;
    int timeout_sec_;
};
