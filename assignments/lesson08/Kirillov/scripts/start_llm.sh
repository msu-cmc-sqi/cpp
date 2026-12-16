#!/usr/bin/env bash
# Запускает локальный llama-server на CPU. Порт по умолчанию 8080.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

HOST="${LLM_HOST:-127.0.0.1}"
PORT="${LLM_PORT:-8080}"
THREADS="${LLM_THREADS:-4}"
CTX="${LLM_CTX:-2048}"
MODEL="${LLM_MODEL_FILE:-models/qwen2.5-1.5b-instruct-q4_k_m.gguf}"
SERVER=".tools/llama-b13098/llama-server"
LOG=".llm-server.log"
PIDFILE=".llm-server.pid"

if curl -sf "http://${HOST}:${PORT}/health" >/dev/null 2>&1; then
  echo "llama-server уже отвечает на http://${HOST}:${PORT}"
  exit 0
fi

[ -x "$SERVER" ] || { echo "Нет $SERVER. Сначала: scripts/setup_model.sh" >&2; exit 2; }
[ -f "$MODEL" ] || { echo "Нет модели $MODEL. Сначала: scripts/setup_model.sh" >&2; exit 2; }

nohup "$SERVER" \
  -m "$MODEL" \
  --host "$HOST" --port "$PORT" \
  -c "$CTX" -t "$THREADS" -np 1 \
  --no-webui >"$LOG" 2>&1 &
echo $! >"$PIDFILE"

for _ in $(seq 1 60); do
  sleep 1
  if curl -sf "http://${HOST}:${PORT}/health" >/dev/null 2>&1; then
    echo "llama-server запущен: pid $(cat "$PIDFILE"), http://${HOST}:${PORT}"
    echo "модель: $MODEL, потоков: $THREADS, контекст: $CTX"
    echo "лог: $LOG"
    exit 0
  fi
done

echo "llama-server не поднялся за 60 с. Хвост лога:" >&2
tr -d '\000' <"$LOG" | tail -30 >&2
exit 1
