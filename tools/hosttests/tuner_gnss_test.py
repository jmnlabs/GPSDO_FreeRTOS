#!/usr/bin/env python3
"""tuner_gnss_test.py - the GNSS tab's reading of the receiver report (build 72),
and of the receiver's own lines while it restarts (build 74), a restart typed
in the command box included (build 75), the systems' boxes when the module
keeps its own (build 75), and an F9's signals (GSIG, build 75): their lists
broken over lines as the board breaks them, the boxes the module can take,
and the command.

The tab fills itself from the report GI prints and sends only the settings
that differ from what the board holds. gnss_report_parse(), gnss_commands()
and gnss_changes() are lifted out of gpsdo_tuner.py as they stand and run
here without Qt, on reports as the firmware writes them (gpsdo_gnss.cpp's
gnss_report() and gpsdo_gps.cpp's gnss_survey_report()). The reports carry
no position, as the firmware's do not.

    python3 tuner_gnss_test.py [path to gpsdo_tuner.py]
"""
import os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "gpsdo_tuner.py")
src = open(path, encoding="utf-8").read().replace("\r\n", "\n")
a = src.index("GNSS_SYS_ORDER = (")
b = src.index("# ------------------------------------------------------------------------------\n"
              "# Serial worker thread", a)
ns = {"re": re}
exec(src[a:b], ns)
parse, commands, changes = ns["gnss_report_parse"], ns["gnss_commands"], ns["gnss_changes"]

fails = checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)

M8T = """GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)
  receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00
  software ROM CORE 3.01 (107888), hardware 00080000 (MON-VER)
  antenna OK (powered), jamming ok (indicator 12/255), noise 87, AGC 2861/8191
  from MON-HW, 3 s ago
  spoofing: none indicated
  faults now: none
  start a holdover on (GI): ANT SPOOF
  masks (GE/GC): elevation 10 deg, C/N0 floor receiver's own
    the receiver now: elevation 10 deg, C/N0 floor 6 dBHz
  delays (CD): cable 50 ns, user -7 ns
    the receiver now: cable 50 ns, user -7 ns
  systems (GNSS): GPS+GAL+QZSS
    the receiver now: GPS+GAL+QZSS
GNSS survey-in (SV): on
  limits: SVT 3600 s, SVA 1.000 m
  now: surveying, 123 s, 7.210 m
  this survey runs to 300 s, 5.000 m - the new limits at the next (GR, or a reboot)
GNSS restart (GR): last 2 min ago, hot start, took 9 s; 1 since boot""".split("\n")

# 1. A report as an M8T's board prints it: the settings, as commands.
st, fx = parse(M8T)
check(st == {"GI": "GI ANT SPOOF", "GE": "GE 10", "GC": "GC OFF", "CD": "CD 50 -7",
             "GNSS": "GNSS GPS,GAL,QZSS", "SV": "SV 1", "SVT": "SVT 3600", "SVA": "SVA 1.000"},
      f"M8T settings: {st}")
check(fx.get("module") == "LEA-M8T-0, firmware TIM 1.10, protocol 22.00", f"module: {fx.get('module')}")
check(fx.get("software") == "ROM CORE 3.01 (107888), hardware 00080000", f"software: {fx.get('software')}")
check(fx.get("antenna") == "OK (powered)" and fx.get("jamming") == "ok, indicator 12/255", "antenna, jamming")
check(fx.get("rf") == "noise 87, AGC 2861/8191" and fx.get("rf_age") == "MON-HW, 3 s ago", "noise, age")
check(fx.get("systems_now") == "GPS+GAL+QZSS" and fx.get("masks_now") == "elevation 10 deg, C/N0 floor 6 dBHz",
      "what the receiver runs now")
check(fx.get("survey") == "surveying, 123 s, 7.210 m" and fx.get("limits") == "3600 s, 1.000 m", "the survey")
check(fx.get("survey_limits") == "300 s, 5.000 m", "the running survey's own limits")
check(fx.get("restart") == "last 2 min ago, hot start, took 9 s; 1 since boot", "the restart")

