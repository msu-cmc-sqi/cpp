#pragma once
#include <nlohmann/json.hpp>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace folderqa {
namespace fs = std::filesystem;
using nlohmann::json;
struct Config {
    fs::path documents, index;
    std::string server_url, model;
    int context_size, max_tokens, timeout_seconds, top_k, max_chunk_bytes;
    std::size_t max_file_bytes, max_total_bytes;
};
struct Chunk { int id, line; std::string path, text; };
struct Index { std::string root; std::map<std::string,std::string> fingerprints; std::vector<Chunk> chunks; };
struct Hit { Chunk chunk; double score; };
Config load_config(const fs::path& path);
std::string read_text(const fs::path& file, std::size_t limit);
void write_atomic(const fs::path& file, const std::string& text);
void validate_utf8(const std::string& text);
void reject_links(const fs::path& path);
std::vector<std::string> tokenize(const std::string& text);
Index build_index(const Config& config);
json encode_index(const Index& index);
Index decode_index(const json& value);
Index load_index(const Config& config);
std::vector<Hit> search(const Index& index, const std::string& question, int top_k);
json validate_evidence(const json& model, const std::vector<Hit>& context);
std::string markdown(const json& report);
json ask(const Config& config, const Index& index, const std::string& question);
std::string http_post(const std::string& url, const std::string& body, int timeout);
int positive_or_zero(const json& object, const char* field);
void protect_output(const Config& config, const fs::path& path);
}
