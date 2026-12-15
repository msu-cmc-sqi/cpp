#pragma once

#include <filesystem>
#include <string_view>

void write_atomically(const std::filesystem::path& destination, std::string_view content);
