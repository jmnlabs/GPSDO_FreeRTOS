#!/usr/bin/env bash
# run.sh — does moving the span jumper keep the oscillator where it was?
#
# WHY THIS EXISTS
# ---------------
# gpsdo_span.cpp moves the control code across two analog paths whose offsets
# the firmware cannot see, re-derives every coefficient from a stored K, and
# persists all of it through the settings store — on a jumper, while the loop
# is running. hostcheck proves it compiles; this proves it DOES what it says,
# against a board model and with the real firmware code in the loop:
#
#   gpsdo_span.cpp, gpsdo_settings_store.cpp, gpsdo_algorithms.cpp and
#   gpsdo_health.cpp are compiled for the PC unmodified, and driven by
#   spansim.cpp: a two-span EFC stage (the V3 level shifter, 4.083:1 on a
#   4.096 V reference, Dan Wiering's measured figures), an OCXO at 1.5967 Hz/V,
#   the LTIC detector, and algorithm 11 steering. Power cycles are separate
#   processes sharing a flash image, so every "reboot" starts from real statics.
#
# The same scenarios are then run against a build with GPSDO_SPAN_SENSE off —
# the firmware as it was, one calibration, the jumper moving underneath it —
# so the difference between the two columns is what the module is for.
#
# Usage:  tools/spansim/run.sh [path-to-sketch-dir]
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
TREE="${1:-$(gpsdo_find_tree "$HERE")}" || exit 1
TREE="$(cd "$TREE" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -fpermissive -w -O2"

# hostcheck's stubs, made observable: printing reaches stdout, millis() and
# PB14 are the simulation's, dtostrf formats, and the event bits are real bits
# (set, cleared and read back), because the hold's CT retry reads them.
cp -r "$HERE/../hostcheck/stub" "$WORK/stub"
python3 - "$WORK/stub" <<'PY'
import sys, re
d = sys.argv[1]
p = d + "/Arduino.h"; s = open(p).read()
def sub(old, new):
    global s
    assert s.count(old) == 1, "stub Arduino.h changed shape - update spansim/run.sh: " + old[:40]
    s = s.replace(old, new)
sub("class Print {\npublic:",
    "extern bool g_sim_quiet;\nextern double g_sim_t;\nclass Print {\n"
    " void pf(const char*t){ if(!g_sim_quiet){ static bool bol=true; if(bol) printf(\"      %8.0f  \", g_sim_t); fputs(t,stdout); bol = (t[0] && t[strlen(t)-1]=='\\n'); } }\n"
    "public:")
s = re.sub(r"size_t print\(const char\*\)\{return 0;\}", "size_t print(const char*a){pf(a);return 0;}", s)
s = re.sub(r"size_t print\(char\)\{return 0;\}", "size_t print(char c){char b[2]={c,0};pf(b);return 0;}", s)
s = s.replace("size_t print(int,int=DEC){return 0;}", "size_t print(int v,int=DEC){char b[24];snprintf(b,24,\"%d\",v);pf(b);return 0;}")
s = s.replace("size_t print(unsigned,int=DEC){return 0;}", "size_t print(unsigned v,int=DEC){char b[24];snprintf(b,24,\"%u\",v);pf(b);return 0;}")
s = s.replace("size_t print(long,int=DEC){return 0;}", "size_t print(long v,int=DEC){char b[24];snprintf(b,24,\"%ld\",v);pf(b);return 0;}")
s = s.replace("size_t print(unsigned long,int=DEC){return 0;}", "size_t print(unsigned long v,int=DEC){char b[24];snprintf(b,24,\"%lu\",v);pf(b);return 0;}")
s = s.replace("size_t print(double,int=2){return 0;} size_t print(float,int=2){return 0;}",
              "size_t print(double v,int d=2){char b[40];snprintf(b,40,\"%.*f\",d,v);pf(b);return 0;} size_t print(float v,int d=2){return print((double)v,d);}")
s = s.replace("size_t println(const char*){return 0;}", "size_t println(const char*a){pf(a);pf(\"\\n\");return 0;}")
s = s.replace("size_t println(int,int=DEC){return 0;}", "size_t println(int v,int b=DEC){print(v,b);pf(\"\\n\");return 0;}")
s = s.replace("size_t println(unsigned,int=DEC){return 0;}", "size_t println(unsigned v,int b=DEC){print(v,b);pf(\"\\n\");return 0;}")
s = s.replace("size_t println(long,int=DEC){return 0;}", "size_t println(long v,int b=DEC){print(v,b);pf(\"\\n\");return 0;}")
s = s.replace("size_t println(unsigned long,int=DEC){return 0;}", "size_t println(unsigned long v,int b=DEC){print(v,b);pf(\"\\n\");return 0;}")
s = s.replace("size_t println(double,int=2){return 0;} size_t println(float,int=2){return 0;}",
              "size_t println(double v,int d=2){print(v,d);pf(\"\\n\");return 0;} size_t println(float v,int d=2){print((double)v,d);pf(\"\\n\");return 0;}")
