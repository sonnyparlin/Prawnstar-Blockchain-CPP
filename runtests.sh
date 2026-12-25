#!/usr/bin/env sh
set -eu
cd "$(dirname "$0")"
cmake --preset dev
cmake --build --preset dev --parallel 2
ctest --preset dev
