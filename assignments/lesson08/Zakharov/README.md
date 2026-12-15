# Чёрный ящик приложения

Роман Захаров, итоговый проект Lesson08. Консольная программа C++17 для студента
или разработчика, которому нужно разобраться в сбое по текстовому логу.
Программа отбирает события вокруг одного инцидента и создаёт Markdown-отчёт
с исходными строками, объяснением и первой проверкой.

## Быстрый старт на Windows x64

Рабочий каталог — `assignments/lesson08/Zakharov`. Нужны MSVC с поддержкой
C++17, CMake 3.24+, Git, PowerShell и `curl.exe`. Python нужен только для
серии контрольных примеров.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
Copy-Item config.example.json config.json
New-Item -ItemType Directory -Force out
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/download_model.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/run_server.ps1
```

Оставьте сервер в первом терминале. Во втором, из того же каталога:

```powershell
curl.exe --noproxy "*" http://127.0.0.1:8088/health
.\build\Release\blackbox.exe --help
.\build\Release\blackbox.exe examples/01-bind.txt out/incident.md
Get-Content -Encoding UTF8 out/incident.md
```

У лога `01-bind.txt` семь строк, из них две — повторяющееся предупреждение.
В итоговом отчёте событие сбоя ведёт на строку 7, явная причина
`port 8080 already in use` — на строку 6, а `Retry bind` показан одной группой
с пометкой `x2`. Пример зафиксирован в [01-bind-report.md](examples/01-bind-report.md).
В примере сохранён вывод модели, а пути ссылок сокращены для просмотра из `examples/`.

Для второго сценария передайте `examples/02-cache.txt` и новый путь
`out/cache.md`. Код пометит вывод как гипотезу: лог показывает, что кэш
не запустился, но явной причины в нём нет.

## Входной формат

UTF-8, одна запись на физическую строку, время UTC.

```text
2026-12-01T10:00:05Z ERROR api CAUSE: port 8080 already in use
2026-12-01T10:00:06Z ERROR api Startup failed
```

Поля разделяются пробелами: время, уровень `DEBUG/INFO/WARN/ERROR`, имя
компонента и текст. Пустые строки допускаются. Опции `--from`, `--to`,
`--min-level` сужают окно, `--config` меняет настройки loopback-сервера.
Явная причина поддерживается для оговорённого префикса `CAUSE: ` в записи
ERROR. Материалы без WARN/ERROR дают короткий отчёт без вызова модели.
Один запуск обрабатывает один инцидент. Выберите новый целевой файл для
каждого отчёта. Консоль и отчёт используют английский язык.

## Документы

- [Постановка и границы](docs/PROPOSAL.md)
- [Архитектура и форматы](docs/ARCHITECTURE.md)
- [Развёртывание с чистого клона](docs/DEPLOYMENT.md)
- [Проверки, модели и измерения](docs/TESTING.md)
- [Работа с coding agent](docs/AI_USAGE.md)
