#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

RUN_TESTS=0
REBUILD=0
PASS_ARGS=()

for arg in "$@"; do
  case "$arg" in
    --test)
      RUN_TESTS=1
      ;;
    --rebuild)
      REBUILD=1
      ;;
    --help|-h)
      echo "CloudFlow launcher"
      echo ""
      echo "Usage: ./run.sh [--demo] [--port <port>] [--host <host>] [--test] [--rebuild]"
      echo ""
      echo "  --demo      Preload a multi-stage demo scenario on startup"
      echo "  --port      TCP port for the HTTP server (default 8080)"
      echo "  --host      Interface to bind (default 127.0.0.1)"
      echo "  --test      Build and run the C++ core unit tests before starting"
      echo "  --rebuild   Clean and rebuild binaries from scratch"
      exit 0
      ;;
    *)
      PASS_ARGS+=("$arg")
      ;;
  esac
done

build_project() {
  if command -v cmake >/dev/null 2>&1; then
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j
  elif command -v make >/dev/null 2>&1; then
    make -j"$(nproc 2>/dev/null || echo 2)" all
  else
    echo "[error] Neither cmake nor make was found. Install g++ and make (or cmake)." >&2
    exit 1
  fi
}

if [[ "$REBUILD" -eq 1 ]]; then
  rm -rf build
fi

if [[ ! -x build/bin/cloudflow ]] || [[ "$RUN_TESTS" -eq 1 && ! -x build/bin/cloudflow_tests ]]; then
  echo "[build] compiling CloudFlow..."
  build_project
fi

if [[ "$RUN_TESTS" -eq 1 ]]; then
  echo "[test] running core unit tests..."
  ./build/bin/cloudflow_tests
fi

exec ./build/bin/cloudflow "${PASS_ARGS[@]}"