# 2. Nothing set: every one of them back to its default, as the commands say it.
OWN = """GNSS integrity: receiver Gen9 (CFG-VALSET)
  receiver identity: no MON-VER answer yet
  antenna / jamming: no MON-HW or MON-RF answer yet
  faults now: none
  start a holdover on (GI): nothing - report only
  masks (GE/GC): elevation receiver's own, C/N0 floor receiver's own
  delays (CD): receiver's own
  systems (GNSS): receiver's own
GNSS survey-in (SV): off - navigation mode
  limits: SVT 300 s (build default), SVA 5.000 m (build default)
  now: no survey under way - navigation mode
GNSS restart (GR): none since boot""".split("\n")
st, fx = parse(OWN)
check(st == {"GI": "GI 0", "GE": "GE OFF", "GC": "GC OFF", "CD": "CD OFF", "GNSS": "GNSS OFF",
             "SV": "SV 0", "SVT": "SVT DEF", "SVA": "SVA DEF"}, f"nothing set: {st}")
check(fx.get("module") == "no MON-VER answer yet" and fx.get("antenna") == "no answer yet",
      f"nothing heard yet: {fx.get('module')} / {fx.get('antenna')}")

# 3. Other receivers: an F9T with two RF blocks, a 6T that states no model,
#    one that has taken no UBX, a build without the timing receiver.
st, fx = parse(["GNSS integrity: receiver Gen9 (CFG-VALSET)",
                "  receiver ZED-F9T, firmware TIM 2.20, protocol 29.20",
                "  antenna OPEN (powered), jamming CRITICAL (indicator 201/255), noise 120, AGC 900/8191",
                "  from MON-RF, 0 s ago; 2 RF blocks: dual band",
                "  spoofing: INDICATED", "  faults now: antenna jamming "])
check(fx.get("module") == "ZED-F9T, firmware TIM 2.20, protocol 29.20" and fx.get("antenna") == "OPEN (powered)"
      and fx.get("jamming") == "CRITICAL, indicator 201/255" and fx.get("rf_age") == "MON-RF, 0 s ago",
      f"F9T: {fx}")
check(fx.get("spoofing") == "INDICATED" and fx.get("faults") == "antenna jamming", "F9T: the faults")
st, fx = parse(["GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)",
                "  receiver (model not stated), protocol 14.00",
                "  software 7.03 (45970), hardware 00040007 (MON-VER)",
                "  antenna OK, jamming no monitor (indicator 0/255), noise 0, AGC 0/8191"])
check(fx.get("module") == "(model not stated), protocol 14.00" and fx.get("jamming") == "no monitor, indicator 0/255",
      f"6T: {fx}")
st, fx = parse(["GNSS integrity: the receiver has taken no UBX command since boot (a clone,",
                "  or no answer to the baud probe) - nothing is polled or set on it",
                "GNSS survey-in: not in this build (GPSDO_GPS_TIMING is off)"])
check(fx.get("generation", "").startswith("has taken no UBX") and fx.get("no_timing") == "1",
      f"no UBX, no timing: {fx}")
check("SV" not in st and "SVT" not in st, "no survey settings from a build without them")

# 4. The controls as commands, and only the differences sent.
ctl = {"sys_own": False, "sys": ["GAL", "QZSS"], "elev_own": False, "elev": 10, "cno_own": True, "cno": 20,
       "cd_own": False, "cable": 50, "user": -7, "gi": ["ANT", "SPOOF"], "timing": True, "sv": True,
       "svt_def": False, "svt": 3600, "sva_def": False, "sva": 1.0}
board, _ = parse(M8T)
cmds = commands(ctl)
check(cmds == board, f"the controls filled from the report give the report's commands: {cmds}")
check(changes(board, cmds) == [], "...so nothing is sent")
ctl2 = dict(ctl, elev=15, sva=0.25, gi=["ANT", "JAM", "SPOOF"])
check(changes(board, commands(ctl2)) == ["GE 15", "GI ANT JAM SPOOF", "SVA 0.250"],
      f"three changed, three sent, in order: {changes(board, commands(ctl2))}")
