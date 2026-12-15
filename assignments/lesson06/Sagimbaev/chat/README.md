# Локальный чат — проверенная копия ДЗ 5

C++17 CLI для llama-server. Исходная версия: `lesson05-Sagimbaev`, коммит `a927046`. После review улучшена проверка server_url, добавлены регрессионные тесты. Исходная ветка ДЗ 5 не менялась.

## Сборка и тесты

Нужны Visual Studio с Desktop development with C++, Windows SDK и CMake 3.20+. Из этого каталога в Developer PowerShell for VS:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
.\build\Debug\local_chat.exe --help
```

Первая конфигурация скачивает JSON v3.11.3 и libcurl 8.12.1. Встроенная статическая libcurl поддерживает HTTP без TLS. Для установленной libcurl: `-DCHAT_FETCH_CURL=OFF` и необходимые настройки поиска/toolchain. На Linux с libcurl development можно использовать `cmake -S . -B build -DCHAT_FETCH_CURL=OFF -DCMAKE_BUILD_TYPE=Debug`, затем `cmake --build build` и `ctest --test-dir build --output-on-failure`.

## Запуск

Отдельно запустите llama-server с GGUF-моделью. Если сохранена установка ДЗ 5:

```powershell
D:/llama-lesson05/server/llama-server.exe -m D:/llama-lesson05/models/qwen2.5-0.5b-instruct-q4_k_m.gguf --alias local-model -c 1024 -ngl 0 -t 2 -np 1 --host 127.0.0.1 --port 8080
```

Пути зависят от установки. Модель — [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF). Модели и бинарники не входят в Git. Во втором терминале, из каталога chat:

```powershell
.\build\Debug\local_chat.exe config.example.json
```

Пример ввода:

```text
My name is Timur.
What is my name?
/reset
/exit
```

Вывод: ответ, токены входа/ответа/сумма, удалённые пары и время. Точная формулировка зависит от модели. В ДЗ 6 повторная генерация моделью не выполнялась: проверялись сборка, unit-тесты, CLI и ошибки конфигурации.

## Структура и поведение

- `include/chat.hpp`: Message, Config, Reply и интерфейсы.
- `src/chat.cpp`: конфигурация, JSON и история; цель chat_logic.
- `src/http.cpp`: HTTP/libcurl и RAII.
- `src/main.cpp`: CLI, команды и транзакционное обновление истории.
- `tests/chat_tests.cpp`: тест chat_tests, зарегистрирован в CTest как chat_logic.

История — std::vector<Message> с role/content. Перед генерацией вызывается `/v1/chat/completions/input_tokens`. Пока вход + 64 > 1024, удаляется старейшая завершённая пара user–assistant. System и текущий вопрос сохраняются. Слишком длинный одиночный вопрос отклоняется. `/reset` сохраняет system, `/exit` завершает программу.

Конфигурация содержит server_url, model, context_size=1024, max_tokens=64, temperature (0..2), timeout_seconds (1..600), system_prompt. Контекст клиента должен совпадать с -c сервера.

server_url — базовый HTTP(S)-адрес с хостом, без пробелов, query и fragment; конечные слеши убираются. Это базовая проверка, а не полный валидатор RFC. Для встроенной HTTP-only libcurl используйте http://.

Тайм-аут соединения — 5 секунд, всего запроса — из конфигурации. Проверяются файл, JSON, поля, транспорт, HTTP-статус, текст и usage. История фиксируется только после успешной проверки ответа. После любой ошибки сессия возвращает 1, даже если пользователь продолжил диалог; успешная сессия возвращает 0.

## Тестирование и ограничения

Unit-тесты не требуют модели: проверяют конфигурацию, ошибочные URL, нормализацию слешей, экранирование, удаление пары, ответ и usage. Проверки не отключаются через NDEBUG. Они не проверяют качество модели или реальную сеть. Модель может ошибаться и забывать факты после обрезки истории.
