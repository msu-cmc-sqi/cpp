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

// fs — сокращение std::filesystem, json — сокращение nlohmann::json (из folderqa.hpp).
// <fstream>: ifstream читает файлы, ofstream записывает; <limits>: пределы числовых типов.
// <chrono>: часы; <atomic>: счётчик с безопасным доступом из нескольких потоков.
// <stdexcept>: runtime_error — исключение с текстом ошибки; throw передаёт его вызывающему коду.
namespace folderqa {
void validate_utf8(const std::string& text) {
    if (text.find('\0') != std::string::npos) throw std::runtime_error("NUL byte: binary input is not supported");
    // Строгая сериализация nlohmann проверяет UTF-8, включая оборванные последовательности.
    // json(text) создаёт JSON-строку, dump() превращает JSON в текст.
    // (void) явно показывает, что возвращённая строка нам не нужна — важна проверка.
    try { (void)json(text).dump(); }
    catch (const json::exception&) { throw std::runtime_error("Input must be valid UTF-8"); }
}
std::string read_text(const fs::path& file, std::size_t limit) {
    // Читаем порциями, чтобы отклонить слишком большой файл до загрузки целиком.
    // binary отключает автоматическую обработку переводов строк файловым потоком.
    // Поток закроет файл сам при выходе из функции (RAII).
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read: " + file.u8string());
    std::string text;
    char buffer[4096];
    while (input) {
        // read() запрашивает sizeof buffer байт; gcount() возвращает реально прочитанное число.
        // std::size_t — беззнаковый тип для размеров; static_cast явно меняет тип числа.
        input.read(buffer, sizeof buffer);
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > limit - text.size()) throw std::runtime_error("File size limit exceeded: " + file.u8string());
        // append(указатель, длина) добавляет ровно count байт, не ожидая завершающий '\0'.
        text.append(buffer,count);
    }
    // eof() означает достижение конца файла. u8string() даёт UTF-8-представление пути.
    if (!input.eof()) throw std::runtime_error("Read error: " + file.u8string());
    validate_utf8(text);
    // Убираем UTF-8 BOM и приводим Windows-переносы CRLF к LF.
    // Это обеспечивает одинаковое разбиение на строки на разных платформах.
    // compare(позиция, длина, образец) возвращает 0 при совпадении; erase(0,3) удаляет 3 байта.
    if (text.compare(0,3,"\xEF\xBB\xBF") == 0) text.erase(0,3);
    std::string normalized;
    for (std::size_t i=0;i<text.size();++i) {
        if (text[i]=='\r' && i+1<text.size() && text[i+1]=='\n') continue;
        normalized += text[i];
    }
    return normalized;
}
void reject_links(const fs::path& path) {
    // Проверяем каждый компонент: ссылка может находиться не только в самом файле,
    // но и в одном из родительских каталогов. Windows junction тоже отклоняются.
    // absolute() делает путь абсолютным; lexically_normal() упрощает . и .. без чтения файлов.
    auto full = fs::absolute(path).lexically_normal();
    fs::path part;
    for (const auto& component : full) {
        // У fs::path оператор / соединяет части пути, а /= дописывает часть к существующему пути.
        part /= component;
#ifdef _WIN32
        // Windows API: W-версия принимает UTF-16. c_str() даёт указатель на символы пути.
        // Атрибуты — битовые флаги, поэтому нужный флаг проверяется операцией &.
        const auto attributes=GetFileAttributesW(part.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Reparse point is not supported: " + part.u8string());
#endif
        // symlink_status() проверяет саму запись пути, не переходя по ссылке.
        if (fs::is_symlink(fs::symlink_status(part)))
            throw std::runtime_error("Symlink path is not supported: " + part.u8string());
    }
}
void write_atomic(const fs::path& file, const std::string& text) {
    reject_links(file);
    // parent_path() убирает имя файла; create_directories() создаёт недостающие родительские папки.
    const auto parent = fs::absolute(file).parent_path();
    fs::create_directories(parent);
    // static сохраняет счётчик между вызовами функции; sequence++ увеличивает его атомарно.
    static std::atomic<unsigned long> sequence{0};
#ifdef _WIN32
    const auto pid = GetCurrentProcessId();
#else
    const auto pid = getpid();
#endif
    // Временный файл расположен рядом с конечным: замена остаётся на одном томе.
    // PID, часы и счётчик уменьшают вероятность столкновения имён разных записей.
    // to_string() превращает число в строку. steady_clock не зависит от перевода системных часов.
    const auto suffix = ".tmp-" + std::to_string(pid) + "-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(sequence++);
    // filename() оставляет только имя файла, без родительских каталогов.
    const auto temporary = parent / (file.filename().u8string() + suffix);
    try {
        // Флаги объединяются через |. trunc очищает только наш новый временный файл.
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("Cannot create output temporary file");
        // data() — указатель на байты строки; size() — их количество.
        // write() пишет байты, flush() сбрасывает буфер потока, close() закрывает файл.
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) throw std::runtime_error("Cannot write output");
        out.close();
        if (!out) throw std::runtime_error("Cannot close output");
#ifdef _WIN32
        // Старый файл заменяется только после успешной записи и закрытия нового.
        if (!MoveFileExW(temporary.c_str(), fs::absolute(file).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Atomic replacement failed, Windows error " + std::to_string(GetLastError()));
#else
        fs::rename(temporary, file);
#endif
    } catch (...) {
        // При ошибке удаляем временный файл; прежний отчёт не затирается заранее.
        // Перегрузка remove(path, error_code) записывает ошибку в объект вместо исключения:
        // при уборке нельзя потерять первоначальную причину сбоя.
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw;
    }
}
int positive_or_zero(const json& j, const char* key) {
    // is_object()/is_number_integer() проверяют тип JSON; contains() — наличие ключа.
    // at() читает поле с проверкой существования; get<int>() извлекает число C++.
    // numeric_limits<int>::max() — наибольшее значение int, а не произвольный лимит проекта.
    // JSON bool и дробное число не принимаются вместо целого параметра.
    if (!j.is_object() || !j.contains(key) || !j.at(key).is_number_integer() ||
        j.at(key)<0 || j.at(key)>(std::numeric_limits<int>::max)())
        throw std::runtime_error(std::string("Expected nonnegative integer: ") + key);
    return j.at(key).get<int>();
}
static std::string field(const json& j, const char* key) {
    // find_first_not_of() ищет первый символ, которого нет в указанном наборе пробелов.
    // std::string::npos — специальное значение «позиция не найдена».
    if (!j.contains(key) || !j.at(key).is_string()) throw std::runtime_error(std::string("Expected string: ")+key);
    auto value=j.at(key).get<std::string>();
    if (value.empty() || value.find_first_not_of(" \r\n\t")==std::string::npos) throw std::runtime_error(std::string("Empty field: ")+key);
    return value;
}
static bool inside(const fs::path& path, const fs::path& root) {
    // Сравниваем компоненты, а не строковый префикс: docs2 не является частью docs.
    // На Windows регистр букв не должен позволять обходить защиту путей.
    // begin()/end() дают итераторы: ими перебираем компоненты двух путей параллельно.
    auto p=path.begin(), r=root.begin();
    for (;r!=root.end();++p,++r) {
        if(p==path.end()) return false;
#ifdef _WIN32
        // native() возвращает путь в родном формате ОС (в Windows это широкая строка).
        // CompareStringOrdinal(..., TRUE) сравнивает её без учёта регистра.
        const auto a=p->native(),b=r->native();
        if(CompareStringOrdinal(a.c_str(),static_cast<int>(a.size()),b.c_str(),static_cast<int>(b.size()),TRUE)!=CSTR_EQUAL) return false;
#else
        if(*p!=*r) return false;
#endif
    }
    return true;
}
void protect_output(const Config& c, const fs::path& path) {
    // Сохранение ответа не должно перезаписать исходные документы или индекс.
    reject_links(path);
    // weakly_canonical() разрешает существующие части пути; конечный файл ещё может отсутствовать.
    const auto output=fs::weakly_canonical(path);
    if (inside(output,fs::weakly_canonical(c.documents)) || output==fs::weakly_canonical(c.index))
        throw std::runtime_error("Output must not overwrite documents or the index");
}
Config load_config(const fs::path& path) {
    // parse() превращает JSON-текст в дерево объектов/массивов/значений.
    const auto j=json::parse(read_text(path,65536));
    if (!j.is_object()) throw std::runtime_error("Configuration must be an object");
    const auto base=fs::absolute(path).parent_path();
    // Относительные пути конфигурации считаются от её каталога, не от рабочего каталога.
    // Лямбда — небольшая локальная функция. [&] позволяет ей использовать base и j по ссылке.
    const auto relative_path=[&](const char* key) {
        // u8path() создаёт путь из UTF-8, правильно преобразуя русские имена на Windows.
        auto rel=fs::u8path(field(j,key));
        if (rel.is_absolute() || rel.has_root_name()) throw std::runtime_error(std::string("Use relative configuration path: ")+key);
        auto full=(base/rel).lexically_normal();
        reject_links(full);
        return full;
    };
    Config c;
    c.documents=relative_path("documents"); c.index=relative_path("index");
    c.server_url=field(j,"server_url"); c.model=field(j,"model");
    // Разрешён только loopback: документы не отправляются во внешний API.
    const std::string prefix="http://127.0.0.1:";
    // rfind(prefix,0)==0 проверяет начало строки; substr(n) берёт остаток с позиции n.
    if(c.server_url.rfind(prefix,0)!=0) throw std::runtime_error("server_url must be http://127.0.0.1:PORT");
    auto port=c.server_url.substr(prefix.size());
    if(!port.empty() && port.back()=='/') port.pop_back();
    // stoi() преобразует текст порта в int; до него проверяются длина и наличие только цифр.
    if(port.empty() || port.size()>5 || port.find_first_not_of("0123456789")!=std::string::npos || std::stoi(port)<1 || std::stoi(port)>65535)
        throw std::runtime_error("Invalid loopback port");
    c.server_url=prefix+port;
    c.context_size=positive_or_zero(j,"context_size"); c.max_tokens=positive_or_zero(j,"max_tokens");
    c.timeout_seconds=positive_or_zero(j,"timeout_seconds"); c.top_k=positive_or_zero(j,"top_k");
    c.max_chunk_bytes=positive_or_zero(j,"max_chunk_bytes");
    c.max_file_bytes=positive_or_zero(j,"max_file_bytes"); c.max_total_bytes=positive_or_zero(j,"max_total_bytes");
    // Ограничиваем расход ресурсов и исключаем бессмысленные сочетания параметров.
    if(c.context_size<512 || c.context_size>32768 || c.max_tokens<32 || c.max_tokens>=c.context_size ||
        c.timeout_seconds<1 || c.timeout_seconds>300 || c.top_k<1 || c.top_k>8 || c.max_chunk_bytes<256 || c.max_chunk_bytes>8192 ||
        c.max_file_bytes<1 || c.max_file_bytes>10485760 || c.max_total_bytes<c.max_file_bytes || c.max_total_bytes>52428800)
        throw std::runtime_error("Configuration value outside supported limits");
    if(inside(fs::weakly_canonical(c.index),fs::weakly_canonical(c.documents)))
        throw std::runtime_error("Keep index outside documents");
    return c;
}
}
