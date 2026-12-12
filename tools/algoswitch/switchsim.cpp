/* Host simulation: does an algorithm change actually restart the incoming loop?
 *
 * Driven by tools/algoswitch/run.sh, which builds it twice — against the tree as
 * it stands and against a copy with algo_take_restart() forced false — so the
 * two outputs bracket the restart hook. See that script for why.
 *
 * PLANT. The board the logs came from: 319.5 uHz per PWM LSB (measured), the
 * LTIC detector at 1252 ns/V centred on 1.85 V (LNV/LTO), LPOL -1, 3 ns of
 * white phase noise and 20 mHz on the frequency average. No thermal drift and
 * no flicker floor: what is under test is a state machine, not a noise budget.
 *
 * SIGN CONVENTION, and it is worth stating because it cost an hour. Two signs
 * are independent — how frequency follows PWM (SIM_FSIGN) and how the detector
 * voltage follows phase (SIM_PSIGN) — and only ONE of the four combinations
 * makes algorithm 11 converge: +1 and -1. That is the firmware's own comment
 * made visible ("TIM2 and the LTIC detector have opposite orientation, so the
 * frequency branch and the phase branch carry opposite signs"): the loops are
 * not sign-agnostic, and a simulation that guesses this wrong reports a runaway
 * that the hardware does not have. run.sh passes the pair that matches the
 * board; change them only against a measurement. */
#include <Arduino.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <event_groups.h>
#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_algorithms.h"
#include <cstdio>
#include <cmath>
#include <cstring>

unsigned long g_sim_evt = 0;

/* ---- symbols the algorithms TU expects from the rest of the firmware ---- */
FreqData_t gFreq;
CtrlData_t gCtrl;
SemaphoreHandle_t xFreqMutex = 0;
EventGroupHandle_t xSysEvents = 0;
float g_aht_temp = 25.0f, g_bmp_temp = 25.0f;
uint16_t g_freq_damp_win_dpll = 100, g_freq_damp_win_lock = 100;
float g_ltic_voltage = 1.85f;
volatile bool g_ltic_kept = false;   /* build 66: algorithm 13 reads it */
TeeSerial g_tee(Serial, Serial1);
bool gpsdo_dac_fine_available(void) { return false; }
double gpsdo_dac_last16f(void) { return 0.0; }   /* double, as gpsdo_dac.h has it */
extern "C" float ubx_timtp_correction_for_pps(uint32_t) { return 0.0f; }
volatile uint32_t g_qerr_paired = 0, g_qerr_unpaired = 0;
/* The flash ring is not part of this harness — algorithm 13 only touches it
 * when the operator changes KR/KQ/KT, which never happens here. */
bool     flash_ring_write(uint8_t, const uint8_t *, uint16_t) { return true; }
uint16_t flash_ring_read_newest(uint8_t, uint8_t *, uint16_t) { return 0; }

/* ---- plant ------------------------------------------------------------- */
#ifndef SIM_FSIGN
#define SIM_FSIGN (+1.0)
#endif
#ifndef SIM_PSIGN
#define SIM_PSIGN (+1.0)
#endif
static const double HZ_PER_LSB = 319.5e-6;     /* measured on the board      */
static const double NS_PER_HZ_S = 100.0;       /* 1 Hz error = 100 ns/s      */
static double sim_phase_ns = 0.0;
static double sim_f_hz     = 0.0;
static uint16_t sim_pwm0   = 41000;            /* PWM at zero frequency error */
static unsigned sim_seed   = 12345u;
static unsigned sim_arms   = 0;

static double sim_noise(double rms)
{
    /* deterministic, so two runs of this program are comparable */
    sim_seed = sim_seed * 1103515245u + 12345u;
    double a = (double)((sim_seed >> 16) & 0x7FFF) / 32767.0;
    sim_seed = sim_seed * 1103515245u + 12345u;
    double b = (double)((sim_seed >> 16) & 0x7FFF) / 32767.0;
    if (a < 1e-9) a = 1e-9;
    return rms * sqrt(-2.0 * log(a)) * cos(6.283185307 * b);
}

static void sim_step(uint16_t pwm, uint32_t pps)
{
    sim_f_hz = SIM_FSIGN * ((double)pwm - (double)sim_pwm0) * HZ_PER_LSB;
    sim_phase_ns += sim_f_hz * NS_PER_HZ_S;
    if (g_sim_evt & EVT_ARM_PICDIV) {
        /* the divider lands on a quantised edge, not exactly zero */
        sim_phase_ns = sim_noise(300.0);
        g_sim_evt &= ~EVT_ARM_PICDIV;
        sim_arms++;
    }

    double v = (double)g_ltic.zero_offset
             + SIM_PSIGN * (sim_phase_ns + sim_noise(3.0))
                         / (double)g_ltic.ns_per_volt;
    if (v < 0.01) v = 0.01;
    if (v > 3.29) v = 3.29;
    g_ltic_voltage = (float)v;

    double f = 10000000.0 + sim_f_hz + sim_noise(0.02);
    gFreq.avg10 = f; gFreq.avg100 = f; gFreq.avg1000 = f;
    gFreq.full10 = gFreq.full100 = (pps > 100);
    gFreq.full1000 = false;
    gFreq.instant_offset = (int16_t)(sim_f_hz + 0.5);
    gFreq.ppscount = pps;
}


