# Инструкция по развёртыванию и запуску (Deployment)

## 1. Проверенное окружение и системные требования

- **ОС:** Ubuntu 24.04 LTS (ядро `Linux 7.0.0-44-generic x86_64`)
- **Компилятор:** `g++ (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0`
- **CMake:** `cmake version 3.28.3`
- **Требования к ресурсам:** от 2.5 ГБ свободной оперативной памяти (пиковое потребление `llama-server` составило ~1.77 ГБ RSS, клиента `askfolder` — ~12.6 МБ) и ~1.5 ГБ на диске под исходники `llama.cpp` и веса модели.
- **Автономность:** интернет требуется только на этапе клонирования зависимостей (`nlohmann/json` v3.11.3 через `FetchContent`) и скачивания GGUF-файла. После сборки приложение работает полностью локально.

## 2. Установка системных зависимостей

**Ubuntu / Debian:**
```bash
sudo apt update
sudo apt install -y git cmake build-essential libcurl4-openssl-dev curl
```

**macOS (Homebrew):**
```bash
xcode-select --install
brew install cmake curl
```

## 3. Установка и запуск локального сервиса модели (`llama-server`)

Инструменты и веса модели устанавливаются **вне** репозитория курса (например, в `~/llm_tools`):

1. Клонирование и сборка `llama.cpp`:
   ```bash
   mkdir -p ~/llm_tools && cd ~/llm_tools
   git clone [https://github.com/ggml-org/llama.cpp.git](https://github.com/ggml-org/llama.cpp.git)
   cd llama.cpp
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLLAMA_OPENSSL=OFF
   cmake --build build --config Release --target llama-server -j 2
   ```
   *(Проверенная версия сервера: `version: 1.1.1-dev (build 13358, commit 08c00f2be)`, `built with GNU 13.3.0 for Linux x86_64`.)*

2. Скачивание модели:
   - **Модель:** `Qwen2.5-0.5B-Instruct-GGUF` (лицензия: Apache-2.0)
   - **Страница на Hugging Face:** https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF
   - **Файл и квантование:** `qwen2.5-0.5b-instruct-q4_k_m.gguf` (`Q4_K_M`, 491 МБ)
   ```bash
   mkdir -p models
   curl -L "[https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/qwen2.5-0.5b-instruct-q4_k_m.gguf](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/qwen2.5-0.5b-instruct-q4_k_m.gguf)" \
     -o models/qwen2.5-0.5b-instruct-q4_k_m.gguf
   ```

3. Запуск сервера (в отдельном терминале):
   ```bash
   ./build/bin/llama-server \
     -m models/qwen2.5-0.5b-instruct-q4_k_m.gguf \
     --alias local-model \
     -c 1024 -ngl 0 -t 2 -np 1 \
     --host 127.0.0.1 --port 8080
   ```

4. Проверка готовности сервиса:
   ```bash
   curl -i [http://127.0.0.1:8080/health](http://127.0.0.1:8080/health)
   # Ожидается: HTTP/1.1 200 OK и {"status":"ok"}
   ```

## 4. Настройка, сборка и запуск `askfolder`

Перейдите в каталог проекта `assignments/lesson08/<фамилия>/`:

1. **Настройка конфигурации:**
   ```bash
   cp config.example.json config.json
   ```
   Назначение полей `config.json`:
   - `server_url` — адрес запущенного `llama-server` (по умолчанию `"http://127.0.0.1:8080"`).
   - `model` — псевдоним модели, переданный в `--alias` (`"local-model"`).
   - `timeout_sec` — максимальное время ожидания HTTP-ответа в секундах (`60`).
   - `max_tokens` — ограничение длины ответа модели (`256`).
   - `temperature` — температура генерации (`0.1` для минимизации фантазий).
   - `top_k` — число лучших фрагментов, передаваемых в промпт (`3`).
   - `min_score` — минимальный порог BM25 для принятия фрагмента (`0.35`).
   - `max_chunk_lines` — максимальное число строк в одном фрагменте при индексации (`10`).

2. **Сборка и запуск unit-тестов:**
   ```bash
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build -j 2
   ctest --test-dir build --output-on-failure
   ```

3. **Демонстрационный сценарий:**
   ```bash
   ./build/askfolder index examples
   ./build/askfolder ask "Как собрать проект в Release и какой командой запустить тесты?"
   ```

## 5. Управление жизненным циклом и устранение неполадок

- **Остановка:** завершите `llama-server` сочетанием `Ctrl+C`. Клиент `askfolder` завершается автоматически после каждого запроса.
- **Сброс данных и повторный запуск:** удалите файл `index.json` (`rm -f index.json`) и заново выполните `./build/askfolder index examples`.
- **Типичные проблемы:**
  - *Порт 8080 занят:* запустите `llama-server` с `--port 8081` и обновите `server_url` в `config.json`.
  - *Нехватка RAM / медленная генерация:* убедитесь, что используются флаги `-c 1024 -np 1` и квантование `Q4_K_M`.
  - *Ошибка соединения с LLM:* проверьте, запущен ли `llama-server` и отвечает ли `/health` статусом `200`.
  - *Индекс не найден:* перед командой `ask` необходимо хотя бы один раз выполнить `index`.

## 6. Проверка воспроизводимости в чистом клоне

- **Дата проверки:** 16 декабря 2026 г.
- **Окружение:** Ubuntu 24.04 LTS (`Linux 7.0.0-44-generic x86_64`), временный каталог `/tmp/clean_check`
- **Результат:** клонирование, конфигурация CMake, сборка `askfolder`, прохождение `ctest` и демонстрационный запуск на `examples/` выполнены без обращения к файлам рабочего каталога.