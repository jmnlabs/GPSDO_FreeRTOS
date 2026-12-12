#!/usr/bin/env bash
# coldstart.sh — algorithm 13 pulling in from far out, on this board's numbers.
#
# WHY THIS EXISTS
# ---------------
# Build 64's first start (04.10) put algorithm 13 in charge of a board 1469 LSB
# (0.47 Hz) off its operating point with the picDIV not yet synced, and it swung
# the PWM rail to rail, 1 <-> 65535, for an hour and a half. run.sh and bench.py
# never asked that question: they start on frequency, on a 3000 ns band, with a
# counter that reads exactly zero below half a hertz. This asks it the way the
# board met it - railed detector (LOOPSIM_RAIL), the counter as it counts
# (LOOPSIM_CNT), the firmware's outlier gate (LOOPSIM_GATE), this board's LC/CT
# numbers and where its picDIV lands - at offsets either side, three noise seeds
# each, and fails if any run has not settled by the end.
#
# AND THE LOOP STARTS WHEN THE BOARD STARTS IT (LOOPSIM_FULL100, build 65 (o)).
# The control task calls the loop only once the 100 s average is full; the
# harness called it from the first second, when algorithm 13 still reads the
# frequency from a one-second EMA - and on that path it armed at ~14 s, before
# the EMA had caught up with a 0.47 Hz offset, a lucky early arm the board can
# never make. That is why the first version of this table said every start
# settles within 12 minutes up to 3000 LSB, and why the board's 07.10 start
# (1498 LSB off, 4 arms, the detector distrusted, no lock in 14 minutes) was
# not in it. With the gate the harness replays that start almost second for
# second (minimum PWM 38377 at 263 s against 38395 at 264, first arm 273 s
# against 273, 100 REJ by 400 s against 99, second arm 410 s against 409).
#
# Two landings, unless the shell sets one: 04.10's (-449 ns; -450 +/- 150) and
# 07.10's (-555 to -824 ns in five arms; -665 +/- 110).
#
# AND THEN THIS BOARD'S DIVIDER, RAMP AND READS (build 66). Both of build 65's
# starts of 07.10 began on frequency, from the operating point the live store
# had kept, and took 17 and 22 minutes to lock: the landings above are drawn at
# random, but a picDIV moves its edge only by whole steps of its own clock, so
# re-arming a synced divider lands it where it was; the detector is an RC ramp,
# steeper below the zero than LNV says; its reading is noisier towards the
# edges; and away from the zero a third of the seconds publish the last reading
# again. The third block switches all four on (LOOPSIM_RAMP 3.15 V,
# LOOPSIM_LANDQ 380:450 ns, LOOPSIM_EDGEN 12 ns, LOOPSIM_KEPT 0.35 - see
# loopsim.cpp) and build 65 no longer settles every start in it.
#
# Usage:  tools/loopsim/coldstart.sh [other-sketch-dir]
#   With a second tree it prints both, that one first (e.g. the previous build).
#   COLDSTART_ALGO=12 runs the same starts with algorithm 12 (build 78: how
#   much a start pays for PR #3's wait on the TIM2 trim).
#   Board numbers can be overridden from the shell: LOOPSIM_LNV, LOOPSIM_LZO,
#   LOOPSIM_LRN, LOOPSIM_KP7, LOOPSIM_ARMOFS, LOOPSIM_ARMSD.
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
assert old in s, "stub FreeRTOS.h changed shape - update coldstart.sh"
open(p, 'w').write(s.replace(old, new))
PY
build() {                                   # $1 = sketch dir, $2 = tag
  ( cd "$1" && $CXX $FLAGS -I. -I"$WORK/stub" -c gpsdo_algorithms.cpp -o "$WORK/a_$2.o" ) || return 1
  $CXX $FLAGS -I"$1" -I"$WORK/stub" -c "$HERE/loopsim.cpp" -o "$WORK/d_$2.o" || return 1
  $CXX "$WORK/d_$2.o" "$WORK/a_$2.o" -o "$WORK/sim_$2"
}
build "$TREE" tree || exit 2
[ -n "$OTHER" ] && { build "$OTHER" other || exit 2; }

