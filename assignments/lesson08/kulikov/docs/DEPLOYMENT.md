# Установка и демонстрация

Проверено 15.12.2026 в Ubuntu 24.04.5 LTS x86-64 под WSL2, GCC 13.3.0, CMake 3.31.5, Core Ultra 5 125H, 15 ГиБ доступно системе. Для небольших журналов закладывайте от 2 ГиБ свободной RAM и 2 ГиБ диска сверх ОС. Это оценка по измерениям.

В отдельный локальный клон репозитория скопированы незакоммиченные исходники без build и config.json. Заголовки и сервер скачаны заново. При первой загрузке GGUF соединение оборвалось. Для проверки использован уже скачанный файл с совпадающим SHA-256. Полная загрузка весов с нуля не проверена. Сборка и CTest прошли. Для прогона без внешней сети сервер и CLI запускались внутри unshare -Urn bash с включённым только ip link set lo up.

## Установка

Из каталога проекта в Ubuntu 24.04 выполните

```bash
sudo apt-get update
sudo apt-get install -y g++-13 make curl ca-certificates tar python3-venv
python3 -m venv .venv
. .venv/bin/activate
pip install cmake==3.31.5
bash scripts/install.sh
cp config.example.json config.json
CXX=g++-13 cmake -S . -B build
cmake --build build -j3
ctest --test-dir build --output-on-failure
```

Скрипт загружает cpp-httplib 0.18.3, nlohmann/json 3.11.3, готовую CPU-сборку llama.cpp b11785 и [Qwen2.5-0.5B-Instruct-GGUF](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/tree/9217f5db79a29953eb74d5343926648285ec7e67) под Apache 2.0. Файл qwen2.5-0.5b-instruct-q4_k_m.gguf, Q4_K_M, 491400032 байта. Заголовки и веса проверяются по SHA-256. Англоязычные короткие логи помещаются в малый контекст. В сравнении с кандидатом 1.5B у 0.5B меньше параметров и ниже требования к памяти при том же квантовании. Выбрана за малый размер и измеренную задержку. Сравнение качества с 1.5B не проводилось.

## Запуск после установки

Все пути отсчитываются от рабочего каталога проекта. В первом терминале запустите сервер на четырёх потоках CPU, контекст 2048, один слот.

```bash
build/llama-b11785/llama-server -m build/qwen*.gguf -ngl 0 -t 4 -c 2048 -np 1 --host 127.0.0.1 --port 18085
```

Во втором терминале проверьте готовность (status ok) и выполните демонстрацию.

```bash
curl -fsS http://127.0.0.1:18085/health
bash scripts/noise.sh
build/blackbox build/noise.txt report.md
sed -n '2001,2002p' build/noise.txt
cat report.md
build/blackbox examples/quiet.txt build/quiet.md
build/blackbox examples/broken.txt build/broken.md
```

В report.md ожидаются предупреждение о диске и ошибка записи со ссылками L2001 и L2002. Во втором случае нет ERROR, в третьем ожидается отказ с кодом 1. Для сброса созданных демонстрацией файлов выполните `rm -f report.md build/quiet.md build/noise.txt`. Сервер останавливается Ctrl+C. Повторите раздел запуска без переустановки.

Если порт занят, измените --port и port в config.json (1–65535), а также адрес проверки. timeout_seconds задаёт таймаут чтения и записи в секундах (1–300), подключение ограничено двумя секундами. При ошибке JSON восстановите пример конфигурации. При нехватке памяти закройте другие программы и собирайте с -j1. При отсутствии модели повторите bash scripts/install.sh. После обрыва загрузка продолжается с файла .part, при несовпадении суммы удалите повреждённый файл и повторите установку.
