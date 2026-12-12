#!/usr/bin/env bash
# run.sh - build the firmware's gpsdo_live_store.cpp against an in-memory ring
# and run livestore_test.cpp (build 65). Exit status 1 if any check fails.
# Builds in a temporary directory; nothing is written into the tree.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SK="$HERE/../../GPSDO_FreeRTOS"
[ -f "$SK/gpsdo_live_store.cpp" ] || SK="$HERE/../.."
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
CXX="${CXX:-g++}"
# hostcheck's stubs, with a mutex the test can hold: case 13 packs a slot
# while xCtrlMutex is busy.
cp -r "$HERE/../hostcheck/stub" "$WORK/stub"
python3 - "$WORK/stub/FreeRTOS.h" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t,TickType_t){return pdTRUE;}"
assert s.count(old) == 1, "stub FreeRTOS.h changed shape - update livestore/run.sh"
s = s.replace(old, "extern bool g_sim_mutex_busy;\n"
              "static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t,TickType_t){return g_sim_mutex_busy ? pdFALSE : pdTRUE;}")
open(p, "w").write(s)
PY
FLAGS="-std=gnu++17 -fpermissive -w -O1 -I$SK -I$WORK/stub"
$CXX $FLAGS -c "$SK/gpsdo_live_store.cpp" -o "$WORK/ls.o"
$CXX $FLAGS -c "$HERE/livestore_test.cpp" -o "$WORK/t.o"
$CXX "$WORK/ls.o" "$WORK/t.o" -o "$WORK/livestore_test"
st=0
"$WORK/livestore_test"       || st=1
"$WORK/livestore_test" fresh || st=1
exit $st
