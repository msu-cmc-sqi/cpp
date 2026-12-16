#!/usr/bin/env bash
# Скачивает закреплённый llama.cpp и GGUF-модель. Модели и .tools/ в Git не
# попадают (см. .gitignore). Интернет нужен только на этом шаге.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
mkdir -p .tools models

LLAMA_TAG="b13098"
LLAMA_ARCHIVE="llama-${LLAMA_TAG}-bin-ubuntu-x64.tar.gz"
LLAMA_URL="https://github.com/ggml-org/llama.cpp/releases/download/${LLAMA_TAG}/${LLAMA_ARCHIVE}"
LLAMA_SHA256="6e9891c4d3af850a1f879aae301e2cc0c45f30d5da2efae9551788cfe2e627e8"
LLAMA_DIR=".tools/llama-${LLAMA_TAG}"

MODEL="${MODEL:-qwen2.5-1.5b-instruct-q4_k_m.gguf}"
case "$MODEL" in
  qwen2.5-3b-instruct-q4_k_m.gguf)
    MODEL_URL="https://huggingface.co/Qwen/Qwen2.5-3B-Instruct-GGUF/resolve/7dabda4d13d513e3e842b20f0d435c732f172cbe/qwen2.5-3b-instruct-q4_k_m.gguf?download=true"
    MODEL_SHA256="626b4a6678b86442240e33df819e00132d3ba7dddfe1cdc4fbb18e0a9615c62d" ;;
  qwen2.5-1.5b-instruct-q4_k_m.gguf)
    MODEL_URL="https://huggingface.co/Qwen/Qwen2.5-1.5B-Instruct-GGUF/resolve/91cad51170dc346986eccefdc2dd33a9da36ead9/qwen2.5-1.5b-instruct-q4_k_m.gguf?download=true"
    MODEL_SHA256="6a1a2eb6d15622bf3c96857206351ba97e1af16c30d7a74ee38970e434e9407e" ;;
  *) echo "Неизвестная модель: $MODEL (поддерживаются 1.5b и 3b Q4_K_M)" >&2; exit 2 ;;
esac

if [ ! -x "$LLAMA_DIR/llama-server" ]; then
  echo "== llama.cpp ${LLAMA_TAG} =="
  curl -fL --retry 3 -o ".tools/${LLAMA_ARCHIVE}" "$LLAMA_URL"
  echo "${LLAMA_SHA256}  .tools/${LLAMA_ARCHIVE}" | sha256sum -c -
  tar -xzf ".tools/${LLAMA_ARCHIVE}" -C .tools
  rm -f ".tools/${LLAMA_ARCHIVE}"
else
  echo "llama.cpp уже установлен: $LLAMA_DIR"
fi

if [ ! -f "models/${MODEL}" ]; then
  echo "== модель ${MODEL} (~2 ГБ) =="
  curl -fL --retry 3 -o "models/${MODEL}.part" "$MODEL_URL"
  echo "${MODEL_SHA256}  models/${MODEL}.part" | sha256sum -c -
  mv "models/${MODEL}.part" "models/${MODEL}"
else
  echo "модель уже скачана: models/${MODEL}"
fi

echo
echo "готово:"
echo "  $LLAMA_DIR/llama-server"
echo "  models/${MODEL}"
echo "дальше: scripts/start_llm.sh"
