#include "folderqa.hpp"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
using namespace folderqa;

int run(int argc,char** argv) {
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
        if(argc==2 && std::string(argv[1])=="--help") {std::cout<<help; return 0;}
        int pos=1; fs::path config_path="config.example.json";
        if(argc>pos && std::string(argv[pos])=="--config") {
            if(argc<=pos+1) throw std::runtime_error("Missing configuration path");
            config_path=fs::u8path(argv[pos+1]); pos+=2;
        }
        if(pos>=argc) throw std::runtime_error(help);
        const std::string command=argv[pos++];
        const auto c=load_config(config_path);
        if(command=="index" && pos==argc) {
            auto index=build_index(c); write_atomic(c.index,encode_index(index).dump(2));
            std::cout<<"Indexed "<<index.fingerprints.size()<<" files, "<<index.chunks.size()<<" chunks\n"; return 0;
        }
        if(command=="search" && pos+1==argc) {
            auto hits=search(load_index(c),argv[pos],c.top_k);
            json out=json::array();
            for(const auto& h:hits) out.push_back({{"source_id",h.chunk.id},{"path",h.chunk.path},{"line",h.chunk.line},{"score",h.score},{"text",h.chunk.text}});
            std::cout<<out.dump(2)<<'\n'; return 0;
        }
        if((command=="ask" || command=="export") && pos+3==argc && std::string(argv[pos+1])=="--out") {
            const auto output=fs::u8path(argv[pos+2]); protect_output(c,output);
            if(command=="ask") {
                auto report=ask(c,load_index(c),argv[pos]);
                const auto rendered=markdown(report);
                write_atomic(output,report.dump(2)); std::cout<<rendered; return 0;
            }
            auto report=json::parse(read_text(fs::u8path(argv[pos]),2097152));
            const auto index=load_index(c);
            if(report.at("fingerprints")!=json(index.fingerprints)) throw std::runtime_error("Saved answer refers to different document content");
            json proposed={{"evidence",json::array()}}; std::vector<Hit> context;
            for(const auto& chunk:index.chunks) context.push_back({chunk,0});
            for(const auto& e:report.at("evidence")) proposed["evidence"].push_back({{"source_id",e.at("source_id")},{"quote",e.at("quote")}});
            if(validate_evidence(proposed,context)!=report.at("evidence")) throw std::runtime_error("Saved citations have been modified");
            write_atomic(output,markdown(report)); std::cout<<"Exported "<<output.u8string()<<'\n'; return 0;
        }
        throw std::runtime_error("Invalid arguments.\n"+help);
    } catch(const std::exception& e) {
        std::cerr<<"Error: "<<e.what()<<'\n'; return 1;
    }
}

#ifdef _WIN32
// Windows passes native command-line arguments as UTF-16, irrespective of console CP.
int wmain(int argc,wchar_t** wide) {
    std::vector<std::string> values;
    for(int i=0;i<argc;++i) {
        const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide[i],-1,nullptr,0,nullptr,nullptr);
        if(!bytes) return 1;
        std::string value(static_cast<std::size_t>(bytes),'\0');
        if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide[i],-1,value.data(),bytes,nullptr,nullptr)) return 1;
        value.pop_back(); values.push_back(std::move(value));
    }
    std::vector<char*> args;
    for(auto& value:values) args.push_back(value.data());
    return run(argc,args.data());
}
#else
int main(int argc,char** argv) { return run(argc,argv); }
#endif
