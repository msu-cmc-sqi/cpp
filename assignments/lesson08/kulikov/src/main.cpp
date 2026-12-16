#include "box.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace std;
namespace fs = std::filesystem;

int main(int argc, char **argv) try {
    if (argc == 2 && string(argv[1]) == "--help") {
        cout << "blackbox LOG NEW.md [FROM TO [MIN_LEVEL]]\n"
                "Time HH:MM:SS inclusive, levels INFO/WARN/ERROR. Reads ./config.json.\n"
                "Log: HH:MM:SS LEVEL message. Reports first ERROR with nearby warnings.\n";
        return 0;
    }
    if (argc != 3 && argc != 5 && argc != 6)
        throw runtime_error("see --help");
    fs::path output(argv[2]);
    if (output.extension() != ".md" || fs::exists(output))
        throw runtime_error("need a new .md file");
    auto path = fs::relative(argv[1], fs::absolute(output).parent_path()).generic_string();
    if (path.find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_/.-") != string::npos)
        throw runtime_error("unsupported log path");
    ifstream input(argv[1]), config("config.json");
    if (!input || !config)
        throw runtime_error("cannot open log or config.json");
    auto settings = configure(config);
    auto events =
        select_events(input, argc >= 5 ? parse_time(argv[3]) : 0,
                      argc >= 5 ? parse_time(argv[4]) : 86399, argc == 6 ? argv[5] : "WARN");
    Advice advice{};
    if (!events.empty()) {
        auto start = chrono::steady_clock::now();
        advice = analyze(settings, events);
        cout << "model_ms="
             << chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now() - start)
                    .count()
             << '\n';
    }
    auto result = report(events, path, advice);
    FILE *file = fopen(argv[2], "wx");
    if (!file)
        throw runtime_error("cannot create output");
    auto written = fwrite(result.data(), 1, result.size(), file);
    if (fclose(file) || written != result.size()) {
        fs::remove(output);
        throw runtime_error("write failed");
    }
    cout << result;
} catch (const exception &e) {
    cerr << "Error: " << e.what() << '\n';
    return 1;
}
