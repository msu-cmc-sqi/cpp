#!/usr/bin/env bash
# Останавливает llama-server, запущенный scripts/start_llm.sh.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
PIDFILE=".llm-server.pid"

if [ ! -f "$PIDFILE" ]; then
  echo "PID-файл не найден; возможно, сервер уже остановлен."
  exit 0
fi
PID="$(cat "$PIDFILE")"
if kill -0 "$PID" 2>/dev/null; then
  kill "$PID" 2>/dev/null || true
  for _ in $(seq 1 20); do
    kill -0 "$PID" 2>/dev/null || break
    sleep 0.2
  done
  kill -9 "$PID" 2>/dev/null || true
  echo "llama-server остановлен (pid $PID)"
else
  echo "Процесс $PID уже не работает"
fi
rm -f "$PIDFILE"
