#!/bin/bash
set -eu
bash scripts/deps.sh
cd build
curl -fLsS --retry 3 https://github.com/ggml-org/llama.cpp/releases/download/b11785/llama-b11785-bin-ubuntu-x64.tar.gz -o server.tar.gz
tar xzf server.tar.gz
file=qwen2.5-0.5b-instruct-q4_k_m.gguf
if [ ! -f "$file" ]; then
    curl -fLsS --retry 4 -C - "https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/9217f5db79a29953eb74d5343926648285ec7e67/$file" -o "$file.part"
    echo "74a4da8c9fdbcd15bd1f6d01d621410d31c6fc00986f5eb687824e7b93d7a9db  $file.part" | sha256sum -c -
    mv "$file.part" "$file"
fi
echo "74a4da8c9fdbcd15bd1f6d01d621410d31c6fc00986f5eb687824e7b93d7a9db  $file" | sha256sum -c -
