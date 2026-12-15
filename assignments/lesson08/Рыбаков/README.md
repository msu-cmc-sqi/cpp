# Что мы всё-таки решили?

Автор — Рыбаков Андрей Вадимович.

CLI проверяет черновик протокола по стенограмме встречи и выводит Markdown со ссылками на реплики. Черновик можно подготовить вручную или извлечь из стенограммы через локальный llama-server. [Постановка проекта](docs/PROPOSAL.md).

## Сборка и запуск

Нужны CMake 3.20 или новее, компилятор с C++20, libcurl и пакет nlohmann-json. На macOS libcurl поставляется с SDK. На macOS зависимости доступны через Homebrew.

```sh
brew install cmake nlohmann-json
cmake -S . -B build
cmake --build build
./build/minutes --help
./build/minutes check examples/meeting.txt examples/draft.json
./build/minutes export examples/meeting.txt examples/draft.json > protocol.md
```

В примере пятница помечена как прежний срок, понедельник представлен как итоговое решение, а исполнитель проверки цифр остаётся неизвестным. Чтобы проверить ручную правку, скопируйте черновик, измените нужную запись в JSON и передайте путь к копии в команды `check` и `export`. Поле `replaced_by` указывает на номер записи, а массив `references` содержит номера реплик.

## Извлечение через локальную модель

Для первого прогона подойдёт Qwen2.5-1.5B-Instruct, Q4_K_M, 1,12 ГБ, Apache 2.0. [Файл модели на Hugging Face](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/blob/dd26da440ef0330c47919d1ecae0966d24022222/qwen2.5-1.5b-instruct-q4_k_m.gguf)

Установите сервер, скачайте модель и запустите её на CPU.

```sh
brew install llama.cpp
mkdir -p models
curl -fL 'https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/dd26da440ef0330c47919d1ecae0966d24022222/qwen2.5-1.5b-instruct-q4_k_m.gguf' \
  -o models/qwen2.5-1.5b-instruct-q4_k_m.gguf
llama-server -m models/qwen2.5-1.5b-instruct-q4_k_m.gguf \
  --alias minutes-model --host 127.0.0.1 --port 8080 -ngl 0 -c 4096
```

Во втором терминале проверьте готовность сервера. Для прогона выберите новое имя файла черновика, поскольку перенаправление оболочки открывает файл до запуска программы.

```sh
curl -fsS http://127.0.0.1:8080/health
./build/minutes extract examples/meeting.txt config.example.json > generated-draft.json &&
  ./build/minutes export examples/meeting.txt generated-draft.json > protocol.md
```

В конфигурации `port` и `model` соответствуют порту и псевдониму сервера. `timeout_seconds` ограничивает время HTTP-запроса. Для остановки сервера нажмите Ctrl+C в первом терминале. API запроса описан в [документации llama-server](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md#post-v1chatcompletions-openai-compatible-chat-completions-api).

## Проверки

```sh
ctest --test-dir build --output-on-failure
python3 scripts/run_control_cases.py
```

Контрольный прогон требует запущенного локального сервера. Отчёт сохраняется в `build/control-results.json`. Статус `review` означает, что приложение вернуло проверяемый JSON, который ещё нужно сравнить с ожидаемым смыслом. Результаты ручной проверки есть в [отчёте о тестировании](docs/TESTING.md).
