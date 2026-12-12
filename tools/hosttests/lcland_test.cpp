/* lcland_test.cpp - build 68's LC landing: one arm, then wait for the ramp.
 *
 * Runs LC's arm-and-wait block, as pulled out of do_ltic_calibrate() by
 * extract.py, against a model of the detector: the divider stops while Arm is
 * held low and reads near its top meanwhile; it syncs on the first pulse after
 * the release and lands where the case puts it; the sweep then grows the
 * interval by `rate` ns each second, and the RC ramp turns the interval into a
 * voltage (tau 1.14 us, Vsat 2.97 V, the author's board) - a full-second pulse
 * (3.28 V) on the wrong side of the edge, the bottom noise (~0.06 V) at it.
 * Before each arm LC asks lc_ref_ok() for a fix and this second's pulse; the
 * test answers it arm by arm. */
#include "common.h"

#define PIN_PICDIV_ARM     3
#define EVT_NEED_LTIC_CAL  (1u << 5)
enum { CALIB_NONE = 0, CALIB_LC = 3 };
static volatile uint16_t g_calib_remaining;
static volatile bool     g_calib_active;
static volatile uint8_t  g_calib_kind;
static volatile float    g_ltic_voltage;
static int    g_restores = 0;
static double g_restored = 0.0;
static void lc_restore(double prev16) { g_restores++; g_restored = prev16; }

/* ---- the detector model ---- */
static double g_rate = 6.0;                  /* ns/s the interval grows by   */
static std::vector<double> g_landings;       /* where each arm lands [ns]    */
static size_t g_arms = 0;
static int    g_pin = HIGH;
static bool   g_stopped = false, g_sync_due = false;
static double g_phi = 0.0;                   /* interval GPS -> picPPS [ns]  */
static const double STOP_V = 1.50;           /* in band on purpose: a trap   */
static void digitalWrite(int, int v)
{
    if (v == LOW && g_pin == HIGH) { g_stopped = true; g_sync_due = false; }
    if (v == HIGH && g_pin == LOW) { g_sync_due = true; }
    g_pin = v;
}
static float ramp(double phi)
{
    if (phi < 0.0) return 3.28f;
    double v = 2.97 * (1.0 - exp(-phi / 1140.0));
    return (float)(v < 0.06 ? 0.06 : v);
}
/* The firmware's wait_secs_pwm(): n seconds, the countdown with them. */
static void wait_secs_pwm(uint16_t n, uint16_t)
{
    while (n--) {
        g_ms += 1000u;
        if (g_calib_remaining > 0) g_calib_remaining--;
        if (g_sync_due) {                           /* the first pulse after release */
            g_sync_due = false; g_stopped = false;
            g_phi = g_landings[g_arms < g_landings.size() ? g_arms : g_landings.size() - 1];
            g_arms++;
        } else if (!g_stopped) {
            g_phi += g_rate;
        }
        g_ltic_voltage = g_stopped ? (float)STOP_V : ramp(g_phi);
    }
}

/* lc_ref_ok(): the answer before each arm, in order; past the list, yes. */
static std::vector<bool> g_ref;
static size_t g_ref_calls = 0;
static bool lc_ref_ok(void) { size_t i = g_ref_calls++; return i < g_ref.size() ? g_ref[i] : true; }

#include "lcland.inc"

