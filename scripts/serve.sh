#!/usr/bin/env bash
# Run the backend API (the web/ front end it used to serve was retired, D56).
#
#   scripts/serve.sh            # API on :8000
#
# Unlike the engine, this doesn't need the toolbox: Python is on the host,
# and the engine binary the API spawns runs fine outside it.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VENV="${HORIZON_VENV:-$ROOT/.venv}"
PORT="${HORIZON_PORT:-8000}"

if [[ ! -x "$VENV/bin/python" ]]; then
    echo "no virtualenv at $VENV -- create one with:" >&2
    echo "  python3 -m venv $VENV && $VENV/bin/pip install -e '$ROOT/server[dev]'" >&2
    exit 1
fi

if [[ ! -x "$ROOT/build/Release/horizon" ]]; then
    echo "no engine at build/Release/horizon -- run scripts/build.sh first" >&2
    exit 1
fi

echo "API      http://127.0.0.1:$PORT"
cd "$ROOT/server" && exec "$VENV/bin/python" -m uvicorn horizon_server.main:app --port "$PORT" --reload
