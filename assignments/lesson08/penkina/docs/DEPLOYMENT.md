# Развёртывание и запуск с чистой машины

* **Проверенное окружение:** Linux x86_64 (виртуальная машина, 1 vCPU, 1.9 ГБ RAM), компилятор GNU `g++` 12.2.0, CMake 3.25, дата проверки — 17 декабря 2026 года.
* **Требования к диску:** ~1 ГБ свободного места (модель ~469 МиБ + зависимости и сборка).

## 1. Установка системных зависимостей
```bash
sudo apt update && sudo apt install -y build-essential cmake git curl
```
Библиотеки `nlohmann/json` (`v3.11.3`) и `cpp-httplib` (`v0.18.3`) загружаются автоматически через `CMake FetchContent` с закреплёнными версиями релизов.

## 2. Загрузка модели и подготовка `llama-server`
* **Источник модели:** `https://huggingface.co` (лицензия Apache-2.0, файл `qwen2.5-0.5b-instruct-q4_k_m.gguf`, квантование `Q4_K_M`, ~469 МиБ).
```bash
cd assignments/lesson08/penkina
./scripts/download_model.sh
```
Скрипт поддерживает докачку (`curl -L -C -`). Проверка целостности: `ls -lh models/` (~469M) и `head -c 4 models/qwen2.5-0.5b-instruct-q4_k_m.gguf` (`GGUF`).

Собранный бинарник `llama-server` (и его `.so`-библиотеки из `llama.cpp/build/bin`) размещается в каталоге `bin/`:
```bash
LD_LIBRARY_PATH=./bin ./bin/llama-server -m models/qwen2.5-0.5b-instruct-q4_k_m.gguf --host 127.0.0.1 --port 8080 -c 1024 -t 1
```
Готовность проверяется появлением строки `HTTP server listening on http://127.0.0.1:8080`.

## 3. Конфигурация, сборка и запуск
Скопируйте шаблон при необходимости правки: `cp config.example.json config.json` (все пути относительные, секретов нет). Поля: `llm_host`, `llm_port`, `timeout_sec` (60), `min_level` (`WARN`), `max_groups` (5), `context_lines` (1).
```bash
cmake -B build && cmake --build build -j 1
ctest --test-dir build --output-on-failure
./build/blackbox --config config.example.json --input examples/01_db_connection_refused.log --output report.md
```
После скачивания модели и первичной сборки основной сценарий работает полностью без внешней сети.

## 4. Остановка, сброс и типичные проблемы
* **Остановка сервера:** `Ctrl+C` в окне `llama-server` (или `pkill -f llama-server`).
* **Сброс результатов:** `rm -f report.md` (исходные логи в `examples/` не изменяются).
* **Занятый порт 8080:** смените `--port` у `llama-server` и `llm_port` в `config.json`.
* **Нехватка RAM:** оставьте `-c 1024 -t 1` и закройте браузер внутри ВМ.
* **Отсутствует модель:** перезапустите `./scripts/download_model.sh`.
* **Ошибка конфигурации:** проверьте валидность JSON в файле, переданном через `--config`.
