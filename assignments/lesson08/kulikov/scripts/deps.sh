#!/bin/bash
set -eu
mkdir -p build/deps/nlohmann
cd build/deps
curl -fLsS --retry 3 https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.18.3/httplib.h -o httplib.h
curl -fLsS --retry 3 https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp -o nlohmann/json.hpp
sha256sum -c <<'HASH'
a0a0c13dc086663863dbe6730a19716f7d3744904b6205496e8301750814dbd5  httplib.h
9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6  nlohmann/json.hpp
HASH
