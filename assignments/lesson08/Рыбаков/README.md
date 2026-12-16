# Что мы всё-таки решили?

Автор — Рыбаков Андрей Вадимович.

CLI проверяет черновик протокола по стенограмме встречи и выводит Markdown со ссылками на реплики. Черновик можно подготовить вручную или извлечь из стенограммы через локальный llama-server. [Постановка проекта](docs/PROPOSAL.md). [Архитектура](docs/ARCHITECTURE.md) · [Работа с ИИ-агентом](docs/AI_USAGE.md).

## Сборка и запуск

Нужны CMake 3.20 или новее, компилятор с C++20, libcurl и пакет nlohmann-json. На macOS libcurl поставляется с SDK. На macOS зависимости доступны через Homebrew.

```sh
brew install cmake nlohmann-json
cmake -S . -B build
cmake --build build
./build/minutes --help
cp examples/draft.json build/draft.json
./build/minutes check examples/meeting.txt build/draft.json
./build/minutes review examples/meeting.txt build/draft.json
./build/minutes edit examples/meeting.txt build/draft.json 3 examples/edit-task.json
./build/minutes export examples/meeting.txt build/draft.json --output build/protocol.md
```

В примере пятница помечена как прежний срок, понедельник представлен как итоговое решение, а исполнитель проверки цифр остаётся неизвестным. `review` показывает записи и цитирует основания. `edit` применяет поля из JSON-объекта к указанной записи. Например, `examples/edit-task.json` меняет текст задачи № 3.

`references` содержит номера реплик, подтверждающих запись. Дополнительные поля `assignee_reference`, `due_reference` и `status_reference` указывают на конкретную реплику для исполнителя, срока или статуса решения. Эти поля можно пропустить или заполнить `null`. При изменении значения старое основание сбрасывается, если в правке не указана ссылка. `replaced_by` указывает на номер записи, которая заменила исходное решение.

Команды `edit`, `extract` и `export` проверяют данные до записи. Если есть выходной путь, файл заменяется после полной записи временного файла в том же каталоге. Без выходного пути `extract` и `export` пишут в stdout.

## Извлечение через локальную модель

Для демонстрации используйте Qwen3‑4B‑Instruct‑2507. [Установка и запуск Qwen3](docs/DEPLOYMENT.md). Ниже приведён запуск базовой Qwen2.5 для сравнения.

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

Во втором терминале проверьте готовность сервера и сгенерируйте черновик. Для стандартного запуска файл конфигурации можно опустить:

```sh
./build/minutes extract examples/meeting.txt --output build/generated-draft.json
```

По умолчанию CLI использует порт 8080, псевдоним `minutes-model` и таймаут 120 секунд. Для других настроек скопируйте `config.example.json`, измените нужные поля и передайте путь к этому файлу через `--config`:

```sh
curl -fsS http://127.0.0.1:8080/health
./build/minutes extract examples/meeting.txt --config config.example.json --output build/generated-draft.json &&
  ./build/minutes review examples/meeting.txt build/generated-draft.json
```

После просмотра и правок экспортируйте черновик:

```sh
./build/minutes export examples/meeting.txt build/generated-draft.json --output build/protocol.md
```

В конфигурации `port` и `model` соответствуют порту и псевдониму сервера. `timeout_seconds` ограничивает время HTTP-запроса. Для остановки сервера нажмите Ctrl+C в первом терминале. API запроса описан в [документации llama-server](https://github.com/ggml-org/llama.cpp/blob/master/tools/server/README.md#post-v1chatcompletions-openai-compatible-chat-completions-api).

## Проверки

```sh
ctest --test-dir build --output-on-failure
python3 scripts/run_control_cases.py
```

Контрольный прогон требует запущенного локального сервера. Отчёт сохраняется в `build/control-results.json`. Статус `review` означает, что приложение вернуло проверяемый JSON, который ещё нужно сравнить с ожидаемым смыслом. Результаты ручной проверки есть в [отчёте о тестировании](docs/TESTING.md).

## Известные ограничения

CLI рассчитан на короткие русскоязычные текстовые встречи в формате примера. Ответ модели нужно просматривать по исходным репликам. Модель иногда превращает предложение в задачу или ссылается на причину переноса вместо реплики, где приняли решение. [Примеры ошибок и измерения](docs/TESTING.md).
