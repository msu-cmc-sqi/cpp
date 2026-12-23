#!/usr/bin/env bash
set -euo pipefail

DEST_DIR="${1:-models}"
mkdir -p "$DEST_DIR"

MODEL_FILE="$DEST_DIR/qwen2.5-1.5b-instruct-q4_k_m.gguf"
HF_URL="https://huggingface.co""/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/main/qwen2.5-1.5b-instruct-q4_k_m.gguf"

echo "Скачивание Qwen2.5-1.5B-Instruct (Q4_K_M, ~1.04 ГБ) в $MODEL_FILE ..."
curl -4 -L -C - -o "$MODEL_FILE" "$HF_URL"
echo "Готово: $MODEL_FILE"
