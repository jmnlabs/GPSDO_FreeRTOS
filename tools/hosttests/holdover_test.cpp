/* holdover_test.cpp - build 68's GPS reference: a fix AND a pulse (and, from
 * build 72, no GNSS integrity fault the operator chose with GI, and no
 * restart of the receiver under way - GR).
 *
 * Runs the auto-holdover step and the picDIV arm step of vControlTask, as
 * pulled out of gpsdo_control.cpp by extract.py, on a 200 ms tick, against a
 * receiver whose fix and pulse the test switches on and off. The cases are
 * the ones the change is for: a Time Mode receiver that keeps its frozen
 * position after the pulse has gone, a pulse that comes back unevenly, the
 * first reference after boot - and the two things a reference that now takes
 * 10 s to come back must not be fooled by: a lock that is busy for a tick,
 * and a manual holdover (MH) the operator set. Build 74: what the TFT says the
 * automatic one is for (g_hold_why) - the restart, the fault, the fix, the
 * pulse, or the 10 s of its return. */
#include "common.h"

static int s_gps_tag, s_ctrl_tag;               /* two locks the hook can tell apart */
static SemaphoreHandle_t xGpsMutex = &s_gps_tag, xCtrlMutex = &s_ctrl_tag;
#define EVT_ARM_PICDIV (1u << 3)
#define PIN_PICDIV_ARM 3
#define PICDIV_ARM_MS  1001u
static int g_pin = HIGH;
static void digitalWrite(int, int v) { g_pin = v; }
static struct { bool pos_valid; } gGps;
static struct { bool holdover_mode, holdover_auto; } gCtrl;
static volatile uint32_t gUpPpsMs = 0;
static uint32_t s_arm_started_ms = 0;
static bool s_arm_active = false, s_arm_wait_warned = false;
/* Build 72: a GNSS integrity fault chosen with GI is a lost reference. The
 * GPS task's verdict, as the test sets it. */
static uint8_t g_gi = 0;
static uint8_t gnss_integrity_fault(void) { return g_gi; }
/* ...and so is a restart of the receiver (GR), from the ask until it has been
 * set up again: gnss_restart_busy(), as the test sets it. */
static bool g_gr = false;
static bool gnss_restart_busy(void) { return g_gr; }
/* Build 74: why the holdover is automatic, for the TFT (gpsdo_state.h). */
#define HOLD_WHY_FIX   0u
#define HOLD_WHY_PPS   1u
#define HOLD_WHY_GR    2u
#define HOLD_WHY_GI    3u
#define HOLD_WHY_BACK  4u
static volatile uint8_t g_hold_why = HOLD_WHY_FIX;

#include "holdover.inc"

/* The receiver: is there a fix, and is there a pulse this second. */
static bool g_fix = false;
static bool (*g_pulse)(uint32_t sec) = nullptr;
static bool always(uint32_t) { return true; }
static bool never(uint32_t)  { return false; }

/* Busy locks. xGpsMutex or xCtrlMutex refused outright, or - for
 * g_busy_second - the second take of xCtrlMutex in a tick refused, which is
 * the one that engages or ends a holdover (the first reads the flags). */
static uint32_t g_tick = 0, g_sec = 0;
static bool g_gps_busy = false, g_ctrl_busy = false;
static int  g_busy_second = 0;
static uint32_t g_hook_tick = 0xFFFFFFFFu;
static int  g_ctrl_in_tick = 0;
static bool take_ok(SemaphoreHandle_t h)
{
    if (h == xGpsMutex) return !g_gps_busy;
    if (h == xCtrlMutex) {
        if (g_ctrl_busy) return false;
        if (g_hook_tick != g_tick) { g_hook_tick = g_tick; g_ctrl_in_tick = 0; }
        if (++g_ctrl_in_tick == 2 && g_busy_second > 0) { g_busy_second--; return false; }
    }
    return true;
}

/* Run for `secs` seconds on the 200 ms tick. Every fifth tick is a whole
 * second, where the pattern may put a pulse, stamped the way uptime_tick_pps()
 * stamps it (never 0). Counted in ticks, not from millis(), so the seconds stay
 * whole across the wrap. */
static void run(double secs)
{
    uint32_t n = (uint32_t)(secs * 5.0 + 0.5);
    for (uint32_t i = 0; i < n; i++) {
        g_ms += 200u;
        if (++g_tick % 5u == 0u) {
            g_sec++;
            if (g_pulse && g_pulse(g_sec)) gUpPpsMs = g_ms ? g_ms : 1u;
        }
        gGps.pos_valid = g_fix;
        arm_step();
        holdover_step();
    }
}

