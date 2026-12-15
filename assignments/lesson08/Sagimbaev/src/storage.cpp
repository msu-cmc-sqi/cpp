#include "folderqa.hpp"
#include <atomic>
#include <chrono>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace folderqa {
void validate_utf8(const std::string& text) {
    if (text.find('\0') != std::string::npos) throw std::runtime_error("NUL byte: binary input is not supported");
    // nlohmann's strict serializer validates UTF-8, including truncated sequences.
    try { (void)json(text).dump(); }
    catch (const json::exception&) { throw std::runtime_error("Input must be valid UTF-8"); }
}
std::string read_text(const fs::path& file, std::size_t limit) {
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read: " + file.u8string());
    std::string text;
    char buffer[4096];
    while (input) {
        input.read(buffer, sizeof buffer);
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > limit - text.size()) throw std::runtime_error("File size limit exceeded: " + file.u8string());
        text.append(buffer,count);
    }
    if (!input.eof()) throw std::runtime_error("Read error: " + file.u8string());
    validate_utf8(text);
    if (text.compare(0,3,"\xEF\xBB\xBF") == 0) text.erase(0,3);
    std::string normalized;
    for (std::size_t i=0;i<text.size();++i) {
        if (text[i]=='\r' && i+1<text.size() && text[i+1]=='\n') continue;
        normalized += text[i];
    }
    return normalized;
}
void reject_links(const fs::path& path) {
    auto full = fs::absolute(path).lexically_normal();
    fs::path part;
    for (const auto& component : full) {
        part /= component;
#ifdef _WIN32
        const auto attributes=GetFileAttributesW(part.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Reparse point is not supported: " + part.u8string());
#endif
        if (fs::is_symlink(fs::symlink_status(part)))
            throw std::runtime_error("Symlink path is not supported: " + part.u8string());
    }
}
void write_atomic(const fs::path& file, const std::string& text) {
    reject_links(file);
    const auto parent = fs::absolute(file).parent_path();
    fs::create_directories(parent);
    static std::atomic<unsigned long> sequence{0};
#ifdef _WIN32
    const auto pid = GetCurrentProcessId();
#else
    const auto pid = getpid();
#endif
    const auto suffix = ".tmp-" + std::to_string(pid) + "-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(sequence++);
    const auto temporary = parent / (file.filename().u8string() + suffix);
    try {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot create output temporary file");
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) throw std::runtime_error("Cannot write output");
        out.close();
        if (!out) throw std::runtime_error("Cannot close output");
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), fs::absolute(file).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Atomic replacement failed, Windows error " + std::to_string(GetLastError()));
#else
        fs::rename(temporary, file);
#endif
    } catch (...) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw;
    }
}
int positive_or_zero(const json& j, const char* key) {
    if (!j.is_object() || !j.contains(key) || !j.at(key).is_number_integer() ||
        j.at(key)<0 || j.at(key)>(std::numeric_limits<int>::max)())
        throw std::runtime_error(std::string("Expected nonnegative integer: ") + key);
    return j.at(key).get<int>();
}
static std::string field(const json& j, const char* key) {
    if (!j.contains(key) || !j.at(key).is_string()) throw std::runtime_error(std::string("Expected string: ")+key);
    auto value=j.at(key).get<std::string>();
    if (value.empty() || value.find_first_not_of(" \r\n\t")==std::string::npos) throw std::runtime_error(std::string("Empty field: ")+key);
    return value;
}
static bool inside(const fs::path& path, const fs::path& root) {
    auto p=path.begin(), r=root.begin();
    for (;r!=root.end();++p,++r) {
        if(p==path.end()) return false;
#ifdef _WIN32
        const auto a=p->native(),b=r->native();
        if(CompareStringOrdinal(a.c_str(),static_cast<int>(a.size()),b.c_str(),static_cast<int>(b.size()),TRUE)!=CSTR_EQUAL) return false;
#else
        if(*p!=*r) return false;
#endif
    }
    return true;
}
void protect_output(const Config& c, const fs::path& path) {
    reject_links(path);
    const auto output=fs::weakly_canonical(path);
    if (inside(output,fs::weakly_canonical(c.documents)) || output==fs::weakly_canonical(c.index))
        throw std::runtime_error("Output must not overwrite documents or the index");
}
Config load_config(const fs::path& path) {
    const auto j=json::parse(read_text(path,65536));
    if (!j.is_object()) throw std::runtime_error("Configuration must be an object");
    const auto base=fs::absolute(path).parent_path();
    const auto relative_path=[&](const char* key) {
        auto rel=fs::u8path(field(j,key));
        if (rel.is_absolute() || rel.has_root_name()) throw std::runtime_error(std::string("Use relative configuration path: ")+key);
        auto full=(base/rel).lexically_normal();
        reject_links(full);
        return full;
    };
    Config c;
    c.documents=relative_path("documents"); c.index=relative_path("index");
    c.server_url=field(j,"server_url"); c.model=field(j,"model");
    // Local-only by construction: documents never go to a remote API.
    const std::string prefix="http://127.0.0.1:";
    if(c.server_url.rfind(prefix,0)!=0) throw std::runtime_error("server_url must be http://127.0.0.1:PORT");
    auto port=c.server_url.substr(prefix.size());
    if(!port.empty() && port.back()=='/') port.pop_back();
    if(port.empty() || port.size()>5 || port.find_first_not_of("0123456789")!=std::string::npos || std::stoi(port)<1 || std::stoi(port)>65535)
        throw std::runtime_error("Invalid loopback port");
    c.server_url=prefix+port;
    c.context_size=positive_or_zero(j,"context_size"); c.max_tokens=positive_or_zero(j,"max_tokens");
    c.timeout_seconds=positive_or_zero(j,"timeout_seconds"); c.top_k=positive_or_zero(j,"top_k");
    c.chunk_lines=positive_or_zero(j,"chunk_lines");
    c.max_file_bytes=positive_or_zero(j,"max_file_bytes"); c.max_total_bytes=positive_or_zero(j,"max_total_bytes");
    if(c.context_size<512 || c.context_size>32768 || c.max_tokens<32 || c.max_tokens>=c.context_size ||
        c.timeout_seconds<1 || c.timeout_seconds>300 || c.top_k<1 || c.top_k>8 || c.chunk_lines<1 || c.chunk_lines>40 ||
        c.max_file_bytes<1 || c.max_file_bytes>10485760 || c.max_total_bytes<c.max_file_bytes || c.max_total_bytes>52428800)
        throw std::runtime_error("Configuration value outside supported limits");
    if(inside(fs::weakly_canonical(c.index),fs::weakly_canonical(c.documents)))
        throw std::runtime_error("Keep index outside documents");
    return c;
}
}
