#include "folderqa.hpp"
#include <curl/curl.h>
#include <limits>
#include <memory>
#include <stdexcept>

namespace folderqa {
namespace {
void check(CURLcode code) {
    if(code!=CURLE_OK) throw std::runtime_error(std::string("libcurl: ")+curl_easy_strerror(code));
}
struct Runtime { Runtime(){check(curl_global_init(CURL_GLOBAL_DEFAULT));} ~Runtime(){curl_global_cleanup();} };
std::size_t receive(char* data,std::size_t size,std::size_t count,void* target) noexcept {
    try {
        if(size && count>(std::numeric_limits<std::size_t>::max)()/size) return 0;
        const auto bytes=size*count;
        auto& text=*static_cast<std::string*>(target);
        if(bytes>2097152-text.size()) return 0;
        text.append(data,bytes); return bytes;
    } catch(...) { return 0; }
}
}
std::string http_post(const std::string& url,const std::string& body,int timeout) {
    static Runtime runtime;
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(curl_slist_append(nullptr,"Content-Type: application/json"),curl_slist_free_all);
    if(!curl || !headers) throw std::runtime_error("Cannot initialize HTTP resources");
    std::string response; char error[CURL_ERROR_SIZE]={}; auto* h=curl.get();
    check(curl_easy_setopt(h,CURLOPT_URL,url.c_str()));
    check(curl_easy_setopt(h,CURLOPT_PROXY,""));
    check(curl_easy_setopt(h,CURLOPT_PROTOCOLS_STR,"http"));
    check(curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers.get()));
    check(curl_easy_setopt(h,CURLOPT_POST,1L));
    check(curl_easy_setopt(h,CURLOPT_POSTFIELDS,body.data()));
    check(curl_easy_setopt(h,CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(body.size())));
    check(curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,3L));
    check(curl_easy_setopt(h,CURLOPT_TIMEOUT,static_cast<long>(timeout)));
    check(curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L));
    check(curl_easy_setopt(h,CURLOPT_ERRORBUFFER,error));
    check(curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive));
    check(curl_easy_setopt(h,CURLOPT_WRITEDATA,&response));
    const auto result=curl_easy_perform(h);
    if(result==CURLE_COULDNT_CONNECT) throw std::runtime_error("Model server is unavailable; start llama-server and check the configured port");
    if(result==CURLE_OPERATION_TIMEDOUT) throw std::runtime_error("Model request timed out");
    if(result!=CURLE_OK) throw std::runtime_error(std::string("HTTP transport error: ")+(error[0]?error:curl_easy_strerror(result)));
    long status=0; check(curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status));
    if(status!=200) throw std::runtime_error("Model server returned HTTP "+std::to_string(status)+": "+response.substr(0,300));
    return response;
}
}
