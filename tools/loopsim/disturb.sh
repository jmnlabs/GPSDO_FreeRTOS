#!/usr/bin/env bash
# disturb.sh — algorithm 12 on a loop that has settled, then knocked.
#
# WHY THIS EXISTS
# ---------------
# run.sh replays a quiet night and coldstart.sh a start from far out; neither
# asks what happens when something knocks a loop that has settled - a detector
# glitch, a divider slip, an oscillator that changes its mind. Build 78 took
# Zsolt Zsiros's fix for algorithm 12's TIM2 trim (pull request #3), which
# trimmed the frequency from a 100 s count that still held the seconds before
# the loop's own last step, and this is the table that showed what that cost:
# on build 77's code a 500 ns jump could take hours and dozens of picDIV arms
# to settle again, on build 78's well under a minute.
#
# The counter is modelled as it counts (LOOPSIM_CNT=1). With the default
# rounding it reads zero below half a hertz, so the trim, gated at 0.03 Hz,
# never fires - which is why run.sh's tables never saw any of this. And the
# loop starts when the board starts it (LOOPSIM_FULL100=1).
#
# Usage:  tools/loopsim/disturb.sh [other-sketch-dir]
#   With a second tree it prints both, that one first (e.g. the previous build).
#   LOOPSIM_MM=0 asks the same of the original correction path, LOOPSIM_CT=<f>
#   of a CT that is off by a factor.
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
PLANT="$HERE/plant/20260927_algo12_mf3_night.csv"
T0=20000                                    # the knock, well after the loop has settled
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
assert old in s, "stub FreeRTOS.h changed shape - update disturb.sh"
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
N=$(($(wc -l < "$PLANT") - 1))

table() {                                   # $1 = binary, $2 = label
  echo "$2  (algorithm 12, knocked at t = $T0 s)"
  printf "  %-11s %-28s %-12s %s\n" "knock" "settled again after [s], 3 seeds" "picDIV arms" "phase sd [ns]"
  local bad=0
  for k in none JUMP:-1000 JUMP:-500 JUMP:+500 JUMP:+1000 FSTEP:-400 FSTEP:-150 FSTEP:+150 FSTEP:+400; do
    local st="" ar="" sd="" e=()
    case $k in
      JUMP:*)  e=("LOOPSIM_JUMP=$T0:${k#JUMP:}") ;;
      FSTEP:*) e=("LOOPSIM_FSTEP=$T0:${k#FSTEP:}") ;;
    esac
    for s in 1 2 3; do
      local line t a v
      line="$(env ${e[@]+"${e[@]}"} "$1" "$PLANT" 12 2.45 $s | head -1)"
      t="$(sed -E 's/.*settled after ([0-9]+) s.*/\1/' <<<"$line")"
      a="$(sed -E 's/.*picDIV arms ([0-9]+).*/\1/;t;s/.*/0/' <<<"$line")"
      v="$(sed -E 's/.*mean +[-+0-9.]+ +sd +([0-9.]+).*/\1/' <<<"$line")"
      if [ "$k" != none ]; then
        t=$(( t > T0 ? t - T0 : 0 ))
        # Settled again means: in the band for the last ten minutes at least.
        if [ "$t" -ge $((N - T0 - 600)) ]; then t="never"; bad=1; fi
      fi
      st="$st $t"; ar="$ar $a"; sd="$sd $v"
    done
    printf "  %-11s %-28s %-12s %s\n" "$k" "$st" "$ar" "$sd"
  done
  return $bad
}
rc=0
if [ -n "$OTHER" ]; then table "$WORK/sim_other" "$OTHER"; echo; fi
table "$WORK/sim_tree" "$TREE" || rc=1
echo
[ $rc -eq 0 ] && echo "disturb: every knocked loop settled again" || echo "disturb: NOT every knocked loop settled again"
exit $rc
