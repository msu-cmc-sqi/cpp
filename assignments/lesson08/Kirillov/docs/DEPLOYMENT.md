# Установка и запуск

**Дата проверки:** 09.12.2026.
**Окружение:** Ubuntu 24.04.4 LTS, g++ 13.3.0, GNU Make 4.3, CMake 3.28.3,
Intel Core i5-1155G7 (4 физических / 8 логических ядра), 15 ГБ RAM, 41 ГБ свободно.

Нужны только `g++` 11+, `make`, `curl`, `sha256sum`, `tar`. CMake 3.16+ — опционально.

## 1. Сборка приложения

```bash
cd /path/to/Navicon_cpp
make -j4
```

Появятся:

- `build/orderdesk` — CLI;
- `build/test_engine` — 59 проверок ядра;
- `build/test_llm` — 32 проверки ответов модели без сети;
- `build/test_state` — 13 проверок сохранения подтверждений.

Альтернатива через CMake:

```bash
cmake -S . -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake -j4
cd build-cmake && ctest --output-on-failure
```

## 2. Проверка без модели

Модель не обязательна. Основной сценарий работает полностью офлайн:

```bash
make test
./build/orderdesk stats
./build/orderdesk demo
```

Ожидаемо: `29 писем → 25 заказов`, `59 прошло, 0 упало`. Полный набор:
`make test-all` → `59` + `32` + `13` проверок, все с нулём падений.

## 3. Установка модели (интернет нужен один раз)

```bash
scripts/setup_model.sh
```

Скрипт:

1. скачивает `llama.cpp` b13098 (`llama-b13098-bin-ubuntu-x64.tar.gz`) в `.tools/`;
2. проверяет SHA-256 архива
   `6e9891c4d3af850a1f879aae301e2cc0c45f30d5da2efae9551788cfe2e627e8`;
3. скачивает `qwen2.5-1.5b-instruct-q4_k_m.gguf` (~1,1 ГБ) в `models/`;
4. проверяет SHA-256 модели
   `6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e`.

Точный источник модели (репозиторий закреплён на коммите, не на плавающем `main`):

| Поле | Значение |
| --- | --- |
| Hugging Face | `Qwen/Qwen2.5-1.5B-Instruct-GGUF` |
| Коммит | `91cad51170dc346986eccefdc2dd33a9da36ead9` |
| Файл | `qwen2.5-1.5b-instruct-q4_k_m.gguf` |
| Квантование | Q4_K_M, GGUF |
| Лицензия | Apache-2.0 (`LICENSE` в репозитории модели) |
| URL | `https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/91cad51170dc346986eccefdc2dd33a9da36ead9/qwen2.5-1.5b-instruct-q4_k_m.gguf?download=true` |
| SHA-256 | `6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e` |

Занятое место: ~59 МБ llama.cpp + 1,1 ГБ модель.

`llama.cpp` закреплён на релизе b13098:

```
https://github.com/ggml-org/llama.cpp/releases/download/b13098/llama-b13098-bin-ubuntu-x64.tar.gz
SHA-256 6e9891c4d3af850a1f879aae301e2cc0c45f30d5da2efae9551788cfe2e627e8
```

Запасной вариант 3B:

```bash
MODEL=qwen2.5-3b-instruct-q4_k_m.gguf scripts/setup_model.sh
```

## 4. Запуск сервера

```bash
scripts/start_llm.sh
```

Скрипт поднимает `llama-server` на `127.0.0.1:8080` с моделью по умолчанию,
4 потоками и контекстом 2048, пишет PID в `.llm-server.pid`, лог в `.llm-server.log`,
и ждёт `/health` до 60 секунд.

Параметры через переменные окружения:

| Переменная | По умолчанию | Назначение |
| --- | --- | --- |
| `LLM_HOST` | `127.0.0.1` | адрес сервера |
| `LLM_PORT` | `8080` | порт |
| `LLM_THREADS` | `4` | потоки CPU |
| `LLM_CTX` | `2048` | контекст |
| `LLM_MODEL_FILE` | `models/qwen2.5-1.5b-instruct-q4_k_m.gguf` | файл модели |

Проверка:

```bash
curl -s http://127.0.0.1:8080/health
# {"status":"ok"}
```

Веб-версия `app/index.html` обращается к этому же серверу (`http://127.0.0.1:8080`):
после запуска `scripts/start_llm.sh` обновите страницу — индикатор в шапке станет
`LLM: подключена`. `llama-server` по умолчанию разрешает CORS для локальной страницы
(`Access-Control-Allow-Origin: null` при открытии через `file://`).

## 5. Конфигурация приложения

```bash
cp config.example.json config.json
```

```json
{
  "llm": {
    "enabled": true,
    "baseUrl": "http://127.0.0.1:8080",
    "model": "qwen2.5-1.5b-instruct-q4_k_m",
    "timeoutMs": 45000,
    "maxTokens": 96,
    "minConfidence": 0.55
  }
}
```

Назначение полей:

| Поле | По умолчанию | Назначение |
| --- | --- | --- |
| `enabled` | `false` (в примере `true`) | включать ли модель |
| `baseUrl` | `http://127.0.0.1:8080` | адрес llama-server; можно указать `/v1` |
| `model` | `qwen2.5-1.5b-instruct-q4_k_m` | имя модели в запросе (для логов) |
| `timeoutMs` | `45000` | таймаут одного запроса, мс |
| `maxTokens` | `96` | максимум токенов ответа |
| `minConfidence` | `0.55` | порог уверенности 0…1 |

`config.json` в Git не попадает. Пути в нём можно не задавать: приложение ищет
`config.json` в текущем каталоге, `app/data.json` — там же или рядом с бинарником.
Порядок приоритета:

