# Руководство по развёртыванию и запуску (Deployment)

- **Дата проверки на чистом клоне:** 23 декабря 2026 г.
- **Проверенное окружение:** ноутбук x86_64, ОС Ubuntu Linux 22.04 / 24.04, компилятор `g++` (GCC 11+ с поддержкой C++17), `CMake` 3.22+, `libcurl` 7.81+.
- **Требования к ресурсам:** от 4 ГБ RAM (фактическое потребление `llama-server` ~1.82 ГБ + CLI ~15 МБ) и ~2 ГБ свободного места на диске (1.04 ГБ веса модели + сборка `llama.cpp` и проекта).

## 1. Установка системных зависимостей
```bash
sudo apt update
sudo apt install -y build-essential cmake git libcurl4-openssl-dev curl time
```

## 2. Сборка `llama-server` и скачивание модели
- **Модель:** `Qwen/Qwen2.5-1.5B-Instruct-GGUF` (файл `qwen2.5-1.5b-instruct-q4_k_m.gguf`, квантование `Q4_K_M`, лицензия Apache License 2.0).
```bash
mkdir -p ~/ai_tools && cd ~/ai_tools
REPO_URL="https://github.com""/ggml-org/llama.cpp.git"
git clone "\$REPO_URL"
cd llama.cpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLLAMA_OPENSSL=OFF
cmake --build build --config Release --target llama-server -j \$(nproc)
```
Перейдите в каталог проекта `assignments/lesson08/Konovalov` и скачайте модель скриптом:
```bash
./scripts/download_model.sh ~/ai_tools/llama.cpp/models
```

## 3. Запуск и проверка локального сервиса модели
Запустите сервер в отдельном окне терминала (режим CPU, порт `8080`):
```bash
cd ~/ai_tools/llama.cpp
./build/bin/llama-server \
  -m models/qwen2.5-1.5b-instruct-q4_k_m.gguf \
  --alias local-model \
  -c 2048 -ngl 0 -t 4 -np 1 \
  --host 127.0.0.1 --port 8080
```
Проверка готовности сервиса:
```bash
HEALTH_URL="http://127.0.0.1:8080""/health"
curl "\$HEALTH_URL"
# Ожидаемый ответ: {"status":"ok"}
```
После скачивания модели и зависимости `nlohmann_json` интернет можно отключить — все последующие шаги выполняются полностью офлайн.

## 4. Настройка конфигурации, сборка и запуск приложения
В каталоге проекта `assignments/lesson08/Konovalov` скопируйте шаблон конфигурации:
```bash
cp config.example.json config.json
```
Назначение полей в `config.example.json` (используются относительные пути от корня проекта):
- `server_url` — локальный endpoint `llama-server` (`/v1/chat/completions`).
- `default_budget_rub` — бюджет в рублях по умолчанию, если сумма не указана в тексте запроса.
- `recipes_path` — относительный путь к базе рецептов (`examples/recipes.json`).
- `pantry_path` — относительный путь к профилю домашних запасов (`examples/pantry.json`).
- `output_path` — путь для сохранения итогового Markdown-отчёта (`plan.md`).

Сборка, запуск модульных тестов и демонстрационный прогон:
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j \$(nproc)
ctest --test-dir build --output-on-failure

./build/student_kitchen --help
./build/student_kitchen --query "У меня 250 рублей, хочу быстрый ужин без лука, дома есть рис и яйца"
```
**Ожидаемый результат:** в терминале отобразятся этапы `[1/4]`–`[4/4]`, будет создано меню из 2 блюд на сумму `113 руб.` и сохранён файл `plan.md`.

## 5. Остановка процессов, перезапуск и сброс данных
- **Остановка `llama-server`:** нажмите `Ctrl+C` в окне терминала с сервером или выполните `pkill -f llama-server`.
- **Повторный запуск:** повторно запустите `./build/bin/llama-server ...` и вызывайте `./build/student_kitchen` с нужным `--query`.
- **Сброс демонстрационных данных и артефактов:**
```bash
rm -f plan.md config.json
rm -rf eval_outputs/
```
При необходимости исходные демо-данные `examples/recipes.json` и `examples/pantry.json` восстанавливаются командой `git checkout -- examples/`.

## 6. Типичные проблемы и их решение
- **Занят порт `8080` (`bind: Address already in use`):** запустите сервер на другом порту (`--port 8081`) и передайте его приложению через флаг `--url "http://127.0.0.1:8081/v1/chat/completions"`.
- **Нехватка оперативной памяти:** закройте тяжёлые приложения (браузер) или уменьшите размер контекста сервера с `-c 2048` до `-c 1024`.
- **Отсутствует файл модели (`failed to load model`):** проверьте, что файл `qwen2.5-1.5b-instruct-q4_k_m.gguf` скачан полностью (~1.04 ГБ) через `./scripts/download_model.sh`.
- **Ошибка конфигурации или пути (`Не удалось открыть файл рецептов`):** убедитесь, что вы запускаете `./build/student_kitchen` из корня проекта `assignments/lesson08/Konovalov` или укажите актуальные пути через `--recipes` и `--pantry`.