static void reset(uint32_t start_ms)
{
    g_ms = start_ms; gUpPpsMs = 0; g_fix = false; g_pulse = never; g_tick = g_sec = 0;
    gCtrl.holdover_mode = gCtrl.holdover_auto = false;
    g_take_ok = take_ok; g_gps_busy = g_ctrl_busy = false; g_busy_second = 0;
    g_gi = 0; g_gr = false;
    OUT_SERIAL.lines.clear();
}

static double since(uint32_t t0, uint32_t t) { return (double)(uint32_t)(t - t0) / 1000.0; }

/* The first line containing `needle` printed at or after t0. */
static uint32_t first_after(const char *needle, uint32_t t0)
{
    for (auto &l : OUT_SERIAL.lines)
        if ((uint32_t)(l.first - t0) < 0x80000000u && l.second.find(needle) != std::string::npos)
            return l.first;
    return 0xFFFFFFFFu;
}

/* Boot with fix and pulse together: taken at once. */
static void boot(uint32_t t0)
{
    g_fix = true; g_pulse = always;
    run(30);
    CHECK(OUT_SERIAL.count("GPS fix acquired") == 1, "first reference reported once (%d)",
          OUT_SERIAL.count("GPS fix acquired"));
    CHECK(since(t0, OUT_SERIAL.first("GPS fix acquired")) <= 1.2, "taken at once (%.1f s)",
          since(t0, OUT_SERIAL.first("GPS fix acquired")));
    CHECK(!gCtrl.holdover_mode, "no holdover while the reference is there");
}

static void scenario_auto(uint32_t start_ms)
{
    reset(start_ms);
    boot(g_ms);

    /* Time Mode with the antenna gone: the position stays valid, the pulse stops */
    uint32_t t_stop = g_ms;
    g_pulse = never;
    run(30);
    uint32_t t_eng = OUT_SERIAL.first("GPS 1PPS lost");
    CHECK(gCtrl.holdover_mode && gCtrl.holdover_auto, "a frozen position without a pulse engages holdover");
    CHECK(g_hold_why == HOLD_WHY_PPS, "...the TFT's reason: 1PPS lost (%u)", g_hold_why);
    CHECK(t_eng != 0xFFFFFFFFu && since(t_stop, t_eng) >= 9.0 && since(t_stop, t_eng) <= 10.6,
          "...after 10 s without a pulse (%.1f s)", since(t_stop, t_eng));

    /* the pulse comes back unevenly: 3 s on, 2 s off - never 10 s unbroken */
    g_pulse = [](uint32_t s) { return (s % 5u) < 3u; };
    run(60);
    CHECK(gCtrl.holdover_auto, "an uneven pulse does not end holdover");
    CHECK(OUT_SERIAL.count("auto-holdover disengaged") == 0, "...and says nothing");

    /* steady again, after a gap that ends the last run: out after 10 s of
     * unbroken pulses, not before */
    g_pulse = never;
    run(3);
    uint32_t t_back = g_ms;
    g_pulse = always;
    run(5);
    CHECK(gCtrl.holdover_auto && g_hold_why == HOLD_WHY_BACK,
          "the pulse back, the 10 s run counting: the TFT's reason: fix back (%u)", g_hold_why);
    run(25);
    uint32_t t_rec = OUT_SERIAL.first("auto-holdover disengaged");
    CHECK(!gCtrl.holdover_mode && !gCtrl.holdover_auto, "a steady pulse with the fix ends holdover");
    CHECK(t_rec != 0xFFFFFFFFu && since(t_back, t_rec) >= 10.0 && since(t_back, t_rec) <= 12.2,
          "...after an unbroken run of ~10 s (%.1f s)", since(t_back, t_rec));
    CHECK(OUT_SERIAL.count("GPS fix acquired") == 1, "recovery is not reported as a first fix");

    /* the fix lost with the pulse still there (the receiver's own clock, or the
     * position timeout first): engaged at once */
    uint32_t t_nofix = g_ms;
    g_fix = false;
    run(5);
    uint32_t t_eng2 = OUT_SERIAL.first("GPS fix lost");
    CHECK(gCtrl.holdover_auto && t_eng2 != 0xFFFFFFFFu && since(t_nofix, t_eng2) <= 0.4,
          "losing the fix engages at once (%.1f s)", since(t_nofix, t_eng2));
    CHECK(g_hold_why == HOLD_WHY_FIX, "...the TFT's reason: fix lost (%u)", g_hold_why);

    /* pulses without a fix never end it */
    run(60);
    CHECK(gCtrl.holdover_auto, "pulses without a fix do not end holdover");

    /* the fix back, pulses running all along: out 10 s after the fix */
    uint32_t t_fix = g_ms;
    g_fix = true;
    run(20);
    uint32_t t_rec2 = OUT_SERIAL.lines.size() ? OUT_SERIAL.lines.back().first : 0;
    CHECK(!gCtrl.holdover_auto && since(t_fix, t_rec2) >= 9.8 && since(t_fix, t_rec2) <= 11.2,
          "fix back with the pulse: out after ~10 s (%.1f s)", since(t_fix, t_rec2));

    /* a manual holdover is left alone while the reference stays */
    gCtrl.holdover_mode = true; gCtrl.holdover_auto = false;
    run(30);
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "manual holdover untouched with the reference up");
    gCtrl.holdover_mode = false;

    /* picDIV: an arm request with the fix but no pulse waits, warns once, then arms */
    g_pulse = never;
    run(3);
    size_t n0 = OUT_SERIAL.lines.size();
    g_evt |= EVT_ARM_PICDIV;
    run(5);
    CHECK(g_pin == HIGH && (g_evt & EVT_ARM_PICDIV), "no arm without a pulse - the request stays");
    int warned = 0;
    for (size_t i = n0; i < OUT_SERIAL.lines.size(); i++)
        if (OUT_SERIAL.lines[i].second.find("arming deferred") != std::string::npos) warned++;
    CHECK(warned == 1, "the deferral is said once (%d)", warned);
    g_pulse = always;
    uint32_t t_arm = 0; bool saw_low = false;
    for (int i = 0; i < 40; i++) {
        run(0.2);
        if (g_pin == LOW && !saw_low) { saw_low = true; t_arm = g_ms; }
    }
    CHECK(saw_low && !(g_evt & EVT_ARM_PICDIV), "armed once the pulse is back");
    CHECK(g_pin == HIGH, "...and released after the hold (%u ms ago)", (unsigned)(g_ms - t_arm));
}

