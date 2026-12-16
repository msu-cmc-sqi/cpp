# Чёрный ящик приложения

Владимир Куликов, урок 08, тема 2.

Утилита помогает разработчику восстановить ход сбоя по журналу одного дня. Она находит первую ошибку в выбранном интервале, группирует повторы и сохраняет в Markdown хронологию со ссылками на исходные строки. Локальная модель предлагает возможное объяснение и первую проверку.

## Быстрый старт

Из assignments/lesson08/kulikov на Ubuntu 24.04 x86-64 с CMake, g++, make и curl выполните команды ниже. Установка требует сети только в первый раз.

```bash
bash scripts/install.sh
cp config.example.json config.json
cmake -S . -B build && cmake --build build -j3
ctest --test-dir build
build/llama-b11785/llama-server -m build/qwen*.gguf -ngl 0 -t 4 -c 2048 -np 1 --host 127.0.0.1 --port 18085
```

Во втором терминале в том же каталоге выполните

```bash
build/blackbox --help
build/blackbox examples/db.txt report.md 10:00:00 10:00:03 WARN
```

Фрагмент полученного отчёта

```md
- 10:00:00 WARN pool full (x1) [L1](examples/db.txt#L1)
- 10:00:01 ERROR db timeout (x3) [L2](examples/db.txt#L2)

## Model hypothesis (unverified) [L1](examples/db.txt#L1)

The pool is likely full.

First check: Inspect the pool size for potential overflow.
```

Входной формат — HH:MM:SS LEVEL message, один день, печатный ASCII, сообщение до 160 байт. Уровни INFO, WARN, ERROR. По умолчанию берётся весь день начиная с WARN. Отчёт на английском, вывод модели требует проверки. Для повторного запуска укажите новое имя файла.

[Постановка](docs/PROPOSAL.md) · [Архитектура](docs/ARCHITECTURE.md) · [Установка и демо](docs/DEPLOYMENT.md) · [Проверки и ограничения](docs/TESTING.md) · [Использование ИИ](docs/AI_USAGE.md)
