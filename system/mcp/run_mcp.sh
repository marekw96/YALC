#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PYTHON_BIN="${SCRIPT_DIR}/.venv/bin/python"

if [[ ! -x "${PYTHON_BIN}" ]]; then
    echo "Missing MCP venv python: ${PYTHON_BIN}. Create it per docs/mcp.md." >&2
    exit 1
fi

exec "${PYTHON_BIN}" "${SCRIPT_DIR}/yalc_mcp.py" "$@"
