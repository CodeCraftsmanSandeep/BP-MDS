#!/usr/bin/env bash
# Wrapper: refuse modal run if credits < $20 or billed_cost > 0.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# shellcheck disable=SC1091
source "$ROOT/.venv-modal/bin/activate"
modal profile activate aquin >/dev/null
python3 "$ROOT/modal_exp/credit_guard.py" --require --stop
exec modal "$@"