s = s.replace("size_t println(){return 0;}", "size_t println(){pf(\"\\n\");return 0;}")
sub("static inline unsigned long millis(){return 0;}", "extern unsigned long g_sim_ms;\nstatic inline unsigned long millis(){return g_sim_ms;}")
sub("static inline char* dtostrf(double,signed char,unsigned char,char*s){return s;}",
    "static inline char* dtostrf(double v,signed char w,unsigned char p,char*s){sprintf(s,\"%*.*f\",(int)w,(int)p,v);return s;}")
sub("static inline int digitalRead(int){return 0;}", "extern int sim_digital_read(int);\nstatic inline int digitalRead(int p){return sim_digital_read(p);}")
open(p, "w").write(s)
p = d + "/FreeRTOS.h"; s = open(p).read()
for old, new in (
    ("static inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t){return 0;}",
     "extern unsigned long g_sim_evt;\nstatic inline EventBits_t xEventGroupSetBits(EventGroupHandle_t,EventBits_t b){ g_sim_evt |= (unsigned long)b; return 0;}"),
    ("static inline EventBits_t xEventGroupClearBits(EventGroupHandle_t,EventBits_t){return 0;}",
     "static inline EventBits_t xEventGroupClearBits(EventGroupHandle_t,EventBits_t b){ g_sim_evt &= ~(unsigned long)b; return 0;}"),
    ("static inline EventBits_t xEventGroupGetBits(EventGroupHandle_t){return 0;}",
     "static inline EventBits_t xEventGroupGetBits(EventGroupHandle_t){ return (EventBits_t)g_sim_evt; }")):
    assert old in s, "stub FreeRTOS.h changed shape - update spansim/run.sh: " + old[:50]
    s = s.replace(old, new)
open(p, "w").write(s)
PY

