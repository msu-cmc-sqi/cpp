# FLESH CARDS

Инструкция проверена на модели **Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M** (GGUF, Q4_K_M, ~986 МБ).

## 1. Зависимости (Ubuntu/Debian)

```bash
sudo apt update
sudo apt install -y build-essential cmake libcurl4-openssl-dev nlohmann-json3-dev git curl ca-certificates
```

## 2. Сборка llama.cpp и скачивание модели

Выполняйте команды в каталоге, где будет лежать `llama.cpp` (рядом с папкой проекта или в любом удобном месте).

```bash
git clone https://github.com/ggml-org/llama.cpp
cd llama.cpp
cmake -B build
cmake --build build --target llama-server -j
mkdir -p models
curl -L -o models/Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M.gguf \
  https://huggingface.co/Vikhrmodels/Vikhr-Qwen-2.5-1.5B-Instruct-GGUF/resolve/main/Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M.gguf
```

## 3. Запуск сервера модели

Из каталога `llama.cpp`:

```bash
./build/bin/llama-server \
  -m models/Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M.gguf \
  -c 2048 -t 4 --port 9931
```

В отдельном терминале проверьте, что сервер готов:

```bash
curl http://127.0.0.1:9931/health
# ожидается: {"status":"ok"}
```

Сервер должен оставаться запущенным во время работы приложения. Адрес и имя модели в `config.json` должны соответствовать запущенному серверу (`http://127.0.0.1:9931/v1/chat/completions`, `Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M`).

## 4. Сборка проекта

Из корня проекта (`Project`):

```bash
cmake -S . -B build
cmake --build build -j
```

## 5. Пример: сгенерировать и принять одну карточку

Запускать приложение нужно **из каталога `build`**: пути к `config.json`, `Deck.json` и `Texts/` отсчитываются от него как `../`.

```bash
cd build
./app
```

Далее в интерактивном меню:

1. Если приложение сразу просит имя файла (чистая колода), введите `parliament_rf.txt`.
   Если открылось главное меню, выберите `1` (сменить текст) и введите `parliament_rf.txt`.
2. Дождитесь генерации заголовка текста.
3. В главном меню выберите `2` (генерация).
4. Введите количество карточек: `1`.
5. Дождитесь ответа модели и просмотрите карточку.
6. Введите `1` (принять), затем нажмите Enter.
7. Введите `0` для выхода.

Результат сохраняется в `Deck.json` в корне проекта: должна появиться одна карточка с вопросом, ответом и цитатой из `Texts/parliament_rf.txt`.
