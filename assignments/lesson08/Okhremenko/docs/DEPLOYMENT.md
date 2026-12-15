# Развёртывание на Windows x64

Проверено 16 декабря 2026 года. Windows 11 Pro, Ryzen 7 7840H, 31,2 ГБ RAM, Visual Studio 2022 Community, MSVC 19.44.35228, SDK 10.0.26100.0, CMake 3.27.1, Git 2.55, PowerShell 7.7. Для работы планируйте от 4 ГБ свободной RAM и 2 ГБ диска под модель и приложение. Для сборки зависимостей рекомендуется 8 ГБ свободной RAM и 10 ГБ диска сверх Visual Studio. Это ориентиры, нижняя граница не измерялась.

16.12.2026 в отдельном чистом клоне c65d5c3 проверены загрузка nlohmann/json и весов 1.5B, SHA-256, сборка Release, все три теста CTest, обычный запуск demo.ps1, варианты -Dates и -Multi и обе серии measure.ps1. Внешние vcpkg с libcurl, llama-server и проверенные по SHA-256 веса 0.5B уже были установлены вне рабочего дерева. Переустановка ОС и пересборка этих зависимостей в проверку не входили.

После установки для прогона задан LLAMA_ARG_OFFLINE=1, а HTTP_PROXY и HTTPS_PROXY указывали на недоступный адрес с исключением localhost и 127.0.0.1. Клиент libcurl обращается напрямую к 127.0.0.1. Системные настройки сети не менялись, физическое отключение сети не проверялось.

## 1. Подготовка

В установщике Visual Studio 2022 выберите «Разработка классических приложений на C++», MSVC v143 и Windows SDK. Нужны Git, CMake 3.24+ и PowerShell 7. Запустите PowerShell 7 в корне клона с веткой проекта. Желателен короткий путь без пробелов. Все команды ниже выполняются из папки автора.

~~~powershell
Set-Location assignments/lesson08/Okhremenko
git clone https://github.com/microsoft/vcpkg.git tools/vcpkg
git -C tools/vcpkg checkout 69a1a33b4ba2b21e392c17e215ff637290778a97
.\tools\vcpkg\bootstrap-vcpkg.bat -disableMetrics
.\tools\vcpkg\vcpkg.exe install curl:x64-windows
$vcpkg = (Resolve-Path tools/vcpkg).Path
~~~

Проверенная libcurl 8.23.0, zlib 1.3.2. Если этот vcpkg уже установлен, достаточно присвоить переменной $vcpkg путь к нему. nlohmann/json 3.11.3 загружается на этапе конфигурации с проверкой SHA-256 в CMakeLists.txt.

~~~powershell
cmake -S . -B out -G "Visual Studio 17 2022" -A x64 "-DCMAKE_TOOLCHAIN_FILE=$vcpkg/scripts/buildsystems/vcpkg.cmake"
cmake --build out --config Release --parallel 4
ctest --test-dir out -C Release --output-on-failure
Copy-Item config.example.json config.json
~~~

## 2. Локальная модель

~~~powershell
git clone https://github.com/ggml-org/llama.cpp.git tools/llama.cpp
git -C tools/llama.cpp checkout a01ce9ffc64cf370439d6f861a534a65100133ae
cmake -S tools/llama.cpp -B tools/llama.cpp/build -G "Visual Studio 17 2022" -A x64 -DGGML_CUDA=OFF -DLLAMA_BUILD_SERVER=ON -DLLAMA_BUILD_UI=OFF -DLLAMA_OPENSSL=OFF
cmake --build tools/llama.cpp/build --config Release --target llama-server --parallel 4
.\scripts\model.ps1
~~~

Выбрана [Qwen2.5-1.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/tree/91cad51170dc346986eccefdc2dd33a9da36ead9), Apache 2.0, файл qwen2.5-1.5b-instruct-q4_k_m.gguf, 1 117 320 736 байт, Q4_K_M. Скрипт проверяет SHA-256. Многоязычная модель поддерживает русский и английский, тестовый набор на русском. Для сравнения доступна [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/tree/9217f5db79a29953eb74d5343926648285ec7e67), Apache 2.0, qwen2.5-0.5b-instruct-q4_k_m.gguf, 491 400 032 байта. [Сравнение моделей](TESTING.md).

## 3. Демо без внешнего доступа

После загрузки зависимостей можно отключить интернет. Выполните в PowerShell 7

~~~powershell
.\scripts\demo.ps1
~~~

При внешней установке сервера передайте -Server с полным путём к llama-server.exe. Скрипт создаёт отдельную папку build/demo-… с конфигурацией, state.json, report.md и журналом сервера. Ожидаются два конфликтующих пункта, дата 17.12.2026 и 33% прогресса. Сообщение про неверную дату при вводе 31 февраля ожидаемо. При повторном запуске создаётся новый список. Скрипт останавливает запущенный им процесс.

## 4. Ручной режим

Первый терминал

~~~powershell
.\tools\llama.cpp\build\bin\Release\llama-server.exe -m models/qwen2.5-1.5b-instruct-q4_k_m.gguf --alias study -t 4 -np 1 -ngl 0 -c 4096 --host 127.0.0.1 --port 18152
~~~

Второй терминал в той же папке

~~~powershell
curl.exe http://127.0.0.1:18152/health
$app = '.\out\Release\studycheck.exe'
& $app help
& $app analyze examples/05.md
& $app base 10.12.2026
& $app explain 1
& $app done 3
& $app conflicts
& $app export report.md
~~~

Ожидается status ok. Ctrl+C в первом терминале останавливает сервис. Для повторного запуска используйте ту же команду сервера. Прочитать старый список можно через list без модели. Для сброса запустите analyze examples/05.md --replace, предварительно сохранив нужный список. Для экспорта укажите свободное имя.

Приложение ищет config.json в текущем каталоге, иначе читает config.example.json. Поля port и model соответствуют порту и псевдониму сервера. timeout_seconds задаёт общий таймаут одного запроса от 1 до 300 секунд. state задаёт имя локального JSON без каталога, например state-course.json. Пути входа и отчёта отсчитываются от рабочего каталога. Не используйте чужие конфигурации, не запускайте два клиента с одним state одновременно.

## Возможные ошибки

- Занятый порт. Завершите свою предыдущую демонстрацию либо поменяйте порт сервера и config.json в ручном режиме. Скрипты демо и измерений требуют свободных 18152 и 18159 соответственно.
- Нет модели или неверный хеш. Сверьте имя, переместите повреждённый файл в резервную папку и повторите model.ps1.
- Мало памяти. Закройте тяжёлые процессы. Для эксперимента можно скачать вариант 0.5B и передать его путь, качество ниже.
- Ошибка конфигурации. Сравните с примером, проверьте типы, номера портов, рабочий каталог и права записи. Если остался state.json.tmp, сначала проверьте и сохраните его содержимое.
- Нет ответа модели. Проверьте /health, журнал, лимит контекста и версию llama.cpp. Разбейте длинные строки, если генерация не завершилась.
