#!/usr/bin/env bash
# hostcheck.sh — compile and link every gpsdo_config.h combination on a PC.
#
# WHY THIS EXISTS
# ---------------
# The firmware is one source tree with about twenty compile-time switches, and
# every board that builds it turns a different subset on. The author's board has
# the phase detector, both displays and all three sensors; the first person to
# build without a detector hit three separate breakages in a row — declarations
# on the wrong side of an #ifdef, an #endif one line above a closing brace, and
# two globals defined inside a guard but persisted and printed outside it. Each
# one cost a round trip through the maintainer's Arduino IDE, and only the last
# was a LINK error, which no amount of reading a single file would have caught.
#
# This does the whole thing in about thirty seconds.
#
# It uses the ARM cross-compiler when one is on PATH, which is worth installing:
#
#   apt-get install gcc-arm-none-eabi        (Debian/Ubuntu)
#   brew install --cask gcc-arm-embedded     (macOS)
#
# With arm-none-eabi-g++ present it builds for cortex-m4 with hard float — the
# real target: 32-bit pointers, target int sizes and alignment, and
# gpsdo_pwm24.cpp included, which the host compiler cannot take because it casts
# a volatile register pointer to uint32_t (correct on the target, a truncation
# on a 64-bit host). Without the cross-compiler it falls back to the host g++,
# skips that one file, and says which compiler it used.
#
# THE SKETCH IS A TRANSLATION UNIT HERE TOO
# ----------------------------------------
# It was not, at first, and that gap cost a round trip: eleven clean
# configurations and an .ino the IDE would not compile, twice in one afternoon.
# The .ino is where the FreeRTOS hooks live and where setup() calls into half
# the tree, so two whole classes of error were invisible — a hook whose linkage
# disagreed with the prototype the Arduino builder generates for it, and a call
# to a function whose header the sketch does not include.
#
# ino2cpp.py reproduces what the builder does to a sketch: prepend <Arduino.h>
# and insert a C++ prototype for every function it defines, line-oriented,
# exactly as the ctags pass is. Both errors above now fail here with the same
# wording the IDE gives.
#
# It is NOT a substitute for a real Arduino build even so: the stubs under stub/
# are just enough to satisfy the includes, so the actual core, HAL, variant and
# linker script are not exercised, and anything that only shows up at final link
# against the core is out of scope. What it DOES catch is the class of bug above
# — a symbol that exists in one configuration and not another — in every
# combination, not just the one on the bench.
#
# Usage:  tools/hostcheck/hostcheck.sh [path-to-sketch-dir]
# Exit 0 = every configuration compiles and links.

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
STUB="$HERE/stub"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

if command -v arm-none-eabi-g++ >/dev/null 2>&1; then
  CXX="arm-none-eabi-g++"
  NM="arm-none-eabi-nm"
  CXXFLAGS="-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -Os -fno-rtti -fno-exceptions"
  SKIP=""                    # nothing to skip: this IS a 32-bit target
  TARGET="arm-none-eabi (cortex-m4, hard float) — all translation units"
else
  CXX="g++"
  NM="nm"
  CXXFLAGS="-fpermissive"
  SKIP="gpsdo_pwm24.cpp gpsdo_backlight.cpp"
  TARGET="host g++, register-level units skipped — install gcc-arm-none-eabi for the real target"
fi

ALL_SWITCHES="GPSDO_LTIC GPSDO_PICDIV GPSDO_AHT10 GPSDO_BMP280_I2C GPSDO_INA219
GPSDO_HT16K33 GPSDO_TFT_ILI9488 GPSDO_TFT_ST7789 GPSDO_TFT_ILI9341 GPSDO_TM1637
GPSDO_TM1637_6 GPSDO_LCD_20x4 GPSDO_OLED_SSD1306 GPSDO_OLED_SH1106
GPSDO_OLED_SSD1309 GPSDO_BLUETOOTH GPSDO_BLUETOOTH_PARALLEL GPSDO_GPS_TIMING
GPSDO_PWM_DITHER GPSDO_DAC_EXT GPSDO_SPAN_SENSE GPSDO_LM75"

# Switches the shipped gpsdo_config.h has ON and every row inherits unless it
# names the switch with a leading '-'. A switch that is on by default and in
# ALL_SWITCHES would otherwise be OFF in every row that does not list it, and
# the rows would quietly stop describing the boards they are named after.
DEFAULT_ON="GPSDO_SPAN_SENSE GPSDO_LM75"

