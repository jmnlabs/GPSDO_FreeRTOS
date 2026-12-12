#!/usr/bin/env bash
# run.sh - build the harness around the firmware's own ltic_fit(), ltic_bend_track() and
# ltic_bend_follow() and run the model.
#   tools/lticsim/run.sh [tau_us ...]     (default: 27000 5000 100000)
# Builds in a temporary directory; nothing is written into the tree.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SK="$HERE/../../GPSDO_FreeRTOS"
[ -f "$SK/gpsdo_tasks.cpp" ] || SK="$HERE/../.."
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
N=$(sed -n 's/^ *#define LTIC_EDGE_N *\([0-9]*\).*/\1/p' "$SK/gpsdo_config.h" | head -1)
N0=$(sed -n 's/^ *#define LTIC_OVERSAMPLE *\([0-9]*\).*/\1/p' "$SK/gpsdo_config.h" | head -1)
D=$(sed -n 's/^#define LTIC_FIT_DROPS *\([0-9]*\).*/\1/p' "$SK/gpsdo_tasks.cpp" | head -1)
[ -n "$N" ] && [ -n "$N0" ] || { echo "LTIC_EDGE_N / LTIC_OVERSAMPLE not found in gpsdo_config.h"; exit 2; }
[ -n "$D" ] || { echo "LTIC_FIT_DROPS not found in gpsdo_tasks.cpp"; exit 2; }
python3 - "$SK/gpsdo_tasks.cpp" "$WORK/fit.inc" "$SK/gpsdo_state.h" <<'PY'
import re, sys
s = open(sys.argv[1], encoding='utf-8').read()
defs = re.findall(r'^#define LTIC_(?:FIT|BEND)_\w+.*$', s, re.M)
defs += re.findall(r'^ *#define LTIC_WHY_\w+.*$', open(sys.argv[3], encoding='utf-8').read(), re.M)
assert defs, 'the LTIC_FIT_/LTIC_BEND_ defines not found in ' + sys.argv[1]
parts = []
for name, pat in (('ltic_fmedian()', r'^static float ltic_fmedian\(.*?^\}\n'),
                  ('ltic_third()', r'^static int ltic_third\(.*?^\}\n'),
                  ('ltic_fit()', r'^static bool (?:__attribute__\(\(noinline\)\) )?ltic_fit\(.*?^\}\n'),
                  ('ltic_bend_track()', r'^static float ltic_bend_track\(.*?^\}\n'),
                  ('ltic_bend_follow()', r'^typedef struct \{[^}]*\} ltic_bend_win_t;\n'
                                         r'static float ltic_bend_follow\(.*?^\}\n')):
    m = re.search(pat, s, re.M | re.S)
    assert m, name + ' not found in ' + sys.argv[1]
    parts.append(m.group(0))
open(sys.argv[2], 'w').write('\n'.join(defs) + '\n' + '\n'.join(parts))
PY
g++ -O2 -std=gnu++17 -DLTIC_EDGE_N="$N" -I"$WORK" -o "$WORK/harness" "$HERE/harness.cpp"
st=0
for t in ${@:-27000 5000 100000}; do
  LTICSIM_HARNESS="$WORK/harness" LTICSIM_N="$N" LTICSIM_N0="$N0" LTICSIM_DROPS="$D" python3 "$HERE/model.py" "$t" || st=1
done
exit $st
