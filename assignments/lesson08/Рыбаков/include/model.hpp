#pragma once

#include "protocol.hpp"

nlohmann::json extract_draft(const Transcript& transcript, const nlohmann::json& config);
