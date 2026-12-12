#!/usr/bin/env python3
"""testmode_test.py - test mode (TEST, build 72) writes nothing to the flash.

Marek's choice: in test mode every flash write is refused - ES, the erases,
the restore, the calibrations, and every setting that saves itself - before
the command changes anything. So, against the sources as they stand:

  1. every console handler in gpsdo_cli.cpp that writes the flash is refused
     in test mode: its verb is in TEST_REFUSE_ALWAYS, TEST_REFUSE_CAL or
     TEST_REFUSE_SETTING, or it is one of the two forms cli_test_refuses()
     names itself (LRN R, SPAN CLR). A new command that saves itself fails
     here until it is listed;
  2. the dispatcher asks cli_test_refuses() before its first handler, and the
     auto-save helper says "not saved" in test mode instead of failing;
  3. the flash ring refuses a write and a wipe in test mode
     (gpsdo_flash_ring.cpp) - the guarantee behind the list;
  4. cli_test_refuses() itself, lifted out of gpsdo_cli.cpp with cli_ieq(),
     compiled and run: what it refuses, for which reason (the flash, or a
     calibration), and what it lets through (HM RESET, the reports);
  5. the TEST, SP and KP/KI/KD/IL branches of dispatch(), lifted with the
     gate and the save hints and run as a session: ON and OFF and what each
     refuses (a calibration running or asked for, the warm-up, a save under
     way, a busy mutex), SP in the test, ES and a setting that saves itself
     refused with nothing written, a calibration refused as one, the code put
     back to the last of its 24 bits at OFF - the flush asked for and the
     pending step dropped while test mode still holds, no loop word until the
     first step - the minutes across the wrap of millis(), and a gain set or
     refused ending with its ES PID hint (build 73), in the test and out;
  6. the gates elsewhere, as they read: the control task (calibrations, the
     span jumper, the step, algorithm 9's holdover, the live store, no step
     while a flush waits), the correction statistics, the TFT's lock verdict,
     the 6-digit TM1637's cache, the holdover model (steering stopped, and
     decided again at TEST OFF in a holdover) and the live store.

    python3 testmode_test.py [path to the sketch folder]
"""
import os, re, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
sk = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "GPSDO_FreeRTOS")
if not os.path.isfile(os.path.join(sk, "gpsdo_cli.cpp")):
    sk = os.path.join(here, "..", "..")
def read(name):
    return open(os.path.join(sk, name), encoding="utf-8").read().replace("\r\n", "\n")
cli, ring = read("gpsdo_cli.cpp"), read("gpsdo_flash_ring.cpp")

fails = checks = 0
def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)

# ---- the three lists
def strings(name):
    m = re.search(r"static const char \*const " + name + r"\[\]\s*=\s*\{(.*?)\};", cli, re.S)
    return set(re.findall(r'"([^"]+)"', m.group(1))) if m else set()
always, cal, setting = strings("TEST_REFUSE_ALWAYS"), strings("TEST_REFUSE_CAL"), strings("TEST_REFUSE_SETTING")
check({"ES", "EE", "EL", "CR"} <= always, f"the saves, erases and restore always: {sorted(always)}")
check({"C", "CT", "LC"} <= cal, f"the calibrations always: {sorted(cal)}")

# ---- 1. every handler that writes the flash is listed
SAVES = re.compile(r"\b(cli_autosaved|kf_store_save|settings_save\w*|persist_erase|settings_import|"
                   r"span_clear|live_store_request_save|flash_ring_write|flash_ring_wipe)\s*\(")
starts = [m.start() for m in re.finditer(r"\n    if \(cli_ieq\(verb", cli)] + [len(cli)]
savers = {}
for a, b in zip(starts, starts[1:]):
    blk = cli[a:b]
    calls = sorted(set(SAVES.findall(blk)))
    if calls:
        for v in re.findall(r'cli_ieq\(\s*verb\s*,\s*"([^"]+)"', blk.split("{", 1)[0]):
            savers[v.upper()] = calls
check(len(savers) >= 20, f"the handlers that save, found ({len(savers)})")
for v, calls in sorted(savers.items()):
    special = v in ("LRN", "SPAN") and re.search(r'cli_ieq\(verb, "' + v + r'"\) && \(arg\[0\]', cli)
    check(v in always or v in cal or v in setting or special,
          f"{v} writes the flash ({', '.join(calls)}) and test mode does not refuse it")

