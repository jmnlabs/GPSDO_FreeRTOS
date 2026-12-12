#!/usr/bin/env bash
# run.sh - builds 68-73's new code paths, pulled out of the firmware and run on a PC.
#
#   holdover_test  the GPS reference as a fix AND a pulse: auto-holdover in and
#                  out (a frozen Time Mode position, an uneven pulse, the wrap
#                  of millis()), a manual holdover through a loss, busy locks,
#                  and the picDIV arm waiting for a pulse
#   lcland_test    LC's one arm and wait, against a model of the divider's
#                  landing and the RC ramp - including the landings build 67's
#                  six tries could not get past - and no reference to arm on
#   lcmaths_test   build 79: LC's sweep rate from the counter over the transit
#                  (clean traces against avg100; a missed second, a gap, a
#                  jump of two counts, a reading off a validated pulse, a rate
#                  that changes, a transit too short) and the ramp fit with
#                  the receiver's sawtooth taken out - the fit as read checked
#                  bit for bit against build 78's own code
#   report_test    the report writer, port by port and as the parallel build
#                  drives both: an undrained CDC, no USB host, a short write,
#                  a UART behind a full buffer
#                  ...and the buffer the reports are built in: sa() stops a
#                  margin short of the end, and the margin holds every single
#                  character either report writes (counted from the source)
#   lm75_test      the LM75 read: decoding at every resolution, the byte order,
#                  something else at the address, a bus that fails
#   ledbusy_test   build 73: the LED clocks while a procedure runs - OuP, Sur,
#                  CAL, Ctu or LC, read back through a seven-segment font, the
#                  spinner on the fourth digit, which one wins when two run
#   tunnel_test    the GPS tunnel at 9600-115200 baud: no byte lost from the
#                  receiver, a file from u-center without ever waiting on the
#                  UART; build 75: "T 0" typed into it after a second's quiet
#                  closes it, by hand too, and nothing else typed does - "T 1",
#                  a T too soon, u-center's frames, a T and then nothing
#   kfdist_test    build 69: algorithm 13's disturbance test (KF in force on a
#                  big phase or the gate giving way, back to KC after two calm
#                  minutes, blocked from a restart or an arm until settled) and
#                  KF's byte in the A13 record
#   dacpark_test   build 69: the PWM pin held low while the AD5680 is live -
#                  the boot in the firmware's order, an hour under EXT, DAC
#                  DITH / PWM / EXT - with the dither engine and the plain timer
#   holdmodel_test build 72: the holdover model (gpsdo_holdmodel_core.cpp,
#                  the file itself) on a synthetic oscillator with known
#                  ageing, pressure and temperature coefficients
#   ubxmon_test    build 72: the UBX integrity / receiver-settings core
#                  (gpsdo_ubx_mon_core.cpp) against frames from pyubx2
#                  (ubxmon_vectors.h, made by ubxmon_vectors.py); build 75:
#                  CFG-SIGNAL's sixteen per-signal keys and their bits
#   gnssglue_test  build 72: gpsdo_gnss.cpp on the GPS task's pass, against
#                  simulated M8T, F9T and 6T receivers that ACK their polls:
#                  nothing written when nothing is set, the masks / delays /
#                  systems through the legacy messages or CFG-VALSET, OFF
#                  restoring the receiver's own, an M8T refusing four systems
#                  or CFG-NAVX5 alone, integrity faults counted and timed,
#                  silence during a survey-in and in the window before a PPS
#                  edge, the wrap of millis(), a receiver that takes no UBX
#                  and one that answers no poll; build 73: the generation
#                  from MON-VER on a receiver nothing is written to, and no
#                  CFG-VALSET to a u-blox 6 that refuses CFG-GNSS; build 75:
#                  the signals (GSIG) - read a band at a time from an L1/L2
#                  and an L1/L5 F9T, each system's L1 always kept, only the
#                  keys it has written, nothing when nothing differs, OFF, a
#                  GR, an M8T sent none; GSIG's words and the report's lists
#   holdglue_test  build 72: gpsdo_holdmodel.cpp on the control task's tick -
#                  learning only in lock, a holdover held until the model has
#                  earned it and steered after, every move handed to the loop
#                  before the holdover ends, an SP or a calibration stopping
#                  it, HM 0, a reset, the wrap of millis(), a PO change, a
#                  pressure sensor stuck at a constant, the half hour after a
#                  holdover, a board without CT, test mode (TEST); build 73:
#                  an MH, TEST and a calibration cut a virtual holdover short
#                  as a lost lock does, and the report names them
#   setbak_test    build 72: the settings backup, EB and EL as dispatch() runs
#                  them - a record out as text and back into a second board
#                  byte for byte, a record from an older build, and everything
#                  that must write nothing: a line out of order, bad hex, one
#                  byte too many, a wrong length or CRC, an END with no data,
#                  a layout the store refuses
#   fwcheck_test   build 72: the flash check at boot, as the firmware decides
#                  it - the CRC with the reference word read as erased, the
#                  first boot after an upload, every boot after it, a bit
#                  flipped anywhere (the word included), an upload of another
#                  image, and a CRC that is itself 0xFFFFFFFF
#   svinboot_test  build 72: the survey-in check at boot - a survey finished
#                  before the reset (active down or still up), a time-only
#                  fix with no survey behind it, a survey still running, a
#                  receiver that answers nothing; and the TIM-SVIN and
#                  NAV-STATUS polls against a receiver that answers late,
#                  behind NMEA and other UBX traffic, or with a frame cut short
#   gpsrestart_test build 72: the receiver's set-up and its restart (GR),
#                  gpsdo_gps.cpp less the tunnel and the task loop, against a
#                  simulated M8T that talks only at its own baud and comes back
#                  from a CFG-RST as it keeps itself: the set-up at boot, GR
#                  hot / warm / cold with everything sent again and the survey
#                  last with SVT / SVA, vTaskDelay() only in the task, the
#                  survey's own limits, no UBX, SV 0; and with the task's loop,
#                  a receiver that loses its settings by itself (its survey
#                  stopped, its uptime back, its NMEA gone quiet) set up again,
#                  not during a calibration, not twice in 10 min; MON-VER: no
#                  survey to a receiver that takes none, each generation its own
#                  message; the receiver found at each of the five rates by a
#                  whole sentence or frame, not by another rate's garbage
#   svlimits_test  build 72: SVA's metres read into millimetres - decimals
#                  to the millimetre, an "m" after them, and everything else
#                  refused with nothing written
#   testmode_test.py  build 72: test mode (TEST) writes nothing to the flash -
#                  every console handler that saves refused in it (a new one
#                  fails here until it is listed), asked before the first
#                  handler, the flash ring refusing too, the refusal itself
#                  compiled and run, and TEST and SP run as a session - ON
#                  and OFF, ES and a setting that saves itself refused with
#                  nothing written, the code put back to its last bit at OFF
#   tuner_backup_test.py  the same format from the tuner's side: a printout
#                  parsed, the EL lines that send it back, and every damaged
#                  file refused before a byte is sent
#   tuner_startup_test.py  when the tuner reads the board: after its start-up
#                  is over, fed line by line - a boot, a board already
#                  running, no receiver, a flash check that stopped it
#   tuner_pacing_test.py  how the tuner sends: one command per 150 ms - a
#                  series of 15 in order, every answer back, a single command
#                  at once (in real time, about six seconds)
#   tuner_history_test.py  the plots past their week: a ring of ten seconds
#                  run for thirty-five, every second drawn at its own time, a
#                  series that starts late, a gap longer than the ring, Clear
#   tuner_csv_test.py  the CSV row: the holdover model's inputs appended,
#                  sensors that are not fitted left empty, and the check that
#                  tells the tab-delimited report (RD) from everything else
#   tuner_gnss_test.py  the GNSS tab's reading of the receiver report (GI):
#                  the settings as the commands that set them, what the module
#                  says of itself, and only the differences sent; build 75:
#                  the signals' lists over two lines, the boxes a module can
#                  take, and GSIG only to a board that has it
#   tuner_span_test.py  the Calibration tab's reading of the span report
#                  (SPAN, and the DAC report), on lines made from
#                  span_report()'s own formats: each position's K and null,
#                  the ratio and the pair, every state of a position not yet
#                  measured, a board without span sensing, a telemetry block
#                  in the middle; and what has the tuner read SPAN again
#   tuner_limits_test.py  build 79: the algorithm 12 limit boxes hold the
#                  configured table - MLP's reply fills them (this build's,
#                  made from gpsdo_cli.cpp's own format, and the one before
#                  78), ML's rows of the table in use do not, and the read at
#                  connect asks MLP n, not ML
#   tuner_help_test.py  the tuner's Help tab against the firmware: every verb
#                  gpsdo_cli.cpp takes (and the sketch's RUN) in it, nothing
#                  in it the firmware does not take, and every verb in the
#                  firmware's own H as well - a new command fails here until
#                  both helps have it
#   cheatsheet_test.py  build 73: the manuals' Appendices E and F against the
#                  firmware - every verb in E.1 and nothing else, the same
#                  commands, messages and pins in EN, PL and ES, every message
#                  quoted in E.2 and E.3 text the firmware prints, and every
#                  pin the firmware assigns in F - a new command or a moved
#                  pin fails here until the cheat sheets have it
#
# holdover_test also runs build 72's GNSS integrity fault through the
# auto-holdover step.
# extract.py copies the code out of gpsdo_control.cpp, gpsdo_tasks.cpp,
# gpsdo_gps.cpp, gpsdo_algorithms.cpp and gpsdo_dac.cpp as it stands (see its header), so these test the firmware, not
# a copy of it. Builds in a temporary directory; nothing is written into the
# tree. Exit status 1 if any check fails.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SK="$HERE/../../GPSDO_FreeRTOS"
[ -f "$SK/gpsdo_control.cpp" ] || SK="$HERE/../.."
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
python3 "$HERE/extract.py" "$SK" "$WORK" >/dev/null
CXX="${CXX:-g++}"
fail=0
# holdglue_test builds gpsdo_holdmodel.cpp beside the stubs in hmglue/, so that
# the file's own #include "..." lines find them before the firmware's headers.
# gnssglue_test does the same with gpsdo_gnss.cpp and the stubs in gnglue/.
mkdir -p "$WORK/hm" "$WORK/gn"
cp "$HERE"/hmglue/*.h "$WORK/hm/"
cp "$SK"/gpsdo_holdmodel.cpp "$SK"/gpsdo_holdmodel.h "$SK"/gpsdo_holdmodel_core.cpp "$SK"/gpsdo_holdmodel_core.h "$WORK/hm/"
cp "$HERE"/gnglue/*.h "$WORK/gn/"
cp "$SK"/gpsdo_gnss.cpp "$SK"/gpsdo_gnss.h "$SK"/gpsdo_ubx_mon_core.cpp "$SK"/gpsdo_ubx_mon_core.h "$WORK/gn/"
for t in holdover lcland lcmaths report lm75 ledbusy tunnel kfdist dacpark holdmodel ubxmon holdglue gnssglue setbak fwcheck svinboot gpsrestart svlimits; do
  INC="-I$SK"; [ "$t" = holdglue ] && INC="-I$WORK/hm"; [ "$t" = gnssglue ] && INC="-I$WORK/gn"
  $CXX -std=gnu++17 -O1 -w -I"$WORK" -I"$HERE" $INC "$HERE/${t}_test.cpp" -o "$WORK/$t" -lm
  if "$WORK/$t" > "$WORK/$t.out"; then tail -1 "$WORK/$t.out"; else cat "$WORK/$t.out"; fail=1; fi
done
# Test mode against gpsdo_cli.cpp and gpsdo_flash_ring.cpp as they stand.
if python3 "$HERE/testmode_test.py" "$SK" > "$WORK/tm.out"; then tail -1 "$WORK/tm.out"; else cat "$WORK/tm.out"; fail=1; fi
# The tuner's side of the settings backup: the three functions of
# gpsdo_tuner.py that know the format, run without Qt. The start-up gate
# that decides when the tuner reads the board, fed a board's start-up. The
# serial thread that spaces out what the tuner sends, on a fake port, and
# opens a port across the network typed as a URL (build 79). The
# plots' history once it holds a week. The CSV row and the RD check. The
# GNSS tab's reading of the receiver report, and the Calibration tab's of the
# span report. The algorithm 12 limit boxes, which hold the configured table
# (build 79). And the Help tab, verb for verb
# against the firmware.
TUNER="$HERE/../gpsdo_tuner.py"
if [ -f "$TUNER" ]; then
  if python3 "$HERE/tuner_backup_test.py" "$TUNER" > "$WORK/tb.out"; then tail -1 "$WORK/tb.out"; else cat "$WORK/tb.out"; fail=1; fi
  if python3 "$HERE/tuner_startup_test.py" "$TUNER" > "$WORK/ts.out"; then tail -1 "$WORK/ts.out"; else cat "$WORK/ts.out"; fail=1; fi
  if python3 "$HERE/tuner_pacing_test.py" "$TUNER" > "$WORK/tp.out"; then tail -1 "$WORK/tp.out"; else cat "$WORK/tp.out"; fail=1; fi
  if python3 "$HERE/tuner_url_test.py" "$TUNER" > "$WORK/tu.out"; then tail -1 "$WORK/tu.out"; else cat "$WORK/tu.out"; fail=1; fi
  if python3 "$HERE/tuner_history_test.py" "$TUNER" > "$WORK/th.out"; then tail -1 "$WORK/th.out"; else cat "$WORK/th.out"; fail=1; fi
  if python3 "$HERE/tuner_csv_test.py" "$TUNER" > "$WORK/tc.out"; then tail -1 "$WORK/tc.out"; else cat "$WORK/tc.out"; fail=1; fi
  if python3 "$HERE/tuner_gnss_test.py" "$TUNER" > "$WORK/tg.out"; then tail -1 "$WORK/tg.out"; else cat "$WORK/tg.out"; fail=1; fi
  if python3 "$HERE/tuner_span_test.py" "$TUNER" "$SK" > "$WORK/tsp.out"; then tail -1 "$WORK/tsp.out"; else cat "$WORK/tsp.out"; fail=1; fi
  if python3 "$HERE/tuner_limits_test.py" "$TUNER" "$SK" > "$WORK/tl.out"; then tail -1 "$WORK/tl.out"; else cat "$WORK/tl.out"; fail=1; fi
  if python3 "$HERE/tuner_help_test.py" "$TUNER" "$SK" > "$WORK/th2.out"; then tail -1 "$WORK/th2.out"; else cat "$WORK/th2.out"; fail=1; fi
fi
# The manuals' cheat sheets (Appendices E and F), command for command, message
# for message and pin for pin against the firmware.
DOC="$HERE/../../doc"
if [ -f "$DOC/MANUAL_EN.md" ]; then
  if python3 "$HERE/cheatsheet_test.py" "$DOC" "$SK" > "$WORK/cs.out"; then tail -1 "$WORK/cs.out"; else cat "$WORK/cs.out"; fail=1; fi
fi
exit $fail
