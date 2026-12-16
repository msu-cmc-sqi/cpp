# Разбор полётов C++

Автор — Гурин. Тема №7.

`cpp-explain` помогает студенту понять сообщение GCC. Он группирует ошибки
и примечания, показывает строки проекта и по запросу объясняет одну группу
на русском с помощью локальной Qwen3-4B. Результат можно сохранить в Markdown
и JSON. Решение о правке принимает пользователь.

## Быстрый старт

Ubuntu 24.04 x86_64, GCC 13, CMake 3.28. Команды обоих терминалов
выполняются из `assignments/lesson08/gurin`. Интернет нужен при установке.

```bash
sudo apt update
```

```bash
sudo apt install build-essential g++-13 cmake libcurl4-openssl-dev python3 curl unzip time ca-certificates
```

```bash
mkdir -p build/downloads
```

```bash
curl -fL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz -o build/downloads/json-3.11.3.tar.xz
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j4
```

```bash
ctest --test-dir build --output-on-failure
```

```bash
cp config.example.json build/config.json
```

## Установка модели

Один раз скачайте сервер и модель. Если файлы уже установлены, переходите к запуску.
Убедитесь, что обе проверки SHA-256 завершились успешно.

```bash
mkdir -p build/downloads build/llama build/models
```

Скачайте архив сервера и проверьте его контрольную сумму.

```bash
curl -fL --retry 3 "https://github.com/ggml-org/llama.cpp/releases/download/b6500/llama-b6500-bin-ubuntu-x64.zip" -o "build/downloads/llama-b6500-bin-ubuntu-x64.zip"
```

```bash
echo "716803084e565fe779bc2d01ea576c418be141f8fabac97509bc6d7c3cd786b2  build/downloads/llama-b6500-bin-ubuntu-x64.zip" | sha256sum -c -
```

Продолжайте только после успешной проверки архива.

```bash
unzip -jo "build/downloads/llama-b6500-bin-ubuntu-x64.zip" 'build/bin/*' -d build/llama
```

```bash
chmod +x build/llama/llama-server
```

Скачайте модель и проверьте её контрольную сумму перед запуском.

```bash
curl -fL --retry 3 "https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/a06e946bb6b655725eafa393f4a9745d460374c9/Qwen3-4B-Instruct-2507-Q4_K_M.gguf" -o "build/models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf"
```

```bash
echo "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597  build/models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf" | sha256sum -c -
```

## Запуск

В первом терминале запустите сервер.

```bash
build/llama/llama-server -m build/models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf --alias cpp-explain --host 127.0.0.1 --port 18081 -c 8192 -t 8 -tb 16 -ngl 0 -np 1 --no-webui --jinja
```

Во втором терминале проверьте готовность сервера.

```bash
curl --noproxy '*' -fsS http://127.0.0.1:18081/health
```

После ответа `{"status":"ok"}` сохраните предупреждения GCC в файл.

```bash
LC_ALL=C g++ -std=c++20 -Wall -Wextra -Wpedantic -fsyntax-only -fdiagnostics-plain-output -fdiagnostics-column-unit=byte -fmessage-length=0 examples/lifetime.cpp 2> build/gcc.log
```

Запросите объяснение и сохраните отчёт в новом каталоге.

```bash
./build/cpp-explain analyze --log build/gcc.log --root examples --build-dir . --config build/config.json --explain --out build/report
```

В проверенном запуске GCC завершился с кодом 0, хотя использовать ссылку опасно.
В группе G1 есть предупреждение в строке 4 и примечание об объявлении в строке 3.
Фрагмент ответа модели из реального запуска

> Возвращается ссылка на локальную переменную `result`, которая уничтожается
> после выхода из функции. Ссылка будет указывать на уже уничтоженный объект.

Модель посоветовала вернуть 42, но не уточнила смену типа возврата.
Одна замена на `return 42;` сохраняет проблему. В копии файла замените
`const int &answer()` на `int answer()`, оставив `return result;`.
[Инструкция для демонстрации](docs/DEPLOYMENT.md) показывает проверку.

В `build/report` появятся `report.md` и `report.json`. Для следующего отчёта
дайте новое имя каталогу. Остановить сервер можно через Ctrl+C.

## Попробовать без модели

После сборки доступны все функции, кроме генерации объяснения.

```bash
./build/cpp-explain --help
```

### Ошибка в шаблоне

В этом примере компиляция ожидаемо завершится с кодом 1. Сообщения GCC попадут в файл.

```bash
LC_ALL=C g++ -std=c++20 -fsyntax-only -fdiagnostics-plain-output examples/templates.cpp 2> build/templates.log
```

```bash
cat build/templates.log
```

```bash
./build/cpp-explain analyze --log build/templates.log --root examples --build-dir .
```

### Две независимые ошибки

Подготовьте примеры, выведите список групп и разберите вторую группу.

```bash
python3 tests/cli_tests.py build/cpp-explain --examples
```

```bash
./build/cpp-explain analyze --log "build/examples/independent_errors/diagnostics.txt"
```

```bash
./build/cpp-explain analyze --log "build/examples/independent_errors/diagnostics.txt" --root "build/examples/independent_errors" --group G2 --format json
```

Без `--root` программа читает только лог и указанную конфигурацию.
Для чтения кода выбирайте узкий корень и ту же версию файлов, что при сборке.
Относительные пути в логе считаются от каталога запуска GCC (`--build-dir`),
по умолчанию от корня. `--explain` отправляет выбранную диагностику и фрагменты
только на 127.0.0.1. Используйте доверенный сервер. Отчёт содержит код и лог.

Поддерживаются английские текстовые логи GCC 13 в UTF-8. Логи линкера,
другие языки, JSON GCC и перемешанные сообщения параллельной сборки
могут остаться нераспознанными. Проверка структуры ответа не гарантирует
его правильность. Программа не запускает сборку и не изменяет исходники.

## Документация

- [Постановка и границы](docs/PROPOSAL.md)
- [Установка, запуск, демонстрация и ошибки](docs/DEPLOYMENT.md)
- [Архитектура и форматы](docs/ARCHITECTURE.md)
- [Выбор модели](docs/MODELS.md)
- [Тесты, результаты и ограничения](docs/TESTING.md)
- [Работа с агентом](docs/AI_USAGE.md)