# ---- 2. asked before the first handler; the auto-save helper knows
gate = cli.find("    if (g_test_mode) {\n        const int why = cli_test_refuses(verb, arg);")
first = cli.find("/* ---- version ---- */")
check(gate != -1 and first != -1 and gate < first, "cli_test_refuses() asked before the first handler")
m = re.search(r"static void cli_autosaved\(.*?\n\}", cli, re.S)
check(m is not None and "if (g_test_mode)" in m.group(0) and "not saved - test mode" in m.group(0),
      "cli_autosaved() says 'not saved' in test mode")

# ---- 3. the ring refuses
def body(src, sig):
    i = src.find(sig)
    return src[i:src.find("\n}\n", i)] if i != -1 else ""
check(re.search(r"\n    if \(!s_ready \|\| g_test_mode\) return false;", body(ring, "bool flash_ring_write(")),
      "flash_ring_write() refuses in test mode, first thing")
check(re.search(r"\n    if \(g_test_mode\) return false;", body(ring, "bool flash_ring_wipe(")),
      "flash_ring_wipe() refuses in test mode, first thing")

# ---- 4. cli_test_refuses(), compiled and run
def lift(sig):
    i = cli.index(sig)
    return cli[i:cli.index("\n}\n", i) + 3]
def between(start, end):
    i = cli.index(start)
    return cli[i:cli.index(end, i)]
lists = between("static const char *const TEST_REFUSE_ALWAYS[]", "static int cli_test_refuses(")
CASES = [  # verb, arg (None = bare), 0 let through / 1 the flash / 2 a calibration
    ("ES", None, 1), ("es", "GNSS", 1), ("EE", None, 1), ("EL", "0 00AB", 1), ("CR", "YES", 1),
    ("C", None, 2), ("CT", None, 2), ("LC", None, 2), ("ct", "x", 2),
    ("TZ", "Adelaide", 1), ("SVT", "600", 1), ("SVA", "1.5", 1), ("BL", "80", 1),
    ("HM", "1", 1), ("HM", "X BMP", 1), ("HM", "RESET", 0), ("hm", "reset", 0),
    ("KR", "0", 1), ("kt", "300", 1), ("GNSS", "GPS,GAL", 1), ("LRN", "R", 1), ("SPAN", "CLR FULL", 1),
    ("TZ", None, 0), ("SVT", None, 0), ("HM", None, 0), ("GI", None, 0), ("KL", None, 0),
    ("SP", "30000", 0), ("up1", None, 0), ("dp10", None, 0), ("LRN", "1", 0), ("SPAN", None, 0),
    ("F", None, 0), ("ER", None, 0), ("LA", "11", 0), ("TEST", "OFF", 0), ("MH", None, 0),
    ("GR", "COLD", 0), ("V", None, 0), ("LG", "0.3", 0), ("DAC", "PWM", 0),
]
WHY = {0: "let through", 1: "refused (the flash)", 2: "refused (a calibration)"}
prog = ["#include <cstdio>", "#include <cstddef>", lift("static bool cli_ieq("), lists,
        lift("static int cli_test_refuses("), "int main() {"]
for v, a, _ in CASES:
    arg = '"%s"' % a if a else "NULL"
    prog.append('  printf("%%d\\n", cli_test_refuses("%s", %s));' % (v, arg))
prog.append("  return 0;\n}\n")
with tempfile.TemporaryDirectory() as d:
    src = os.path.join(d, "t.cpp")
    open(src, "w").write("\n".join(prog))
    exe = os.path.join(d, "t")
    r = subprocess.run([os.environ.get("CXX", "g++"), "-std=gnu++17", "-w", src, "-o", exe],
                       capture_output=True, text=True)
    check(r.returncode == 0, "cli_test_refuses() compiles on its own: " + r.stderr[:300])
    if r.returncode == 0:
        got = subprocess.run([exe], capture_output=True, text=True).stdout.split()
        check(len(got) == len(CASES), "one answer per case")
        for (v, a, want), g in zip(CASES, got):
            check(int(g) == want, f"{v} {a or ''}: {WHY.get(int(g), g)}, should be {WHY[want]}")

