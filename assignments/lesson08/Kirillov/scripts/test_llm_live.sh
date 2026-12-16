#!/usr/bin/env bash
# Живые контрольные примеры для локальной модели.
# Запуск: scripts/test_llm_live.sh   (поднимет llama-server, если он не запущен)
set -uo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

[ -x build/orderdesk ] || make >/dev/null
scripts/start_llm.sh >/dev/null || { echo "Не удалось запустить llama-server"; exit 2; }

PASS=0
FAIL=0
run_case() {
  local name="$1" body="$2" mode="$3"; shift 3
  local out
  out="$(printf '%s\n\n' "$body" | timeout 120 ./build/orderdesk \
          --config config.example.json --no-color paste orders@alta.example "Заказ" "14:00" 2>&1)"
  local ok=1
  if [ "$mode" = "found" ]; then
    for needle in "$@"; do
      echo "$out" | grep -qF -- "$needle" || ok=0
    done
  elif [ "$mode" = "notfound" ]; then
    for needle in "$@"; do
      echo "$out" | grep -qF -- "$needle" || ok=0
    done
  fi
  if [ "$ok" = 1 ]; then
    echo "  ✓ $name"
    PASS=$((PASS + 1))
  else
    echo "  ✗ $name"
    echo "$out" | grep -E 'распознано|LLM|НЕ В КАТАЛОГЕ|Итого|флаг|версия|объём' | head -8 | sed 's/^/      /'
    FAIL=$((FAIL + 1))
  fi
}

echo "== контрольные примеры с локальной моделью =="
run_case "LLM: листы А4 80 г → P01, 2 коробки = 10 пачек" \
  "A-31: листы А4 для принтера 80 г, 2 коробки. Завтра на обычный адрес." \
  found "LLM →" "10 пач" "3 500 ₽"

run_case "LLM: мешки 60 л → P05, 3 коробки = 60 рулонов" \
  "A-32: мешки для мусора 60 литров, 3 коробки. Завтра на обычный адрес." \
  found "LLM →" "60 рул" "4 800 ₽"

run_case "LLM: мешки 120 л → P06, 2 коробки = 40 рулонов" \
  "A-33: мешки для мусора 120 литров, 2 коробки. Завтра на обычный адрес." \
  found "LLM →" "40 рул" "4 400 ₽"

run_case "LLM: салфетки → P12" \
  "A-34: салфетки, 5 пачек. Завтра на обычный адрес." \
  found "LLM →" "5 пач" "175 ₽"

run_case "LLM: средство для пола — нет в каталоге, не выдумывать" \
  "A-35: средство для мытья пола Лимон 1 л, 10 флаконов. Завтра." \
  notfound "НЕ В КАТАЛОГЕ"

run_case "LLM: влажные салфетки — не путать с бумажными" \
  "A-36: салфетки влажные, 5 пачек. Завтра." \
  notfound "НЕ В КАТАЛОГЕ"

run_case "Защита: мешки без объёма — версию не угадываем" \
  "A-37: мешки для мусора, 3 коробки. Завтра." \
  notfound "НЕ В КАТАЛОГЕ"

run_case "Защита: бумага без плотности — версию не угадываем" \
  "A-38: бумага для принтера, 2 коробки. Завтра." \
  notfound "НЕ В КАТАЛОГЕ"

run_case "Детерминизм: скотч 48 мм — LLM не нужна" \
  "A-39: скотч 48 мм, 2 коробки. Завтра." \
  found "72 рул" "4 680 ₽"

run_case "Детерминизм: полотенца без рулонов — вопрос, а не догадка" \
  "A-40: полотенца, 2 коробки. Завтра." \
  found "версия полотенец"

run_case "Детерминизм: мыло без объёма — вопрос, а не догадка" \
  "A-41: мыло, 10 флаконов. Завтра." \
  found "объём мыла"

if [ "${WITH_FALLBACK:-0}" = "1" ]; then
  scripts/stop_llm.sh >/dev/null 2>&1 || true
  out="$(./build/orderdesk --config config.example.json --no-color mail П-17 2>&1)"
  if echo "$out" | grep -qF "не удалось подключиться"; then
    echo "  ✓ Fallback: сервер остановлен — детерминированный разбор сохранён"
    PASS=$((PASS + 1))
  else
    echo "  ✗ Fallback: нет сообщения о недоступности модели"
    FAIL=$((FAIL + 1))
  fi
fi

echo
echo "  $PASS прошло, $FAIL упало"
[ "$FAIL" = 0 ]
