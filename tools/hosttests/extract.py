#!/usr/bin/env python3
"""extract.py - pull builds 68-69's new code paths out of the firmware, verbatim.

    extract.py SKETCH_DIR OUT_DIR

The tests must exercise the FIRMWARE, not a transcription of it, or they stop
being evidence the moment the two drift apart (the rule of
tools/uptime_test_extract.py). So the code is copied out of the sources as it
stands and changed only where a host build needs it - a block from inside a task
loop becomes the body of a function, and the one `return;` that leaves LC
becomes `return false;`. Each piece is found by text that names it, and the
script fails loudly if that text has moved.

Writes into OUT_DIR:
  holdover.inc  the REF_* limits, ref_pps_within(), the picDIV arm step and the
                auto-holdover step of vControlTask (gpsdo_control.cpp)
  lcland.inc    LC's arm-once-and-wait block of do_ltic_calibrate()
  report.inc    the report budgets, report_write_one() and report_write();
                the report buffer's size and margin, sa(), s2(), su64() and how many
                single characters each report writes (gpsdo_tasks.cpp)
  lm75.inc      lm75_read() (gpsdo_tasks.cpp)
  tunnel.inc    one pass of the GPS tunnel: tunnel_pass(), the copy loop and
                "T 0" typed into it (gpsdo_gps.cpp, build 75)
  kfdist.inc    build 69's disturbance test kf_dist_step() and KF's byte in the
                A13 record (gpsdo_algorithms.cpp)
  fwcheck.inc   build 72's flash check: the CRC that reads the reference word
                as erased, the recorded word and the verdict (gpsdo_build.cpp)
  setbak.inc    build 72's settings backup: the hex and CRC helpers and the
                EB / EL branches of dispatch() (gpsdo_cli.cpp)
  dacpark.inc   build 69's pwm_park() and dac_emit(), the one place a code
                reaches the pins (gpsdo_dac.cpp)
  svinboot.inc  build 72's survey-in check at boot: the NAV-STATUS decode and
                the decision whether to start a survey (gpsdo_gps.cpp)
  svinpoll.inc  ...and the polls that ask the receiver: send_ubx(), ubx_cksum(),
                poll_feed() (build 75), ubx_poll_svin() and ubx_poll_navstatus()
                (gpsdo_gps.cpp)
  gpssetup.inc  build 72's receiver set-up and its restart (GR): all of
                gpsdo_gps.cpp from the survey-in's limits to the end of
                ubx_config(), and from the baud candidates to the end - the
                file without the tunnel and the GPS task's loop
  svlimits.inc  ...and SVA's reading of metres, cli_metres_mm() (gpsdo_cli.cpp)
  ledbusy.inc   build 73's led_busy_frame(): what the LED clocks show while a
                procedure runs (gpsdo_tasks.cpp)
  lcmaths.inc   build 79's LC maths: the counter trace over the transit, its
                checks, and the ramp fit with and without the receiver's
                sawtooth - the block between the LC MATHS markers
                (gpsdo_control.cpp)
"""
import os, sys

sk, out = sys.argv[1], sys.argv[2]
def load(name):
    return open(os.path.join(sk, name), encoding="utf-8").read().replace("\r\n", "\n")
ctl, tsk, gps = load("gpsdo_control.cpp"), load("gpsdo_tasks.cpp"), load("gpsdo_gps.cpp")
alg, dac = load("gpsdo_algorithms.cpp"), load("gpsdo_dac.cpp")

def braces(src, i):
    """The text from the first '{' at or after i up to its matching '}'."""
    j = src.index("{", i)
    d = 0
    for k in range(j, len(src)):
        if src[k] == "{": d += 1
        elif src[k] == "}":
            d -= 1
            if d == 0:
                return src[j:k + 1]
    sys.exit("extract.py: unbalanced braces")

def find(src, text, what):
    i = src.find(text)
    if i < 0:
        sys.exit("extract.py: cannot find %s - the firmware moved, update the test" % what)
    if src.find(text, i + 1) >= 0:
        sys.exit("extract.py: %s is not unique - update the test" % what)
    return i

def function(src, sig, what):
    i = find(src, sig, what)
    return src[i:i + len(sig)] + " " + braces(src, i + len(sig))

# ---- holdover.inc ----------------------------------------------------------
i = find(ctl, "#define REF_PPS_FRESH_MS", "the REF_* limits")
j = find(ctl, "static inline bool ref_pps_within(uint32_t ms)", "ref_pps_within()")
limits = ctl[i:j]
refpps = function(ctl, "static inline bool ref_pps_within(uint32_t ms)", "ref_pps_within()")
i = find(ctl, "#ifdef GPSDO_PICDIV\n        if (xEventGroupGetBits(xSysEvents) & EVT_ARM_PICDIV) {",
         "the picDIV arm step")
