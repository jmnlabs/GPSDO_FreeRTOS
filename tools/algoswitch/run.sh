#!/usr/bin/env bash
# run.sh — does changing the algorithm actually restart the incoming loop?
#
# WHY THIS EXISTS
# ---------------
# hostcheck.sh proves every configuration COMPILES. It cannot prove that a loop
# switched to at 14:32 starts from a defined state, because that is behaviour,
# not linkage — and the bug it was written for was exactly that: switching from
# algorithm 11 in LOCK to algorithm 12 left algorithm 12 holding a flag
# (s_mla_returning) set by a correction ten minutes earlier, which suppresses
# both of its correction paths, and an accumulator hierarchy full of phase
# samples from before the switch.
#
# So this builds gpsdo_algorithms.cpp for the PC TWICE — once as it is, once
# with algo_take_restart() forced to false, which is the code as it was before
# the restart hook — links each against a simulated board, and runs the same
# switch sequence through both. The difference between the two columns IS the
# fix.
#
# The plant is the board the logs came from: 319.5 uHz per PWM LSB (measured),
# the LTIC detector at 1252 ns/V centred on 1.85 V (LNV/LTO), LPOL -1. It is
# deliberately crude — no thermal drift, no flicker floor, white phase noise
# only — because what is under test is a state machine, not a noise budget.
#
# Usage:  tools/algoswitch/run.sh [path-to-sketch-dir]
# Exit 0 = both builds ran. Read the two columns; they are the answer.

set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# WHERE THE SOURCES ARE, without hardcoding a level count.
#
# Walks up from this script looking for the directory that actually holds
# GPSDO_FreeRTOS.ino. That way the tools work whether tools/ sits INSIDE the
# sketch folder (the layout up to v1.07) or beside it at the repository root
# (the layout after it) — which matters most while a tree is being migrated
# from one to the other. An explicit path as $1 still wins.
gpsdo_find_tree() {
    local d="$1"
    for _ in 1 2 3 4 5; do
        [ -f "$d/GPSDO_FreeRTOS.ino" ] && { (cd "$d" && pwd); return 0; }
        [ -f "$d/GPSDO_FreeRTOS/GPSDO_FreeRTOS.ino" ] && { (cd "$d/GPSDO_FreeRTOS" && pwd); return 0; }
        d="$d/.."
    done
    echo "no GPSDO_FreeRTOS.ino found above $1" >&2
    return 1
}
TREE="${1:-$(gpsdo_find_tree "$HERE")}" || exit 1
TREE="$(cd "$TREE" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -fpermissive -w -DSIM_FSIGN=(+1.0) -DSIM_PSIGN=(-1.0)"

# The stubs hostcheck already carries, plus one change: xEventGroupSetBits has
# to be observable, because arming the picDIV is a bit set on an event group and
# "did it arm?" is one of the questions being asked.
cp -r "$HERE/../hostcheck/stub" "$WORK/stub"
python3 - "$WORK/stub/FreeRTOS.h" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t){return 0;}"
new = ("extern unsigned long g_sim_evt;\n"
       "static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t b)"
       "{ g_sim_evt |= (unsigned long)b; return 0;}")
assert old in s, "stub FreeRTOS.h changed shape - update run.sh"
open(p, 'w').write(s.replace(old, new))
PY

cp -r "$TREE" "$WORK/new"
cp -r "$TREE" "$WORK/old"
python3 - "$WORK/old/gpsdo_algorithms.cpp" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "static bool algo_take_restart(void)\n{\n    if (!s_algo_restart) return false;"
new = ("static bool algo_take_restart(void)\n{\n"
       "    if (1) return false;   /* SIM: the code before the restart hook */\n"
       "    if (!s_algo_restart) return false;")
assert s.count(old) == 1, "algo_take_restart() changed shape - update run.sh"
open(p, 'w').write(s.replace(old, new))
PY

fail=0
for V in new old; do
  ( cd "$WORK/$V" && $CXX $FLAGS -I. -I"$WORK/stub" -c gpsdo_algorithms.cpp -o "$WORK/algo_$V.o" ) \
    || { echo "algoswitch: $V build failed"; fail=1; continue; }
  $CXX $FLAGS -I"$WORK/$V" -I"$WORK/stub" -c "$HERE/switchsim.cpp" -o "$WORK/drv_$V.o" \
    || { echo "algoswitch: $V driver build failed"; fail=1; continue; }
  $CXX "$WORK/drv_$V.o" "$WORK/algo_$V.o" -o "$WORK/sim_$V" \
    || { echo "algoswitch: $V link failed"; fail=1; continue; }
done
[ "$fail" = 0 ] || exit 1

echo "=========== BEFORE (algo_take_restart() forced false) ==========="
"$WORK/sim_old"
echo
echo "=========== AFTER (the tree as it stands) ======================="
"$WORK/sim_new"
