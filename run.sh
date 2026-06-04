#!/usr/bin/env bash
# Build (if needed) and run papero locally.
set -euo pipefail
cd "$(dirname "$0")"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j"$(nproc)"

export PORT="${PORT:-8080}"
export PAPERO_DB="${PAPERO_DB:-papero_data}"
echo "→ http://localhost:${PORT}"
exec ./build/papero