i += len("#ifdef GPSDO_PICDIV\n")
k = ctl.index("\n#else", i)
arm = ctl[i:k]
i = find(ctl, "        /* ---- Auto-holdover: engage on reference loss", "the auto-holdover step")
k = ctl.index("            /* ---- Timezone:", i)
hold = ctl[i:k] + "        }\n"          # close the block the timezone code shares
with open(os.path.join(out, "holdover.inc"), "w") as f:
    f.write(limits + refpps + "\n\nstatic void arm_step(void)\n{\n" + arm +
            "\n}\n\nstatic void holdover_step(void)\n{\n" + hold + "}\n")

# ---- lcland.inc ------------------------------------------------------------
i = find(ctl, "#define LC_RAMP_WAIT_S", "LC_RAMP_WAIT_S")
waitdef = ctl[i:ctl.index("\n", i) + 1]
i = find(ctl, "        /* ARM ONCE, THEN LET THE SWEEP CARRY THE PHASE IN", "LC's landing block")
i = ctl.index("*/", i) + 2
block = braces(ctl, i)
ret = "                return;\n"
if block.count(ret) != 1:
    sys.exit("extract.py: LC's landing block no longer has exactly one return - update the test")
block = block.replace(ret, "                return false;\n")
with open(os.path.join(out, "lcland.inc"), "w") as f:
    f.write(waitdef + "\nstatic bool lc_land(uint16_t ramp_pwm, double lc_prev)\n{\n" +
            block + "\n    return true;\n}\n")

# ---- report.inc ------------------------------------------------------------
i = find(tsk, "#define REPORT_USB_BUDGET_MS", "the report budgets")
budgets = tsk[i:tsk.index("static bool report_write_one(", i)]
rw = function(tsk, "static bool report_write_one(Stream &port, const uint8_t *buf, int n,\n"
                   "                             uint32_t budget_ms)", "report_write_one()")
disp = function(tsk, "static bool report_write(const uint8_t *buf, int n)", "report_write()")
# The buffer the reports are built in: its size, the margin sa() keeps, sa()
# and s2() themselves, and a count of the single characters each report writes
# straight into the buffer (every `buf[p++] =`, and two for every s2()). The
# test holds the margin against that count.
import re
i = find(tsk, "#define SBUF_SIZE", "SBUF_SIZE")
sbuf = tsk[i:tsk.index("\n", i) + 1]
i = find(tsk, "#define SBUF_TAIL", "SBUF_TAIL")
sbuf += tsk[i:tsk.index("\n", i) + 1]
sa = function(tsk, "static int sa(char *buf, int pos, const char *s)", "sa()")
s2 = function(tsk, "static int s2(char *buf, int pos, uint8_t v)", "s2()")
su64 = function(tsk, "static int su64(char *buf, int pos, uint64_t v)", "su64()")
def singles(sig, what):
    b = braces(tsk, find(tsk, sig, what))
    return len(re.findall(r"buf\[p\+\+\]\s*=", b)) + 2 * len(re.findall(r"\bs2\s*\(\s*buf", b))
counts = ("#define TAB_SINGLES %d\n#define HUMAN_SINGLES %d\n" %
          (singles("static void print_tab_report(", "print_tab_report()"),
           singles("static void print_human_report(", "print_human_report()")))
with open(os.path.join(out, "report.inc"), "w") as f:
    f.write(budgets + rw + "\n\n" + disp + "\n\n" + sbuf + sa + "\n\n" + s2 + "\n\n" + su64 + "\n" + counts)

# ---- lm75.inc --------------------------------------------------------------
with open(os.path.join(out, "lm75.inc"), "w") as f:
    f.write(function(tsk, "static bool lm75_read(float *out_c)", "lm75_read()") + "\n")
# ---- ledbusy.inc (build 73) ------------------------------------------------
with open(os.path.join(out, "ledbusy.inc"), "w") as f:
    f.write(function(tsk, "static bool led_busy_frame(uint8_t d[4])", "led_busy_frame()") + "\n")
# ---- tunnel.inc ------------------------------------------------------------
i = find(gps, "#define TUNNEL_ESC_QUIET_MS", "the tunnel's pass")
k = find(gps, "static void run_tunnel_mode(void)", "run_tunnel_mode()")
with open(os.path.join(out, "tunnel.inc"), "w") as f:
    f.write(gps[i:k])
# ---- kfdist.inc (build 69) -------------------------------------------------
i = find(alg, "#define KF_DIST_CALM_S", "KF_DIST_CALM_S")
sig = "static uint16_t kf_fast_from_byte(uint8_t b)"
j = find(alg, sig, "kf_fast_from_byte()")
with open(os.path.join(out, "kfdist.inc"), "w") as f:
    f.write(alg[i:j] + function(alg, sig, "kf_fast_from_byte()") + "\n")
