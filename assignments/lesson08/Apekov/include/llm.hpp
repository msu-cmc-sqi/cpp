#pragma once

#include "search.hpp"
#include "storage.hpp"

#include <string>
#include <vector>

namespace askfolder {

class LlmClient {
public:
    explicit LlmClient(AppConfig config);
    ~LlmClient();

    LlmClient(const LlmClient&) = delete;
    LlmClient& operator=(const LlmClient&) = delete;

    VerifiedAnswer ask(
        const std::string& question,
        const std::vector<SearchHit>& hits
    ) const;

private:
    AppConfig config_;
    std::string post_json(const std::string& endpoint, const std::string& payload) const;
};

} // namespace askfolder