static uint16_t g_pwm = 41500;
static uint32_t g_pps = 0;

static void run(uint8_t algo, int secs)
{
    for (int i = 0; i < secs; i++) {
        g_pps++;
        sim_step(g_pwm, g_pps);
        g_pwm = adjustVctlPWM(g_pwm, g_pps, algo);
    }
}

/* Run algo 12 until it applies a correction, then return immediately: this
 * leaves the loop with a slew in flight (s_mla_returning true), which is the
 * exact moment Marek's switch happened. */
static int run12_until_correction(int limit)
{
    mlacc_stats_t s0, s1; mlacc_get_stats(&s0);
    for (int i = 0; i < limit; i++) {
        g_pps++;
        sim_step(g_pwm, g_pps);
        g_pwm = adjustVctlPWM(g_pwm, g_pps, 12);
        mlacc_get_stats(&s1);
        if (s1.corrections != s0.corrections) return i + 1;
    }
    return -1;
}

int main(void)
{
    g_ltic.ns_per_volt = 1252.0f;
    g_ltic.zero_offset = 1.85f;
    g_ltic.range_ns    = 1880.0f;
    g_ltic.polarity    = -1;
    g_ltic.acq_threshold_ns = 100.0f;
    g_ltic.dpll_lock_thresh = 0.05f;
    g_ltic.lock_interval_s  = 10;
    g_ltic.state       = 2;                 /* a persisted LOCK, as on the bench */
    g_lars.time_const_s = 100; g_lars.filter_div = 4; g_lars.gain = 0.0f;
    g_lars.lock_ns_lim = 50; g_lars.lock_factor = 2;
    g_pid[7].Kp = 1252.0;
    ltic_autotune();

    printf("plant: 319.5 uHz/LSB, detector 1252 ns/V @1.85 V, LPOL -1\n\n");

    /* ---- TEST 1: 12 -> 11 -> 12, leaving algo 12 mid-slew --------------- */
    run(11, 1200);                                  /* algo 11 takes the lock */
    int t = run12_until_correction(3000);
    mlacc_stats_t a; mlacc_get_stats(&a);
    printf("algo 12 first correction after %d s (level %u)\n", t, a.last_action);

    run(11, 600);                                   /* switch away, mid-slew  */
    printf("away on algo 11 for 600 s, phase %+.1f ns\n", sim_phase_ns);

    mlacc_stats_t b0, b1, b2;
    run(12, 2);                                     /* re-entry               */
    mlacc_get_stats(&b0);
    run(12, 300);
    mlacc_get_stats(&b1);
    printf("BACK ON ALGO 12, first  300 s: corrections %u, level %u, phase %+.1f ns\n",
           b1.corrections - b0.corrections, b1.last_action, sim_phase_ns);
    run(12, 1500);
    mlacc_get_stats(&b2);
    printf("BACK ON ALGO 12, first 1800 s: corrections %u, level %u, phase %+.1f ns\n",
           b2.corrections - b0.corrections, b2.last_action, sim_phase_ns);

    /* ---- TEST 2: 10 -> 11 -> 10, with a persisted LOCK ------------------ */
    run(10, 600);                                   /* algo 10 owns the loop  */
    run(11, 600);                                   /* operator tries algo 11 */
    unsigned arms0 = sim_arms;
    uint8_t  st0   = g_ltic.state;
    run(10, 300);                                   /* and switches back      */
    printf("BACK ON ALGO 10 after 300 s: state %u -> %u, picDIV arms %u\n",
           st0, g_ltic.state, sim_arms - arms0);

    /* ---- TEST 4: switch to algo 10 while the phase is NOT where a LOCK
     * belongs. The persisted state still says LOCK; only a loop that starts
     * from a defined state re-checks that claim, demotes to ACQ and re-arms. */
    run(11, 300);
    sim_phase_ns = -1200.0;                         /* knocked off the ramp   */
    {
        unsigned arms1 = sim_arms;
        uint8_t  s1x   = g_ltic.state;
        run(10, 200);
        printf("ALGO 10 entered with the phase off the ramp: state %u -> %u,"
               " picDIV arms %u, phase %+.1f ns\n",
               s1x, g_ltic.state, sim_arms - arms1, sim_phase_ns);
    }

    /* ---- TEST 3: does a legacy PID carry its integrator across? --------- */
    run(3, 400);
    uint16_t p0 = g_pwm;
    run(11, 300);
    uint16_t p1 = g_pwm;
    run(3, 100);                                    /* one 100 s update       */
    printf("ALGO 3 re-entry: pwm %u -> %u on the first update (step %+d)\n",
           p1, g_pwm, (int)g_pwm - (int)p1);
    (void)p0;
    return 0;
}