# ---- dacpark.inc (build 69) ------------------------------------------------
i = find(dac, "#if defined(GPSDO_DAC_EXT)\n/* THE PWM PIN WHILE THE AD5680 IS LIVE", "pwm_park()")
sig = "static void dac_emit(uint32_t code24, uint16_t code16)\n{"
j = find(dac, sig, "dac_emit()")
with open(os.path.join(out, "dacpark.inc"), "w") as f:
    f.write(dac[i:j] + "static void dac_emit(uint32_t code24, uint16_t code16)\n" +
            braces(dac, j) + "\n")
# ---- setbak.inc (build 72) -------------------------------------------------
# The settings backup: the pure helpers and the buffer, as they stand, and the
# EB / EL branches of dispatch() wrapped into a function of the verb and the
# argument - the same two strings dispatch() has when it reaches them.
cli = load("gpsdo_cli.cpp")
i = find(cli, "#define SB_LINE_BYTES", "SB_LINE_BYTES")
j = find(cli, "/* -----------------------------------------------------------------------\n * Help text", "the help text")
a = find(cli, '    if (cli_ieq(verb, "EB")) {', "the EB branch")
b = find(cli, '    if (cli_ieq(verb, "ER")) {', "the ER branch")
with open(os.path.join(out, "setbak.inc"), "w") as f:
    f.write(cli[i:j] + "\nstatic void sb_dispatch(const char *verb, char *arg)\n{\n" + cli[a:b] + "}\n")
# ---- fwcheck.inc (build 72) ------------------------------------------------
# The flash check's pure part: the CRC table, the CRC that reads the reference
# word as erased, the recorded word and the verdict (gpsdo_build.cpp).
bld = load("gpsdo_build.cpp")
a = find(bld, "/* -- fw_crc_skip() to fw_check_decide()", "the pure part")
z = find(bld, "/* -- end of the pure part -- */", "the end of the pure part")
with open(os.path.join(out, "fwcheck.inc"), "w") as f:
    f.write(bld[a:z] + "\n")
# ---- svinboot.inc (build 72) -----------------------------------------------
# The survey-in check at boot: the NAV-STATUS decode and the decision whether a
# receiver is already in Time Mode (gpsdo_gps.cpp).
a = find(gps, "/* -- navstatus_decode() and svin_boot_decide()", "the survey check's pure part")
z = find(gps, "/* -- end of the survey check's pure part -- */", "the end of the survey check's pure part")
with open(os.path.join(out, "svinboot.inc"), "w") as f:
    f.write(gps[a:z] + "\n")
# ...and the polls that ask the receiver, for the test's scripted one: TIM-SVIN
# and NAV-STATUS, with send_ubx() and ubx_cksum() under them.
with open(os.path.join(out, "svinpoll.inc"), "w") as f:
    for sig, what in (
            ("static void send_ubx(const uint8_t *msg, uint8_t len)", "send_ubx()"),
            ("static void ubx_cksum(uint8_t *msg, uint8_t len)", "ubx_cksum()"),
            ("static void poll_feed(uint8_t b)", "poll_feed()"),
            ("static bool ubx_poll_svin(uint32_t *dur, uint32_t *acc_mm,\n"
             "                          bool *valid, bool *active)", "ubx_poll_svin()"),
            ("static bool ubx_poll_navstatus(uint8_t *fix, bool *fix_ok)", "ubx_poll_navstatus()")):
        f.write(function(gps, sig, what) + "\n\n")
# ---- gpssetup.inc (build 72) ---------------------------------------------
# The receiver's set-up at boot and its restart (GR), against the test's
# simulated receiver: the file as it stands, less the tunnel and vGpsTask.
a = find(gps, "/* ---- the survey-in's limits (SVT / SVA, build 72) ----", "the survey-in's limits")
b = find(gps, "/* ---- Tunnel mode ----\n * run_tunnel_mode", "the tunnel")
c = find(gps, "/* Candidate baud rates, most likely first.", "the baud candidates")
with open(os.path.join(out, "gpssetup.inc"), "w") as f:
    f.write(gps[a:b] + "\n" + gps[c:] + "\n")
with open(os.path.join(out, "svlimits.inc"), "w") as f:
    f.write(function(cli, "static bool cli_metres_mm(const char *s, uint32_t *mm)", "cli_metres_mm()") + "\n")
# ---- lcmaths.inc (build 79) ------------------------------------------------
a = find(ctl, "/* ---- LC MATHS (build 79)", "LC's maths")
z = find(ctl, "/* ---- end of LC MATHS ---- */", "the end of LC's maths")
with open(os.path.join(out, "lcmaths.inc"), "w") as f:
    f.write(ctl[a:z] + "\n")
print("extract.py: holdover.inc lcland.inc report.inc lm75.inc tunnel.inc kfdist.inc dacpark.inc setbak.inc fwcheck.inc svinboot.inc svinpoll.inc gpssetup.inc svlimits.inc lcmaths.inc")
