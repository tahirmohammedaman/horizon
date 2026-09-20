#!/usr/bin/env bash
# Run the backend, and the frontend dev server alongside it.
#
#   scripts/serve.sh            # API on :8000, Vite on :5173
#   scripts/serve.sh --api-only # just the API, serving web/dist if it exists
#
# Unlike the engine, none of this needs the toolbox: Python and node are on
# the host, and the engine binary the API spawns was built in the container
# but runs fine outside it.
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

api_only=0
[[ "${1:-}" == "--api-only" ]] && api_only=1

cleanup() { jobs -p | xargs -r kill 2>/dev/null || true; }
trap cleanup EXIT INT TERM

(cd "$ROOT/server" && exec "$VENV/bin/python" -m uvicorn horizon_server.main:app --port "$PORT" --reload) &

if [[ $api_only -eq 0 ]]; then
    (cd "$ROOT/web" && HORIZON_API="http://127.0.0.1:$PORT" exec npm run dev) &
    echo "API      http://127.0.0.1:$PORT"
    echo "Frontend http://127.0.0.1:5173"
else
    echo "API      http://127.0.0.1:$PORT"
fi

wait