/* MH: the operator's holdover survives a loss of the reference and its return. */
static void scenario_manual(uint32_t start_ms)
{
    reset(start_ms);
    boot(g_ms);
    gCtrl.holdover_mode = true; gCtrl.holdover_auto = false;     /* MH */
    run(5);

    uint32_t t_stop = g_ms;
    g_pulse = never;
    run(30);
    uint32_t t_kept = first_after("GPS 1PPS lost — manual holdover kept", t_stop);
    CHECK(t_kept != 0xFFFFFFFFu && since(t_stop, t_kept) >= 9.0 && since(t_stop, t_kept) <= 10.6,
          "the loss is reported as such (%.1f s)", since(t_stop, t_kept));
    CHECK(OUT_SERIAL.count("manual holdover kept") == 1, "...once (%d)", OUT_SERIAL.count("manual holdover kept"));
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "MH stays manual through the loss");
    CHECK(OUT_SERIAL.count("auto-holdover engaged") == 0, "...and is not turned into an automatic one");

    uint32_t t_back = g_ms;
    g_pulse = always;
    run(30);
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "MH stays on when the reference comes back");
    CHECK(OUT_SERIAL.count("auto-holdover disengaged") == 0, "...nothing is disengaged");
    CHECK(first_after("GPS fix acquired", t_back) != 0xFFFFFFFFu, "...the reference's return is reported");

    uint32_t t_nofix = g_ms;
    g_fix = false;
    run(5);
    uint32_t t_kept2 = first_after("GPS fix lost — manual holdover kept", t_nofix);
    CHECK(t_kept2 != 0xFFFFFFFFu && since(t_nofix, t_kept2) <= 0.4, "a lost fix too (%.1f s)",
          since(t_nofix, t_kept2));
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "...and MH is still the operator's");
}

/* Busy locks: a tick that cannot read is not a loss, and a change that cannot
 * be made is tried again - and said once, when it is made. */
