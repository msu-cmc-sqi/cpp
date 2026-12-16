#include "box.hpp"
#include <httplib.h>

std::string post(Config config, const std::string &body) {
    httplib::Client server("127.0.0.1", config.port);
    server.set_connection_timeout(2);
    server.set_read_timeout(config.timeout);
    server.set_write_timeout(config.timeout);
    auto result = server.Post("/v1/chat/completions", body, "application/json");
    if (!result)
        throw std::runtime_error("llama-server: connection or timeout: " +
                                 httplib::to_string(result.error()));
    if (result->status != 200)
        throw std::runtime_error("llama-server HTTP " + std::to_string(result->status));
    return result->body;
}