build() {   # $1 = label, $2 = 1 to keep GPSDO_SPAN_SENSE, 0 to switch it off
  local T="$WORK/tree_$1"; cp -r "$TREE" "$T"
  python3 - "$T/gpsdo_config.h" "$2" <<'PY'
import sys, re
p, keep = sys.argv[1], sys.argv[2] == "1"
s = open(p, encoding="utf-8").read()
# the board the figures come from: LTIC, dither and the AD5680 compiled in
for d in ("GPSDO_LTIC", "GPSDO_PWM_DITHER", "GPSDO_DAC_EXT"):
    s = re.sub(r"(?m)^//+\s*#define\s+" + d + r"\b", "#define " + d, s)
if not keep:
    s = re.sub(r"(?m)^#define\s+GPSDO_SPAN_SENSE\b", "//#define GPSDO_SPAN_SENSE", s)
open(p, "w", encoding="utf-8").write(s)
PY
  local o="$WORK/o_$1"; mkdir -p "$o"
  for f in gpsdo_span.cpp gpsdo_settings_store.cpp gpsdo_algorithms.cpp gpsdo_health.cpp; do
    $CXX $FLAGS -I"$T" -I"$WORK/stub" -c "$T/$f" -o "$o/$f.o" || return 1
  done
  $CXX $FLAGS -I"$T" -I"$WORK/stub" -c "$HERE/spansim.cpp" -o "$o/drv.o" || return 1
  $CXX "$o"/*.o -o "$WORK/sim_$1" -lm || return 1
}
build span 1 || { echo "spansim: build (span sensing) failed"; exit 1; }
build none 0 || { echo "spansim: build (no span sensing) failed"; exit 1; }

# ---- the scenario ---------------------------------------------------------
# One line per power-on period. Each is a fresh process: fresh statics, the
# flash image and the oscillator carried over in files, exactly as a power cycle
# carries them. Read the SPAN column against the ONE-CAL column.
scenario() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_$2.bin" P="$WORK/plant_$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: a board calibrated in FULL before PB14 existed (legacy record) ----"
  "$B" "$F" "$P" legacy        pin:1 run:3600 report
  echo "---- power-on 2: runs, then the jumper goes to REDUCED for the first time ----"
  "$B" "$F" "$P" boot          pin:1 run:1800 report mark flip:0 cterr:-0.10 ct run:7200 report
  echo "---- power-on 3: a day on REDUCED, then REDUCED -> FULL -> REDUCED ----"
  "$B" "$F" "$P" boot          pin:0 run:86400 report mark flip:1 run:3600 report mark flip:0 run:3600 report
  echo "---- power-on 4: switched off on REDUCED, jumper moved to FULL while off ----"
  "$B" "$F" "$P" boot          pin:1 mark run:3600 report
  echo "---- power-on 5: a cold start - 3e-8 of retrace in FULL, settle, then REDUCED ----"
  "$B" "$F" "$P" boot          retrace:3e-8 pin:1 run:43200 report mark flip:0 run:3600 report
}
# A board calibrated on REDUCED before PB14 was wired: the migration can only
# file that calibration under FULL, because the unwired pin reads FULL. Wiring
# it has to be caught before the first real move to FULL runs the full span on
# the reduced span's gain. And a CT that fails has to be tried again, with the
# loop running on in the meantime.
mislabel() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_m$2.bin" P="$WORK/plant_m$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: calibrated on REDUCED, PB14 not wired yet (reads FULL) ----"
  "$B" "$F" "$P" legacy_red    pin:0 unwired run:3600 report
  echo "---- power-on 2: PB14 wired with the jumper still on REDUCED; CT fails twice, the third attempt succeeds; then FULL ----"
  "$B" "$F" "$P" boot          pin:0 unwired run:600 report wire cterr:nan run:3 trend run:1200 trend cterr:+0.03 run:1800 report mark flip:1 run:7200 report trend
  echo "---- power-on 2 cont.: back to REDUCED, both positions calibrated now ----"
  "$B" "$F" "$P" boot          pin:1 run:3600 report mark flip:0 run:3600 report
}
# CT cannot succeed for a while: the jumper was moved to REDUCED while the
# board was off, and the receiver has no fix for the first two minutes. CT has
# to wait for the fix instead of spending an attempt on it, and a failed CT has
# to be tried again at growing intervals — the loop running on FULL's
# coefficients meanwhile, as the firmware always did with one calibration.
retry() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_r$2.bin" P="$WORK/plant_r$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: calibrated in FULL, PB14 wired ----"
  "$B" "$F" "$P" legacy        pin:1 run:3600 report
  echo "---- power-on 2: moved to REDUCED while off, no fix for 2 min, CT fails 3 times, the 4th succeeds ----"
  "$B" "$F" "$P" boot          nofix cterr:nan pin:0 mark run:60 span run:60 trend fix:1 run:400 span run:2480 trend span cterr:-0.05 run:7200 report trend span
}
# ...and when it never succeeds: four attempts, then it stops sweeping a
# working loop and says so. CT by hand still works.
giveup() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_g$2.bin" P="$WORK/plant_g$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: calibrated in FULL, PB14 wired ----"
  "$B" "$F" "$P" legacy        pin:1 run:3600 report
  echo "---- power-on 2: moved to REDUCED while off, every CT fails for 3 h; then CT by hand ----"
  "$B" "$F" "$P" boot          cterr:nan pin:0 mark run:10800 report trend span cterr:-0.05 ct run:3600 report span
}
# Build 58: a locked loop's code is not always a null. On Dan Wiering's bench
# (build 57) the two false pairs came from a hand-wired bench where the shifter
# went in or out of the EFC path before PB14 followed, and what was being done
# there - DMM readings in holdover with SP - would have made more. Each case
# here, on a board whose two positions both have a CT of their own (so both
# nulls are known), and each followed by a clean move that shows what the
# stored pair is worth (in case 5 the code is carried unchanged either way, so
# the difference is only the false pair left in flash):
#   2  holdover, SP 52000, the jumper to FULL, MD
#   3  SP 52000 under a running, locked loop, the jumper moved at once
#   4  the shifter back in with PB14 still high: REDUCED's plant locked as
#      FULL, then PB14 follows
#   5  the shifter out with PB14 still low, FULL forgotten: only the CT that
#      completes the pair can tell (build 57's second false pair)
notnull() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_n$2.bin" P="$WORK/plant_n$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: calibrated in FULL, CT in FULL, then REDUCED gets its own CT ----"
  "$B" "$F" "$P" legacy        pin:1 run:1800 ct run:3600 report flip:0 run:7200 report span
  echo "---- power-on 2: holdover, SP 52000, the jumper to FULL, MD; then a clean move back ----"
  "$B" "$F" "$P" boot          pin:0 run:1800 report mh sp:52000 run:30 flip:1 run:30 md run:3600 report span mark flip:0 run:3600 report
  echo "---- power-on 3: SP 52000 under the running loop, the jumper moved at once; then back ----"
  "$B" "$F" "$P" boot          pin:0 run:1800 sp:52000 flip:1 run:3600 report span mark flip:0 run:3600 report
  echo "---- power-on 4: FULL; the shifter goes in with PB14 held high; then PB14 follows; then back ----"
  "$B" "$F" "$P" boot          pin:0 run:1800 flip:1 run:3600 report pb14:1 flip:0 run:3600 report pb14:j run:3600 report span mark flip:1 run:3600 report
  echo "---- power-on 5: REDUCED; the shifter comes out with PB14 held low; SPAN CLR FULL; PB14 follows (CT); then back ----"
  "$B" "$F" "$P" boot          pin:0 run:1800 pb14:0 flip:1 run:3600 report clr:0 pb14:j run:3600 report span mark flip:0 run:3600 report span
}
# The mirror of case 4 of notnull, on a board whose FULL calibration predates
# build 58 and so has no null: PB14 goes to REDUCED while the shifter is still
# out of the path, and the REDUCED-named loop locks on FULL's plant. FULL's
# anchor - FULL's own null, taken on FULL's plant - stands in for the null
# FULL does not have yet, which is what the new lock is tested against.
mirror() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_x$2.bin" P="$WORK/plant_x$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: calibrated in FULL before build 58 (no null); REDUCED gets its own CT ----"
  "$B" "$F" "$P" legacy        pin:1 run:3600 flip:0 run:7200 report span
  echo "---- power-on 2: to FULL; PB14 held low with the shifter still out; the shifter goes in; then back to FULL ----"
  "$B" "$F" "$P" boot          pin:0 run:1800 flip:1 run:3600 report pb14:0 run:3600 report flip:0 run:3600 pb14:j report span mark flip:1 run:3600 report
}
# Build 65: the code and the span it is in, across a power cut. The span record
# (settings) and the code (live store) are two writes; up to build 64 boot took
# the code to be in the span the RECORD names. Two ways for them to disagree:
#   2-3  the record reached flash after a move and the live store's slot did not
#        (the power went in between): the code recalled is the old span's
#   4-5  the record's save failed at a move and the live store's slot did not:
#        the code recalled is already the new span's, and the record says old
# The boot line's f is what the oscillator starts at. From build 65 the live
# store's slot says which span its code is in and boot remaps from that; built
# against an older tree this harness shows what boot did before.
race() {   # $1 = binary, $2 = tag
  local B="$1" F="$WORK/flash_c$2.bin" P="$WORK/plant_c$2.txt"
  rm -f "$F" "$P"
  echo "---- power-on 1: calibrated in FULL, CT in FULL, then REDUCED gets its own CT ----"
  "$B" "$F" "$P" legacy        pin:1 run:1800 ct run:3600 report flip:0 run:7200 report
  echo "---- power-on 2: back to FULL, and the power goes before the live store's slot follows ----"
  "$B" "$F" "$P" boot          pin:0 run:1800 livestop flip:1 run:5
  echo "---- power-on 3: on FULL, as the span record says; the live store's code is REDUCED's ----"
  "$B" "$F" "$P" boot          pin:1 mark run:3600 report
  echo "---- power-on 4: to REDUCED, the span record's save fails; the live store's slot follows ----"
  "$B" "$F" "$P" boot          pin:1 run:1800 setfail flip:0 run:1800 report
  echo "---- power-on 5: on REDUCED, the span record still says FULL ----"
  "$B" "$F" "$P" boot          pin:0 mark run:3600 report
}
echo "==================== SPAN (this tree, GPSDO_SPAN_SENSE on) ===================="
scenario "$WORK/sim_span" span
echo
mislabel "$WORK/sim_span" span
echo
retry "$WORK/sim_span" span
echo
giveup "$WORK/sim_span" span
echo
notnull "$WORK/sim_span" span
echo
mirror "$WORK/sim_span" span
echo
race "$WORK/sim_span" span
echo
echo "==================== ONE-CAL (GPSDO_SPAN_SENSE off: the firmware before) ======"
scenario "$WORK/sim_none" none
echo
mislabel "$WORK/sim_none" none
echo
retry "$WORK/sim_none" none
echo
giveup "$WORK/sim_none" none
