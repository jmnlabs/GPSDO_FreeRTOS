/* livestore_test.cpp - the live store's slot and its reasons to be written,
 * run against the firmware's own gpsdo_live_store.cpp (build 65).
 *
 * WHY THIS EXISTS
 * ---------------
 * Build 65 gave the slot a 28th byte (the span its code is in) and the PWM a
 * reason of its own to be saved. Both are the kind of change that is right on
 * the bench and wrong a year later: a board that still has a 27-byte slot from
 * build 64 in its ring must come up exactly as before, and a code must be
 * written only after an unbroken lock, never in holdover or halfway through a
 * jumper move, never a code typed with SP, up or dp or left by a calibration
 * (which runs on the control task: no tick for minutes), never the default
 * code for a mutex that was busy, and a write that fails must not be
 * hammered five times a second. The firmware's
 * file is compiled unmodified against a ring kept in memory and a lock,
 * holdover, calibration and span state the test sets; nothing else of the
 * firmware is linked.
 *
 * Usage: tools/livestore/run.sh      (exit status 1 if any check fails)
 */
#include <Arduino.h>
#include <FreeRTOS.h>
#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_algorithms.h"
#include "gpsdo_flash_ring.h"
#include "gpsdo_live_store.h"
#include "gpsdo_span.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <map>

/* ---- what gpsdo_live_store.cpp links against -------------------------- */
CtrlData_t        gCtrl;
LticParams_t      g_ltic;
SemaphoreHandle_t xCtrlMutex = (SemaphoreHandle_t)1;
float g_lrn_drift = 0.0f, g_lrn_damp = 1.0f;
volatile bool g_calib_active = false;
volatile bool g_test_mode = false;               /* TEST (build 72): not under test here */
bool g_sim_mutex_busy = false;                   /* xCtrlMutex refuses (run.sh) */
PidParams_t g_pid[10];                           /* CT's K: g_pid[7].Kp = 0.40/K; 0 = no CT */

static std::map<int, std::vector<uint8_t>> s_ring;
static int  s_writes = 0, s_tries = 0;
static bool s_wfail = false;                     /* the flash refuses writes */
bool flash_ring_write(uint8_t t, const uint8_t *d, uint16_t n)
{ s_tries++; if (s_wfail) return false; s_ring[t].assign(d, d + n); s_writes++; return true; }
uint16_t flash_ring_read_newest(uint8_t t, uint8_t *o, uint16_t maxlen)
{
    auto it = s_ring.find(t);
    if (it == s_ring.end()) return 0;
    uint16_t n = (uint16_t)it->second.size(); if (n > maxlen) n = maxlen;
    memcpy(o, it->second.data(), n); return n;
}
uint16_t flash_ring_slot_count(void) { return 256; }

static bool    s_locked = false, s_settled = true;
static uint8_t s_span = SPAN_FULL;
bool    health_loop_locked(void) { return s_locked; }
uint8_t span_active(void)        { return s_span; }
bool    span_settled(void)       { return s_settled; }

/* ---- the checks ---------------------------------------------------------- */
static int s_fail = 0, s_n = 0;
static void check(bool ok, const char *what)
{ s_n++; if (!ok) s_fail++; printf("  %-58s %s\n", what, ok ? "ok" : "FAIL"); }

static std::vector<uint8_t> slot_v1(uint16_t pwm)        /* what build 64 wrote */
{
    std::vector<uint8_t> b(27, 0);
    float drift = 2.0f, damp = 0.9f, nsv = 1041.1f, zero = 1.8843f, range = 1665.0f, centre = 1.6f;
    memcpy(&b[0], &drift, 4); memcpy(&b[4], &damp, 4); memcpy(&b[8], &nsv, 4);
    memcpy(&b[12], &zero, 4); memcpy(&b[16], &range, 4);
    b[20] = (uint8_t)(pwm & 0xFF); b[21] = (uint8_t)(pwm >> 8);
    memcpy(&b[22], &centre, 4); b[26] = 11;
    return b;
}
static uint16_t slot_pwm(void) { auto &b = s_ring[REC_LIVE]; return (uint16_t)(b[20] | (b[21] << 8)); }
static void run_s(uint32_t &t, uint32_t secs)              /* the control task's 5 Hz tick */
{ for (uint32_t i = 0; i < secs * 5u; i++) { t += 200u; live_store_tick(t); } }

