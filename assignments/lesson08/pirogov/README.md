# Карточки из конспекта

Автор — Пирогов Александр. Итоговый проект C++17, тема №8.

Программа предлагает учебные карточки из конспекта TXT или Markdown. Перед добавлением видны вопрос, ответ и строка источника. Карточку можно принять, исправить или пропустить. Во время повторения ученик оценивает себя сам. Колода и прогресс сохраняются в JSON, карточки можно экспортировать в TXT.

Модель предлагает вопрос и номер строки. C++ проверяет номер и берёт ответ из указанной строки конспекта. Пользователь решает, подходит ли вопрос. Для импорта нужен локальный сервер, а повторение и экспорт работают и после его остановки.

Постановка задачи, устройство программы, результаты тестов и выводы собраны в [отчёте](docs/REPORT.md).

## Установка на Windows

Нужны Git, `curl.exe` и Visual Studio с компонентом «Разработка классических приложений на C++», MSVC, Windows SDK и CMake. В Developer PowerShell проверьте `git --version`, `cmake --version` и `cl`. Для CLI-тестов нужен Python 3.12, внешних пакетов Python не требуется.

Проверенное окружение от 7 декабря 2026 года — Windows 11 x64 (10.0.26100), Visual Studio Community 18, MSVC 19.50.35725, CMake 4.1.2-msvc8, Intel Core i9-12900H и 15,7 ГиБ RAM. Для комфортного запуска рекомендуется 8 ГиБ RAM и 5 ГиБ свободного места без учёта установки компилятора.

Соберите сервер в папке, где будут храниться его исходники.

```powershell
git clone https://github.com/ggml-org/llama.cpp.git
git -C llama.cpp checkout --detach 1b29621bacc6a446bd523fc790316a24a06e886f
cmake -S llama.cpp -B llama.cpp/build -DLLAMA_OPENSSL=OFF -DGGML_CUDA=OFF -DLLAMA_BUILD_UI=OFF -DLLAMA_USE_PREBUILT_UI=OFF
cmake --build llama.cpp/build --config Release --target llama-server -j 4
Resolve-Path llama.cpp/build/bin/Release/llama-server.exe
```

Запомните путь, который выведет последняя команда. Используйте свежую папку сборки, если раньше пробовали собрать сервер с веб-интерфейсом: старые скачанные ресурсы могут мешать.

Перейдите в `assignments/lesson08/pirogov` и соберите приложение.

```powershell
cmake -S . -B build
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure
py -3 -X utf8 scripts/check.py build/Release/note_cards.exe
Copy-Item config.example.json config.json
powershell -ExecutionPolicy Bypass -File scripts/download-model.ps1
```

CMake сам скачивает nlohmann/json 3.11.3 и cpp-httplib 0.18.1, версии заданы в `CMakeLists.txt`.

### Модель

Используется [Qwen2.5-1.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF), Apache-2.0, русские и английские короткие вопросы. Файл `qwen2.5-1.5b-instruct-q4_k_m.gguf`, Q4_K_M, 1 117 320 736 байт. Скрипт скачивает закреплённую ревизию `91cad51170dc346986eccefdc2dd33a9da36ead9`, сверяет SHA-256 и сохраняет файл в `models/`.

Альтернатива — [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF), Apache-2.0, ревизия `9217f5db79a29953eb74d5343926648285ec7e67`, файл `qwen2.5-0.5b-instruct-q4_k_m.gguf` (491 400 032 байта). Для сравнения запустите тот же сервер с этим файлом и тем же псевдонимом `note-cards`. Меньшая модель экономнее, но заметно хуже формулирует вопросы на контрольном наборе. Результаты приведены в разделе «Сравнение моделей» [отчёта](docs/REPORT.md).

## Запуск и демонстрация

В первом окне PowerShell запустите сервер. Подставьте реальный путь из команды `Resolve-Path`.

```powershell
powershell -ExecutionPolicy Bypass -File scripts/start-model.ps1 -Server 'C:/путь/к/llama-server.exe'
```

Скрипт запускает сервер на `127.0.0.1:8098` на CPU (`-ngl 0`), с четырьмя потоками, контекстом 8192 и одним слотом. Во втором окне откройте папку проекта. Команды `import` и `study` ждут ввода, поэтому запускайте их по очереди.

```powershell
curl.exe --fail http://127.0.0.1:8098/health
$app = './build/Release/note_cards.exe'
& $app --help
& $app config.json import examples/04-one.txt
& $app config.json study
& $app config.json list
& $app config.json export cards.txt
& $app config.json import examples/07-empty.md
```

Готовый сервер возвращает `{"status":"ok"}`. При импорте проверьте, что вопрос касается минут в часе и источник — строка 1. Введите `1`. В `study` нажмите Enter, затем `3`. На пустой колоде команда `list` после этих шагов покажет одну карточку, одно повторение, оценку 3 и 7 дней до следующего повтора. В `cards.txt` будут вопрос, ответ и цитата. Последняя команда намеренно выдаст сообщение о пустом конспекте.