check(changes({}, cmds) == [cmds[k] for k in ("GNSS", "GE", "GC", "CD", "GI", "SV", "SVT", "SVA")],
      "nothing read from the board: all of them")
own = commands(dict(ctl, sys_own=True, elev_own=True, cd_own=True, gi=[], sv=False, svt_def=True, sva_def=True))
check(own == {"GNSS": "GNSS OFF", "GE": "GE OFF", "GC": "GC OFF", "CD": "CD OFF", "GI": "GI 0",
              "SV": "SV 0", "SVT": "SVT DEF", "SVA": "SVA DEF"}, f"everything back to its default: {own}")
check(commands(dict(ctl, sys=["SBAS", "GLO", "GAL"]))["GNSS"] == "GNSS GPS,GAL,GLO,SBAS",
      "systems in the firmware's order, GPS always")
check("SV" not in commands(dict(ctl, timing=False)), "no survey commands to a build without the timing receiver")

# 6. A module that lost its settings by itself and was set up again (build 72):
#    the report's line for it, and the one for a set-up still waiting - as
#    gpsdo_gps.cpp's gnss_survey_report() writes them.
fw = os.path.join(here, "..", "..", "GPSDO_FreeRTOS", "gpsdo_gps.cpp")
if os.path.exists(fw):
    fsrc = open(fw, encoding="utf-8").read()
    check('"  set up again (lost settings): last %lu %s ago, %s, took %lu s; %u since boot"' in fsrc and
          '"  set up again (lost settings): asked for - waiting for a calibration, or 10 min since the last"' in fsrc,
          "the firmware's two lines, as this test has them")
st, fx = parse(M8T + ["  set up again (lost settings): last 3 min ago, its survey-in had stopped, took 21 s; 1 since boot"])
check(fx.get("resetup") == "last 3 min ago, its survey-in had stopped, took 21 s; 1 since boot",
      f"set up again: {fx.get('resetup')}")
check(fx.get("restart") == "last 2 min ago, hot start, took 9 s; 1 since boot" and st == parse(M8T)[0],
      "...beside GR's line, and no setting taken from it")
st, fx = parse(M8T + ["  set up again (lost settings): last 15 min ago, no NMEA for 10 s, took 24 s; 2 since boot",
                      "  set up again (lost settings): asked for - waiting for a calibration, or 10 min since the last"])
check(fx.get("resetup") == "last 15 min ago, no NMEA for 10 s, took 24 s; 2 since boot\n"
                           "asked for - waiting for a calibration, or 10 min since the last",
      f"the last one, and one waiting: {fx.get('resetup')!r}")
check("resetup" not in parse(M8T)[1], "none since boot: nothing")

# 5. Nothing in the report is a position, and the parse takes none from a
#    position line that strays into it.
st, fx = parse(M8T + ["Lat: 0.000000  Lon: 0.000000  Alt: 0.0m  Sat:12  HDOP:TIME"])
check(not any("Lat" in v or "Lon" in v for v in list(st.values()) + list(fx.values())), "no position taken")

# 6. The receiver's own lines, which the tab follows while it restarts: its
#    name at their head from build 74, LEA-T up to build 73 (RX_LINE_RE).
rx = ns["RX_LINE_RE"]
for s in ("LEA-T: survey-in command accepted",
          "LEA-M8T: receiver now: survey valid=0 active=0 dur=0s acc=0mm, fix 3D",
          "ZED-F9T: Time Mode off first (CFG-VALSET), for a survey anew",
          "NEO-M8N: not a timing receiver - no survey-in is sent to it; navigation mode",
          "MAX-M10S: receiver at boot: no survey status, fix 3D",
          "u-blox 6: starting survey-in (Time Mode)",
          "u-blox M8: svin dur=12s acc=40000mm valid=0 active=1"):
    check(rx.match(s) is not None, "a receiver's line: " + s[:40])