/* A board whose ring has no live slot at all, in a process of its own so the
 * live store's statics are as a power-on leaves them. */
static int fresh(void)
{
    uint32_t t = 0;
    check(!live_store_begin(), "empty ring: nothing to load");
    gCtrl.pwm_output = 41000; s_locked = true; run_s(t, 19 * 60);
    check(s_writes == 0, "no slot yet, locked 19 min: nothing written");
    run_s(t, 2 * 60);
    check(s_writes == 1 && s_ring[REC_LIVE].size() == 28 && slot_pwm() == 41000,
          "...first code written after 20 min locked");
    printf("livestore (fresh board): %d/%d\n", s_n - s_fail, s_n);
    return s_fail ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "fresh")) return fresh();

    /* 1. a slot from build 64 (27 bytes) loads as before, span unknown */
    s_ring[REC_LIVE] = slot_v1(42429);
    gCtrl.pwm_output = 32767;
    check(live_store_begin(), "27-byte slot from build 64 loads");
    check(gCtrl.pwm_output == 42429, "...and its code is applied");
    check(live_store_code_span() == 0xFFu, "...with the span unknown (boot falls back)");
    check(g_ltic.ns_per_volt > 1041.0f && g_ltic.range_ns == 1665.0f, "...and LC with it");

    /* 2. the PWM is not saved before 20 min of unbroken lock */
    uint32_t t = 0; s_writes = 0;
    gCtrl.pwm_output = 40960;                        /* 1469 LSB from the slot */
    s_locked = false; run_s(t, 3600);
    check(s_writes == 0, "not locked for an hour: nothing written");
    s_locked = true;  run_s(t, 19 * 60);
    check(s_writes == 0, "locked 19 min: nothing written");
    s_locked = false; run_s(t, 1);
    s_locked = true;  run_s(t, 19 * 60);
    check(s_writes == 0, "lock broken once, 19 min again: nothing written");
    run_s(t, 2 * 60);
    check(s_writes == 1, "21 min of unbroken lock, 1469 LSB away: written");
    check(s_ring[REC_LIVE].size() == 28, "...as a 28-byte slot");
    check(slot_pwm() == 40960 && s_ring[REC_LIVE][27] == SPAN_FULL, "...with the code and its span");

    /* 3. once written, a small move is not a reason; a large one is, after 20 min */
    gCtrl.pwm_output = 40960 + 64; run_s(t, 3600);
    check(s_writes == 1, "moved 64 LSB: not written");
    gCtrl.pwm_output = 40960 + 65; run_s(t, 10);
    check(s_writes == 2, "moved 65 LSB, 20 min since the last: written");
    gCtrl.pwm_output = 40960 + 200; run_s(t, 60);
    check(s_writes == 2, "moved again within 20 min of it: waits");
    run_s(t, 20 * 60);
    check(s_writes == 3, "...and goes once the 20 min are up");

    /* 4. never in holdover, never with the span in flight */
    gCtrl.pwm_output = 30000; gCtrl.holdover_mode = true; run_s(t, 3600);
    check(s_writes == 3, "holdover: nothing written");
    gCtrl.holdover_mode = false; s_settled = false; run_s(t, 3600);
    check(s_writes == 3, "span not settled: nothing written");
    s_settled = true; s_span = SPAN_REDUCED; run_s(t, 21 * 60);
    check(s_writes == 4 && s_ring[REC_LIVE][27] == SPAN_REDUCED, "settled on REDUCED: written, and says REDUCED");

    /* 5. a 28-byte slot gives its span back at boot */
    check(live_store_begin() && live_store_code_span() == SPAN_REDUCED, "28-byte slot: the span comes back at boot");
    s_ring[REC_LIVE][27] = 7;
    check(live_store_begin() && live_store_code_span() == 0xFFu, "a span byte that is neither: unknown");

    /* 6. a forced save still goes at once, span included */
    int w = s_writes;
    s_span = SPAN_FULL; live_store_request_save(); run_s(t, 1);
    check(s_writes == w + 1 && s_ring[REC_LIVE][27] == SPAN_FULL, "LC/span request: written at once, with the span");

    /* 7. a code typed with SP is not where the loop settled (review of build 65:
     * the lock verdict only changes at the loop's next step, so the tick right
     * after SP still sees "locked") */
    gCtrl.pwm_output = 41000; s_locked = true; run_s(t, 45 * 60);
    w = s_writes;
    gCtrl.pwm_output = 20000; run_s(t, 1);
    check(s_writes == w, "SP 20000 while locked 45 min: not written");
    run_s(t, 19 * 60);
    check(s_writes == w, "...nor in the 19 min after it, still \"locked\"");
    run_s(t, 2 * 60);
    check(s_writes == w + 1 && slot_pwm() == 20000, "...only after 20 min held there");

    /* 8. a calibration's sweep is not the operating point either (the guard
     * on g_calib_active; in the firmware no tick runs during one - see 11) */
    gCtrl.pwm_output = 41000; run_s(t, 25 * 60);
    w = s_writes;
    g_calib_active = true; gCtrl.pwm_output = 41150; run_s(t, 10 * 60);
    check(s_writes == w, "LC sweeping 150 LSB off, \"locked\": not written");
    g_calib_active = false; gCtrl.pwm_output = 41000; run_s(t, 19 * 60);
    check(s_writes == w, "...nor in the first 19 min after it");
    gCtrl.pwm_output = 41200; run_s(t, 21 * 60);
    check(s_writes == w + 1 && slot_pwm() == 41200, "...a real move, held 20 min: written");

    /* 9. a write that fails is tried again after 20 min, not on every tick */
    s_tries = 0; s_wfail = true; w = s_writes;
    gCtrl.pwm_output = 41400;
    for (int i = 0; i < 3 * 3600 && s_tries == 0; i++) run_s(t, 1);   /* to the first try */
    check(s_tries == 1, "write refused: tried once");
    run_s(t, 19 * 60);
    check(s_tries == 1, "...and not again for 19 min (was 5 times a second)");
    run_s(t, 2 * 60);
    check(s_tries == 2, "...the next try 20 min after it");
    s_wfail = false; run_s(t, 21 * 60);
    check(s_writes == w + 1 && slot_pwm() == 41400, "...and it goes in once the flash takes it");

    /* 10. a requested save that fails stays pending through the wait */
    s_tries = 0; s_wfail = true; w = s_writes;
    live_store_request_save(); run_s(t, 1);
    check(s_tries == 1 && s_writes == w, "LC save refused: tried once");
    s_wfail = false; run_s(t, 19 * 60);
    check(s_writes == w, "...waits");
    run_s(t, 2 * 60);
    check(s_writes == w + 1, "...and goes in after the wait, not dropped");

    /* 11. C, CT and LC run on the control task: minutes without a tick, the
     * lock verdict untouched. The tick after one used to find the code within
     * LS_JUMP_LSB of the one before and count the lock as unbroken - after a
     * failed LC that saved the sweep code, where LC left gCtrl.pwm_output
     * (second review of build 65). */
    gCtrl.pwm_output = slot_pwm(); run_s(t, 25 * 60);
    {
        const uint16_t was = slot_pwm();
        w = s_writes;
        t += 12u * 60u * 1000u;                          /* twelve minutes of LC */
        gCtrl.pwm_output = (uint16_t)(was - 186);         /* left at the sweep code */
        run_s(t, 1);
        check(s_writes == w, "12 min of LC, 186 LSB off, \"locked\": not written");
        run_s(t, 19 * 60);
        check(s_writes == w, "...nor in the 19 min after it");
        run_s(t, 2 * 60);
        check(s_writes == w + 1 && slot_pwm() == (uint16_t)(was - 186), "...only after 20 min there");
    }

    /* 12. A code typed with SP, up or dp within LS_JUMP_LSB of the loop's:
     * the jump test does not see it, the CLI's note does - however small. */
    gCtrl.pwm_output = slot_pwm(); run_s(t, 25 * 60);
    {
        const uint16_t was = slot_pwm();
        w = s_writes;
        live_store_note_manual(); gCtrl.pwm_output = (uint16_t)(was + 200);   /* as the CLI's SP */
        run_s(t, 1);
        check(s_writes == w, "SP 200 LSB off under a held lock: not written");
        run_s(t, 19 * 60);
        check(s_writes == w, "...nor in the 19 min after it");
        run_s(t, 2 * 60);
        check(s_writes == w + 1 && slot_pwm() == (uint16_t)(was + 200), "...only after 20 min held there");
        gCtrl.pwm_output = (uint16_t)(was + 300); run_s(t, 10 * 60);       /* the loop's own move */
        w = s_writes;
        live_store_note_manual(); gCtrl.pwm_output++;                      /* up1 */
        run_s(t, 15 * 60);
        check(s_writes == w, "up1 under a held lock: the 20 min start again");
        run_s(t, 6 * 60);
        check(s_writes == w + 1, "...and are counted from it");
    }

    /* 13. xCtrlMutex busy past 50 ms when the slot is packed: nothing written
     * that tick - up to build 64 the slot got DEFAULT_PWM_OUTPUT as its code. */
    {
        w = s_writes; s_tries = 0;
        g_sim_mutex_busy = true;
        live_store_request_save(); run_s(t, 1);
        check(s_tries == 0 && s_writes == w, "mutex busy: nothing written (was: the default code)");
        g_sim_mutex_busy = false; run_s(t, 1);
        check(s_writes == w + 1 && slot_pwm() == gCtrl.pwm_output, "...the next tick writes the loop's code");
    }

    /* 14. The threshold is 0.02 Hz through CT's K (TODO 159 (l)): 62 LSB on the
     * author's board, ~818 on the V3 shifter's REDUCED span, and 64 LSB
     * without a CT - as in every check above. */
    {
        g_pid[7].Kp = 1239.78;                                 /* the author's CT */
        const uint16_t a = slot_pwm();
        gCtrl.pwm_output = a; run_s(t, 25 * 60);
        w = s_writes;
        gCtrl.pwm_output = (uint16_t)(a + 62); run_s(t, 25 * 60);
        check(s_writes == w, "author's K: 62 LSB (0.0200 Hz) not written");
        gCtrl.pwm_output = (uint16_t)(a + 63); run_s(t, 1);
        check(s_writes == w + 1, "...63 LSB written");
        g_pid[7].Kp = 0.40 / (62.5e-6 * 1.5967 / 4.083);       /* V3 shifter, REDUCED */
        const uint16_t b = slot_pwm();
        w = s_writes;
        gCtrl.pwm_output = (uint16_t)(b + 800); run_s(t, 25 * 60);
        check(s_writes == w, "REDUCED span: 800 LSB (1.96e-9) not written");
        gCtrl.pwm_output = (uint16_t)(b + 830); run_s(t, 1);
        check(s_writes == w + 1, "...830 LSB written");
        g_pid[7].Kp = 0.0;                                     /* no CT */
        const uint16_t c = slot_pwm();
        w = s_writes;
        gCtrl.pwm_output = (uint16_t)(c - 64); run_s(t, 25 * 60);
        check(s_writes == w, "no CT: 64 LSB not written");
        gCtrl.pwm_output = (uint16_t)(c - 65); run_s(t, 1);
        check(s_writes == w + 1, "...65 LSB written");
    }

    printf("livestore: %d/%d\n", s_n - s_fail, s_n);
    return s_fail ? 1 : 0;
}
