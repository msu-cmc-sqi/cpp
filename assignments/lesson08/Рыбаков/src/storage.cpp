#include "storage.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <system_error>
#include <unistd.h>

void write_atomically(const std::filesystem::path& destination, std::string_view content) {
    auto temporary = (destination.parent_path() / ".minutes-XXXXXX").string();
    int descriptor = mkstemp(temporary.data());
    if (descriptor == -1) {
        throw std::system_error(errno, std::generic_category(), "Не удалось создать временный файл");
    }
    auto fail = [&](int error, const char* message) {
        std::remove(temporary.c_str());
        throw std::system_error(error, std::generic_category(), message);
    };
    auto* stream = fdopen(descriptor, "wb");
    if (!stream) {
        int error = errno;
        close(descriptor);
        fail(error, "Не удалось открыть временный файл");
    }

    bool written = std::fwrite(content.data(), 1, content.size(), stream) == content.size() &&
                   std::fflush(stream) == 0 && fsync(descriptor) == 0;
    int write_error = errno;
    int close_result = std::fclose(stream);
    if (!written) fail(write_error ? write_error : EIO, "Не удалось записать файл");
    if (close_result != 0) fail(errno, "Не удалось закрыть временный файл");
    if (std::rename(temporary.c_str(), destination.c_str()) != 0) {
        fail(errno, "Не удалось заменить файл");
    }
}