static void scenario_locks(uint32_t start_ms)
{
    reset(start_ms);
    boot(g_ms);
    size_t lines0 = OUT_SERIAL.lines.size();

    /* xGpsMutex busy for 10 s, the receiver fine: nothing happens */
    g_gps_busy = true;
    run(10);
    g_gps_busy = false;
    CHECK(!gCtrl.holdover_mode && OUT_SERIAL.lines.size() == lines0,
          "a busy GPS lock is not a lost fix (%d new lines)", (int)(OUT_SERIAL.lines.size() - lines0));

    /* the fix really lost while that lock is busy: seen when the lock frees */
    g_gps_busy = true; g_fix = false;
    run(3);
    CHECK(!gCtrl.holdover_mode, "the fix as last read stands while the lock is busy");
    uint32_t t_free = g_ms;
    g_gps_busy = false;
    run(2);
    uint32_t t_eng = first_after("GPS fix lost — auto-holdover engaged", t_free);
    CHECK(gCtrl.holdover_auto && t_eng != 0xFFFFFFFFu && since(t_free, t_eng) <= 0.4,
          "...and the loss is taken as soon as it can be read (%.1f s)", since(t_free, t_eng));

    g_fix = true;
    run(15);
    CHECK(!gCtrl.holdover_mode, "recovered");

    /* xCtrlMutex busy while the pulse goes: nothing until it frees, then the
     * engagement, said once */
    int eng0 = OUT_SERIAL.count("auto-holdover engaged");
    g_ctrl_busy = true; g_pulse = never;
    run(30);
    CHECK(!gCtrl.holdover_mode && OUT_SERIAL.count("auto-holdover engaged") == eng0,
          "flags that cannot be read change nothing");
    t_free = g_ms;
    g_ctrl_busy = false;
    run(2);
    t_eng = first_after("GPS 1PPS lost — auto-holdover engaged", t_free);
    CHECK(gCtrl.holdover_auto && t_eng != 0xFFFFFFFFu && since(t_free, t_eng) <= 0.4,
          "...the loss is acted on when they can (%.1f s)", since(t_free, t_eng));
    CHECK(OUT_SERIAL.count("auto-holdover engaged") == eng0 + 1, "...and said once");

    /* the disengaging take busy three ticks running: tried again, said once */
    int dis0 = OUT_SERIAL.count("auto-holdover disengaged");
    uint32_t t_back = g_ms;
    g_busy_second = 3; g_pulse = always;
    run(20);
    uint32_t t_rec = first_after("auto-holdover disengaged", t_back);
    CHECK(!gCtrl.holdover_mode && !gCtrl.holdover_auto, "a busy lock delays the disengagement, does not lose it");
    CHECK(t_rec != 0xFFFFFFFFu && since(t_back, t_rec) >= 11.4 && since(t_back, t_rec) <= 11.8,
          "...by the three busy ticks (%.1f s, 11.0 s without them)", since(t_back, t_rec));
    CHECK(OUT_SERIAL.count("auto-holdover disengaged") == dis0 + 1, "...and says so once");

    /* the engaging take busy three ticks running: the same */
    eng0 = OUT_SERIAL.count("auto-holdover engaged");
    uint32_t t_stop = g_ms;
    g_busy_second = 3; g_pulse = never;
    run(20);
    t_eng = first_after("GPS 1PPS lost — auto-holdover engaged", t_stop);
    CHECK(gCtrl.holdover_mode && gCtrl.holdover_auto, "a busy lock delays the engagement, does not lose it");
    CHECK(t_eng != 0xFFFFFFFFu && since(t_stop, t_eng) >= 10.4 && since(t_stop, t_eng) <= 10.8,
          "...by the three busy ticks (%.1f s, 10.0 s without them)", since(t_stop, t_eng));
    CHECK(OUT_SERIAL.count("auto-holdover engaged") == eng0 + 1, "...and says so once");
}

/* Build 72: an integrity fault (an open antenna, a jammer, a spoofer) with the
 * fix and the pulse both still there. It engages at once, keeps the holdover
 * for as long as it lasts - pulses or not - and the return needs the usual
 * unbroken 10 s, counted from when the fault is gone. A manual holdover is
 * the operator's through it, as through any loss. */
