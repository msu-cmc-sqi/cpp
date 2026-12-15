#!/bin/sh
set -eu

model_file=${1:-models/Qwen3-4B-Instruct-2507-Q4_K_M.gguf}
port=${2:-8080}
if [ ! -r "$model_file" ]; then
    printf 'Файл модели недоступен: %s\n' "$model_file" >&2
    exit 1
fi

exec llama-server -m "$model_file" --alias minutes-model --host 127.0.0.1 \
    --port "$port" -ngl 0 -c 4096 -t 4
