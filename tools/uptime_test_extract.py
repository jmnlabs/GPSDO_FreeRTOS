#!/usr/bin/env python3
"""Pull the uptime functions out of gpsdo_tasks.cpp into uptime_extracted.inc.

The test must exercise the FIRMWARE, not a transcription of it, or it stops
being evidence the moment the two drift apart. This copies the three functions
verbatim and makes only the two changes a host build needs: the task's infinite
wait on the 2 Hz semaphore becomes a single callable step, and the `continue`
statements that belonged to that loop become `return`.
"""
import os, sys, re

HERE = os.path.dirname(os.path.abspath(__file__))
# tools/ sat inside the sketch folder up to v1.07 and beside it since; take
# whichever layout this is, or the sketch folder given on the command line.
SK   = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "GPSDO_FreeRTOS")
if not os.path.isfile(os.path.join(SK, "gpsdo_tasks.cpp")):
    SK = os.path.join(HERE, "..")
SRC  = os.path.join(SK, "gpsdo_tasks.cpp")
OUT  = os.path.join(HERE, "uptime_extracted.inc")

src = open(SRC, encoding="utf-8").read()

def grab(sig):
    i = src.index(sig)
    j = src.index("{", i)
    d = 0
    for k in range(j, len(src)):
        if src[k] == "{":
            d += 1
        elif src[k] == "}":
            d -= 1
            if d == 0:
                return src[i:k + 1]
    raise SystemExit("unbalanced braces after " + sig)

pre = ("static uint32_t s_up_last_ms = 0;\n"
       "static inline void up_advance(uint32_t at_ms)"
       "{ gUpSecs++; s_up_last_ms = at_ms ? at_ms : 1u; }\n")

body = pre + grab("void uptime_tick_pps(void)") + "\n\n" \
           + grab("void uptime_snapshot(Uptime_t *out)")

task = grab("void vUptimeTask(void *pvParameters)")
task = task.replace("void vUptimeTask(void *pvParameters)", "void uptime_hold_step(void)")
task = task.replace("(void)pvParameters;", "")
task = re.sub(r"for \(;;\)\s*\{\s*xSemaphoreTake\(xTwoHzSemaphore, portMAX_DELAY\);\s*", "{\n", task, count=1)
task = task.replace("continue;", "return;")

open(OUT, "w", encoding="utf-8").write(body + "\n\n" + task + "\n")
print("wrote", OUT)
