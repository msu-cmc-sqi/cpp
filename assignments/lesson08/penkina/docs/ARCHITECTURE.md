# Архитектура проекта

## Компоненты
* `src/main.cpp` — разбор аргументов CLI (`--help`, `--config`, `--input`, `--output`, `--min-level`, `--from`, `--to`), загрузка JSON-конфигурации и координация конвейера.
* `include/LogParser.hpp`, `src/LogParser.cpp` — построчный разбор регулярным выражением, нормализация приоритета уровня (`DEBUG`..`FATAL`), фильтрация по уровню и интервалу времени, группировка повторов по ключу `level|component|message` и сбор соседних строк контекста.
* `include/LlmClient.hpp`, `src/LlmClient.cpp` — отправка POST-запроса на `/v1/chat/completions` локального `llama-server` с таймаутами подключения и чтения, измерение времени (`std::chrono::steady_clock`) и строгая проверка ответа (`parseAndValidateJson`).
* `include/ReportBuilder.hpp`, `src/ReportBuilder.cpp` — генерация Markdown-отчёта с точными цитатами строк `file:line`.

## Поток данных и граница ответственности
1. `LogParser::parseFile` читает файл и сохраняет массив всех исходных строк `raw_lines`.
2. `LogParser::groupErrors` отбрасывает шум ниже `min_level` и оставляет не более `max_groups` уникальных групп.
3. Если групп нет, `LlmClient::analyzeGroups` сразу возвращает `insufficient_data` без сетевого запроса.
4. Иначе модель получает только сводку групп и контекст и должна вернуть JSON с полями `what_broke` (string), `confidence` (`confirmed_fact` или `hypothesis`), `evidence_lines` (массив целых чисел от `1` до `total_file_lines`) и `first_check` (string).
5. При сетевой ошибке, таймауте, битом JSON или выдуманном номере строки программа не падает и не портит данные: отчёт всё равно формируется с детерминированной сводкой C++ и явным описанием ошибки анализа.
