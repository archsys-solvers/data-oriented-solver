#!/usr/bin/env bash
# Sync assets, build or serve the Zensical documentation site locally.
#   bash tools/docs/serve.sh          sync assets and serve at http://127.0.0.1:8000/data-oriented-solver/
#   bash tools/docs/serve.sh check    sync assets, validate JS, build site, and check all internal links
set -euo pipefail
cd "$(dirname "$0")/../.."

PYTHON_BIN="${DOCS_PYTHON:-.venv/bin/python}"
ZENSICAL_BIN="${DOCS_ZENSICAL:-.venv/bin/zensical}"

if [[ ! -x "$ZENSICAL_BIN" ]]; then
  python3 -m venv .venv
  .venv/bin/pip install -q -r requirements-docs.txt
  PYTHON_BIN=".venv/bin/python"
  ZENSICAL_BIN=".venv/bin/zensical"
fi

echo "==> Syncing documentation assets"
"$PYTHON_BIN" tools/docs/sync_assets.py

if [[ "${1:-}" == "check" ]]; then
  if command -v node >/dev/null 2>&1; then
    echo "==> Checking JavaScript syntax"
    node --check docs/javascripts/solver-ui.js
    node --check docs/javascripts/mathjax.js
    echo "OK: JavaScript syntax valid."
  fi

  echo "==> Building Zensical site and verifying internal links"
  "$ZENSICAL_BIN" build
  "$PYTHON_BIN" tools/docs/check_links.py
  rm -rf site
  echo "ALL CHECKS PASSED."
else
  "$ZENSICAL_BIN" serve
fi
