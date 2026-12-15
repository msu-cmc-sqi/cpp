# Развёртывание

## Проверенное окружение

Windows 11 Home Single Language, сборка 26300, AMD Ryzen 5 7535HS, 16 ГБ RAM (16325472256 байт доступно ОС). Visual Studio Community 2026, MSVC 19.50.35728; CMake 4.2.3-msvc3. Python 3.12.10 — только для интеграционных тестов и evaluate.py, сторонних Python-пакетов нет.

Режим CPU: llama-server b11788 (0.7.0-dev, commit 74b115ca6), -c 4096 -ngl 0 -t 4 -np 1. GPU не используется. Ориентир для установки: 4 ГБ RAM и 2 ГБ свободного диска для модели/сборки, кроме ОС и инструментов Visual Studio; фактически проверено на 16 ГБ. Пиковая память измерена отдельно в TESTING.md. Для больших своих документов действуют ограничения конфигурации.

## Чистая установка

1. Установить Git for Windows и Visual Studio с нагрузкой Desktop development with C++, Windows SDK, C++ CMake tools. Открыть Developer PowerShell for VS. При необходимости установить Python 3.12.10 с python.org; pip-зависимости не нужны.
2. Клонировать репозиторий и выбрать ветку проекта:

```powershell
git clone https://github.com/Timdevcc/Prak_Sagimbaev_Timur_323.git folderqa-course
cd folderqa-course
git switch project/Sagimbaev
cd assignments/lesson08/Sagimbaev
```

До публикации ветки эта команда удалённого клонирования недоступна; локальная проверка чистого клона отдельно зафиксирована ниже. После публикации используйте SHA защищаемой версии из PR.

3. Настроить, собрать и проверить:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release -j 4
ctest --test-dir build -C Release --output-on-failure
```

Зависимости закреплены в CMakeLists.txt: nlohmann JSON v3.11.3, SHA-256 d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d; curl 8.12.1, SHA-256 0341f1ed97a26c811abaebd37d62b833956792b7607ea3f15d001613c76de202. CMake скачивает архивы и проверяет хеши; библиотека curl статическая HTTP-only. Для своей установленной libcurl используется -DFOLDERQA_SYSTEM_CURL=ON. Обычная сборка не требует исходников ДЗ 5. После первой успешной конфигурации зависимости находятся в build/_deps.

## Модель и сервер

Выбрана [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF), лицензия Apache-2.0. Точная ревизия 9217f5db79a29953eb74d5343926648285ec7e67, файл qwen2.5-0.5b-instruct-q4_k_m.gguf, Q4_K_M, 491400032 байт. SHA-256 74a4da8c9fdbcd15bd1f6d01d621410d31c6fc00986f5eb687824e7b93d7a9db проверен по LFS-метаданным Hugging Face и локальному файлу. Для русского и английского короткого текста; качество на наших данных измерено, не гарантируется карточкой модели.

Причина выбора: модель уже запускается на CPU с небольшим потреблением RAM, умеет выбирать фрагменты и выдавать JSON; меньшие требования важнее свободного длинного ответа. Qwen2.5-1.5B-Instruct (~1,12 ГБ) — кандидат на улучшение качества при большей памяти/времени; Qwen2.5-Coder-0.5B (~491 МБ) ориентирован на код и не даёт очевидного преимущества в документах. Карточки кандидатов — в PROPOSAL.md. Они не скачивались и не сравнивались экспериментально, сравнительных чисел не заявляем.

```powershell
.\scripts\setup-model.ps1
.\scripts\start-server.ps1
```

setup-model.ps1 скачивает только CPU Windows x64 сервер b11788 с фиксированного GitHub release (SHA-256 ec59fdc23d1ad5a8223dfcc9b1ef61148f136ff690f380d17a06a28f47852de8) и один GGUF по фиксированной ревизии. Проверяет оба хеша. По умолчанию установка — LocalAppData/FolderQA, вне Git. Для другого каталога передайте -ToolDirectory путь в оба скрипта. Вес модели не равен расходу RAM: нужен контекст и рабочие буферы.

Сервер остаётся в первом терминале. Во втором:

```powershell
curl.exe --fail http://127.0.0.1:8088/health
```

Ожидается {"status":"ok"}; 503 означает загрузку. Остановка — Ctrl+C в первом терминале; повторный запуск — start-server.ps1. Для собственного сервера параметры должны совпадать с model=folder-model и context_size=4096. Модель запускается сервером, отдельного запуска весов нет.

## Конфигурация и полный сценарий

```powershell
Copy-Item config.example.json config.local.json
.\build\Release\folderqa.exe --config config.local.json index
.\build\Release\folderqa.exe --config config.local.json search "Как запустить тесты?"
.\build\Release\folderqa.exe --config config.local.json ask "Как запустить тесты?" --out data/answer.json
.\build\Release\folderqa.exe --config config.local.json export data/answer.json --out data/answer.md
```

Документы — синтетические инструкции examples/documents. Ожидается команда ctest и источник build.md. JSON и Markdown сохраняются в data и доступны после перезапуска. Вопрос What is the tuition price? возвращает not_found. config.local.json нужен только при собственных настройках; пример можно использовать напрямую.

Поля: documents — каталог TXT/Markdown, index — файл индекса (оба пути относительно конфигурации); server_url — loopback HTTP-адрес; model — alias сервера; context_size/max_tokens — бюджет входа+ответа; timeout_seconds — общий тайм-аут HTTP; top_k — 1..8 фрагментов; chunk_lines — 1..40; max_file_bytes/max_total_bytes — лимиты чтения. Адреса удалённых API не допускаются. CLI-пути --out и входной JSON export считаются относительно текущего рабочего каталога.

После изменения файла, добавления или удаления выполните index повторно. До этого search/ask откажутся использовать устаревший индекс. Чтобы начать демонстрацию заново, удалите созданные data/index.json, data/answer.json и data/answer.md, затем выполните index; исходные examples/documents удалять не нужно. Программа не удаляет ваши документы.

## Ошибки

| Симптом | Действие |
| --- | --- |
| Порт 8088 занят | Остановить старый сервер либо задать другой -Port и тот же порт в config |
| Модель не найдена | Проверить ToolDirectory, запустить setup-model.ps1 |
| Сервер недоступен/тайм-аут | Проверить health и порт, дождаться загрузки; для медленного CPU увеличить timeout_seconds до 300 |
| Недостаточно памяти | Закрыть тяжёлые программы; не увеличивать модель без измерения; меньший контекст менять и в сервере, и в config |
| Некорректный JSON/цитата модели | Ошибка, старый отчёт остаётся; переформулировать вопрос; не отключать проверку цитат |
| Stale index | Повторить index после изменения документов |
| Symlink/reparse point | Использовать обычный каталог, скопировать нужные текстовые документы |
| Invalid UTF-8/слишком длинная строка | Пересохранить текст в UTF-8, разбить длинную строку |
| Неверная конфигурация | Проверить обязательные поля/типы/диапазоны; пути должны быть относительными |

## Проверка воспроизводимости

Фактическая запись проверки чистого клона, её SHA, команды и ограничения находятся в `examples/results/clean-clone.json` и TESTING.md. Не считать удалённую ветку опубликованной до push. Запуск основного сценария не скачивает зависимости и не обращается к внешним API: libcurl ограничен loopback HTTP и не использует proxy. Результаты проверки без внешних обращений описаны по фактическому проведению, а не предположению.