static void scenario_integrity(uint32_t start_ms)
{
    reset(start_ms);
    boot(g_ms);

    uint32_t t_f = g_ms;
    g_gi = 0x01;                                  /* GI_ANT */
    run(2);
    uint32_t t_eng = OUT_SERIAL.first("GNSS integrity fault — auto-holdover engaged");
    CHECK(gCtrl.holdover_mode && gCtrl.holdover_auto, "a fault with fix and pulse engages holdover");
    CHECK(t_eng != 0xFFFFFFFFu && since(t_f, t_eng) <= 0.4, "...at once (%.1f s)", since(t_f, t_eng));
    CHECK(OUT_SERIAL.count("GPS 1PPS lost") == 0 && OUT_SERIAL.count("GPS fix lost") == 0,
          "...and it is not called a lost pulse or fix");
    CHECK(g_hold_why == HOLD_WHY_GI, "...the TFT's reason: integrity (%u)", g_hold_why);

    run(60);                                      /* fix and pulse fine all along */
    CHECK(gCtrl.holdover_auto, "the holdover lasts as long as the fault, pulses or not");
    CHECK(OUT_SERIAL.count("auto-holdover disengaged") == 0, "...and nothing is disengaged");

    uint32_t t_ok = g_ms;
    g_gi = 0;
    run(30);
    uint32_t t_rec = first_after("auto-holdover disengaged", t_ok);
    CHECK(!gCtrl.holdover_mode, "gone: the holdover ends");
    CHECK(t_rec != 0xFFFFFFFFu && since(t_ok, t_rec) >= 9.8 && since(t_ok, t_rec) <= 11.2,
          "...after an unbroken 10 s without it (%.1f s)", since(t_ok, t_rec));
    CHECK(OUT_SERIAL.count("GNSS integrity fault gone — auto-holdover disengaged") == 1 &&
          OUT_SERIAL.count("GPS fix recovered") == 0, "...and it is not called a recovered fix");

    /* a fault that comes back in the middle of the returning run restarts it */
    g_gi = 0x02;                                  /* GI_JAM */
    run(2);
    CHECK(gCtrl.holdover_auto, "a jamming fault engages it again");
    g_gi = 0; run(6); g_gi = 0x02; run(1); g_gi = 0;
    uint32_t t_ok2 = g_ms;
    run(30);
    uint32_t t_rec2 = first_after("auto-holdover disengaged", t_ok2);
    CHECK(t_rec2 != 0xFFFFFFFFu && since(t_ok2, t_rec2) >= 9.8 && since(t_ok2, t_rec2) <= 11.2,
          "a fault inside the run starts the 10 s again (%.1f s)", since(t_ok2, t_rec2));

    /* MH through a fault: kept, and said so */
    gCtrl.holdover_mode = true; gCtrl.holdover_auto = false;
    uint32_t t_m = g_ms;
    g_gi = 0x04;                                  /* GI_SPOOF */
    run(2);
    CHECK(first_after("GNSS integrity fault — manual holdover kept", t_m) != 0xFFFFFFFFu,
          "MH: the fault is reported as such");
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "...and MH stays the operator's");
}

/* Build 72: a restart of the receiver (GR). The holdover is engaged as soon
 * as it is asked for, while the fix and the pulse are still there; it lasts
 * through the pulses stopping and coming back while the receiver is set up
 * again, and ends on the usual unbroken 10 s, counted from the end of the
 * restart - not from the first pulse back. A manual holdover stays the
 * operator's; a restart on top of a lost fix ends with whichever is last. */
