# Установка и локальное развёртывание

## Проверенное окружение

Windows 10 Pro 22H2 x64, build 19045, Intel Core i7-12700K, 31,8 ГиБ RAM.
Проверены Visual Studio Community 2026 18.x, MSVC 19.51.36257.0, Windows SDK
10.0.26100.0, CMake 4.3.1-msvc1, Git 2.53.0.windows.1 и Python 3.13.15.
Для повторения рекомендуются 8 ГиБ RAM и 3 ГиБ свободного рабочего места
сверх установленных инструментов на томе с поддержкой жёстких ссылок (NTFS).
GPU не требуется. Права администратора нужны только если их требует установщик.

## Зависимости и сборка

Установите [Visual Studio Community 2026](https://visualstudio.microsoft.com/downloads/)
с компонентами Desktop development with C++ и C++ CMake tools for Windows.
Откройте Developer PowerShell for VS. Для серии измерений нужен
[Python 3.13.15](https://www.python.org/downloads/release/python-31315/) в PATH.
Python-пакетов через pip нет. Git нужен для клонирования.

CMake сам получает [nlohmann/json 3.11.3](https://github.com/nlohmann/json/releases/tag/v3.11.3)
и [cpp-httplib 0.28.0](https://github.com/yhirose/cpp-httplib/releases/tag/v0.28.0)
по закреплённым URL в `CMakeLists.txt`. Системные OpenSSL и библиотеки сжатия
для loopback HTTP отключены. Соберите из папки проекта:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Модель и сервер

Скрипт загружает Windows CPU x64 билд
[llama.cpp b11755](https://github.com/ggml-org/llama.cpp/releases/tag/b11755)
и выбранный GGUF, сверяет SHA-256 и распаковывает сервер в `runtime/llama`.
Модели — [Qwen2.5-1.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/tree/91cad51170dc346986eccefdc2dd33a9da36ead9)
и [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/tree/9217f5db79a29953eb74d5343926648285ec7e67),
обе Apache-2.0. Файлы `qwen2.5-1.5b-instruct-q4_k_m.gguf` (1 117 320 736 байт)
и `qwen2.5-0.5b-instruct-q4_k_m.gguf` (491 400 032 байта), Q4_K_M.
Для задач проекта проверялись англоязычные логи и ответы.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/download_model.ps1 -Size 1.5
Copy-Item config.example.json config.json
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/run_server.ps1 -Size 1.5
```

Сервер слушает `127.0.0.1:8088`. Параметры `-c 4096 -ngl 0 -t 4 -np 1`
задают контекст, работу на CPU, четыре потока и один слот. Используется
псевдоним `blackbox-local`. Для другой модели добавьте `-Size 0.5` обоим
скриптам. `runtime/` относительно каталога проекта используется по умолчанию.

Конфигурация: `port` совпадает с портом скрипта, `model` — псевдоним,
`timeout_seconds` — ограничение времени запроса (1–120). Адрес loopback
задан кодом. Секреты и абсолютные пути в конфигурации не нужны. Относительные
пути CLI разрешаются от текущего каталога.

## Демонстрация и перезапуск

После запуска сервера откройте второй Developer PowerShell в папке проекта:

```powershell
curl.exe --noproxy "*" http://127.0.0.1:8088/health
New-Item -ItemType Directory -Force out
.\build\Release\blackbox.exe examples/01-bind.txt out/incident.md
.\build\Release\blackbox.exe examples/02-cache.txt out/cache.md
.\build\Release\blackbox.exe examples/09-bad-date.txt out/invalid.md
```

Ожидается ответ health со статусом `ok`, затем два отчёта и сообщение об
ошибке строки 2 для третьей команды. Для повторного запуска используйте
свежий каталог `out/` или другие имена отчётов. Исходные данные не меняются.
Модель, сборка и отчёты хранятся локально. Остановка сервера — Ctrl+C в его
терминале, повторный запуск — та же команда `run_server.ps1`. При занятом
порту остановите свой прошлый процесс либо передайте `-Port 8089` и обновите
`port` в `config.json`.

При отсутствии модели запустите скачивание с тем же `-Size`. При неверной
контрольной сумме переместите повреждённый файл из `runtime/` и повторите
скрипт. При нехватке RAM попробуйте модель 0.5B, предварительно сверив её
результат с контрольными примерами. При ошибке JSON сравните свой
`config.json` с примером. При отказе записи проверьте каталог, свободное
имя файла и поддержку hard links. Если осталась временная папка
`имя.md.tmp` после аварийного завершения, используйте новое имя отчёта.

После установки Интернет для CLI и сервера не требуется: сервер получает
путь к локальному GGUF, C++ обращается только к 127.0.0.1.

## Повторение в чистом клоне

11 декабря 2026 года проверен отдельный чистый локальный клон снимка проекта
на Windows 10 Pro 22H2 x64 в указанном выше окружении. В клоне заново собраны
зависимости и приложение, получены GGUF и CPU-сервер с проверкой SHA-256.
Результат CTest — 2/2. Затем все 20 контрольных сценариев прошли в клоне
с локальной моделью 1.5B. После установки внешние HTTP(S)-запросы через
прокси направлялись на недоступный адрес, а loopback оставался доступным.
Клиент использует только loopback, сервер загрузил веса из каталога клона.