# THE TFT PANELS ARE COMPILED HERE NOW. They were not, and the claim that this
# was "not a gap in coverage" was wrong: the display block is the largest thing
# in gpsdo_tasks.cpp, its two panels take different branches of a dozen #ifs,
# and on 01.09 the 320x240 build turned out not to compile AT ALL — a variable
# declared inside the 480 branch and used in the 320 one. Nobody could have
# noticed, because nothing built it. A configuration nobody can build is not a
# configuration, it is a rumour.
#
# stub/TFT_eSPI.h is enough of the API to compile against and draws nothing. It
# cannot catch a clipped glyph — only the panel can — but it catches the typo,
# the wrong type, the datum that does not exist and the variable out of scope.
#
# The SENSORS still stay off: Adafruit_AHTX0 and friends are real libraries with
# real headers and stubbing them buys much less, since those switches gate
# short self-contained blocks. The LM75 (build 68) is the exception: it needs
# no library, only Wire, which is stubbed - so it is on in every row, as in
# the shipped config, and one row builds without it.
fail=0

run_cfg() {
  local label="$1"; shift
  local on=" $* "
  rm -rf "$WORK/t"; cp -r "$TREE" "$WORK/t"
  ( cd "$WORK/t"
    ON="$on" ALL="$ALL_SWITCHES" DEF="$DEFAULT_ON" python3 - <<'PY'
import re, os
s = open('gpsdo_config.h', encoding='utf-8').read()
row = os.environ['ON'].split()
off = {d[1:] for d in row if d.startswith('-')}
on = {d for d in row if not d.startswith('-')} | (set(os.environ['DEF'].split()) - off)
for d in os.environ['ALL'].split():
    if d in on:
        s = re.sub(r'(?m)^//+\s*#define\s+' + d + r'\b', '#define ' + d, s)
    else:
        s = re.sub(r'(?m)^#define\s+' + d + r'\b', '//#define ' + d, s)
open('gpsdo_config.h', 'w', encoding='utf-8').write(s)
PY
  )
  local objs="$WORK/o"; rm -rf "$objs"; mkdir -p "$objs"
  local bad=0
  for f in "$WORK"/t/*.cpp; do
    local b; b="$(basename "$f")"
    case " $SKIP " in *" $b "*) continue;; esac
    if ! $CXX -c -std=gnu++17 $CXXFLAGS -w -I"$STUB" -I"$WORK/t" "$f" -o "$objs/$b.o" 2>"$WORK/err"; then
      printf '  %-34s COMPILE FAIL %s\n' "$label" "$b"
      grep -m2 'error:' "$WORK/err" | sed 's/^/      /'
      bad=1
    fi
  done
  # The sketch, as a translation unit. Not a nicety: the .ino is where the
  # FreeRTOS hooks live and where setup() calls into half the tree, and until
  # this was here, two errors that stop the Arduino IDE dead were invisible to a
  # run that reported eleven clean configurations. ino2cpp.py reproduces the two
  # things the Arduino builder does to a sketch — prepend <Arduino.h> and insert
  # a C++ prototype for every function it defines — because those are precisely
  # what breaks. GPSDO_STUB_SKETCH tells the stub to stand back from Serial2,
  # which the sketch defines itself under the Bluetooth switches.
  for f in "$WORK"/t/*.ino; do
    [ -e "$f" ] || continue
    local ib; ib="$(basename "$f")"
    if ! python3 "$HERE/ino2cpp.py" "$f" "$WORK/sketch.cpp" 2>/dev/null; then
      printf '  %-34s SKETCH PREPROCESS FAIL %s\n' "$label" "$ib"; bad=1; continue
    fi
    if ! $CXX -c -std=gnu++17 $CXXFLAGS -w -DGPSDO_STUB_SKETCH -I"$STUB" -I"$WORK/t" \
              "$WORK/sketch.cpp" -o "$objs/$ib.o" 2>"$WORK/err"; then
      printf '  %-34s COMPILE FAIL %s\n' "$label" "$ib"
      grep -m2 'error:' "$WORK/err" | sed 's/^/      /'
      bad=1
    fi
  done

  $NM -uC "$objs"/*.o 2>/dev/null | sed 's/^ *U //' | sort -u > "$WORK/u"
  $NM -C  "$objs"/*.o 2>/dev/null | grep -vE '^ *U |^$|:$' | sed 's/^[0-9a-f]* [A-Za-z] //' | sort -u > "$WORK/d"
  local miss
  # The prefixes are the firmware's own symbols; the rest is the core's and
  # the stubs'. span_, algo_ and health_ joined when gpsdo_span.cpp arrived:
  # with the definition of span_poll renamed away the list without them still
  # said "clean", because nothing that is called from a .cpp and defined in
  # another under those names was being checked at all.
  miss="$(comm -23 "$WORK/u" "$WORK/d" \
          | grep -E '^(g_|s_|mlacc|ltic|gpsdo|settings|live|flash|ubx|take_freq|set_trend|clamp_pwm|span_|algo_|health_|hm_|gnss_|sensors_)' \
          | grep -vE '^pwm24_' | tr '\n' ' ')"
  if [ -n "$miss" ]; then
    printf '  %-34s UNDEFINED -> %s\n' "$label" "$miss"; bad=1
  fi
  [ $bad -eq 0 ] && printf '  %-34s clean\n' "$label"
  [ $bad -ne 0 ] && fail=1
  return 0
}

echo "hostcheck: $TREE"
echo "compiler:  $TARGET"
run_cfg "counter only (no detector)"
run_cfg "LTIC + picDIV"                  GPSDO_LTIC GPSDO_PICDIV
run_cfg "LTIC + BT parallel"             GPSDO_LTIC GPSDO_PICDIV GPSDO_BLUETOOTH_PARALLEL
run_cfg "BT serial only"                 GPSDO_BLUETOOTH
run_cfg "LTIC + dither + GPS timing"     GPSDO_LTIC GPSDO_PICDIV GPSDO_PWM_DITHER GPSDO_GPS_TIMING
run_cfg "GPS timing, no detector"        GPSDO_GPS_TIMING
run_cfg "dither, no detector"            GPSDO_PWM_DITHER
# The AD5680 path is mutually exclusive with the dithered PWM (both drive Vctl,
# and gpsdo_config.h #errors if both are on), so it needs its own row.
run_cfg "AD5680 external DAC"            GPSDO_LTIC GPSDO_PICDIV GPSDO_DAC_EXT
run_cfg "AD5680, no detector"            GPSDO_DAC_EXT
# The combined build is the point of the runtime DAC path: one binary that can
# drive the dithered PWM or the AD5680 and be switched between them with the
# DAC command. These two used to be mutually exclusive at compile time.
run_cfg "dither + AD5680 together"       GPSDO_LTIC GPSDO_PICDIV GPSDO_PWM_DITHER GPSDO_DAC_EXT
run_cfg "dither + AD5680, no detector"   GPSDO_PWM_DITHER GPSDO_DAC_EXT
# The two panels, which take different branches through the whole display block.
run_cfg "LTIC + TFT 480x320 (ILI9488)"   GPSDO_LTIC GPSDO_PICDIV GPSDO_TFT_ILI9488
run_cfg "LTIC + TFT 320x240 (ST7789)"    GPSDO_LTIC GPSDO_PICDIV GPSDO_TFT_ST7789
run_cfg "TFT 320x240, no detector"       GPSDO_TFT_ST7789
# THE TM1637 CLOCK DISPLAYS WERE NEVER COMPILED HERE, and that is how two
# separate faults in that block survived: a brightness call asking for 1 of 7
# under a comment claiming 5/7, and a six-digit colon mask that its own comment
# says lights nothing. Neither is the kind of thing a compiler catches, but a
# configuration nobody builds is a configuration nobody reads either. Dave
# (Solder_Junkie) building a GPS clock out of this firmware is what made the gap
# visible. (The 20x4 LCD still has no row: it needs hd44780 stubs, which do not
# exist yet — an honest gap rather than a silent one.)
run_cfg "TM1637 4-digit clock"           GPSDO_LTIC GPSDO_PICDIV GPSDO_TM1637
run_cfg "TM1637 6-digit clock"           GPSDO_TM1637_6
# THE HT16K33 is the clock the shipped config turns on, and until build 67 no
# row built it: every row switches off what it does not name. The author's
# board, then - detector, dither, Bluetooth alongside, the 480x320 panel and
# the HT16K33 - which is also where build 67's write cache lives. Since build
# 68 with the AD5680 path and the timing receiver too, which the shipped
# config also has on: the row is the shipped config, but for the three
# library sensors, which no row builds (see above).
run_cfg "HT16K33 clock (author's board)"  GPSDO_LTIC GPSDO_PICDIV GPSDO_PWM_DITHER GPSDO_BLUETOOTH_PARALLEL GPSDO_TFT_ILI9488 GPSDO_HT16K33 GPSDO_DAC_EXT GPSDO_GPS_TIMING
# THE SPAN JUMPER (PB14) is on in the shipped config, so every row above builds
# it. These two build without it: the settings store still carries the span
# record then, gpsdo_span.cpp still compiles its passive half, and CT still
# calls into it — exactly the kind of guard-straddling this script exists for.
run_cfg "span sensing off, counter only" -GPSDO_SPAN_SENSE
run_cfg "span sensing off, dither+AD5680" GPSDO_LTIC GPSDO_PICDIV GPSDO_PWM_DITHER GPSDO_DAC_EXT -GPSDO_SPAN_SENSE
# THE LM75 (build 68) is on in the shipped config, so every row above builds
# it; this one builds the author's board without it.
run_cfg "author's board without the LM75" GPSDO_LTIC GPSDO_PICDIV GPSDO_PWM_DITHER GPSDO_BLUETOOTH_PARALLEL GPSDO_TFT_ILI9488 GPSDO_HT16K33 GPSDO_DAC_EXT GPSDO_GPS_TIMING -GPSDO_LM75

if [ $fail -eq 0 ]; then echo "hostcheck: all configurations clean"; else echo "hostcheck: FAILURES above"; fi
exit $fail