static void scenario_restart(uint32_t start_ms)
{
    reset(start_ms);
    boot(g_ms);

    uint32_t t_ask = g_ms;
    g_gr = true;                                  /* GR typed: the GPS task waits a second */
    run(1);
    uint32_t t_eng = OUT_SERIAL.first("GNSS receiver restart — auto-holdover engaged");
    CHECK(gCtrl.holdover_mode && gCtrl.holdover_auto, "a restart engages holdover");
    CHECK(t_eng != 0xFFFFFFFFu && since(t_ask, t_eng) <= 0.4,
          "...at once, before the pulses stop (%.1f s)", since(t_ask, t_eng));
    CHECK(OUT_SERIAL.count("GPS 1PPS lost") == 0 && OUT_SERIAL.count("GNSS integrity fault") == 0,
          "...and it is called a restart, not a lost pulse or a fault");
    CHECK(g_hold_why == HOLD_WHY_GR, "...the TFT's reason: GNSS restart (%u)", g_hold_why);

    g_pulse = never;                              /* the reset: no pulses */
    run(5);
    CHECK(g_hold_why == HOLD_WHY_GR, "...still the restart with the pulses gone (%u)", g_hold_why);
    g_pulse = always;                             /* back, while it is set up again */
    run(12);
    CHECK(gCtrl.holdover_auto && OUT_SERIAL.count("auto-holdover disengaged") == 0,
          "the pulses back during the set-up do not end it");

    uint32_t t_end = g_ms;
    g_gr = false;                                 /* set up again */
    run(1);
    CHECK(gCtrl.holdover_auto && g_hold_why == HOLD_WHY_BACK,
          "set up again, the 10 s run counting: the TFT's reason: fix back (%u)", g_hold_why);
    run(29);
    uint32_t t_rec = first_after("auto-holdover disengaged", t_end);
    CHECK(!gCtrl.holdover_mode, "over: the holdover ends");
    CHECK(t_rec != 0xFFFFFFFFu && since(t_end, t_rec) >= 9.8 && since(t_end, t_rec) <= 11.2,
          "...an unbroken 10 s after the restart (%.1f s)", since(t_end, t_rec));
    CHECK(OUT_SERIAL.count("GNSS receiver back after the restart — auto-holdover disengaged") == 1 &&
          OUT_SERIAL.count("GPS fix recovered") == 0, "...and says what it was");

    /* a restart on top of a lost fix: it ends when both are over */
    g_fix = false;
    run(3);
    CHECK(gCtrl.holdover_auto, "a lost fix engages it");
    g_gr = true; run(5);
    CHECK(g_hold_why == HOLD_WHY_GR, "a restart outranks the lost fix on the TFT (%u)", g_hold_why);
    g_fix = true; run(15);
    CHECK(gCtrl.holdover_auto, "the fix back during a restart does not end it");
    uint32_t t_end2 = g_ms;
    g_gr = false;
    run(30);
    uint32_t t_rec2 = first_after("auto-holdover disengaged", t_end2);
    CHECK(t_rec2 != 0xFFFFFFFFu && since(t_end2, t_rec2) >= 9.8 && since(t_end2, t_rec2) <= 11.2,
          "...it ends 10 s after the later of the two (%.1f s)", since(t_end2, t_rec2));

    /* MH through a restart: kept, and said so */
    gCtrl.holdover_mode = true; gCtrl.holdover_auto = false;
    uint32_t t_m = g_ms;
    g_gr = true;
    run(2);
    CHECK(first_after("GNSS receiver restart — manual holdover kept", t_m) != 0xFFFFFFFFu,
          "MH: the restart is reported as such");
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "...and MH stays the operator's");
    g_gr = false;
    run(20);
    CHECK(gCtrl.holdover_mode && !gCtrl.holdover_auto, "...also after it");
}

/* Each scenario in its own process: the firmware keeps its state in function
 * statics, which a second scenario in the same process would inherit. */
#include <sys/wait.h>
#include <unistd.h>
int main()
{
    struct { const char *name; void (*fn)(uint32_t); uint32_t start; } sc[] = {
        { "auto-holdover, from boot",                     scenario_auto,   1000u },
        { "auto-holdover, across the wrap of millis()",   scenario_auto,   0xFFFFFFFFu - 95000u },
        { "a manual holdover through a loss",             scenario_manual, 1000u },
        { "busy locks",                                   scenario_locks,  1000u },
        { "busy locks, across the wrap of millis()",      scenario_locks,  0xFFFFFFFFu - 75000u },
        { "a GNSS integrity fault (build 72)",            scenario_integrity, 1000u },
        { "a GNSS integrity fault, across the wrap",      scenario_integrity, 0xFFFFFFFFu - 40000u },
        { "a restart of the receiver (GR, build 72)",     scenario_restart, 1000u },
        { "a restart of the receiver, across the wrap",   scenario_restart, 0xFFFFFFFFu - 60000u },
    };
    int pass = 0, total = 0;
    for (auto &c : sc) {
        int fd[2];
        if (pipe(fd) != 0) return 2;
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            printf("%s\n", c.name);
            c.fn(c.start);
            if (g_fail) OUT_SERIAL.dump();
            fflush(stdout);
            int r[2] = { g_pass, g_fail };
            if (write(fd[1], r, sizeof r) != (ssize_t)sizeof r) _exit(2);
            _exit(0);
        }
        int r[2] = { 0, 1 };
        if (read(fd[0], r, sizeof r) != (ssize_t)sizeof r) { r[0] = 0; r[1] = 1; }
        waitpid(pid, nullptr, 0);
        close(fd[0]); close(fd[1]);
        pass += r[0]; total += r[0] + r[1];
    }
    printf("holdover: %d/%d\n", pass, total);
    return pass == total ? 0 : 1;
}