for s in ("PWM-10: 40940", "GNSS: set up again in 21 s", "GNSS restart: done in 9 s",
          "KAL: from CT/LC  res 0.84ns", "UBX: CFG-NAV5 ACK", "Freq: 10000000 Hz",
          "u-blox 6/7/8 (CFG-NAV5/TP5)"):
    check(rx.match(s) is None, "not a receiver's line: " + s[:40])

# 7. A restart's first line, however it was asked for (GR_START_RE, build 75):
#    the tab follows a GR typed in the command box as one from its buttons.
gr = ns["GR_START_RE"]
for s, start in (("GR: restarting the receiver, hot start - the loop holds over until it is back", "hot"),
                 ("GR: restarting the receiver, COLD start - the loop holds over until it is back", "COLD")):
    m = gr.match(s)
    check(m is not None and m.group(1) == start, "a restart begins: " + start)
for s in ("GR: a restart is under way - wait for it", "GR: not during a calibration",
          "GNSS restart: hot start - holdover first", "    then: set up as at boot, GE GC CD GNSS sent again"):
    check(gr.match(s.strip()) is None, "not a restart's first line: " + s.strip()[:40])

# 8. The systems' boxes with the systems left to the module (build 75): what
#    it uses now, not GPS alone - Marek's M8T on GPS+QZSS, 26.11.
shown = ns["gnss_sys_shown"]
own = """  systems (GNSS): receiver's own
    the receiver now: GPS+QZSS""".split("\n")
st, fx = parse(own)
check(st.get("GNSS") == "GNSS OFF" and shown(st, fx) == ["GPS", "QZSS"],
      f"module's own systems shown as it has them: {shown(st, fx)}")
st, fx = parse(M8T)
check(shown(st, fx) == ["GPS", "GAL", "QZSS"], f"the board's own setting shown: {shown(st, fx)}")
check(shown({"GNSS": "GNSS OFF"}, {}) == [] and shown({"GNSS": "GNSS OFF"}, {"systems_now": "none"}) == [],
      "module's own, nothing said yet: no box")

# 9. The signals (GSIG, build 75), as gpsdo_gnss.cpp prints them for a
#    ZED-F9T-00B (gnssglue_test runs the firmware's side): the lists broken
#    after a comma and put back together; a board without GSIG, and a module
#    without signals, sent no GSIG and offered no box.
F9 = """GNSS integrity: receiver Gen9 (CFG-VALSET)
  receiver ZED-F9T, firmware TIM 2.20, protocol 29.20
  systems (GNSS): receiver's own
    the receiver now: GPS+GAL+GLO+BDS+QZSS
  signals (GSIG): receiver's own
    the receiver now: GPS L1CA+L2C, GAL E1+E5B, GLO L1+L2, BDS B1+B2,
                      QZSS L1CA+L2C, SBAS L1CA
    also on the receiver, off: QZSS L1S
GNSS survey-in (SV): on""".split("\n")
join, names = ns["gnss_join"], ns["gnss_sig_names"]
sshown, have = ns["gnss_sig_shown"], ns["gnss_sig_have"]
check(len(join(F9)) == len(F9) - 1 and join(F9)[5].endswith("BDS B1+B2, QZSS L1CA+L2C, SBAS L1CA"),
      f"a list over two lines read as one: {join(F9)[5]!r}")
check(join(["  faults now: none", "      x"]) == ["  faults now: none", "      x"], "nothing else joined")
st, fx = parse(F9)
check(st.get("GSIG") == "GSIG OFF" and st.get("GNSS") == "GNSS OFF" and fx.get("systems_now") == "GPS+GAL+GLO+BDS+QZSS",
      f"F9T, the module's own: {st}")
check(fx.get("signals_now") == "GPS L1CA+L2C, GAL E1+E5B, GLO L1+L2, BDS B1+B2, QZSS L1CA+L2C, SBAS L1CA"
      and fx.get("signals_off") == "QZSS L1S", f"what it runs, and has off: {fx.get('signals_now')} / {fx.get('signals_off')}")
