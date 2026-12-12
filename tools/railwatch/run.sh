#!/usr/bin/env bash
# run.sh - build the firmware's gpsdo_health.cpp against the hostcheck stubs,
# with millis() and printing made real, and run railwatch_test.cpp (build 65).
# Exit status 1 if any check fails. Builds in a temporary directory; nothing
# is written into the tree.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SK="$HERE/../../GPSDO_FreeRTOS"
[ -f "$SK/gpsdo_health.cpp" ] || SK="$HERE/../.."
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
cp -r "$HERE/../hostcheck/stub" "$WORK/stub"
python3 - "$WORK/stub/Arduino.h" <<'PY'
import sys, re
p = sys.argv[1]; s = open(p).read()
def sub(old, new):
    global s
    assert s.count(old) == 1, "stub Arduino.h changed shape - update railwatch/run.sh: " + old[:40]
    s = s.replace(old, new)
sub("static inline unsigned long millis(){return 0;}",
    "extern unsigned long g_sim_ms;\nstatic inline unsigned long millis(){return g_sim_ms;}")
# the console, so the line the watch prints is seen
s = re.sub(r"size_t print\(const char\*\)\{return 0;\}", "size_t print(const char*a){fputs(a,stdout);return 0;}", s)
s = s.replace("size_t print(int,int=DEC){return 0;}", "size_t print(int v,int=DEC){::printf(\"%d\",v);return 0;}")
s = s.replace("size_t print(unsigned,int=DEC){return 0;}", "size_t print(unsigned v,int=DEC){::printf(\"%u\",v);return 0;}")
s = s.replace("size_t print(unsigned long,int=DEC){return 0;}", "size_t print(unsigned long v,int=DEC){::printf(\"%lu\",v);return 0;}")
s = s.replace("size_t println(const char*){return 0;}", "size_t println(const char*a){::printf(\"%s\\n\",a);return 0;}")
open(p, "w").write(s)
PY
# The sketch as a board with the console on USB alone: with the Bluetooth tee
# the console is g_tee, which this test has no use for.
cp -r "$SK" "$WORK/t"
sed -i -E 's@^#define (GPSDO_BLUETOOTH_PARALLEL|GPSDO_BLUETOOTH)\b@//#define \1@' "$WORK/t/gpsdo_config.h"
CXX="${CXX:-g++}"
FLAGS="-std=gnu++17 -fpermissive -w -O1 -I$WORK/t -I$WORK/stub"
$CXX $FLAGS -include cstdio -c "$WORK/t/gpsdo_health.cpp" -o "$WORK/h.o"
$CXX $FLAGS -c "$HERE/railwatch_test.cpp" -o "$WORK/t.o"
$CXX "$WORK/h.o" "$WORK/t.o" -o "$WORK/railwatch_test" -lm
"$WORK/railwatch_test"
