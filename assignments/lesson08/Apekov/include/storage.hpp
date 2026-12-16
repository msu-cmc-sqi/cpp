#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace askfolder {

struct AppConfig {
    std::string server_url = "http://127.0.0.1:8080";
    std::string model = "local-model";
    long timeout_sec = 60;
    int max_tokens = 256;
    double temperature = 0.1;
    std::size_t top_k = 3;
    double min_score = 0.35;
    std::size_t max_chunk_lines = 10;
};

struct TextChunk {
    std::size_t id = 0;
    std::string file_path;
    std::size_t start_line = 0;
    std::size_t end_line = 0;
    std::string content;
};

struct FileMeta {
    std::int64_t mtime = 0;
    std::uint64_t size = 0;
};

struct DocumentIndex {
    std::string root_dir;
    std::unordered_map<std::string, FileMeta> files;
    std::vector<TextChunk> chunks;
};

struct IndexStats {
    std::size_t added = 0;
    std::size_t updated = 0;
    std::size_t unchanged = 0;
    std::size_t removed = 0;
    std::size_t total_chunks = 0;
};

AppConfig load_config(const std::string& path);

std::vector<TextChunk> split_into_chunks(
    const std::string& rel_path,
    const std::string& text,
    std::size_t max_chunk_lines = 10
);

IndexStats update_index(
    const std::string& docs_dir,
    const std::string& index_path,
    std::size_t max_chunk_lines = 10
);

DocumentIndex load_index(const std::string& index_path);

} // namespace askfolder