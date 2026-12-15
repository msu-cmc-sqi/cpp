# Локальный запуск на macOS

Проверенная конфигурация — macOS 26.5.1 на Apple M4 с 16 ГБ RAM, AppleClang 21.0.0, CMake 4.2.3, nlohmann-json 3.12.0, libcurl из SDK macOS и llama.cpp 1.1.1. Для воспроизведения используйте машину с 16 ГБ RAM и от 4 ГБ свободного места для модели, приложения и артефактов, сверх установленной среды разработки. На проверенной машине максимум RSS сервера при тестировании составил 5,17 ГиБ. Минимальный объём памяти на меньших машинах не измеряли. Для контрольного скрипта нужен Python 3.

На чистом Mac установите Xcode Command Line Tools командой `xcode-select --install` и [Homebrew](https://brew.sh/). Системный компилятор и libcurl берутся из Command Line Tools. Для установки указанных версий формул используйте команды Homebrew:

```sh
brew version-install cmake 4.2.3
brew version-install nlohmann-json 3.12.0
brew version-install llama.cpp 1.1.1
```

Команда `version-install` извлекает заданную версию в личный локальный tap по [инструкции Homebrew](https://docs.brew.sh/Manpage#version-install-formulaversion-version). На проверенной машине использовались уже установленные бутылки этих версий. Установка через извлечение формул с нуля не проверялась. Если Homebrew уже предлагает нужные версии напрямую, можно использовать `brew install cmake nlohmann-json llama.cpp` и сверить их командой `brew list --versions cmake nlohmann-json llama.cpp`.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
cp config.example.json build/config.json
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
sh scripts/run_server.sh
```

После загрузки в отдельном терминале проверьте готовность и извлеките черновик:

```sh
curl -fsS http://127.0.0.1:8080/health
./build/minutes extract examples/meeting.txt build/config.json build/qwen3-draft.json
./build/minutes review examples/meeting.txt build/qwen3-draft.json
./build/minutes export examples/meeting.txt build/qwen3-draft.json build/qwen3-protocol.md
```

Скрипт запускает CPU-режим с `-ngl 0 -c 4096 -t 4`, слушает только `127.0.0.1` и использует псевдоним `minutes-model`. Путь к модели можно указать первым аргументом, порт — вторым. Относительные пути вычисляются от текущего каталога. Команды рассчитаны на запуск из корня проекта.

- Если порт занят, передайте другой порт скрипту и измените поле `port` в `build/config.json`. Поле `model` должно совпадать с псевдонимом сервера, `timeout_seconds` задаёт таймаут запроса.
- HTTP 503 от `/health` сразу после старта означает, что загрузка ещё идёт. Если GGUF отсутствует, скачайте его и сверьте хеш.
- Если сервер не загружает модель из-за нехватки памяти, освободите RAM. Для проверки интерфейса без модели используйте готовый черновик из `examples/`.
- При ошибке конфигурации проверьте JSON, порт, имя модели и таймаут. Сервер останавливается по Ctrl+C и запускается повторно той же командой.
- Для сброса демо сгенерируйте черновик заново под новым именем в `build/` и экспортируйте новый Markdown. Исходные данные в `examples/` можно использовать повторно.

## Репетиция защиты

После просмотра найдите запись о выпуске в пятницу. В проверенном прогоне это запись № 1. Модель сослалась на реплику 2, но перенос явно зафиксирован в реплике 3. Исправьте основание, проверьте черновик и повторите экспорт:

```sh
./build/minutes edit examples/meeting.txt build/qwen3-draft.json 1 examples/edit-status.json
./build/minutes check examples/meeting.txt build/qwen3-draft.json
./build/minutes export examples/meeting.txt build/qwen3-draft.json build/qwen3-protocol.md
```

В Markdown исходное решение ссылается на реплику 1, изменение статуса — на реплику 3, а у задачи «Проверить цифры» исполнитель остаётся неизвестным. Если модель вернула другой порядок записей, используйте номер из `review`.

Для проверки ошибочного входа:

```sh
printf '1. Маша: Начнём.\n1. Илья: Хорошо.\n' > build/duplicate-turn.txt
./build/minutes extract build/duplicate-turn.txt build/config.json build/invalid-draft.json
```

Ожидается сообщение «Повтор номера реплики 1», код возврата 1 и отсутствие нового черновика.

15 декабря 2026 года демонстрацию проверили в отдельном чистом клоне коммита `039d0cc`. Зависимости уже стояли на машине, файл модели скопировали в клон и сверили SHA-256. Сборка и оба теста CTest прошли. Сервер запускался на порту 8081, а в копии конфигурации изменили только порт. Извлечение заняло 41,90 с. Просмотр, правка, экспорт и отказ на повторном номере прошли. В этом сценарии CLI обращался только к локальному серверу, модель была загружена из файла.

## Проверка без интернета

15 декабря 2026 года автор повторил демонстрацию на Mac с отключённым интернетом. Qwen3 запустилась из локального GGUF на порту 8081. CLI создал черновик, показал его через `review` и экспортировал Markdown. Появление обоих файлов проверено после прогона. В Markdown отмечен перенос с пятницы на понедельник, исполнитель проверки цифр остался неизвестным. Модель сослалась на реплику 2 как на основание переноса, хотя само решение зафиксировано в реплике 3. Для исправления подходит правка из сценария защиты выше.
