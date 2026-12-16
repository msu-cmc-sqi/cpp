#include "storage.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace askfolder {
namespace {

bool is_text_doc(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext == ".txt" || ext == ".md";
}

bool is_blank(const std::string& s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isspace(c) != 0;
    });
}

std::int64_t file_mtime_sec(const fs::path& p) {
    auto ft = fs::last_write_time(p);
    auto st = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        ft - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    return std::chrono::duration_cast<std::chrono::seconds>(st.time_since_epoch()).count();
}

void save_index(const DocumentIndex& idx, const std::string& path) {
    json j;
    j["root_dir"] = idx.root_dir;
    j["files"] = json::object();
    for (const auto& kv : idx.files) {
        j["files"][kv.first] = {{"mtime", kv.second.mtime}, {"size", kv.second.size}};
    }
    j["chunks"] = json::array();
    for (const auto& c : idx.chunks) {
        j["chunks"].push_back({
            {"id", c.id},
            {"file_path", c.file_path},
            {"start_line", c.start_line},
            {"end_line", c.end_line},
            {"content", c.content}
        });
    }
    std::ofstream out(path);
    if (!out.is_open()) {
        throw std::runtime_error("Не удалось сохранить индекс: " + path);
    }
    out << j.dump(2) << '\n';
}

} // namespace

AppConfig load_config(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("Не удалось открыть конфиг: " + path);
    }
    json j;
    try {
        in >> j;
    } catch (const json::parse_error& e) {
        throw std::runtime_error(std::string("Ошибка JSON в конфиге: ") + e.what());
    }
    if (!j.is_object()) {
        throw std::runtime_error("Конфиг должен быть JSON-объектом");
    }

    AppConfig cfg;
    if (j.contains("server_url")) cfg.server_url = j.at("server_url").get<std::string>();
    if (j.contains("model")) cfg.model = j.at("model").get<std::string>();
    if (j.contains("timeout_sec")) cfg.timeout_sec = j.at("timeout_sec").get<long>();
    if (j.contains("max_tokens")) cfg.max_tokens = j.at("max_tokens").get<int>();
    if (j.contains("temperature")) cfg.temperature = j.at("temperature").get<double>();
    if (j.contains("top_k")) cfg.top_k = j.at("top_k").get<std::size_t>();
    if (j.contains("min_score")) cfg.min_score = j.at("min_score").get<double>();
    if (j.contains("max_chunk_lines")) cfg.max_chunk_lines = j.at("max_chunk_lines").get<std::size_t>();

    if (cfg.server_url.empty() || cfg.model.empty() || cfg.timeout_sec <= 0 ||
        cfg.max_tokens <= 0 || cfg.top_k == 0 || cfg.max_chunk_lines == 0) {
        throw std::runtime_error("Некорректные значения параметров в конфиге");
    }
    return cfg;
}

std::vector<TextChunk> split_into_chunks(
    const std::string& rel_path,
    const std::string& text,
    std::size_t max_chunk_lines
) {
    if (max_chunk_lines == 0) max_chunk_lines = 10;

    std::vector<TextChunk> chunks;
    std::istringstream stream(text);
    std::string line, buf;
    std::size_t line_no = 0, start = 0, end = 0, count = 0;

    auto flush = [&]() {
        if (count > 0 && !is_blank(buf)) {
            chunks.push_back(TextChunk{0, rel_path, start, end, buf});
        }
        buf.clear();
        start = end = count = 0;
    };

    while (std::getline(stream, line)) {
        ++line_no;
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (is_blank(line)) {
            flush();
            continue;
        }
        if (count == 0) {
            start = line_no;
        } else {
            buf += '\n';
        }
        buf += line;
        end = line_no;
        if (++count >= max_chunk_lines) {
            flush();
        }
    }
    flush();
    return chunks;
}

