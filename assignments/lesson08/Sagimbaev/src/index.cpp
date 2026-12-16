#include "folderqa.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

// <algorithm>: sort, transform; <cmath>: log; <sstream>: текстовые потоки в памяти.
// vector — динамический массив; map — словарь ключ → значение; set — набор без повторов.
// Эти контейнеры стандартной библиотеки используются здесь вместо внешней поисковой библиотеки.
namespace folderqa {
// Отпечаток FNV-1a и длина текста помогают обнаруживать изменения документа.
// Это не криптографическая подпись: при загрузке также сравнивается весь снимок индекса.
static std::string fingerprint(const std::string& text) {
    std::uint64_t value=14695981039346656037ULL;
    for(unsigned char b:text) { value^=b; value*=1099511628211ULL; }
    // ostringstream собирает строку через <<; std::hex переключает вывод чисел в шестнадцатеричный вид.
    // str() возвращает собранную строку.
    std::ostringstream out; out<<std::hex<<value<<":"<<text.size(); return out.str();
}
Index build_index(const Config& c) {
    // Собираем только обычные TXT/Markdown-файлы; ссылки и чрезмерный объём запрещены.
    reject_links(c.documents);
    if(!fs::is_directory(c.documents) || fs::is_symlink(c.documents)) throw std::runtime_error("Documents directory missing or symlinked");
    // canonical() получает нормализованный абсолютный путь к существующему каталогу.
    Index index; index.root=fs::canonical(c.documents).u8string();
    std::vector<fs::path> files;
    std::size_t entries=0;
    // recursive_directory_iterator обходит папку и подпапки. const auto& не копирует запись.
    for(const auto& entry:fs::recursive_directory_iterator(c.documents)) {
        if(++entries>10000) throw std::runtime_error("Too many filesystem entries (maximum 10000)");
        reject_links(entry.path());
        if(entry.is_symlink()) throw std::runtime_error("Symlink inside corpus: "+entry.path().u8string());
        if(!entry.is_regular_file()) continue;
        // extension() возвращает расширение с точкой. transform() меняет каждый символ через лямбду.
        // std::tolower применяем только к байтам расширения .txt/.md, не к русскому тексту документа.
        auto ext=entry.path().extension().u8string();
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char b){return static_cast<char>(std::tolower(b));});
        if(ext==".txt" || ext==".md") files.push_back(entry.path());
        if(files.size()>512) throw std::runtime_error("At most 512 text documents supported");
    }
    // Постоянный порядок файлов обеспечивает одинаковые ID при повторной индексации.
    std::sort(files.begin(),files.end());
    std::size_t total=0;
    for(const auto& file:files) {
        auto text=read_text(file,c.max_file_bytes);
        total+=text.size(); if(total>c.max_total_bytes) throw std::runtime_error("Corpus size limit exceeded");
        // relative() убирает общий корень; generic_u8string() использует / даже на Windows.
        const auto relative=fs::relative(file,c.documents).generic_u8string();
        // map[key] создаёт запись при отсутствии ключа или позволяет изменить существующую.
        index.fingerprints[relative]=fingerprint(text);
        // group — очередной фрагмент; first — номер его первой строки в исходном файле.
        // istringstream читает уже загруженную строку как поток; getline() извлекает строку без '\n'.
        std::istringstream in(text); std::string line, group; int number=0,first=1,count=0;
        // Завершаем фрагмент, пропуская группы, состоящие только из пробелов.
        const auto flush=[&] {
            if(group.find_first_not_of(" \t\r\n")!=std::string::npos)
                // push_back() добавляет Chunk в конец vector; {...} заполняет поля структуры по порядку.
                index.chunks.push_back({static_cast<int>(index.chunks.size()),first,relative,group});
            group.clear(); count=0;
            if(index.chunks.size()>4096) throw std::runtime_error("Too many chunks (maximum 4096)");
        };
        while(std::getline(in,line)) {
            ++number;
            if(line.size()>static_cast<std::size_t>(c.max_chunk_bytes)) throw std::runtime_error("Line exceeds max_chunk_bytes: "+relative+":"+std::to_string(number));
            // Пустая строка завершает абзац. Большой абзац делим только между строками.
            // Номер number увеличивается и для пустых строк: ссылки сохраняют точность.
            if(line.find_first_not_of(" \t\r")==std::string::npos) { flush(); continue; }
            if(count && group.size()+line.size()+1>static_cast<std::size_t>(c.max_chunk_bytes)) flush();
            if(!count) first=number;
            if(count) group+='\n';
            group+=line; ++count;
        }
        if(count) flush();
    }
    return index;
}
json encode_index(const Index& x) {
    // Сохраняем исходные тексты фрагментов, пути, строки и отпечатки в один JSON-файл.
    // В nlohmann::json пары {ключ, значение} создают объект; json::array() — пустой массив.
    json j={{"version",2},{"root",x.root},{"fingerprints",x.fingerprints},{"chunks",json::array()}};
    for(const auto& c:x.chunks) j["chunks"].push_back({{"id",c.id},{"line",c.line},{"path",c.path},{"text",c.text}});
    return j;
}
Index decode_index(const json& j) {
    // Файлу индекса тоже не доверяем: проверяем схему, последовательность ID и пути.
    if(!j.is_object() || j.at("version")!=2 || !j.at("root").is_string() || !j.at("fingerprints").is_object() || !j.at("chunks").is_array())
        throw std::runtime_error("Invalid index schema");
    Index x; x.root=j.at("root").get<std::string>();
    // У итератора JSON-объекта key() возвращает имя поля, value() — его JSON-значение.
    for(auto it=j.at("fingerprints").begin();it!=j.at("fingerprints").end();++it) x.fingerprints[it.key()]=it.value().get<std::string>();
    for(const auto& v:j.at("chunks")) {
        Chunk c{positive_or_zero(v,"id"),positive_or_zero(v,"line"),v.at("path").get<std::string>(),v.at("text").get<std::string>()};
        const auto path=fs::u8path(c.path);
        if(c.id!=static_cast<int>(x.chunks.size()) || c.line<1 || path.is_absolute() || path.has_root_name() || c.path.find('\\')!=std::string::npos ||
            c.path.empty() || x.fingerprints.count(c.path)==0 || c.text.empty()) throw std::runtime_error("Invalid index chunk");
        for(const auto& component:path) if(component==".." || component==".") throw std::runtime_error("Unsafe index path");
        // move() разрешает перенести строки структуры в контейнер вместо их копирования.
        x.chunks.push_back(std::move(c));
    }
    return x;
}
Index load_index(const Config& c) {
    auto stored=decode_index(json::parse(read_text(c.index,67108864)));
    // Сравниваем содержимое, а не только даты изменения. Также обнаруживаются
    // новые/удалённые файлы и подмена текста внутри самого JSON-индекса.
    auto current=build_index(c);
    if(encode_index(stored)!=encode_index(current)) throw std::runtime_error("Index is stale or modified; run index again");
    return stored;
}
static std::string encode(unsigned cp) {
    // Кодируем обратно в UTF-8 символы, используемые поиском: латиницу и кириллицу.
    if(cp<128) return std::string(1,static_cast<char>(cp));
    if(cp<2048) return {static_cast<char>(0xC0|(cp>>6)),static_cast<char>(0x80|(cp&63))};
    return {static_cast<char>(0xE0|(cp>>12)),static_cast<char>(0x80|((cp>>6)&63)),static_cast<char>(0x80|(cp&63))};
}
std::vector<std::string> tokenize(const std::string& text) {
    // Поисковые слова не совпадают с токенами нейросети. Здесь достаточно
    // выделить слова, убрать частые служебные слова и упростить русские окончания.
    validate_utf8(text);
    static const std::set<std::string> stop={"a","an","the","is","are","to","of","for","how","what","which","in","and","do","i","can","on","как","что","где","кто","это","для","или","на","по","из","не","ли","и","в","с","о","а","у"};
    std::vector<std::string> tokens; std::string word;
    const auto flush=[&] {
        if(!word.empty() && !stop.count(word)) {
            if(static_cast<unsigned char>(word[0])>=128) {
                // Упрощённый стемминг: удаляем одно известное окончание,
                // оставляя хотя бы три двухбайтовые кириллические буквы основы.
                for(const std::string suffix:{"ами","ями","ого","ему","ах","ях","ов","ев","ом","ем","ую","ые","ый","ий","ая","ое","ие","ы","и","а","я","у","ю","е","о"})
                    if(word.size()>=suffix.size()+6 && word.compare(word.size()-suffix.size(),suffix.size(),suffix)==0) { word.resize(word.size()-suffix.size()); break; }
            }
            tokens.push_back(word);
        }
        word.clear();
    };
    for(std::size_t i=0;i<text.size();) {
        // После проверки UTF-8 декодируем символ целиком, а не отдельные байты.
        unsigned cp=static_cast<unsigned char>(text[i++]);
        if(cp>=128) {
            int following=cp<224?1:cp<240?2:3;
            cp&=following==1?31:following==2?15:7;
            for(int n=0;n<following;++n) cp=(cp<<6)|(static_cast<unsigned char>(text[i++])&63);
        }
        // Нормализуем регистр латиницы/кириллицы и заменяем ё на е.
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
    // TF-IDF: словарь хранит частоту термина; DF — число фрагментов с этим словом.
    using Frequencies=std::map<std::string,int>;
    const auto frequencies=[](const std::vector<std::string>& words) {
        Frequencies result; for(const auto& word:words) ++result[word]; return result;
    };
    std::vector<Frequencies> documents;
    Frequencies df;
    for(const auto& chunk:index.chunks) {
        auto counts=frequencies(tokenize(chunk.text));
        for(const auto& term:counts) ++df[term.first];
        documents.push_back(std::move(counts));
    }
    const auto query=frequencies(tokenize(question));
    if(documents.empty() || query.empty()) return {};
    // Сглаженный IDF. Неизвестные слова вопроса тоже входят в его норму с DF=0.
    const auto idf=[&](const std::string& word) {
        const auto found=df.find(word);
        const double n=found==df.end()?0:found->second;
        return 1+std::log((1.0+documents.size())/(1.0+n));
    };
    const auto weight=[&](const std::string& word,int count) {
        return (1+std::log(static_cast<double>(count)))*idf(word);
    };
    double query_norm=0;
    std::map<std::string,double> query_weights;
    for(const auto& term:query) {
        const double w=weight(term.first,term.second);
        query_weights[term.first]=w; query_norm+=w*w;
    }
    std::vector<Hit> hits;
    for(std::size_t i=0;i<documents.size();++i) {
        double dot=0, norm=0;
        for(const auto& term:documents[i]) {
            const double w=weight(term.first,term.second); norm+=w*w;
            const auto found=query_weights.find(term.first);
            if(found!=query_weights.end()) dot+=w*found->second;
        }
        // Косинус: скалярное произведение делим на длины векторов.
        // sqrt() — квадратный корень. Нулевые векторы и отсутствие совпадений пропускаем.
        if(dot>0 && norm>0) hits.push_back({index.chunks[i],std::min(1.0,dot/std::sqrt(norm*query_norm))});
    }
    // Оставляем top-k положительных оценок. Score — мера совпадения, не вероятность.
    // При равных оценках ID делает порядок выдачи воспроизводимым.
    // sort() принимает диапазон и компаратор: true означает, что a должен стоять раньше b.
    std::sort(hits.begin(),hits.end(),[](const Hit& a,const Hit& b){return a.score==b.score?a.chunk.id<b.chunk.id:a.score>b.score;});
    // resize(k) здесь только обрезает хвост vector, если результатов больше k.
    if(hits.size()>static_cast<std::size_t>(k)) hits.resize(k);
    return hits;
}
}