/* want_err: the reason LC must give when it gives up, nullptr if it must not */
static bool one(const char *name, double rate, std::vector<double> landings,
                const char *want_err, int want_arms, int max_wait_s,
                std::vector<bool> ref = {})
{
    printf("%s\n", name);
    bool want_ok = want_err == nullptr;
    g_rate = rate; g_landings = landings; g_arms = 0; g_ref = ref; g_ref_calls = 0;
    g_pin = HIGH; g_stopped = false; g_sync_due = false; g_phi = 0.0;
    g_ltic_voltage = ramp(0.0);
    g_calib_remaining = 1000; g_calib_active = true; g_calib_kind = CALIB_LC;
    g_evt = EVT_NEED_LTIC_CAL; g_restores = 0;
    OUT_SERIAL.lines.clear();
    uint32_t t0 = g_ms;
    bool ok = lc_land(40000, 41234.5);
    double secs = (g_ms - t0) / 1000.0;
    int f0 = g_fail;
    CHECK(ok == want_ok, "result %d, wanted %d", ok, want_ok);
    CHECK((int)g_arms == want_arms, "%d arms, wanted %d", (int)g_arms, want_arms);
    CHECK(g_pin == HIGH, "the Arm pin is released");
    if (want_ok) {
        float v = g_ltic_voltage;
        CHECK(v > 0.10f && v < 2.5f, "on the ramp (%.3f V)", v);
        if (max_wait_s > 0)          /* carried in from below: enters at the bottom */
            CHECK(v < 0.3f, "entered at the bottom of the band (%.3f V)", v);
        CHECK(OUT_SERIAL.count("on the ramp —") == 1, "says so");
        CHECK(g_restores == 0, "the code is not restored");
        CHECK(g_calib_remaining == 1000 - 8, "countdown paused while waiting (%u)", (unsigned)g_calib_remaining);
        CHECK(secs <= 8.0 * want_arms + LC_RAMP_WAIT_S * (want_arms - 1) + max_wait_s,
              "took %.0f s", secs);
    } else {
        CHECK(g_restores == 1 && g_restored == 41234.5, "the loop's code is put back");
        CHECK(!(g_evt & EVT_NEED_LTIC_CAL) && !g_calib_active && g_calib_kind == CALIB_NONE &&
              g_calib_remaining == 0, "LC ends cleanly");
        CHECK(OUT_SERIAL.count("ERROR") == 1 && OUT_SERIAL.count(want_err) == 1, "and says why");
    }
    printf("    %.0f s, %d arm(s): %s\n", secs, (int)g_arms,
           OUT_SERIAL.lines.empty() ? "" : OUT_SERIAL.lines.back().second.c_str());
    if (g_fail != f0) OUT_SERIAL.dump();
    return ok;
}

int main()
{
    /* the author's board: landings in the band - goes on at the first look */
    const char *E_ARMS = "the phase did not reach the ramp after two arms";
    const char *E_REF  = "no GPS fix or no 1PPS to sync the picDIV to";
    one("landing +500 ns (in the band)",                    6.0, {500.0},          nullptr, 1, 0);
    /* right at the edge: build 67 looked at 30-36 ns, under the 39 ns floor */
    one("landing +2 ns (at the edge)",                      6.0, {2.0},            nullptr, 1, 3);
    /* the wrong side of the edge: the full-second pulse, then the ramp */
    one("landing -100 ns (wrong side), 6 ns/s",             6.0, {-100.0},         nullptr, 1, 20);
    one("landing -400 ns (wrong side), 4 ns/s",             4.0, {-400.0},         nullptr, 1, 105);
    /* too far for one wait: a second arm that lands well */
    one("landing -700 ns, then +300 ns on the second arm",  4.0, {-700.0, 300.0},  nullptr, 2, 0);
    /* and one that does not: LC gives up, restored */
    one("landing -700 ns twice, 4 ns/s",                    4.0, {-700.0, -700.0}, E_ARMS, 2, 0);
    /* past the top of the band (2.5 V): the sweep only takes it further */
    one("landing +2500 ns twice (above the band)",          6.0, {2500.0, 2500.0}, E_ARMS, 2, 0);
    /* nothing to sync to: no arm at all, and the reason given */
    one("no fix or no pulse before the first arm",          6.0, {500.0},          E_REF,  0, 0, {false});
    /* the reference gone by the second arm: not armed blind */
    one("reference lost before the second arm",             4.0, {-700.0, 300.0},  E_REF,  1, 0, {true, false});
    printf("lcland: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
