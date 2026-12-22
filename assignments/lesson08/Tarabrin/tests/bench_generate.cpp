#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include "config.h"
#include "file_reader.h"
#include "http_client.h"
#include "request_construct.h"

using json = nlohmann::json;
using std::cout;
using std::string;

// Читает значение (в КБ) из /proc/<pid>/status, например VmRSS или VmHWM.
static long readProcStatusKb(int pid, const string& key) {
    std::ifstream f("/proc/" + std::to_string(pid) + "/status");
    string line;
    while (std::getline(f, line)) {
        if (line.rfind(key + ":", 0) == 0) {
            std::istringstream ss(line.substr(key.size() + 1));
            long value = 0;
            ss >> value;
            return value;
        }
    }
    return -1;
}

static int findLlamaServerPid() {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/proc", ec)) {
        string name = entry.path().filename().string();
        bool numeric = !name.empty();
        for (char ch : name) {
            if (ch < '0' || ch > '9') { numeric = false; break; }
        }
        if (!numeric) continue;

        std::ifstream cmdline(entry.path() / "cmdline", std::ios::binary);
        string cmd((std::istreambuf_iterator<char>(cmdline)),
                   std::istreambuf_iterator<char>());
        if (cmd.find("llama-server") != string::npos ||
            cmd.find("llama_server") != string::npos) {
            return std::atoi(name.c_str());
        }
    }
    return -1;
}

int main(int argc, char** argv) {
    int cards = argc > 1 ? std::atoi(argv[1]) : 2;
    string text_path = argc > 2
        ? string(argv[2])
        : string(PROJECT_SOURCE_DIR) + "/Texts/parliament_rf.txt";

    loadConfig(string(PROJECT_SOURCE_DIR) + "/config.json");
    string text = loadTextFile(text_path);
    json request = request_construct_1(text, cards);

    int pid = findLlamaServerPid();
    long rss_before = pid > 0 ? readProcStatusKb(pid, "VmRSS") : -1;
    long hwm_before = pid > 0 ? readProcStatusKb(pid, "VmHWM") : -1;

    auto start = std::chrono::steady_clock::now();
    string raw_response = sendHttpRequest(cfg.server_url, request.dump());
    auto finish = std::chrono::steady_clock::now();
    double elapsed_ms =
        std::chrono::duration<double, std::milli>(finish - start).count();

    json response = json::parse(raw_response);
    json content = content_get_1(response);

    long rss_after = pid > 0 ? readProcStatusKb(pid, "VmRSS") : -1;
    long hwm_after = pid > 0 ? readProcStatusKb(pid, "VmHWM") : -1;

    cout << "text: " << text_path << "\n";
    cout << "cards requested: " << cards << "\n";
    cout << "cards received: "
         << (content.contains("cards") ? content["cards"].size() : 0) << "\n";
    cout << "generation_time_ms: " << elapsed_ms << "\n";
    cout << "server_pid: " << pid << "\n";
    cout << "server_vm_rss_before_kb: " << rss_before << "\n";
    cout << "server_vm_rss_after_kb: " << rss_after << "\n";
    cout << "server_vm_hwm_before_kb: " << hwm_before << "\n";
    cout << "server_vm_hwm_after_kb: " << hwm_after << "\n";
    return 0;
}
