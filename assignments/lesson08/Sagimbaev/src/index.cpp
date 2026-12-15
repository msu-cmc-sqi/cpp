#include "folderqa.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

namespace folderqa {
static std::string fingerprint(const std::string& text) {
    std::uint64_t value=14695981039346656037ULL;
    for(unsigned char b:text) { value^=b; value*=1099511628211ULL; }
    std::ostringstream out; out<<std::hex<<value<<":"<<text.size(); return out.str();
}
Index build_index(const Config& c) {
    reject_links(c.documents);
    if(!fs::is_directory(c.documents) || fs::is_symlink(c.documents)) throw std::runtime_error("Documents directory missing or symlinked");
    Index index; index.root=fs::canonical(c.documents).u8string();
    std::vector<fs::path> files;
    std::size_t entries=0;
    for(const auto& entry:fs::recursive_directory_iterator(c.documents)) {
        if(++entries>10000) throw std::runtime_error("Too many filesystem entries (maximum 10000)");
        reject_links(entry.path());
        if(entry.is_symlink()) throw std::runtime_error("Symlink inside corpus: "+entry.path().u8string());
        if(!entry.is_regular_file()) continue;
        auto ext=entry.path().extension().u8string();
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char b){return static_cast<char>(std::tolower(b));});
        if(ext==".txt" || ext==".md") files.push_back(entry.path());
        if(files.size()>512) throw std::runtime_error("At most 512 text documents supported");
    }
    std::sort(files.begin(),files.end());
    std::size_t total=0;
    for(const auto& file:files) {
        auto text=read_text(file,c.max_file_bytes);
        total+=text.size(); if(total>c.max_total_bytes) throw std::runtime_error("Corpus size limit exceeded");
        const auto relative=fs::relative(file,c.documents).generic_u8string();
        index.fingerprints[relative]=fingerprint(text);
        std::istringstream in(text); std::string line, group; int number=0,first=1,count=0;
        const auto flush=[&] {
            if(group.find_first_not_of(" \t\r\n")!=std::string::npos)
                index.chunks.push_back({static_cast<int>(index.chunks.size()),first,relative,group});
            group.clear(); count=0;
            if(index.chunks.size()>4096) throw std::runtime_error("Too many chunks (maximum 4096)");
        };
        while(std::getline(in,line)) {
            ++number;
            if(line.size()>2000) throw std::runtime_error("Line exceeds 2000 UTF-8 bytes: "+relative+":"+std::to_string(number));
            if(count && (count>=c.chunk_lines || group.size()+line.size()+1>2400)) flush();
            if(!count) first=number;
            if(count) group+='\n';
            group+=line; ++count;
        }
        if(count) flush();
    }
    return index;
}
json encode_index(const Index& x) {
    json j={{"version",1},{"root",x.root},{"fingerprints",x.fingerprints},{"chunks",json::array()}};
    for(const auto& c:x.chunks) j["chunks"].push_back({{"id",c.id},{"line",c.line},{"path",c.path},{"text",c.text}});
    return j;
}
Index decode_index(const json& j) {
    if(!j.is_object() || j.at("version")!=1 || !j.at("root").is_string() || !j.at("fingerprints").is_object() || !j.at("chunks").is_array())
        throw std::runtime_error("Invalid index schema");
    Index x; x.root=j.at("root").get<std::string>();
    for(auto it=j.at("fingerprints").begin();it!=j.at("fingerprints").end();++it) x.fingerprints[it.key()]=it.value().get<std::string>();
    for(const auto& v:j.at("chunks")) {
        Chunk c{positive_or_zero(v,"id"),positive_or_zero(v,"line"),v.at("path").get<std::string>(),v.at("text").get<std::string>()};
        const auto path=fs::u8path(c.path);
        if(c.id!=static_cast<int>(x.chunks.size()) || c.line<1 || path.is_absolute() || path.has_root_name() || c.path.find('\\')!=std::string::npos ||
            c.path.empty() || x.fingerprints.count(c.path)==0 || c.text.empty()) throw std::runtime_error("Invalid index chunk");
        for(const auto& component:path) if(component==".." || component==".") throw std::runtime_error("Unsafe index path");
        x.chunks.push_back(std::move(c));
    }
    return x;
}
Index load_index(const Config& c) {
    auto stored=decode_index(json::parse(read_text(c.index,67108864)));
    // Compare actual content, not just timestamps. Deleted/new/changed files invalidate the index.
    auto current=build_index(c);
    if(encode_index(stored)!=encode_index(current)) throw std::runtime_error("Index is stale or modified; run index again");
    return stored;
}
static std::string encode(unsigned cp) {
    if(cp<128) return std::string(1,static_cast<char>(cp));
    if(cp<2048) return {static_cast<char>(0xC0|(cp>>6)),static_cast<char>(0x80|(cp&63))};
    return {static_cast<char>(0xE0|(cp>>12)),static_cast<char>(0x80|((cp>>6)&63)),static_cast<char>(0x80|(cp&63))};
}
std::vector<std::string> tokenize(const std::string& text) {
    validate_utf8(text);
    static const std::set<std::string> stop={"a","an","the","is","are","to","of","for","how","what","which","in","and","do","i","can","on","как","что","где","кто","это","для","или","на","по","из","не","ли","и","в","с","о","а","у"};
    std::vector<std::string> tokens; std::string word;
    const auto flush=[&] {
        if(!word.empty() && !stop.count(word)) {
            if(static_cast<unsigned char>(word[0])>=128) {
                for(const std::string suffix:{"ами","ями","ого","ему","ах","ях","ов","ев","ом","ем","ую","ые","ый","ий","ая","ое","ие","ы","и","а","я","у","ю","е","о"})
                    if(word.size()>=suffix.size()+6 && word.compare(word.size()-suffix.size(),suffix.size(),suffix)==0) { word.resize(word.size()-suffix.size()); break; }
            }
            tokens.push_back(word);
        }
        word.clear();
    };
    for(std::size_t i=0;i<text.size();) {
        unsigned cp=static_cast<unsigned char>(text[i++]);
        if(cp>=128) {
            int following=cp<224?1:cp<240?2:3;
            cp&=following==1?31:following==2?15:7;
            for(int n=0;n<following;++n) cp=(cp<<6)|(static_cast<unsigned char>(text[i++])&63);
        }
        if(cp>='A' && cp<='Z') cp+=32;
        if(cp>=0x410 && cp<=0x42F) cp+=32;
        if(cp==0x401 || cp==0x451) cp=0x435;
        if((cp>='a'&&cp<='z') || (cp>='0'&&cp<='9') || (cp>=0x430&&cp<=0x44F)) word+=encode(cp);
        else flush();
    }
    flush(); return tokens;
}
std::vector<Hit> search(const Index& index,const std::string& question,int k) {
    if(k<1 || k>8) throw std::runtime_error("top_k must be 1..8");
    auto q=tokenize(question); std::set<std::string> terms(q.begin(),q.end());
    std::vector<std::map<std::string,int>> counts; std::vector<double> lengths; std::map<std::string,int> df;
    double average=0;
    for(const auto& chunk:index.chunks) {
        auto words=tokenize(chunk.text); std::map<std::string,int> local;
        for(const auto& word:words) ++local[word];
        for(const auto& item:local) ++df[item.first];
        lengths.push_back(static_cast<double>(words.size())); average+=words.size(); counts.push_back(std::move(local));
    }
    if(counts.empty() || average==0) return {};
    average/=counts.size(); std::vector<Hit> hits;
    for(std::size_t i=0;i<counts.size();++i) {
        double score=0;
        for(const auto& t:terms) {
            const auto found=counts[i].find(t); if(found==counts[i].end()) continue;
            const double idf=std::log(1+(counts.size()-df[t]+0.5)/(df[t]+0.5));
            const double frequency=found->second;
            score+=idf*frequency*2.2/(frequency+1.2*(0.25+0.75*lengths[i]/average));
        }
        if(score>0) hits.push_back({index.chunks[i],score});
    }
    std::sort(hits.begin(),hits.end(),[](const Hit& a,const Hit& b){return a.score==b.score?a.chunk.id<b.chunk.id:a.score>b.score;});
    if(hits.size()>static_cast<std::size_t>(k)) hits.resize(k);
    return hits;
}
}