В `config.json` поле `port` задаёт порт локального сервера, `model` — его псевдоним в `--alias`, `timeout_seconds` — таймаут чтения ответа, `deck` — путь к колоде от папки конфигурации. Пути конспекта и экспорта задаются от текущей папки. Приложение обращается только к `127.0.0.1`.

Остановите сервер через Ctrl+C. Повторный запуск приложения загрузит ту же колоду. Чтобы начать демо с нуля, укажите новые имена файлов для колоды и экспорта либо переименуйте демонстрационные `deck.json` и `cards.txt`.

- Занят порт — выберите, например, `-Port 8099` и измените `port` в конфигурации.
- Не найдена модель — скачайте её скриптом и проверьте имя и контрольную сумму.
- Не хватает памяти — закройте другие программы или используйте меньшую модель с тем же псевдонимом.
- Ошибка конфигурации — сверьте структуру с `config.example.json`, существование папки колоды и относительный путь.
- Слишком долгий ответ — проверьте `/health` и при необходимости увеличьте `timeout_seconds`.

При импорте программа показала следующий вопрос.

```text
Вопрос: Сколько минут в одном часе?
Ответ: В одном часе 60 минут.
Источник examples/04-one.txt:1
```

В импорте `1` сохраняет карточку, `2` позволяет исправить вопрос и сократить ответ до фрагмента цитаты, Enter пропускает карточку. В `study` оценки `1`, `2` и `3` назначают повтор через 1, 3 и 7 дней.

Входной файл должен быть в UTF-8. За один импорт принимается до 24 строк, до 350 байт в строке. Модель предлагает до трёх карточек. Одну колоду открывайте в одном процессе за раз.

## Сборка и офлайн-проверка в WSL

Ubuntu 24.04.3, GCC 13.3.0, Python 3.12. Понадобятся Git, curl, g++, make и Python с pip. CMake ставится в отдельный каталог. После скачивания зависимостей приложение и сервер можно запустить в сетевом пространстве, где доступен только loopback.

7 декабря 2026 года проект проверен в чистом локальном клоне снимка lesson 8. Приложение и сервер собраны заново. GGUF скопирован из заранее скачанного файла и проверен по SHA-256. В сетевом пространстве был только интерфейс `lo`, таблица маршрутов была пустой. Импорт, оценка 3, чтение прогресса новым процессом и экспорт прошли. Пустой конспект отклонён. Unit-тест и все 17 проверок CLI также прошли в этом клоне.

```bash
python3 -m pip install --target "$PWD/cmake-tools" cmake==4.1.2
export PYTHONPATH="$PWD/cmake-tools"
export PATH="$PWD/cmake-tools/bin:$PATH"
git clone https://github.com/ggml-org/llama.cpp.git
git -C llama.cpp checkout --detach 1b29621bacc6a446bd523fc790316a24a06e886f
cmake -S llama.cpp -B llama.cpp/build -DCMAKE_BUILD_TYPE=Release -DLLAMA_OPENSSL=OFF -DGGML_CUDA=OFF -DLLAMA_BUILD_UI=OFF -DLLAMA_USE_PREBUILT_UI=OFF
cmake --build llama.cpp/build --target llama-server -j 4
```

Сохраните путь к этому `llama-server`. Из каталога проекта соберите приложение и скачайте тот же файл модели.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure
python3 scripts/check.py build/note_cards
cp config.example.json config.json
mkdir -p models
curl -fL 'https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/91cad51170dc346986eccefdc2dd33a9da36ead9/qwen2.5-1.5b-instruct-q4_k_m.gguf' -o models/qwen2.5-1.5b-instruct-q4_k_m.gguf
echo '6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e  models/qwen2.5-1.5b-instruct-q4_k_m.gguf' | sha256sum -c
```

Для проверки изоляции откройте оболочку `unshare -Urn bash`, выполните `ip link set lo up` и `ip -br link`. Оставьте сервер и приложение в одной изолированной оболочке. Для этого запустите сервер в фоне.

```bash
/путь/к/llama-server -m models/qwen2.5-1.5b-instruct-q4_k_m.gguf --alias note-cards -c 8192 -ngl 0 -t 4 -np 1 --host 127.0.0.1 --port 8098 --no-webui &
server_pid=$!
curl --fail http://127.0.0.1:8098/health
./build/note_cards config.json import examples/04-one.txt
./build/note_cards config.json study
./build/note_cards config.json list
./build/note_cards config.json export cards.txt
kill "$server_pid"
```

Если первый запрос пришёл до загрузки модели, дождитесь готовности и повторите `/health`.