check(sshown(st, fx) == ["GPS_L2C", "GAL_E5B", "GLO_L2", "BDS_B2", "QZSS_L2C", "SBAS_L1CA"], f"its boxes: {sshown(st, fx)}")
h = have(fx)
check("QZSS_L1S" in h and "GPS_L2C" in h and "GPS_L5" not in h and "GAL_E5A" not in h,
      f"the boxes it can take - an L1/L2 module: no L5 ({sorted(h)})")
check(names("none") == set() and names("GPS L1CA+L5, SBAS L1CA") == {"GPS_L1CA", "GPS_L5", "SBAS_L1CA"}, "names")
L1 = ["  signals (GSIG): GPS L1CA, GAL E1, GLO L1, BDS B1, QZSS L1CA",
      "    the receiver now: GPS L1CA, GAL E1, GLO L1, BDS B1, QZSS L1CA",
      "    also on the receiver, off: GPS L2C, GAL E5B, GLO L2, BDS B2, QZSS L1S+L2C"]
st, fx = parse(L1)
check(st == {"GSIG": "GSIG L1"} and sshown(st, fx) == [], f"GSIG L1: {st}")
two = ["  signals (GSIG): GPS L1CA+L2C, GAL E1+E5B, GLO L1, BDS B1, QZSS L1CA+L1S,",
       "                  SBAS L1CA",
       "    the receiver now: GPS L1CA+L2C, GAL E1+E5B, GLO L1, BDS B1, QZSS L1CA+L1S,",
       "                      SBAS L1CA"]
st, fx = parse(two)
check(st == {"GSIG": "GSIG GPS_L2C,GAL_E5B,QZSS_L1S,SBAS_L1CA"}, f"a setting of its own, over two lines: {st}")
check(sshown(st, fx) == ["GPS_L2C", "GAL_E5B", "QZSS_L1S", "SBAS_L1CA"], "its boxes")
st, fx = parse(M8T + ["  signals (GSIG): receiver's own"])
check(st.get("GSIG") == "GSIG OFF" and have(fx) == set(), "an M8T: GSIG known, no signal to offer")
check(have(parse(M8T)[1]) == set(), "a board from before build 75: none either")
sig = dict(ctl, sig_fw=True, sig_own=False, sig=["QZSS_L1S", "GPS_L2C", "GAL_E5B"])
check(commands(sig)["GSIG"] == "GSIG GPS_L2C,GAL_E5B,QZSS_L1S", f"the command, in order: {commands(sig)['GSIG']}")
check(commands(dict(sig, sig=[]))["GSIG"] == "GSIG L1" and commands(dict(sig, sig_own=True))["GSIG"] == "GSIG OFF",
      "L1 alone; the module's own")
check("GSIG" not in commands(dict(sig, sig_fw=False)), "no GSIG to a board that does not print it")
board, _ = parse(F9)
c9 = commands(dict(sig, sig_own=True, sys_own=True))
check([c for c in changes(board, c9) if c.startswith(("GSIG", "GNSS"))] == [], "the module's own on both: not sent")
c9 = commands(dict(sig, sys_own=True))
check(changes(board, c9)[0] == "GSIG GPS_L2C,GAL_E5B,QZSS_L1S", f"GSIG right after GNSS: {changes(board, c9)}")
check(ns["GNSS_CMD_ORDER"].index("GSIG") == ns["GNSS_CMD_ORDER"].index("GNSS") + 1, "GSIG after GNSS")
# what GSIG takes, the firmware's own words: every name the tab sends
fwg = os.path.join(here, "..", "..", "GPSDO_FreeRTOS", "gpsdo_gnss.cpp")
if os.path.exists(fwg):
    g = open(fwg, encoding="utf-8").read()
    tab = re.findall(r'\{ UBXM_SIG_(\w+?)_(\w+?), +UBXM_K_\w+, +UBXM_SYS_(\w+), +"(\w+)" +\}', g)
    fw = {f"{sysn}_{nm}" for _s, _n, sysn, nm in tab}
    check(len(tab) == 16 and set(ns["GNSS_SIG_EXTRAS"]) <= fw, f"the tab's names are the firmware's ({len(tab)})")

print(f"tuner_gnss_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
