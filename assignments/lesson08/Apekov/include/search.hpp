#pragma once

#include "storage.hpp"

#include <string>
#include <vector>

namespace askfolder {

struct SearchHit {
    TextChunk chunk;
    double score = 0.0;
};

struct VerifiedAnswer {
    bool found = false;
    std::string answer;
    std::vector<SearchHit> sources;
};

std::vector<std::string> tokenize(const std::string& text);

std::vector<SearchHit> search_chunks(
    const DocumentIndex& index,
    const std::string& query,
    std::size_t top_k = 3,
    double min_score = 0.35
);

VerifiedAnswer verify_model_answer(
    const std::string& raw_model_text,
    const std::vector<SearchHit>& candidates
);

} // namespace askfolder