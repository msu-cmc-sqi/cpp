#include "folderqa.hpp"
#include <curl/curl.h>
#include <limits>
#include <memory>
#include <stdexcept>

// <curl/curl.h> — внешний HTTP-клиент libcurl. Он передаёт байты, но не разбирает JSON.
// <memory> даёт unique_ptr — указатель, автоматически освобождающий принадлежащий ему ресурс.
namespace folderqa {
namespace {
// Безымянный namespace скрывает вспомогательные функции от других .cpp.
void check(CURLcode code) {
    if(code!=CURLE_OK) throw std::runtime_error(std::string("libcurl: ")+curl_easy_strerror(code));
}
// RAII: общая инициализация libcurl выполняется один раз и освобождается при завершении.
struct Runtime { Runtime(){check(curl_global_init(CURL_GLOBAL_DEFAULT));} ~Runtime(){curl_global_cleanup();} };
// noexcept означает, что функция не выпускает исключения наружу.
// data — байты порции, size*count — её размер, target — наш указатель на строку response.
std::size_t receive(char* data,std::size_t size,std::size_t count,void* target) noexcept {
    // libcurl передаёт тело ответа частями. Исключения не должны выйти из callback в C.
    try {
        if(size && count>(std::numeric_limits<std::size_t>::max)()/size) return 0;
        const auto bytes=size*count;
        // void* не содержит информации о типе. Восстанавливаем string*, затем * даёт саму строку.
        // auto& создаёт ссылку на неё, поэтому append() меняет исходный response, не копию.
        auto& text=*static_cast<std::string*>(target);
        // Лимит 2 МиБ защищает от неожиданно большого ответа сервера.
        if(bytes>2097152-text.size()) return 0;
        // Возвращаем libcurl число принятых байт. 0 для непустой порции прерывает передачу.
        text.append(data,bytes); return bytes;
    } catch(...) { return 0; }
}
}
std::string http_post(const std::string& url,const std::string& body,int timeout) {
    // Локальный static Runtime создаётся при первом вызове и живёт до завершения процесса.
    static Runtime runtime;
    // unique_ptr с пользовательскими deleter освобождает соединение и заголовки
    // как при успешном завершении, так и при исключении.
    // curl_easy_init() создаёт соединение. Второй аргумент unique_ptr — функция его освобождения.
    // decltype(&curl_easy_cleanup) выводит тип указателя на эту функцию.
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
    // curl_slist — список HTTP-заголовков. append(nullptr,...) создаёт его первый элемент.
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(curl_slist_append(nullptr,"Content-Type: application/json"),curl_slist_free_all);
    if(!curl || !headers) throw std::runtime_error("Cannot initialize HTTP resources");
    // get() даёт обычный CURL*, но владельцем ресурса остаётся unique_ptr.
    // error — буфер диагностики; {} заполняет массив нулями.
    std::string response; char error[CURL_ERROR_SIZE]={}; auto* h=curl.get();
    // curl_easy_setopt(handle, опция, значение) настраивает запрос; check() проверяет код возврата.
    // c_str() даёт C-строку с завершающим '\0', ожидаемую функцией C-библиотеки.
    check(curl_easy_setopt(h,CURLOPT_URL,url.c_str()));
    // Не используем proxy из окружения: запрос предназначен локальному серверу.
    check(curl_easy_setopt(h,CURLOPT_PROXY,""));
    check(curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"http"));
    check(curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers.get()));
    check(curl_easy_setopt(h,CURLOPT_POST,1L));
    // POSTFIELDS — указатель на тело запроса, POSTFIELDSIZE_LARGE — его точная длина в байтах.
    // libcurl использует нашу строку body; она должна существовать до конца perform().
    check(curl_easy_setopt(h,CURLOPT_POSTFIELDS,body.data()));
    check(curl_easy_setopt(h,CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(body.size())));
    // Отдельные ограничения на установление соединения и на запрос целиком.
    check(curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,3L));
    check(curl_easy_setopt(h,CURLOPT_TIMEOUT,static_cast<long>(timeout)));
    check(curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L));
    check(curl_easy_setopt(h,CURLOPT_ERRORBUFFER,error));
    // Регистрируем callback receive и передаём ему &response через параметр target.
    // Символ & здесь берёт адрес объекта; в объявлении auto& выше он обозначает ссылку.
    check(curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive));
    check(curl_easy_setopt(h,CURLOPT_WRITEDATA,&response));
    // Пока выполняется запрос, строки body и response должны оставаться живыми.
    // perform() выполняет запрос синхронно: вернётся после ответа или ошибки.
    const auto result=curl_easy_perform(h);
    if(result==CURLE_COULDNT_CONNECT) throw std::runtime_error("Model server is unavailable; start llama-server and check the configured port");
    if(result==CURLE_OPERATION_TIMEDOUT) throw std::runtime_error("Model request timed out");
    if(result!=CURLE_OK) throw std::runtime_error(std::string("HTTP transport error: ")+(error[0]?error:curl_easy_strerror(result)));
    // Успешная передача по сети ещё не означает HTTP 200: проверяем статус отдельно.
    // getinfo() записывает HTTP-статус в переменную, адрес которой передан через &status.
    long status=0; check(curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status));
    if(status!=200) throw std::runtime_error("Model server returned HTTP "+std::to_string(status)+": "+response.substr(0,300));
    return response;
}
}