DocumentIndex load_index(const std::string& index_path) {
    std::ifstream in(index_path);
    if (!in.is_open()) {
        throw std::runtime_error("Индекс не найден (" + index_path + "). Сначала выполните 'index'.");
    }
    json j;
    try {
        in >> j;
    } catch (const json::parse_error& e) {
        throw std::runtime_error(std::string("Повреждённый JSON индекса: ") + e.what());
    }
    if (!j.is_object() || !j.contains("chunks") || !j["chunks"].is_array()) {
        throw std::runtime_error("Неверная структура файла индекса");
    }

    DocumentIndex idx;
    idx.root_dir = j.value("root_dir", "");
    if (j.contains("files") && j["files"].is_object()) {
        for (const auto& kv : j["files"].items()) {
            idx.files[kv.key()] = FileMeta{
                kv.value().value("mtime", static_cast<std::int64_t>(0)),
                kv.value().value("size", static_cast<std::uint64_t>(0))
            };
        }
    }
    for (const auto& item : j["chunks"]) {
        idx.chunks.push_back(TextChunk{
            item.value("id", static_cast<std::size_t>(0)),
            item.value("file_path", ""),
            item.value("start_line", static_cast<std::size_t>(0)),
            item.value("end_line", static_cast<std::size_t>(0)),
            item.value("content", "")
        });
    }
    return idx;
}

IndexStats update_index(
    const std::string& docs_dir,
    const std::string& index_path,
    std::size_t max_chunk_lines
) {
    fs::path root(docs_dir);
    if (!fs::exists(root) || !fs::is_directory(root)) {
        throw std::runtime_error("Каталог не существует: " + docs_dir);
    }
    fs::path canonical_root = fs::weakly_canonical(root);

    DocumentIndex old_idx;
    bool has_old = false;
    if (fs::exists(index_path)) {
        try {
            old_idx = load_index(index_path);
            has_old = (old_idx.root_dir == canonical_root.string());
        } catch (...) {
            has_old = false;
        }
    }

    std::unordered_map<std::string, std::vector<TextChunk>> old_by_file;
    if (has_old) {
        for (auto& c : old_idx.chunks) {
            old_by_file[c.file_path].push_back(std::move(c));
        }
    }

    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(
             canonical_root, fs::directory_options::skip_permission_denied)) {
        if (!entry.is_regular_file() || !is_text_doc(entry.path())) continue;
        fs::path resolved = fs::weakly_canonical(entry.path());
        if (std::mismatch(canonical_root.begin(), canonical_root.end(),
                          resolved.begin(), resolved.end()).first != canonical_root.end()) {
            continue;
        }
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());

    DocumentIndex next_idx;
    next_idx.root_dir = canonical_root.string();
    IndexStats stats;
    std::unordered_set<std::string> seen;

    for (const auto& fp : files) {
        std::string rel = fs::relative(fp, canonical_root).generic_string();
        seen.insert(rel);

        FileMeta meta{file_mtime_sec(fp), static_cast<std::uint64_t>(fs::file_size(fp))};
        next_idx.files[rel] = meta;

        auto it = has_old ? old_idx.files.find(rel) : old_idx.files.end();
        if (it != old_idx.files.end() && it->second.mtime == meta.mtime && it->second.size == meta.size) {
            auto& cached = old_by_file[rel];
            next_idx.chunks.insert(next_idx.chunks.end(), cached.begin(), cached.end());
            ++stats.unchanged;
        } else {
            (has_old && old_idx.files.count(rel) ? ++stats.updated : ++stats.added);
            std::ifstream in(fp, std::ios::binary);
            if (!in.is_open()) throw std::runtime_error("Не удалось прочитать: " + fp.string());
            std::ostringstream ss;
            ss << in.rdbuf();
            auto parsed = split_into_chunks(rel, ss.str(), max_chunk_lines);
            next_idx.chunks.insert(next_idx.chunks.end(), parsed.begin(), parsed.end());
        }
    }

    if (has_old) {
        for (const auto& kv : old_idx.files) {
            if (!seen.count(kv.first)) ++stats.removed;
        }
    }
    for (std::size_t i = 0; i < next_idx.chunks.size(); ++i) {
        next_idx.chunks[i].id = i + 1;
    }
    stats.total_chunks = next_idx.chunks.size();

    save_index(next_idx, index_path);
    return stats;
}

} // namespace askfolder