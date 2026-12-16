#include "folderqa.hpp"
#include <chrono>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>

using namespace folderqa;
void require(bool value) {if(!value) throw std::runtime_error("assertion failed");}
template<class F> void rejects(F f) { bool caught=false; try{f();}catch(const std::exception&){caught=true;} require(caught); }
int main() {
    const auto root=fs::current_path()/fs::u8path("unit-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {fs::path root; ~Cleanup(){std::error_code e; fs::remove_all(root,e);}} cleanup{root};
    fs::create_directories(root/"docs");
    Config c{root/"docs",root/"data/index.json","http://127.0.0.1:8088","folder-model",4096,256,10,4,2400,1048576,10485760};
    int passed=0,failed=0;
    const auto test=[&](const char* name,const std::function<void()>& f) {
        try{f();++passed;std::cout<<"PASS "<<name<<'\n';}catch(const std::exception& e){++failed;std::cerr<<"FAIL "<<name<<": "<<e.what()<<'\n';}
    };
    test("atomic replacement",[&]{write_atomic(root/"saved.txt","old");write_atomic(root/"saved.txt","new");require(read_text(root/"saved.txt",10)=="new");});
    test("file size limit",[&]{rejects([&]{read_text(root/"saved.txt",2);});});
    test("invalid UTF8 and NUL",[&]{rejects([]{validate_utf8(std::string("\xC3"));});rejects([]{validate_utf8(std::string("x\0y",3));});});
    test("BOM and CRLF",[&]{write_atomic(root/"bom.txt","\xEF\xBB\xBF" "a\r\nb");require(read_text(root/"bom.txt",30)=="a\nb");});
    test("token normalization",[&]{require(tokenize("CMAKE ТЕСТЫ") == tokenize("cmake тесты"));require(tokenize("the and как и").empty());});
    write_atomic(c.documents/"a.md","Build with CMake.\nRun CTest tests.\n\nSave the report.\n");
    write_atomic(c.documents/"b.txt","Backup retention is 7 days.\n");
    Index index=build_index(c);
    test("line-aware chunks",[&]{require(index.chunks.size()==3);require(index.chunks[1].line==4);});
    test("persistent index roundtrip",[&]{write_atomic(c.index,encode_index(index).dump());require(encode_index(load_index(c))==encode_index(index));});
    test("TF-IDF matches",[&]{auto h=search(index,"CTest tests",4);require(!h.empty() && h[0].chunk.path=="a.md");});
    test("out of domain",[&]{require(search(index,"quasars unicorns",4).empty());});
    test("index corrupt id",[&]{auto j=encode_index(index);j["chunks"][0]["id"]=9;rejects([&]{decode_index(j);});});
    test("index traversal",[&]{auto j=encode_index(index);j["chunks"][0]["path"]="../outside";rejects([&]{decode_index(j);});});
    test("changed deleted and added document detection",[&]{
        write_atomic(c.documents/"a.md","Changed\n");rejects([&]{load_index(c);});
        write_atomic(c.documents/"a.md","Build with CMake.\nRun CTest tests.\n\nSave the report.\n");
        write_atomic(c.documents/"new.md","new");rejects([&]{load_index(c);}); fs::remove(c.documents/"new.md");
        fs::remove(c.documents/"b.txt");rejects([&]{load_index(c);});write_atomic(c.documents/"b.txt","Backup retention is 7 days.\n");
    });
    test("empty folder",[&]{fs::create_directories(root/"empty");auto e=c;e.documents=root/"empty";require(build_index(e).chunks.empty());});
    test("long lines rejected",[&]{write_atomic(c.documents/"long.md",std::string(2401,'x'));rejects([&]{build_index(c);});fs::remove(c.documents/"long.md");});
    test("document output protected",[&]{rejects([&]{protect_output(c,c.documents/"new.md");});rejects([&]{protect_output(c,c.index);});});
    test("integer fields",[&]{rejects([]{positive_or_zero({{"n",true}},"n");});rejects([]{positive_or_zero({{"n",-1}},"n");});rejects([]{positive_or_zero({{"n",1.0}},"n");});});
    auto hits=search(index,"CTest tests",4);
    const auto model=json({{"evidence",json::array({{{"source_id",hits[0].chunk.id},{"quote","Run CTest tests."}}})}});
    test("quote location",[&]{auto evidence=validate_evidence(model,hits);require(evidence[0]["line_start"]==2 && evidence[0]["line_end"]==2);});
    test("unknown citation",[&]{auto bad=model;bad["evidence"][0]["source_id"]=999;rejects([&]{validate_evidence(bad,hits);});});
    test("hallucinated quote",[&]{auto bad=model;bad["evidence"][0]["quote"]="Run DELETE.";rejects([&]{validate_evidence(bad,hits);});});
    test("duplicates and extra fields",[&]{auto bad=model;bad["evidence"].push_back(bad["evidence"][0]);rejects([&]{validate_evidence(bad,hits);});bad=model;bad["answer"]="invented";rejects([&]{validate_evidence(bad,hits);});});
    test("empty evidence is explicit refusal",[&]{require(validate_evidence({{"evidence",json::array()}},hits).empty());});
    test("tampered source content detection",[&]{auto bad=encode_index(index);bad["chunks"][0]["text"]="tampered";write_atomic(c.index,bad.dump());rejects([&]{load_index(c);});write_atomic(c.index,encode_index(index).dump());});
    test("config limits and remote URL",[&]{
        json cfg={{"documents","docs"},{"index","data/config-index.json"},{"server_url","http://127.0.0.1:8088"},{"model","folder-model"},
            {"context_size",4096},{"max_tokens",256},{"timeout_seconds",10},{"top_k",4},{"max_chunk_bytes",2400},{"max_file_bytes",1024},{"max_total_bytes",4096}};
        write_atomic(root/"config.json",cfg.dump());require(load_config(root/"config.json").top_k==4);
        cfg["server_url"]="https://example.com";write_atomic(root/"config.json",cfg.dump());rejects([&]{load_config(root/"config.json");});
        cfg["server_url"]="http://127.0.0.1:8088";cfg["top_k"]=0;write_atomic(root/"config.json",cfg.dump());rejects([&]{load_config(root/"config.json");});
    });
    test("cosine analytic value and direction",[&]{
        Index x; x.chunks={{0,1,"a","alpha beta"},{1,1,"b","alpha beta gamma"},{2,1,"c","alpha"}};
        auto h=search(x,"alpha beta",8);
        require(h.size()==3 && h[0].chunk.id==0 && std::abs(h[0].score-1.0)<1e-12);
        for(const auto& hit:h) require(hit.score>0 && hit.score<=1);
        require(search(x,"unknown",4).empty());
        require(search(x,"the and",4).empty());
        Index simple; simple.chunks={{0,1,"a","alpha beta"}};
        require(std::abs(search(simple,"alpha",1)[0].score-1/std::sqrt(2.0))<1e-12);
    });
    test("paragraph boundaries and long paragraph splitting",[&]{
        auto local=c; local.documents=root/"paragraphs"; local.max_chunk_bytes=256;
        fs::create_directories(local.documents);
        write_atomic(local.documents/"p.txt","\nfirst\nsecond\n \t\n\nthird\n");
        auto x=build_index(local);
        require(x.chunks.size()==2 && x.chunks[0].line==2 && x.chunks[0].text=="first\nsecond" && x.chunks[1].line==6);
        write_atomic(local.documents/"p.txt",std::string(150,'a')+"\n"+std::string(150,'b')+"\n");
        x=build_index(local);require(x.chunks.size()==2 && x.chunks[1].line==2);
    });
    std::cout<<passed<<" passed, "<<failed<<" failed\n"; return failed?1:0;
}
