#!/usr/bin/env bash
# run.sh — replay a measured board through a control loop, before and after.
#
# WHY THIS EXISTS
# ---------------
# hostcheck proves the tree compiles. algoswitch proves a loop restarts from a
# defined state. Neither can answer the only question that matters on the bench:
# does the loop actually HOLD THE PHASE on this oscillator, against the drift it
# really saw?
#
# So this replays a plant reconstructed from a log — see loopsim.cpp for how the
# oscillator's required control is recovered from the applied PWM and the phase
# the detector reported — and runs the real algorithm code against it. Twice:
# once as the tree stands, once with the 26.08 fixes reverted, so the difference
# between the two columns is the change and nothing else.
#
# It is also how a proposed change gets REJECTED. The first attempt at the 26.08
# fix replaced the zero-crossing give-up window with an adaptive one; it looked
# unanswerable on paper and measured worse on the longer plant, so it is not in
# the tree. See the give-up comment in gpsdo_algorithms.cpp.
#
# The plant file is "pwm_req,qerr", one row per second. tools/loopsim/plant/
# carries the ones extracted from the logs; making a new one is a dozen lines of
# python against a capture (again, see loopsim.cpp).
#
# Usage:  tools/loopsim/run.sh <plant.csv> [algo] [MG values...]
#   e.g.  tools/loopsim/run.sh tools/loopsim/plant/20260826_algo12.csv 12 0 2.130 31.3
#
# Reported per configuration: mean and worst phase sd over five noise seeds.
# Five because one seed is an anecdote — the under-gained cases are chaotic and
# a single run of them says nothing.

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
TREE="${GPSDO_TREE:-$(gpsdo_find_tree "$HERE")}" || exit 1
TREE="$(cd "$TREE" && pwd)"
PLANT="${1:?usage: run.sh <plant.csv> [algo] [MG...]}"
PLANT="$(cd "$(dirname "$PLANT")" && pwd)/$(basename "$PLANT")"
ALGO="${2:-12}"
shift 2 2>/dev/null || shift $#
MGS=("$@"); [ ${#MGS[@]} -gt 0 ] || MGS=(0)

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -fpermissive -w"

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
# The two 26.08 changes, reverted by anchoring on code rather than comments.
subs = [
    # only a limit correction armed the zero-crossing test
    ("    s_mla_zc_armed  = true;",          "    s_mla_zc_armed  = from_limit;"),
    # the limit table followed the gain, so typing MG swapped it silently
    ("    return MLACC_THR_SIGMA;\n}",
     "    return (g_mlacc_gain <= 0.0f) ? MLACC_THR_SIGMA : MLACC_THR_STORED;\n}"),
]
for a, b in subs:
    assert s.count(a) == 1, "anchor moved, update run.sh: " + a.strip()[:48]
    s = s.replace(a, b)
open(p, 'w').write(s)
PY

for V in new old; do
  ( cd "$WORK/$V" && $CXX $FLAGS -I. -I"$WORK/stub" -c gpsdo_algorithms.cpp -o "$WORK/a_$V.o" ) || exit 1
  $CXX $FLAGS -I"$WORK/$V" -I"$WORK/stub" -c "$HERE/loopsim.cpp" -o "$WORK/d_$V.o" || exit 1
  $CXX "$WORK/d_$V.o" "$WORK/a_$V.o" -o "$WORK/sim_$V" || exit 1
done

# THE PHASE SD, ANCHORED ON "mean". The report line has carried a second
# "sd" since the tracking statistics were added ("track sd 0.71 LSB"), and a
# greedy '.*sd' took that one: this table printed the tracking sd in LSB under
# a heading that says phase sd in ns, and nothing looked wrong because both are
# small positive numbers. Anchoring on the field before it reproduces the
# README's table again (algo-12 window, MG 0: 3.70 / 2.93 ns against 3.57 /
# 2.95 there, the tree having moved since).
score() {                      # $1 = binary, $2 = MG
  local tot=0 worst=0 v
  for s in 1 2 3 4 5; do
    v=$(LOOPSIM_MG="$2" LOOPSIM_SKIP=0 "$1" "$PLANT" "$ALGO" 2.45 "$s" | head -1 \
        | sed -E 's/.*mean +[-+0-9.]+ +sd +([0-9.]+).*/\1/')
    tot=$(python3 -c "print($tot+$v)")
    worst=$(python3 -c "print(max($worst,$v))")
  done
  python3 -c "print('%6.2f   %6.2f' % ($tot/5, $worst))"
}

echo "plant: $PLANT   algorithm $ALGO   phase sd over 5 noise seeds [ns]"
printf "  %-10s  %-17s  %-17s\n" "" "BEFORE (mean/worst)" "AFTER (mean/worst)"
for mg in "${MGS[@]}"; do
  printf "  MG=%-8s %s   %s\n" "$mg" "$(score "$WORK/sim_old" "$mg")" "$(score "$WORK/sim_new" "$mg")"
done
if [ "$ALGO" = 12 ]; then
  echo
  printf "  algorithm 11 on the same plant, for reference: "
  t=0; for s in 1 2 3 4 5; do
    v=$(LOOPSIM_SKIP=0 "$WORK/sim_new" "$PLANT" 11 2.45 $s | head -1 | sed -E 's/.*mean +[-+0-9.]+ +sd +([0-9.]+).*/\1/')
    t=$(python3 -c "print($t+$v)"); done
  python3 -c "print('%.2f ns' % ($t/5))"
fi
