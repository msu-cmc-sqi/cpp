#include "search.hpp"
#include "storage.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace askfolder;

int main() {
    // 1. Разбиение текста на фрагменты и номера строк
    auto chunks = split_into_chunks("a.md", "Строка 1\nСтрока 2\n\nСтрока 4\n", 10);
    assert(chunks.size() == 2);
    assert(chunks[0].start_line == 1 && chunks[0].end_line == 2);
    assert(chunks[1].start_line == 4 && chunks[1].end_line == 4);

    // 2. Инкрементальное обновление индекса
    fs::path tmp = fs::temp_directory_path() / "askfolder_unit_test";
    fs::remove_all(tmp);
    fs::create_directories(tmp / "docs");
    {
        std::ofstream(tmp / "docs" / "1.md") << "Сборка выполняется через CMake.\n";
        std::ofstream(tmp / "docs" / "2.txt") << "Тесты запускаются командой ctest.\n";
    }
    std::string idx_file = (tmp / "index.json").string();
    auto s1 = update_index((tmp / "docs").string(), idx_file, 10);
    assert(s1.added == 2 && s1.total_chunks == 2);

    auto s2 = update_index((tmp / "docs").string(), idx_file, 10);
    assert(s2.unchanged == 2 && s2.updated == 0);

    {
        std::ofstream(tmp / "docs" / "1.md") << "Сборка выполняется через CMake в режиме Release.\n";
    }
    auto s3 = update_index((tmp / "docs").string(), idx_file, 10);
    assert(s3.updated == 1 && s3.unchanged == 1);
    fs::remove_all(tmp);

    // 3. Поиск и отказ при нерелевантном вопросе
    DocumentIndex idx;
    idx.chunks = {
        {1, "setup.md", 1, 2, "Для сборки выполните cmake -S . -B build."},
        {2, "rules.txt", 4, 5, "Запуск тестов: ctest --test-dir build."}
    };
    auto hits = search_chunks(idx, "Как запустить тесты?", 3, 0.2);
    assert(!hits.empty() && hits[0].chunk.file_path == "rules.txt");
    assert(search_chunks(idx, "Рецепт борща", 3, 0.2).empty());

    // 4. Проверка защиты от выдуманных ссылок модели
    auto ok = verify_model_answer("{\"found\": true, \"answer\": \"Через ctest.\", \"sources\": [1, 99]}", hits);
    assert(ok.found && ok.sources.size() == 1);

    auto bad = verify_model_answer("{\"found\": true, \"answer\": \"Выдумка\", \"sources\": [5]}", hits);
    assert(!bad.found && bad.answer == "В источниках не найдено.");

    std::cout << "Все тесты пройдены!\n";
    return 0;
}