# This board, 04.10: LC (LL) 1041.1 ns/V, zero 1.8843 V, range 1665 ns; CT Kp
# 1239.78; white detector noise ~1 ns.
export LOOPSIM_LNV="${LOOPSIM_LNV:-1041.1}" LOOPSIM_LZO="${LOOPSIM_LZO:-1.8843}"
export LOOPSIM_LRN="${LOOPSIM_LRN:-1665}" LOOPSIM_KP7="${LOOPSIM_KP7:-1239.78}"
export LOOPSIM_RAIL=1 LOOPSIM_CNT=1 LOOPSIM_GATE=1 LOOPSIM_FULL100=1 LOOPSIM_SKIP=0
if [ -n "${LOOPSIM_ARMOFS:-}" ] || [ -n "${LOOPSIM_ARMSD:-}" ]; then
  LANDINGS=("${LOOPSIM_ARMOFS:--450} ${LOOPSIM_ARMSD:-150} as set")
else
  LANDINGS=("-450 150 04.10" "-665 110 07.10" "board")
fi
N=$(($(wc -l < "$PLANT") - 1))
KEPT0="${LOOPSIM_KEPT0:-}"                   # the board block only, if the shell sets it

table() {                                   # $1 = binary, $2 = label
  if [ -n "${LOOPSIM_LANDQ:-}" ]; then
    echo "$2  (this board: ramp $LOOPSIM_RAMP V, landing steps $LOOPSIM_LANDQ ns, edge noise $LOOPSIM_EDGEN ns, kept $LOOPSIM_KEPT${LOOPSIM_KEPT0:+, $LOOPSIM_KEPT0 near zero})"
  else
    echo "$2  (arm landing $LOOPSIM_ARMOFS +/- $LOOPSIM_ARMSD ns)"
  fi
  printf "  %7s  %-26s %-14s %s\n" "F0 LSB" "settled after [s], 3 seeds" "picDIV arms" "f at the end [Hz]"
  local bad=0
  for f0 in 0 300 -300 800 -800 1469 -1469 3000 -3000 6000 -6000; do
    local st="" ar="" fe=""
    for s in 1 2 3; do
      local line
      line="$(LOOPSIM_F0=$f0 "$1" "$PLANT" "${COLDSTART_ALGO:-13}" 1.0 $s | head -1)"
      local t a f
      t="$(sed -E 's/.*settled after ([0-9]+) s.*/\1/' <<<"$line")"
      a="$(sed -E 's/.*picDIV arms ([0-9]+).*/\1/;t;s/.*/0/' <<<"$line")"
      f="$(sed -E 's/.*fend ([-+0-9.]+) Hz.*/\1/' <<<"$line")"
      # Settled means: in the band for the last hour at least, and on frequency.
      if [ "$t" -ge $((N - 3600)) ] || ! python3 -c "import sys; sys.exit(0 if abs($f) < 0.01 else 1)"; then
        t="never"; bad=1
      fi
      st="$st $t"; ar="$ar $a"; fe="$fe $f"
    done
    printf "  %+7d  %-26s %-14s %s\n" "$f0" "$st" "$ar" "$fe"
  done
  return $bad
}
rc=0
for land in "${LANDINGS[@]}"; do
  if [ "$land" = "board" ]; then
    export LOOPSIM_RAMP=3.15 LOOPSIM_LANDQ=380:450 LOOPSIM_EDGEN=12 LOOPSIM_KEPT=0.35 LOOPSIM_KEPT0="$KEPT0"
  else
    read -r ofs sd _ <<<"$land"
    export LOOPSIM_ARMOFS="$ofs" LOOPSIM_ARMSD="$sd" LOOPSIM_RAMP= LOOPSIM_LANDQ= LOOPSIM_EDGEN= LOOPSIM_KEPT= LOOPSIM_KEPT0=
  fi
  if [ -n "$OTHER" ]; then table "$WORK/sim_other" "$OTHER"; echo; fi
  table "$WORK/sim_tree" "$TREE" || rc=1
  echo
done
[ $rc -eq 0 ] && echo "coldstart: every railed cold start settled" || echo "coldstart: NOT every cold start settled"
exit $rc
