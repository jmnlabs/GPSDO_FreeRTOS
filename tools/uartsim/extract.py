#!/usr/bin/env python3
"""Pull the port test - nmea_hexdig(), the two byte checkers and rx_talks() -
verbatim out of gpsdo_gps.cpp.

The test has to exercise the FIRMWARE, not a Python transcription of it, or it
stops being evidence the moment the two drift apart.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "..", "GPSDO_FreeRTOS", "gpsdo_gps.cpp")
if not os.path.exists(SRC):                       # the sketch at the top, as it once was
    SRC = os.path.join(HERE, "..", "..", "gpsdo_gps.cpp")
src = open(SRC, encoding="utf-8").read()

def grab(sig):
    i = src.index(sig); j = src.index("{", i); d = 0
    for k in range(j, len(src)):
        if src[k] == "{": d += 1
        elif src[k] == "}":
            d -= 1
            if d == 0: return src[i:k+1]
    sys.exit("unbalanced braces after " + sig)

# the two state types, the length cap and the result codes: the lines from the
# first typedef up to the first checker
t0 = src.index("typedef struct { char body[84]")
t1 = src.index("static bool nmea_chk_feed(")
out = "\n\n".join([grab("static int nmea_hexdig(char c)"),
                   src[t0:t1].rstrip(),
                   grab("static bool nmea_chk_feed("),
                   grab("static bool ubx_chk_feed("),
                   grab("static uint8_t rx_talks(")])
open(os.path.join(HERE, "extracted.inc"), "w", encoding="utf-8").write(out + "\n")
print("wrote extracted.inc")
