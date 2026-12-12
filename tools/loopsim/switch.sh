#!/usr/bin/env bash
# switch.sh - an algorithm switch in the middle of a night, on the board model.
#
# WHY THIS EXISTS
# ---------------
# Build 79 took the warm takeover from Zsolt Zsiros's fork: algorithm 13
# taking over from a LOCKED 11 or 12 seeds its filter from that loop's phase
# and 100 s frequency instead of starting wide open, and algorithm 12 taking
# over from a locked 11 or 13 keeps the divider instead of re-arming it once.
# tools/algoswitch says the restart happens; this says what it does to the
# phase. Each run settles the outgoing loop on the 29.09 night plant
# (LOOPSIM_CNT, _FULL100 as coldstart.sh) and switches at T0 = 20000 s with
# LOOPSIM_SWITCH; the report line gives the outgoing loop's verdict at that
# second, the worst |phase| and the largest DAC move in the ten minutes after,
# and the arms. Three seeds per switch.
#
# Usage:  tools/loopsim/switch.sh [other-sketch-dir]
#   With a second tree (say the previous build) both are run, that one first.
#   Exit 0 = the runs ran; the columns are the answer.

set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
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
TREE="$(gpsdo_find_tree "$HERE")" || exit 1
OTHER=""
[ $# -ge 1 ] && { OTHER="$(gpsdo_find_tree "$1")" || exit 1; }
PLANT="$HERE/plant/20260929_algo11_night.csv"
T0=20000
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -fpermissive -w -O2"
cp -r "$HERE/../hostcheck/stub" "$WORK/stub"
python3 - "$WORK/stub/FreeRTOS.h" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t){return 0;}"
new = ("extern unsigned long g_sim_evt;\n"
       "static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t b)"
       "{ g_sim_evt |= (unsigned long)b; return 0;}")
assert old in s, "stub FreeRTOS.h changed shape - update switch.sh"
open(p, 'w').write(s.replace(old, new))
PY
build() {                                   # $1 = sketch dir, $2 = tag
  ( cd "$1" && $CXX $FLAGS -I. -I"$WORK/stub" -c gpsdo_algorithms.cpp -o "$WORK/a_$2.o" ) || return 1
  $CXX $FLAGS -I"$1" -I"$WORK/stub" -c "$HERE/loopsim.cpp" -o "$WORK/d_$2.o" || return 1
  $CXX "$WORK/d_$2.o" "$WORK/a_$2.o" -o "$WORK/sim_$2"
}
build "$TREE" tree || exit 2
[ -n "$OTHER" ] && { build "$OTHER" other || exit 2; }

export LOOPSIM_CNT=1 LOOPSIM_FULL100=1 LOOPSIM_SKIP=0

table() {                                   # $1 = binary, $2 = label
  echo "$2  (switch at t = $T0 s)"
  printf "  %-9s %-5s %-34s %-30s %s\n" "switch" "seed" "outgoing loop / worst |phase| [ns]" "largest DAC move [LSB] / arms" "phase sd [ns]"
  for sw in 11:13 12:13 11:12 13:12; do
    for s in 1 2 3; do
      local line lk ph du ar sd
      line="$(LOOPSIM_SWITCH=$T0:${sw#*:} "$1" "$PLANT" "${sw%:*}" 2.45 $s | head -1)"
      lk="$(sed -E 's/.*from a ([a-z]+) loop.*/\1/' <<<"$line")"
      ph="$(sed -E 's/.*worst \|phase\| ([0-9.]+) ns.*/\1/' <<<"$line")"
      du="$(sed -E 's/.*DAC moved up to ([0-9.]+) LSB.*/\1/' <<<"$line")"
      ar="$(sed -E 's/.*LSB, arms ([0-9]+).*/\1/' <<<"$line")"
      sd="$(sed -E 's/.*mean +[-+0-9.]+ +sd +([0-9.]+).*/\1/' <<<"$line")"
      printf "  %-9s %-5s %-34s %-30s %s\n" "${sw/:/ -> }" "$s" "$lk / $ph" "$du / $ar" "$sd"
    done
  done
}
if [ -n "$OTHER" ]; then table "$WORK/sim_other" "$OTHER"; echo; fi
table "$WORK/sim_tree" "$TREE"
