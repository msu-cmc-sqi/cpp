#!/bin/sh
set -eu

deps=${1:-build/deps}
mkdir -p "$deps"
cd "$deps"
deps=$(pwd -P)

fetch() {
    archive=$1
    url=$2
    checksum=$3
    if [ ! -f "$archive" ]; then
        curl -fL --retry 2 -o "$archive.part" "$url"
        printf '%s  %s\n' "$checksum" "$archive.part" | shasum -a 256 -c
        mv "$archive.part" "$archive"
    else
        printf '%s  %s\n' "$checksum" "$archive" | shasum -a 256 -c
    fi
}

llama_revision=1579b02545274244eb159d204218d8dfab37baf0
fetch cmake.tar.gz \
    https://github.com/Kitware/CMake/releases/download/v4.2.3/cmake-4.2.3-macos-universal.tar.gz \
    c2302d3e9c48daabee5ea7c4db4b2b93b989bcc89dae8b760880e00120641b5b
fetch json.tar.gz \
    https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0 \
    4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187
fetch llama.tar.gz \
    "https://codeload.github.com/ggml-org/llama.cpp/tar.gz/$llama_revision" \
    4dbb399c78926173db017bf6305c2293193d6701def327ecb886790ec8016862

unpack() {
    archive=$1
    directory=$2
    if [ ! -d "$directory" ]; then
        staging=$(mktemp -d "$deps/unpack.XXXXXX")
        tar -xzf "$archive" -C "$staging"
        mv "$staging/$directory" "$directory"
        rmdir "$staging"
    fi
}

unpack cmake.tar.gz cmake-4.2.3-macos-universal
unpack json.tar.gz json-3.12.0
unpack llama.tar.gz "llama.cpp-$llama_revision"

cmake_bin="$deps/cmake-4.2.3-macos-universal/CMake.app/Contents/bin/cmake"
"$cmake_bin" -S json-3.12.0 -B json-build \
    -DJSON_BuildTests=OFF -DCMAKE_INSTALL_PREFIX="$deps/prefix"
"$cmake_bin" --install json-build
"$cmake_bin" -S "llama.cpp-$llama_revision" -B llama-build -DCMAKE_BUILD_TYPE=Release \
    -DGGML_METAL=OFF -DGGML_OPENMP=OFF -DLLAMA_OPENSSL=OFF -DLLAMA_BUILD_UI=OFF \
    -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_APP=OFF \
    -DBUILD_SHARED_LIBS=OFF -DLLAMA_BUILD_IS_DEV=OFF -DLLAMA_BUILD_COMMIT="$llama_revision"
"$cmake_bin" --build llama-build --target llama-server --parallel 6
