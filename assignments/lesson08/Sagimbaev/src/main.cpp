#include "folderqa.hpp"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
// using namespace позволяет писать Config/json/fs без префикса folderqa:: в этом .cpp.
using namespace folderqa;

// argc — количество аргументов; argv — массив C-строк. argv[0] — имя/путь программы.
int run(int argc,char** argv) {
    // Здесь только разбор CLI и связывание компонентов; алгоритмы вынесены в библиотеку.
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8); SetConsoleCP(CP_UTF8);
#endif
    try {
        const std::string help=
            "FolderQA / Спроси свою папку (UTF-8)\n"
            "folderqa [--config config.example.json] index\n"
            "folderqa [--config config.example.json] search \"question\"\n"
            "folderqa [--config config.example.json] ask \"question\" --out data/answer.json\n"
            "folderqa [--config config.example.json] export data/answer.json --out data/answer.md\n"
            "Paths in config are relative to its file. CLI input/output paths are relative to current directory.\n";
        // std::cout — обычный вывод, std::cerr ниже — вывод ошибок. << добавляет текст в поток.
        if(argc==2 && std::string(argv[1])=="--help") {std::cout<<help; return 0;}
        // Сначала необязательный --config, затем команда и её аргументы.
        int pos=1; fs::path config_path="config.example.json";
        if(argc>pos && std::string(argv[pos])=="--config") {
            if(argc<=pos+1) throw std::runtime_error("Missing configuration path");
            config_path=fs::u8path(argv[pos+1]); pos+=2;
        }
        if(pos>=argc) throw std::runtime_error(help);
        const std::string command=argv[pos++];
        const auto c=load_config(config_path);
        if(command=="index" && pos==argc) {
            // Строим новый снимок целиком и лишь затем заменяем файл индекса.
            // dump(2) сериализует JSON с отступом 2 пробела, чтобы файл было удобно читать.
            auto index=build_index(c); write_atomic(c.index,encode_index(index).dump(2));
            std::cout<<"Indexed "<<index.fingerprints.size()<<" files, "<<index.chunks.size()<<" chunks\n"; return 0;
        }
        if(command=="search" && pos+1==argc) {
            // Поиск показывает кандидатов с оценками TF-IDF; модель здесь не нужна.
            auto hits=search(load_index(c),argv[pos],c.top_k);
            json out=json::array();
            for(const auto& h:hits) out.push_back({{"source_id",h.chunk.id},{"path",h.chunk.path},{"line",h.chunk.line},{"score",h.score},{"text",h.chunk.text}});
            std::cout<<out.dump(2)<<'\n'; return 0;
        }
        if((command=="ask" || command=="export") && pos+3==argc && std::string(argv[pos+1])=="--out") {
            const auto output=fs::u8path(argv[pos+2]); protect_output(c,output);
            if(command=="ask") {
                // Сначала получаем и проверяем весь отчёт. При исключении старый
                // выходной файл не изменится, потому что запись ещё не начиналась.
                auto report=ask(c,load_index(c),argv[pos]);
                const auto rendered=markdown(report);
                write_atomic(output,report.dump(2)); std::cout<<rendered; return 0;
            }
            // export использует сохранённый JSON, не запускает генерацию повторно.
            auto report=json::parse(read_text(fs::u8path(argv[pos]),2097152));
            const auto index=load_index(c);
            if(report.at("fingerprints")!=json(index.fingerprints)) throw std::runtime_error("Saved answer refers to different document content");
            // Повторно вычисляем сведения об источниках: нельзя незаметно подменить
            // путь или номера строк в сохранённом отчёте перед экспортом.
            json proposed={{"evidence",json::array()}}; std::vector<Hit> context;
            for(const auto& chunk:index.chunks) context.push_back({chunk,0});
            for(const auto& e:report.at("evidence")) proposed["evidence"].push_back({{"source_id",e.at("source_id")},{"quote",e.at("quote")}});
            if(validate_evidence(proposed,context)!=report.at("evidence")) throw std::runtime_error("Saved citations have been modified");
            write_atomic(output,markdown(report)); std::cout<<"Exported "<<output.u8string()<<'\n'; return 0;
        }
        throw std::runtime_error("Invalid arguments.\n"+help);
    // Сюда доходят исключения из файловой системы, JSON, HTTP и наших проверок.
    // what() возвращает текст ошибки; код 1 сообщает оболочке о неуспешном завершении.
    } catch(const std::exception& e) {
        std::cerr<<"Error: "<<e.what()<<'\n'; return 1;
    }
}

#ifdef _WIN32
// Windows передаёт аргументы в UTF-16 независимо от кодовой страницы консоли.
// Явное преобразование сохраняет русские вопросы и имена файлов в UTF-8.
int wmain(int argc,wchar_t** wide) {
    std::vector<std::string> values;
    for(int i=0;i<argc;++i) {
        // Первый вызов Windows API узнаёт размер UTF-8-буфера (включая завершающий ноль),
        // второй записывает результат в выделенную строку. -1 означает «до конца C-строки».
        const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide[i],-1,nullptr,0,nullptr,nullptr);
        if(!bytes) return 1;
        std::string value(static_cast<std::size_t>(bytes),'\0');
        if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide[i],-1,value.data(),bytes,nullptr,nullptr)) return 1;
        // pop_back() убирает служебный завершающий ноль из размера std::string.
        // push_back(move(...)) переносит строку в vector, не копируя её содержимое.
        value.pop_back(); values.push_back(std::move(value));
    }
    std::vector<char*> args;
    // Создаём char**-совместимый массив указателей. Сами строки живут в values до конца run().
    for(auto& value:values) args.push_back(value.data());
    return run(argc,args.data());
}
#else
int main(int argc,char** argv) { return run(argc,argv); }
#endif
