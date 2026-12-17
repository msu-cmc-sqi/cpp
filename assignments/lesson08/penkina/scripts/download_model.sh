#!/usr/bin/env bash
set -e

mkdir -p models bin

BASE="https://huggingface.co"
PATH_PART="Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/main/qwen2.5-0.5b-instruct-q4_k_m.gguf"
MODEL_FILE="models/qwen2.5-0.5b-instruct-q4_k_m.gguf"

echo "Скачивание / докачка модели Qwen2.5-0.5B-Instruct (Q4_K_M, ~468 МБ)..."
curl -L -C - --fail -o "$MODEL_FILE" "${BASE}/${PATH_PART}"

echo "Готово!"