# ---- 5. TEST and SP as dispatch() runs them, against stubs that count
helpers = between("static bool s_cli_rejected = false;", "static void cli_manual_save(") + lift("static void cli_manual_save(")
gate = between("    /* Test mode (TEST, build 72) writes nothing to the flash: a command that", "    /* ---- version ---- */")
sp = between('    if (cli_ieq(verb, "SP")) {', "    /* ---- LA <0-12> ---- */")
tb = between("    /* ---- TEST [ON|OFF] - test mode (build 72) ----", "    /* ---- arm picDIV ---- */")
kp = between("    /* ---- KP/KI/KD/IL n val", "    /* ====================================================================\n     * Algorithm 10 (LTIC)")
STUBS = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
static std::vector<std::string> g_out; static std::string g_cur;
static void cli_puts(const char *s) { g_cur += s; }
static void cli_putln(const char *s) { g_cur += s; g_out.push_back(g_cur); g_cur.clear(); }
static void cli_putintln(int v) { char b[16]; snprintf(b, sizeof b, "%d", v); cli_putln(b); }
static void cli_putfloatln(float v, int d) { char b[32]; snprintf(b, sizeof b, "%.*f", d, (double)v); cli_putln(b); }
static struct { double Kp, Ki, Kd, I_LIMIT; } g_pid[10];
volatile bool g_test_mode = false, g_calib_active = false, g_warmup_active = false;
static uint32_t g_ms = 0; static uint32_t millis(void) { return g_ms; }
static uint32_t g_dac24 = 0;                                  /* the code on the pin */
static void gpsdo_dac_write16(uint16_t v) { g_dac24 = (uint32_t)v << 8; }
static void gpsdo_dac_write24(uint32_t v) { g_dac24 = v; }
static uint32_t gpsdo_dac_last24(void) { return g_dac24; }
static uint16_t gpsdo_dac_last16(void) { uint32_t v = (g_dac24 + 128u) >> 8; return (uint16_t)(v > 65535u ? 65535u : v); }
static struct { uint16_t pwm_output; char trendstr[5]; bool holdover_mode; } gCtrl;
/* The flush flag remembers whether test mode still held when it was asked for. */
struct FlushFlag {
    bool v = false, test_at_set = false;
    FlushFlag &operator=(bool b) { v = b; if (b) test_at_set = g_test_mode; return *this; }
    operator bool() const { return v; }
};
static struct { FlushFlag flush_requested; bool must_adjust; } gFreq;
static int xCtrlMutex = 1, xFreqMutex = 2; static bool g_busy_ctrl = false, g_busy_freq = false;
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
static int xSemaphoreTake(int m, int) { return (m == 2 ? g_busy_freq : g_busy_ctrl) ? 0 : pdTRUE; }
static int xSysEvents; static unsigned g_bits = 0;       /* calibrations asked for */
static unsigned xEventGroupGetBits(int) { return g_bits; }
#define EVT_NEED_CALIBRATION  (1u << 0)
#define EVT_NEED_TUNE         (1u << 6)
#define EVT_NEED_LTIC_CAL     (1u << 7)
static void xSemaphoreGive(int) {}
static int g_ls_manual = 0, g_span_manual = 0, g_saves = 0, g_tz = 0;
static bool g_ls_pending = false;
static void live_store_note_manual(void) { g_ls_manual++; }
static bool live_store_save_pending(void) { return g_ls_pending; }
static void span_note_manual(void) { g_span_manual++; }
#define DEFAULT_PWM_OUTPUT 32768
typedef int settings_partial_t;
static bool settings_save_partial(settings_partial_t) { g_saves++; return true; }
"""
MAIN = r"""
static void dispatch(const char *v, const char *a)
{
    char vb[16], ab[40]; strcpy(vb, v); char *verb = vb; char *arg = NULL;
    if (a) { strcpy(ab, a); arg = ab; }
    g_out.clear();
    s_cli_rejected = false;
@GATE@
@SP@
@TEST@
    if (cli_ieq(verb, "TZ")) {             /* a setting that saves itself, as TZ does */
        if (arg) { g_tz++; cli_putln("TZ set"); cli_autosaved(0, "TZ"); }
        else cli_putln("TZ: UTC");
        return;
    }
@KP@
    cli_putln("Unknown command");
}
static int checks = 0, fails = 0;
static void check(bool c, const char *what)
{
    checks++;
    if (!c) { fails++; printf("FAIL: %s\n", what); for (auto &l : g_out) printf("   | %s\n", l.c_str()); }
}
static bool said(const char *s) { for (auto &l : g_out) if (l == s) return true; return false; }
static bool hinted(void) { for (auto &l : g_out) if (l.find("[not saved") != std::string::npos) return true; return false; }
int main()
{
    g_dac24 = (31850u << 8) | 77u; gCtrl.pwm_output = 31850; strcpy(gCtrl.trendstr, "LOCK");
    dispatch("TEST", NULL);
    check(said("TEST: off - the loop runs (TEST ON: test mode)"), "TEST bare, off");
    dispatch("TZ", "Adelaide");
    check(g_tz == 1 && g_saves == 1 && said("  [auto-saved: TZ]"), "TZ out of test mode: set and saved");
    dispatch("KP", "7 1200");
    check(g_pid[7].Kp == 1200.0 && said("Algo 7 KP=1200.000000") && said("  [not saved — run 'ES PID' to keep it]"),
          "KP set: the value, then the ES PID hint");
    dispatch("ki", "3 0.5");
    check(g_pid[3].Ki == 0.5 && said("Algo 3 ki=0.500000") && said("  [not saved — run 'ES PID' to keep it]"),
          "ki set, lower case: the same");
    dispatch("KD", "4 2"); check(g_pid[4].Kd == 2.0 && said("  [not saved — run 'ES PID' to keep it]"), "KD set: the hint");
    dispatch("IL", "9 500"); check(g_pid[9].I_LIMIT == 500.0 && said("  [not saved — run 'ES PID' to keep it]"), "IL set: the hint");
    dispatch("IL", "9 50");
    check(g_pid[9].I_LIMIT == 500.0 && said("IL: algo 3-9, val 100..100000") &&
          said("  [not saved — value out of range; accepted range shown above]") && !said("  [not saved — run 'ES PID' to keep it]"),
          "IL out of range: refused, nothing changed, the out-of-range hint");
    dispatch("KD", "8 1");
    check(g_pid[8].Kd == 0.0 && said("KD: algo 3-7, val 0..100000") &&
          said("  [not saved — value out of range; accepted range shown above]"), "KD for algorithm 8: refused the same way");
    dispatch("KP", "7");
    check(said("Algo 7 KP=1200.000000") && !hinted(), "KP n: shows the value, no hint");
    dispatch("KP", NULL);
    check(said("KP: need <algo> <value>") && !hinted(), "KP bare: says what it needs, no hint");
    dispatch("TEST", "maybe");
    check(!g_test_mode && said("TEST [ON|OFF] - test mode: the loop off, the DAC by hand, no flash writes"), "TEST maybe: refused");
    g_calib_active = true; dispatch("TEST", "ON"); g_calib_active = false;
    check(!g_test_mode && said("TEST: not during a calibration"), "TEST ON during a calibration: refused");
    g_bits = EVT_NEED_TUNE; dispatch("TEST", "ON"); g_bits = 0;
    check(!g_test_mode && said("TEST: not during a calibration"), "TEST ON with a CT asked for: refused");
    g_bits = EVT_NEED_LTIC_CAL; dispatch("TEST", "ON"); g_bits = 0;
    check(!g_test_mode && said("TEST: not during a calibration"), "TEST ON with an LC asked for: refused");
    g_warmup_active = true; dispatch("TEST", "ON"); g_warmup_active = false;
    check(!g_test_mode && said("TEST: not during the OCXO warm-up"), "TEST ON during the warm-up: refused");
    g_ls_pending = true; dispatch("TEST", "ON"); g_ls_pending = false;
    check(!g_test_mode && said("TEST: a save to the flash is under way - try again"), "TEST ON with a save under way: refused");
    g_busy_ctrl = true; dispatch("TEST", "ON"); g_busy_ctrl = false;
    check(!g_test_mode && said("TEST: busy - try again"), "TEST ON with the mutex busy: nothing done");
    check(g_dac24 == ((31850u << 8) | 77u) && strcmp(gCtrl.trendstr, "LOCK") == 0, "...and nothing changed");

    g_ms = 1000; dispatch("test", "on");
    check(g_test_mode && strcmp(gCtrl.trendstr, "TEST") == 0, "TEST ON: on, the trend TEST");
    check(said("TEST: test mode ON - the loop is off, the DAC holds 31850"), "TEST ON: the code it holds");
    check(g_dac24 == ((31850u << 8) | 77u), "TEST ON: the DAC left where it was");
    dispatch("TEST", "ON");
    check(said("TEST: on already"), "TEST ON twice");
    dispatch("SP", "30000");
    check(g_dac24 == (30000u << 8) && gCtrl.pwm_output == 30000 && said("PWM set: 30000"), "SP in test mode moves the DAC");
    check(said("  [test mode - TEST OFF puts back the code the test began at]"), "SP in test mode: the code is the test's");
    dispatch("SP", "70000");
    check(g_dac24 == (30000u << 8) && said("SP: value must be 1..65535") &&
          said("  [not saved — value out of range; accepted range shown above]") &&
          !said("  [test mode - TEST OFF puts back the code the test began at]"), "SP out of range in test mode: refused as always");
    dispatch("ES", NULL);
    check(said("ES: not in test mode - it writes to the flash (TEST OFF first)") && g_saves == 1, "ES refused, nothing written");
    dispatch("es", "PID");
    check(said("es: not in test mode - it writes to the flash (TEST OFF first)") && g_saves == 1, "es PID refused");
    dispatch("C", NULL);
    check(said("C: not in test mode - a calibration moves the DAC itself (TEST OFF first)"), "C refused, as a calibration");
    dispatch("HM", "RESET");
    check(said("Unknown command"), "HM RESET let through - it forgets in RAM only");
    dispatch("TZ", "Adelaide");
    check(g_tz == 1 && g_saves == 1 && said("TZ: not in test mode - it writes to the flash (TEST OFF first)"), "TZ Adelaide refused before its handler");
    dispatch("TZ", NULL);
    check(said("TZ: UTC"), "TZ bare still reports");
    dispatch("KP", "7 1200");
    check(said("  [not saved — run 'ES PID' after TEST OFF to keep it]"), "a RAM setting in test mode: ES after TEST OFF");
    g_ms = 1000 + 12u * 60000u + 5u; dispatch("TEST", NULL);
    check(said("TEST: on for 12 min - the DAC at 30000, 31850 before the test; nothing written to the flash"), "TEST bare in test mode");

    g_busy_freq = true; dispatch("TEST", "OFF"); g_busy_freq = false;
    check(g_test_mode && said("TEST: busy - try again") && !gFreq.flush_requested && g_dac24 == (30000u << 8),
          "TEST OFF with the frequency data busy: still on, nothing done");
    gFreq.must_adjust = true;                  /* a pulse came, the control task has not seen it */
    g_ms += 2u * 60000u; dispatch("TEST", "OFF");
    check(!g_test_mode && said("TEST: test mode OFF after 14 min - the DAC back at 31850, the loop on"), "TEST OFF: off, and says so");
    check(g_dac24 == ((31850u << 8) | 77u) && gCtrl.pwm_output == 31850, "TEST OFF: the code back to the last of its 24 bits");
    check(gFreq.flush_requested && gFreq.flush_requested.test_at_set && !gFreq.must_adjust,
          "TEST OFF: the flush asked for and the pending step dropped while test mode still held");
    check(strcmp(gCtrl.trendstr, " ___") == 0, "TEST OFF: no loop word until the loop's first step");
    check(g_ls_manual == 2 && g_span_manual == 2, "TEST OFF: a code the loop did not set, as SP (SP once, OFF once)");
    dispatch("TEST", "OFF");
    check(said("TEST: off already"), "TEST OFF twice");
    dispatch("TZ", "Adelaide");
    check(g_tz == 2 && g_saves == 2 && said("  [auto-saved: TZ]"), "after TEST OFF TZ saves again");
    dispatch("KP", "7 1200");
    check(said("  [not saved — run 'ES PID' to keep it]"), "...and the RAM settings' hint is the usual one");
    dispatch("C", NULL);
    check(said("Unknown command"), "...and C is through to its handler");

    g_ms = 0xFFFF0000u; dispatch("TEST", "1");
    check(g_test_mode, "TEST 1 = ON");
    g_ms += 3u * 60000u; dispatch("TEST", NULL);
    check(said("TEST: on for 3 min - the DAC at 31850, 31850 before the test; nothing written to the flash"), "the minutes across the wrap of millis()");
    dispatch("IL", "5 20");
    check(said("IL: algo 3-9, val 100..100000") && said("  [not saved — value out of range; accepted range shown above]"),
          "IL out of range in test mode: refused as always");
    gCtrl.holdover_mode = true; dispatch("TEST", "0");
    check(!g_test_mode && said("TEST: test mode OFF after 3 min - the DAC back at 31850, still in holdover"),
          "TEST 0 = OFF, and in a holdover it says so");
    printf("%d %d\n", checks, fails);
    return 0;
}
"""
prog5 = (STUBS + lift("static bool cli_ieq(") + helpers + "\n" +
         MAIN.replace("@GATE@", gate).replace("@SP@", sp).replace("@TEST@", tb).replace("@KP@", kp))
with tempfile.TemporaryDirectory() as d:
    src = os.path.join(d, "t5.cpp")
    open(src, "w", encoding="utf-8").write(prog5)
    exe = os.path.join(d, "t5")
    r = subprocess.run([os.environ.get("CXX", "g++"), "-std=gnu++17", "-w", src, "-o", exe],
                       capture_output=True, text=True)
    check(r.returncode == 0, "TEST and SP compile with the gate: " + r.stderr[:600])
    if r.returncode == 0:
        out = subprocess.run([exe], capture_output=True, text=True).stdout.splitlines()
        for l in out[:-1]:
            print(l)
        n, f = (int(x) for x in out[-1].split())
        checks += n
        fails += f

# ---- 6. the gates elsewhere, as they read
ctl, health, tasks = read("gpsdo_control.cpp"), read("gpsdo_health.cpp"), read("gpsdo_tasks.cpp")
hm, ls = read("gpsdo_holdmodel.cpp"), read("gpsdo_live_store.cpp")
for ev in ("EVT_NEED_CALIBRATION", "EVT_NEED_TUNE", "EVT_NEED_LTIC_CAL"):
    check(f"if (!g_test_mode && (xEventGroupGetBits(xSysEvents) & {ev}))" in ctl,
          f"the control task holds {ev} back in test mode")
check("if (!g_test_mode) span_poll();" in ctl, "the span jumper is not followed in test mode")
check("test     = g_test_mode;" in ctl and "if (adjust && !holdover && !test && !g_calib_active) {" in ctl,
      "the loop's step: the flag read with the code, and no step in test mode")
m = re.search(r"uint16_t new_pwm = adjustVctlPWM\(old_pwm, pps, algo\);\n\s*if \(g_test_mode\) \{", ctl)
check(m is not None, "a step in flight when TEST ON came is dropped before the DAC")
check("} else if (holdover && !test && algo == 9 && !g_calib_active) {" in ctl and
      "if (dp != 0 && !g_test_mode) {" in ctl, "algorithm 9's holdover step: none in test mode")
check(re.search(r"if \(!g_test_mode\)[^\n]*\n\s*live_store_tick\(", ctl) is not None,
      "the live store does not save in test mode")
check(re.search(r"adjust = have_ctrl && gFreq\.must_adjust && gFreq\.full100 &&\s*!gFreq\.flush_requested;", ctl),
      "no step while a flush waits for its pulse")
check("if (g_test_mode) return false;" in body(health, "static bool counting_now("),
      "the correction statistics do not count the operator's codes")
check(re.search(r"static bool tft_loop_locked\(.*?\)\n  \{\n(\s*/\*.*?\*/\n)?\s*if \(g_test_mode\) return false;",
                tasks, re.S) is not None, "the TFT's lock verdict: not locked in test mode")
check('if (strcmp(c->trendstr, " ___") == 0) locked = false;' in tasks,
      "the TFT's lock verdict on algorithm 13: not before the first step after TEST OFF")
m = re.search(r"s_tm\.showNumberDecEx\(t, 0b01010000, true\);(.*?)#else", tasks, re.S)
check(m is not None and "tm_cache_invalidate();" in m.group(1),
      "the 6-digit TM1637 clock invalidates the cache, so tESt shows again in a second test")
check(hm.count('stop_steering("test mode");') == 2, "the holdover model stops steering in test mode, twice checked")
check("if (hold && !entered && !s_steer) hold_enter(t, algo);" in hm,
      "a holdover that goes on after TEST OFF: the model decides again")
check("} else if (!g_test_mode) {" in body(ls, "void live_store_tick(") and
      "bool live_store_save_pending(void)" in ls,
      "the live store: a refusal in test mode is no flash failure, and a pending save is known")

print(f"testmode_test: {checks - fails}/{checks} checks passed"
      + ("" if fails == 0 else f", {fails} FAILED"))
sys.exit(1 if fails else 0)
