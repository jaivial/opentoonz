#!/bin/sh
# Runs every test headless (no X display, QT_QPA_PLATFORM=offscreen).
HERE=$(cd "$(dirname "$0")" && pwd)
export TOONZROOT=${TOONZROOT:-$HERE/../runtime/stuff}
TS=${TOONZSCRIPT:-$HERE/../toonz/build/bin/toonzscript}
PY=${QA_PYTHON:-$HOME/ratchef/.venv/bin/python}
unset DISPLAY WAYLAND_DISPLAY
mkdir -p "$HERE/out"
fail=0
for t in test_palette test_vector test_animation test_svg; do
  if "$TS" "$HERE/$t.js" > "$HERE/out/$t.log" 2>&1; then echo "PASS $t"
  else echo "FAIL $t"; tail -5 "$HERE/out/$t.log"; fail=1; fi
done
if [ -f "$HOME/ratchef/out3/it3.svg" ]; then
  rsvg-convert -b white "$HOME/ratchef/out3/it3.svg" -o "$HERE/out/svg_ref.png" 2>/dev/null &&
  if "$PY" "$HERE/compare.py" "$HERE/out/svg.0001.png" "$HERE/out/svg_ref.png" \
       --max-mae 10 --min-f1 0.9; then echo "PASS svg_vs_rsvg"; else echo "FAIL svg_vs_rsvg"; fail=1; fi
fi
if sh "$HERE/qa_tracer.sh" > "$HERE/out/qa_tracer.log" 2>&1; then
  echo "PASS qa_tracer $(tail -1 "$HERE/out/qa_tracer.log")"
else echo "FAIL qa_tracer"; tail -5 "$HERE/out/qa_tracer.log"; fail=1; fi
exit $fail
