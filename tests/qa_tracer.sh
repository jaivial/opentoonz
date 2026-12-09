#!/bin/sh
# Milestone 4c QA: trace it3_color.png with the C++ BezierTracer, save .pli +
# .tnz, render headless, compare the render with the input.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
TS=${TOONZSCRIPT:-$HERE/../toonz/build/bin/toonzscript}
PY=${QA_PYTHON:-$HOME/ratchef/.venv/bin/python}
SRC=${1:-$HOME/ratchef/out3/it3_color.png}
mkdir -p "$HERE/out"
"$TS" "$HERE/test_tracer.js" "$SRC" trace "${TRACE_OPTS:-{\}}"
"$PY" "$HERE/compare.py" "$HERE/out/trace.0001.png" "$SRC" \
  --json "$HERE/out/trace_metrics.json" --max-mae 15 --min-f1 0.85
