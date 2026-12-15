# Локальный запуск на macOS

Проверенные инструменты — macOS 26.5.1 на Apple M4 с 16 ГБ RAM, AppleClang 21.0.0, CMake 4.2.3, nlohmann-json 3.12.0, libcurl из SDK macOS и llama.cpp 1.1.1. Команды Homebrew устанавливают доступные версии формул. Для повторения измерений сверяйте версии с указанными выше.

```sh
brew install cmake nlohmann-json llama.cpp
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Qwen3‑4B‑Instruct‑2507

GGUF Q4_K_M, 2,5 ГБ, лицензия Apache 2.0. [Файл и опубликованная контрольная сумма](https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/blob/20d7c3d07e6fbfa56d9a7718dbca2b04ef004a4e/Qwen3-4B-Instruct-2507-Q4_K_M.gguf)

```sh
mkdir -p models
curl -fL 'https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/20d7c3d07e6fbfa56d9a7718dbca2b04ef004a4e/Qwen3-4B-Instruct-2507-Q4_K_M.gguf' \
  -o models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf
shasum -a 256 models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf
```

Ожидаемая сумма — `3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597`.

```sh
llama-server -m models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf \
  --alias minutes-model --host 127.0.0.1 --port 8080 -ngl 0 -c 4096
```

После загрузки в отдельном терминале проверьте готовность и извлеките черновик:

```sh
curl -fsS http://127.0.0.1:8080/health
./build/minutes extract examples/meeting.txt config.example.json build/qwen3-draft.json
./build/minutes review examples/meeting.txt build/qwen3-draft.json
./build/minutes export examples/meeting.txt build/qwen3-draft.json build/qwen3-protocol.md
```

При занятом порте можно указать другой в `--port` и в поле `port` копии конфигурации. Поле `model` должно совпадать с `--alias`. Поле `timeout_seconds` задаёт таймаут HTTP-запроса. Если `/health` отвечает HTTP 503 сразу после старта, дождитесь загрузки. Остановить сервер можно через Ctrl+C. Для нового демо укажите новый путь к черновику в `build/`.

Демонстрацию на этой машине проверили 15 декабря 2026 года в рабочем каталоге, используя порт 8081 и псевдоним `minutes-qwen3`. Проверка в чистом клоне ещё не выполнена.