1. значения по умолчанию в `LlmConfig`;
2. `config.json` в текущем каталоге (если есть);
3. переменные окружения `ORDERDESK_LLM`, `ORDERDESK_LLM_URL`, `ORDERDESK_LLM_MODEL`;
4. флаги CLI.

Флаги:

| Флаг | Назначение |
| --- | --- |
| `--config <файл>` | прочитать конфигурацию |
| `--llm` | включить модель |
| `--no-llm` | выключить модель |
| `--llm-url <url>` | адрес llama-server |
| `--llm-model <имя>` | имя модели в запросе |
| `--llm-timeout <мс>` | таймаут |
| `--llm-min-conf <0..1>` | порог уверенности |
| `--state <файл>` | файл подтверждений (по умолчанию `orderdesk-state.txt`) |

Переменные состояния: `ORDERDESK_STATE` — путь к файлу подтверждений; `ORDERDESK_LLM`,
`ORDERDESK_LLM_URL`, `ORDERDESK_LLM_MODEL` — то же, что флаги `--llm*`.

## 6. Запуск с моделью

```bash
./build/orderdesk --config config.example.json demo
./build/orderdesk --config config.example.json mail П-17
./build/orderdesk --config config.example.json paste orders@alta.example "Заказ A-31" "14:00"
# тело письма:
# A-31: листы А4 для принтера 80 г, 2 коробки. Завтра на обычный адрес.
```

Ожидаемо для `paste`:

```
распознано: LLM → Бумага офисная A4 80 г/м², пачка 500 листов  LLM: 0.90 · …
Итого  3 500 ₽
```

Для `mail П-17` («средство для мытья пола Лимон 1л»):

```
Позиция не найдена: «средство для мытья пола лимон 1 л»
  LLM: нет в каталоге (…)
```

Подтверждение готового заказа и сохранение:

```bash
./build/orderdesk confirm C01|A-17
./build/orderdesk stats          # подтверждено менеджером: 1
./build/orderdesk order C01|A-17 # ✅ подтверждён менеджером
./build/orderdesk unconfirm C01|A-17
```

Номер может быть неоднозначным (A-17 есть у двух клиентов) — тогда команда попросит
указать полный ключ `клиент|номер`.

## 7. Остановка и офлайн-режим

```bash
scripts/stop_llm.sh
./build/orderdesk stats      # полностью детерминированно, без сети
```

После остановки сервера `--config` можно не убирать: приложение покажет
«LLM: не удалось подключиться…» и продолжит детерминированный разбор.

Проверить офлайн-работу можно, отключив сеть: приложение не делает внешних запросов,
кроме `127.0.0.1:8080`.

Сброс демонстрационных данных и прогресса:

```bash
rm -f orderdesk-state.txt          # подтверждения менеджера
# app/data.json только читается и не меняется приложением
```

`demo` не читает `orderdesk-state.txt`, поэтому сценарий защиты всегда начинается
с 25 заказов. Если нужно показать сохранение, используйте `confirm` и затем `stats`. 

## 8. Диагностика

| Симптом | Что проверить |
| --- | --- |
| `Нет .tools/llama-b13098/llama-server` | `scripts/setup_model.sh` |
| `Нет модели …` | `scripts/setup_model.sh` или `LLM_MODEL_FILE` |
| `/health` не отвечает | `.llm-server.log`, порт занят, RAM |
| `Address already in use` | занят порт 8080: `LLM_PORT=8081 scripts/start_llm.sh` и `--llm-url http://127.0.0.1:8081` |
| Не хватает памяти / процесс убит | закройте браузер, используйте 1.5B, проверьте `free -h`; минимум ~4 ГБ |
| `LLM: таймаут ответа модели` | увеличьте `timeoutMs`, проверьте нагрузку CPU |
| `LLM: не удалось подключиться` | сервер не запущен или другой `baseUrl` |
| Модель всегда возвращает null | проверьте, что запущена инструктивная GGUF-модель, а не base |
| Медленно | уменьшите `LLM_THREADS` при нехватке ядер; 1.5B быстрее 3B |

Лог сервера: `.llm-server.log` (может содержать `\0` из-за прогресс-бара, читайте
`tr -d '\000' < .llm-server.log | tail -50`).

## 9. Требования к машине

| | Минимум | Проверено |
| --- | --- | --- |
| RAM | 4 ГБ | 15 ГБ |
| Диск | 2 ГБ | — |
| CPU | 4 потока | i5-1155G7, 4 потока |
| ОС | Linux x86-64 | Ubuntu 24.04.4 |
| GPU | не нужен | не использовался |

Модель работает на CPU; GPU не требуется и не настраивался.

## 10. Проверка в чистом каталоге

09.12.2026 инструкция проверена в отдельном каталоге `/tmp/orderdesk-clean`,
куда были скопированы только исходники, данные, тесты, скрипты и документация —
без `build/`, `models/`, `.tools/` и локального `config.json`.

Выполнено:

```bash
scripts/setup_model.sh      # скачал llama.cpp b13098 и модель 1,1 ГБ
make -j4                    # собрал orderdesk + три теста
make test-all               # 59 + 32 + 13, все прошли
cmake -S . -B build-cmake && cmake --build build-cmake -j4
(cd build-cmake && ctest --output-on-failure)   # 3/3
scripts/start_llm.sh
scripts/test_llm_live.sh    # 11/11
./build/orderdesk confirm C01|A-17
./build/orderdesk stats     # подтверждено 1, сумма 83 393 ₽
./build/orderdesk order C01|A-17   # ✅ подтверждён менеджером
scripts/stop_llm.sh
```

Скачивание и SHA-256 обеих зависимостей прошли без ошибок; после установки
живые примеры работают с локальным сервером. Это подтверждает воспроизводимость
инструкции, а не только рабочего каталога автора.
