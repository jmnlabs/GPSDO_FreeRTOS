/* loopsim — run a real control loop against a MEASURED board.
 *
 * hostcheck proves the tree compiles; algoswitch proves a loop restarts. This
 * one asks the question neither can: does the loop actually hold the phase, on
 * THIS oscillator, against the disturbance it really saw?
 *
 * It does that by replaying a plant reconstructed from a log rather than a
 * plant invented here. Given the PWM the firmware applied and the phase the
 * detector reported, the control the oscillator NEEDED at each second follows
 * directly:
 *
 *     d(phase)/dt = -(pwm_applied - pwm_required) * K     [ns/s]
 *
 * so pwm_required = pwm_applied + (d phase/dt) / K. K is one PWM LSB expressed
 * in ns/s of phase, measured on the board (319.5 uHz per LSB at 10 MHz = 0.03195
 * ns/s per LSB). Feed that pwm_required back in as the disturbance and the
 * simulated oscillator drifts exactly as the real one did, including whatever
 * the room was doing to it.
 *
 * THE SIGN IS MEASURED, NOT ASSUMED. The reconstruction works for either
 * polarity, but only one of them yields a plausible oscillator: on the 26.08 log
 * "frequency falls as PWM rises" gives a required control wandering 3.3 LSB over
 * 2.25 h, while the opposite sign demands 8.6 LSB of far faster motion to explain
 * the same data. The gentler one is the oscillator; the other is an artefact of
 * the wrong sign. Check this again on any board whose EFC wiring differs.
 *
 * The sawtooth is replayed from the log too, so the qErr path is exercised with
 * the receiver's real ramp rather than a random draw.
 *
 * Usage:  loopsim <plant.csv> <algo> [noise_ns] [seed]
 *   plant.csv: header "pwm_req,qerr", one row per second.
 */
#include <Arduino.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <event_groups.h>
#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_algorithms.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <vector>

unsigned long g_sim_evt = 0;

FreqData_t gFreq;
CtrlData_t gCtrl;
SemaphoreHandle_t  xFreqMutex  = 0;
EventGroupHandle_t xSysEvents  = 0;
float    g_aht_temp = 25.0f, g_bmp_temp = 25.0f;
uint16_t g_freq_damp_win_dpll = 100, g_freq_damp_win_lock = 100;
float    g_ltic_voltage = 2.08f;
/* Whether this second's reading is a kept one - the last reading published
 * again, because the burst could not be read at its edge or the outlier gate
 * held a jump back (ltic_read_fast() in gpsdo_tasks.cpp). Build 66's
 * algorithm 13 reads it. Only the board model sets it: LOOPSIM_KEPT and
 * LOOPSIM_KEPT0, and the gate's hold (LOOPSIM_GATE) while any board knob is
 * on. */
volatile bool g_ltic_kept = false;
TeeSerial g_tee(Serial, Serial1);
/* Whether the board has a sub-LSB path at all. A plain 16-bit PWM build has
 * none, and then a correction smaller than one LSB is not merely rounded — it
 * is LOST, because the integer step is truncated toward zero. Switchable so the
 * same plant can be run both ways: LOOPSIM_FINE=0 for a 16-bit board. */
static bool s_fine = true;
/* The second the loop first ran - LOOPSIM_FULL100 delays it - for the
 * first-minute figure in the report. */
static bool   s_loop_started = false;
static size_t s_loop_start   = 0;
/* LOOPSIM_SWITCH (build 79): the second, what the outgoing loop said of
 * itself then, and what happened in the ten minutes after. */
static size_t   s_sw_i      = (size_t)-1;
static bool     s_sw_locked = false;
static double   s_sw_pwm0   = 0.0, s_sw_maxph = 0.0, s_sw_maxdu = 0.0;
static unsigned s_sw_arms0  = 0;
bool  gpsdo_dac_fine_available(void) { return s_fine; }
static double g_dac_fine = 0.0;
/* DOUBLE, as gpsdo_dac.h declares it. This read float, and nothing warned:
 * the header is not included here, so the two only met at link time and the
 * firmware's fine_base() read the return register as a double - garbage,
 * usually within one LSB of the truth, so it was believed. Every correction
 * of algorithms 12 and 13 was booked against a wrong base: algorithm 13's
 * frequency state picked up an error of several LSB, and its longer horizons
 * looked unstable (KT 1000: 777 ns) when they are not (9 ns). A board has no
 * such fault - there the definition is double. `g++ -flto -Wlto-type-mismatch`
 * over loopsim.cpp and gpsdo_algorithms.cpp is the check that finds it. */
double gpsdo_dac_last16f(void) { return g_dac_fine; }
static double s_qerr_now = 0.0;
/* What the firmware subtracts: this second's qErr, or - for a kept reading -
 * the qErr of the pulse that reading came from, as ubx_timtp_latch_keep()
 * arranges on the board. */
static double s_qerr_corr = 0.0;
extern "C" float ubx_timtp_correction_for_pps(uint32_t) { return (float)s_qerr_corr; }
volatile uint32_t g_qerr_paired = 0, g_qerr_unpaired = 0;
/* The flash ring is not part of this harness — algorithm 13 only touches it
 * when the operator changes KR/KQ/KT, which never happens here. */
bool     flash_ring_write(uint8_t, const uint8_t *, uint16_t) { return true; }
uint16_t flash_ring_read_newest(uint8_t, uint8_t *, uint16_t) { return 0; }

/* ---- measured board constants ---------------------------------------- */
static const double K_NS_PER_S_PER_LSB = 319.5e-6 * 100.0;   /* 0.03195 */
static double NS_PER_VOLT = 1252.0;   /* LNV */
static double ZERO_OFFSET = 2.0809;  /* LZO */
static double RANGE_NS    = 3000.0;   /* LRN — the swing LC measured  */

/* LOOPSIM_HOLD's measurements: the second the loop resumed, the code then,
 * how far the model had moved it, the jump the loop's first second made, and
 * the worst phase in the hour after. */
static size_t s_hold_end_i = (size_t)-1;
static double s_hold_pre = 0.0, s_hold_moved = 0.0, s_hold_jump = 0.0, s_hold_maxph = 0.0;

static unsigned s_seed = 1;
static double gauss(double rms)
{
    s_seed = s_seed * 1103515245u + 12345u;
    double a = ((s_seed >> 16) & 0x7FFF) / 32767.0;
    s_seed = s_seed * 1103515245u + 12345u;
    double b = ((s_seed >> 16) & 0x7FFF) / 32767.0;
    if (a < 1e-9) a = 1e-9;
    return rms * sqrt(-2.0 * log(a)) * cos(6.283185307 * b);
}

/* A SECOND STREAM for the board model (LOOPSIM_LANDQ, _EDGEN, _KEPT), so that
 * switching it on does not reshuffle the detector's white noise: a run with
 * and without it then differ by the model and by nothing else. */
static unsigned s_seed2 = 1;
static double urand2(void)
{
    s_seed2 = s_seed2 * 1103515245u + 12345u;
    return ((s_seed2 >> 16) & 0x7FFF) / 32768.0;
}
static double gauss2(double rms)
{
    double a = urand2(), b = urand2();
    if (a < 1e-9) a = 1e-9;
    return rms * sqrt(-2.0 * log(a)) * cos(6.283185307 * b);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: loopsim <plant.csv> <algo> [noise_ns] [seed]\n"); return 2; }
    const char *path = argv[1];
    int algo = atoi(argv[2]);
    double noise = (argc > 3) ? atof(argv[3]) : 2.45;
    if (argc > 4) s_seed = (unsigned)atoi(argv[4]);
    /* The seed offsets the replayed noise as well, so "five seeds" still means
     * five independent draws when the noise comes from a file. */
    unsigned s_seed_start = s_seed;
    s_seed2 = 7907u * s_seed_start + 101u;
    { const char *e = getenv("LOOPSIM_FINE"); if (e && atoi(e) == 0) s_fine = false; }
    bool trace = false;
    { const char *e = getenv("LOOPSIM_TRACE"); if (e && atoi(e)) trace = true; }
    const char *dump = getenv("LOOPSIM_DUMP");

    std::vector<double> req, qerr;
    {
        FILE *f = fopen(path, "r");
        if (!f) { fprintf(stderr, "cannot open %s\n", path); return 2; }
        char line[256];
        if (!fgets(line, sizeof(line), f)) return 2;    /* header */
        while (fgets(line, sizeof(line), f)) {
            double a, b;
            if (sscanf(line, "%lf,%lf", &a, &b) == 2) { req.push_back(a); qerr.push_back(b); }
        }
        fclose(f);
    }
    if (req.empty()) { fprintf(stderr, "no rows\n"); return 2; }

    /* Board configuration as the 26.08 run had it - or another board's:
     * LOOPSIM_LNV / LOOPSIM_LZO / LOOPSIM_LRN are LC's three numbers and
     * LOOPSIM_KP7 the CT result (g_pid[7].Kp), as LL prints them. Build 65
     * needed them: a 1665 ns band does not behave like a 3000 ns one at a
     * cold start, and the 04.10 fault only reproduced with the board's own. */
    { const char *e = getenv("LOOPSIM_LNV"); if (e) NS_PER_VOLT = atof(e); }
    { const char *e = getenv("LOOPSIM_LZO"); if (e) ZERO_OFFSET = atof(e); }
    { const char *e = getenv("LOOPSIM_LRN"); if (e) RANGE_NS    = atof(e); }
    g_ltic.ns_per_volt = (float)NS_PER_VOLT;
    g_ltic.zero_offset = (float)ZERO_OFFSET;
    g_ltic.range_ns    = (float)RANGE_NS;
    g_ltic.polarity    = -1;
    g_ltic.acq_threshold_ns = 200.0f;   /* LAT */
    g_ltic.dpll_lock_thresh = 0.05f;
    g_ltic.lock_interval_s  = 10;
    g_ltic.state       = 2;
    g_lars.time_const_s = 100; g_lars.filter_div = 4; g_lars.gain = 0.0f;
    g_lars.lock_ns_lim  = 50;  g_lars.lock_factor = 2;
    /* ...and the same knobs the CLI exposes, so a capture can be replayed with
     * the settings the board actually had rather than with these defaults. The
     * 12.09 work needed LTC 60 / LFD 3 / LPL 100 / LPF 5 / LG 2.130 to
     * reproduce what the bench log showed, and reproducing it was the whole
     * argument. Same pattern as LOOPSIM_MG and the KT/KR/KQ trio below. */
    { const char *e = getenv("LOOPSIM_LTC"); if (e) g_lars.time_const_s = (uint16_t)atoi(e); }
    { const char *e = getenv("LOOPSIM_LFD"); if (e) g_lars.filter_div   = (uint8_t)atoi(e); }
    { const char *e = getenv("LOOPSIM_LPL"); if (e) g_lars.lock_ns_lim  = (uint16_t)atoi(e); }
    { const char *e = getenv("LOOPSIM_LPF"); if (e) g_lars.lock_factor  = (uint8_t)atoi(e); }
    { const char *e = getenv("LOOPSIM_LG");  if (e) g_lars.gain         = (float)atof(e); }
    { const char *e = getenv("LOOPSIM_LD");  if (e && atof(e) > 0.0) g_lars.damping = (float)atof(e); }
    g_pid[7].Kp = 1252.0;                /* CT: lsb_per_ns = Kp/0.40/100 = 31.3 */
    { const char *e = getenv("LOOPSIM_KP7"); if (e) g_pid[7].Kp = atof(e); }
    /* LOOPSIM_CT=<factor>: what if CT is wrong? The firmware believes this many
     * times the gain the plant actually has. A loop whose only memory of the
     * phase is a frequency state can turn a gain error into a STANDING PHASE
     * OFFSET rather than slow convergence, which is not obvious until you look
     * for it — so it has to be askable. 1.0 = CT is right. */
    { const char *e = getenv("LOOPSIM_CT"); if (e) g_pid[7].Kp *= atof(e); }
    /* LOOPSIM_KALL=<factor>: the same question for the WHOLE set CT derives —
     * every PID set, the NN step and (through ltic_autotune below) the LTIC
     * gains — from a K this many times too small, as algo_coeffs_from_k()
     * would on a board whose EFC span jumper sits in the other position.
     * LOOPSIM_CT scales only the one Kp that algorithms 11-13 read. 1.0 =
     * CT is right; 0.2 = a fifth of the gain. */
    { const char *e = getenv("LOOPSIM_KALL"); if (e) algo_coeffs_from_k((0.40 / 1252.0) / atof(e)); }
    /* MG override, to ask what a hand-set algo-12 gain does. Zero = derive. */
    { const char *e = getenv("LOOPSIM_MG"); if (e) g_mlacc_gain = (float)atof(e); }
    /* KT/KR/KQ, so the algo-13 knobs can be swept the way MG can. */
    { const char *e = getenv("LOOPSIM_KT"); if (e) g_kf_horizon_s = (uint16_t)atoi(e); }
    /* KC: the controller's horizon, separate from KT since build 36. 0 = KT/3
     * (KT/6 in builds 61-67). */
    { const char *e = getenv("LOOPSIM_KC"); if (e) g_kf_ctl_s = (uint16_t)atoi(e); }
    /* LOOPSIM_KF: the horizon while a disturbance lasts (build 69); 0 = off. */
    { const char *e = getenv("LOOPSIM_KF"); if (e) g_kf_fast_s = (uint16_t)atoi(e); }
    { const char *e = getenv("LOOPSIM_KR"); if (e) g_kf_r_ns = (float)atof(e); }
    { const char *e = getenv("LOOPSIM_KQ"); if (e) g_kf_q = (float)atof(e); }
    { const char *e = getenv("LOOPSIM_MR"); if (e) g_mlacc_run_level = (uint8_t)atoi(e); }
    /* MF override: 0 follow, 1 stored, 2 sigma formula, 3 measured. Lets the
     * gain and the limit table be varied independently, which is the only way
     * to tell which of the two a symptom belongs to. */
    { const char *e = getenv("LOOPSIM_MF"); if (e) g_mlacc_thr_src = (uint8_t)atoi(e); }
    /* MM: algorithm 12's mode, 1 calm (default) or 0 the original path. */
    { const char *e = getenv("LOOPSIM_MM"); if (e) g_mlacc_mode = (uint8_t)atoi(e); }
    ltic_autotune();

    double   s_last_err_lsb = 0.0;       /* control minus what the plant needed */
    double   phase = 0.0;                /* true detector phase [ns]        */
    /* Start away from zero to ask about PULL-IN rather than hold. */
    { const char *e = getenv("LOOPSIM_PH0"); if (e) phase = atof(e); }
    /* LOOPSIM_STUCK=<ns>: the detector reports this, always, whatever the
     * oscillator does. A picDIV that never synced looks exactly like this — see
     * the 26.08 21:47 log, Vphase flat at 3.116 V for five and a half minutes. */
    double stuck = 0.0; bool is_stuck = false;
    { const char *e = getenv("LOOPSIM_STUCK"); if (e) { stuck = atof(e); is_stuck = true; } }
    /* LOOPSIM_RAIL=1: the picDIV never synced, so the ramp sits against a rail
     * and the detector reports nothing VALID at all — distinct from STUCK,
     * which reports a valid reading that never moves. This is the failure the
     * board actually shows after a reset, and the one a loop with no frequency
     * input cannot see its way out of: no phase, no measurement, no correction,
     * and the oscillator walks. Arming the divider clears it, which is the
     * whole point of having something that arms. */
    bool is_rail = false;
    { const char *e = getenv("LOOPSIM_RAIL"); if (e) is_rail = (atoi(e) != 0); }

    /* LOOPSIM_NOISEFILE=<csv with a dph column>: use a MEASURED detector
     * residual instead of white Gaussian noise.
     *
     * This exists because the white model flattered algorithm 13. A ramp TIC
     * read by a 12-bit ADC does not produce white noise — there is the
     * receiver's sawtooth residual, the ramp's own drift, and 1/f in
     * everything — and a Kalman filter that estimates R from FIRST DIFFERENCES
     * measures only the white part. Correlated noise therefore makes the filter
     * believe the detector more than it deserves, which is exactly the
     * bandwidth error the 27/28.08 hardware run showed: identical short-tau
     * ADEV, 30% worse at 256-4096 s.
     *
     * The sequence replayed here is the dph column from a real disciplined run,
     * so it carries the loop's own residual as well as the detector's noise —
     * an overestimate. That is the safe direction for the question being asked,
     * which is whether a loop over-trusts a correlated measurement. */
    /* LOOPSIM_DNOISE=<ns> [LOOPSIM_DTAU=<s>]: a SLOW error in the detector's
     * zero, on top of the white noise.
     *
     * This is the thing the white model cannot represent and the thing the
     * hardware plainly has: LZO moves with temperature, the receiver's
     * sawtooth residual walks over minutes, and the ramp itself drifts. A
     * filter that estimates its measurement noise from FIRST DIFFERENCES — as
     * algorithm 13 does, and as algorithm 12's sigma does — measures only the
     * white part and is blind to this by construction. It therefore trusts the
     * detector more than it should, and follows the drift into the oscillator.
     *
     * Modelled as Ornstein-Uhlenbeck so it is stationary rather than a random
     * walk that wanders off: a stated sd and a stated correlation time, both
     * askable, so the question "how much correlated detector error does it take
     * to explain the bench result" has a number for an answer. */
    double dn = 0.0, dtau = 1000.0;
    { const char *e = getenv("LOOPSIM_DNOISE"); if (e) dn = atof(e); }
    { const char *e = getenv("LOOPSIM_DTAU");   if (e) dtau = atof(e); }
    double dz = 0.0;
    double dstep = (dn > 0.0 && dtau > 1.0) ? dn * sqrt(2.0 / dtau) : 0.0;

    std::vector<double> nfile;
    { const char *e = getenv("LOOPSIM_NOISEFILE");
      if (e) {
        FILE *nf = fopen(e, "r");
        if (!nf) { fprintf(stderr, "cannot open %s\n", e); return 1; }
        char ln[4096]; int col = -1;
        if (fgets(ln, sizeof(ln), nf)) {          /* header: find "dph" */
            int i = 0; char *tok = strtok(ln, ",\r\n");
            while (tok) { if (!strcmp(tok, "dph")) { col = i; break; } i++; tok = strtok(NULL, ",\r\n"); }
        }
        if (col < 0) { fprintf(stderr, "%s has no dph column\n", e); return 1; }
        while (fgets(ln, sizeof(ln), nf)) {
            int i = 0; char *tok = strtok(ln, ",\r\n"); double v = 0.0; bool got = false;
            while (tok) { if (i == col) { v = atof(tok); got = (tok[0] != '\0'); break; } i++; tok = strtok(NULL, ",\r\n"); }
            if (got) nfile.push_back(v);
        }
        fclose(nf);
        if (nfile.size() < 100) { fprintf(stderr, "%s: too few rows\n", e); return 1; }
        /* Centre it: a standing offset would be a calibration error, not noise. */
        double mu = 0.0; for (double v : nfile) mu += v; mu /= (double)nfile.size();
        for (double &v : nfile) v -= mu;
      }
    }
    uint16_t pwm   = (uint16_t)(req[0] + 0.5);
    /* LOOPSIM_F0=<lsb>: start with the control this far from what the oscillator
     * needs, i.e. with a real frequency error. Without it the run begins exactly
     * on frequency, which makes a far-out phase sit perfectly still — a state
     * the hardware essentially never reaches and which no stall test can tell
     * from a dead detector. */
    { const char *e = getenv("LOOPSIM_F0"); if (e) pwm = (uint16_t)(req[0] + atof(e) + 0.5); }
    g_dac_fine     = pwm;
    unsigned arms_seen = 0, first_arm = 0;
    unsigned last_unsettled = 0;
    /* Where an arm actually lands, measured on hardware — see the arm model. */
    double arm_ofs = -1300.0, arm_sd = 300.0;
    { const char *e = getenv("LOOPSIM_ARMOFS"); if (e) arm_ofs = atof(e); }
    { const char *e = getenv("LOOPSIM_ARMSD");  if (e) arm_sd  = atof(e); }
    /* THE FOURTH FLATTERING MODEL IN THIS FILE: the arm used to land instantly.
     *
     * It does not. Arming stops the divider's output and waits for the next
     * 1PPS edge; the LTIC ramp is sampled throughout and, with nothing stopping
     * it, reads near its top. Six arms in the 03/04.09 overnight capture, the
     * three seconds after each and then the fourth:
     *
     *   1425.4 1378.0 1378.0 | -1453.4      1444.7 1394.9 1397.0 | -1326.9
     *   1437.5 1381.0 1381.0 |  -947.1     -1357.5 1378.1 1380.3 | -1320.8
     *   1437.5 1381.0 1381.0 | -1106.4
     *   1437.5 1381.0 1381.0 | -1740.9
     *
     * The same three numbers every time, because it is the rail and not a
     * measurement - and IN BAND, so a simulator that lands instantly cannot see
     * what the loop does with them. The first arm of that capture is what it
     * does: +1653 LSB commanded in 105 s off three rail readings, a board taken
     * from 0.01 Hz to 0.50 Hz by its own loop, and 2373 s of HOLD after.
     *
     * FOUR, NOT THREE (build 42). Three is how many rail readings a capture
     * SHOWS; the loop sees one more, because ltic_arm_picdiv() only sets an
     * event bit and the control task pulls the pin on its next wake. Build 41
     * blanked three and leaked the fourth at both of its arms - rails ending at
     * A+4 in both, the start varying with the dispatch wake and the end fixed by
     * the 1001 ms hold and the resync. The harness has the same one-cycle
     * dispatch (the stub sets g_sim_evt, this file consumes it next iteration),
     * so four here is four there.
     *
     * LOOPSIM_ARMSETTLE=0 turns it off, which is the "before" column. */
    int arm_settle_n = 4; double arm_settle_ns = 1400.0;
    { const char *e = getenv("LOOPSIM_ARMSETTLE"); if (e) arm_settle_n = atoi(e); }
    int arm_settle = 0; double arm_land = 0.0; bool arm_land_due = false;

    /* THIS BOARD'S DIVIDER, RAMP AND READS - three models that build 65's
     * two starts of 07.10 asked for (both from the saved operating point,
     * 17 and 22 minutes to lock, and neither seen in this harness).
     *
     * LOOPSIM_RAMP=<Vsat>: the Kaashoek detector is an RC charge, V =
     * Vsat (1 - exp(-w/tau)) for a pulse w long, and LC measures only its
     * local slope (LNV) at the zero (LZO). With Vsat given, both follow:
     * tau = LNV (Vsat - LZO), and the zero's own width w0 = -tau ln(1 -
     * LZO/Vsat). Below the zero the curve is STEEPER than LNV says - at
     * 17:33 the reading fell 538 ns while the PWM, integrated, moved the
     * phase 243 - and a phase past -w0 wraps the pulse to most of a second,
     * so the reading jumps to the top (3.14 V on the board, after 0.11).
     * Without it the harness stays linear and rails at half the band.
     *
     * LOOPSIM_LANDQ=<L>:<Q>: where an arm lands. The divider's edge can only
     * sit on its own instruction clock and it re-syncs on the first sample
     * of that clock after the PPS, so an arm moves the phase by whole steps
     * of Q, into (-L-Q, -L]: set by the phase the arm was fired from, not
     * drawn afresh. So the board: re-arming a synced divider landed where it
     * was (-1106 -> -1103, -1099 -> -1099, -1117 -> -1118 at 11:49) until
     * the phase crossed the window's floor (-1144 -> -438, one step). Read
     * through the ramp above (Vsat 3.15), ten landings of 04-07.10 lie in
     * -830..-375 ns: L 380, Q 450. At boot the divider has never synced, so
     * the phase it is first armed from is anywhere on a step.
     *
     * LOOPSIM_EDGEN=<ns>: the reading's noise grows away from the zero -
     * 1.2 ns there, ~11 at -900, 10-17 below the window, in the same
     * captures - from nothing at 400 ns to <ns> at 800 and beyond, on top of
     * the white noise.
     *
     * LOOPSIM_KEPT=<p>: away from the zero the board keeps a reading - the
     * last one published again, see ltic_read_fast() - in 30-38 % of
     * seconds, against 0.1 % at lock. With probability p a second more
     * than 50 ns out is kept, never more than LTIC_HOLD_MAX = 3 in a row,
     * and g_ltic_kept says so; LOOPSIM_KEPT0=<p> does the same nearer the
     * zero, where the board keeps about one second in a thousand. */
    double ramp_vs = 0.0, ramp_tau = 0.0, ramp_w0 = 0.0;
    { const char *e = getenv("LOOPSIM_RAMP");
      if (e && atof(e) > ZERO_OFFSET + 0.1) {
          ramp_vs  = atof(e);
          ramp_tau = NS_PER_VOLT * (ramp_vs - ZERO_OFFSET);
          ramp_w0  = -ramp_tau * log(1.0 - ZERO_OFFSET / ramp_vs);
      } }
    double land_L = 0.0, land_Q = 0.0;
    { const char *e = getenv("LOOPSIM_LANDQ");
      if (!(e && sscanf(e, "%lf:%lf", &land_L, &land_Q) == 2 && land_Q > 0.0)) land_Q = 0.0;
      else if (is_rail) phase = -land_Q * urand2(); }
    double edge_n = 0.0, kept_p = 0.0, kept_p0 = 0.0;
    { const char *e = getenv("LOOPSIM_EDGEN"); if (e) edge_n = atof(e); }
    { const char *e = getenv("LOOPSIM_KEPT");  if (e) kept_p = atof(e); }
    { const char *e = getenv("LOOPSIM_KEPT0"); if (e) kept_p0 = atof(e); }
    int kept_run = 0; float kept_v = -1.0f; double kept_q = 0.0;
    const bool board_model = (ramp_vs > 0.0 || land_Q > 0.0 || edge_n > 0.0 || kept_p > 0.0 || kept_p0 > 0.0);
    std::vector<double> rec, applied, wanted, detv;
    rec.reserve(req.size()); applied.reserve(req.size()); wanted.reserve(req.size());

    for (size_t i = 0; i < req.size(); i++) {
        uint32_t pps = (uint32_t)(i + 1);
        /* plant: the applied control is the FINE one, so sub-LSB steering counts */
        /* LOOPSIM_RWFM=<LSB per sqrt(s)>: a random walk added to the required
         * control. The plants are fitted over 600 s windows, so they carry the
         * oscillator's slow wander but none of its faster frequency noise; this
         * puts some back, to ask how a loop copes with an OCXO noisier than the
         * one the plant came from. 0.03 is about 5e-12 at 100 s. */
        static double s_rw = 0.0, s_rw_sig = -1.0; static unsigned s_rw_seed = 0;
        if (s_rw_sig < 0.0) {
            const char *e = getenv("LOOPSIM_RWFM"); s_rw_sig = e ? atof(e) : 0.0;
            s_rw_seed = 7919u * s_seed_start + 17u;
        }
        if (s_rw_sig > 0.0) {
            s_rw_seed = s_rw_seed * 1103515245u + 12345u;
            double a = ((s_rw_seed >> 16) & 0x7FFF) / 32767.0;
            s_rw_seed = s_rw_seed * 1103515245u + 12345u;
            double b = ((s_rw_seed >> 16) & 0x7FFF) / 32767.0;
            if (a < 1e-9) a = 1e-9;
            s_rw += s_rw_sig * sqrt(-2.0 * log(a)) * cos(6.283185307 * b);
        }
        /* LOOPSIM_JUMP=<t>:<ns> and LOOPSIM_FSTEP=<t>:<lsb> (build 78): a
         * disturbance on a loop that has settled - the phase jumps by <ns> at
         * second <t> (a detector glitch, a divider slip), or the control the
         * oscillator needs steps by <lsb> at <t> and stays there. Written to
         * check PR #3 (algorithm 12's TIM2 trim after a slew), and only
         * meaningful for that with LOOPSIM_CNT=1: the default counter reads
         * zero below half a hertz, so the trim's 0.03 Hz gate never opens. */
        static long s_jt = -2, s_ft = -2; static double s_jns = 0.0, s_flsb = 0.0;
        if (s_jt == -2) { s_jt = -1; const char *e = getenv("LOOPSIM_JUMP"); if (e) sscanf(e, "%ld:%lf", &s_jt, &s_jns); }
        if (s_ft == -2) { s_ft = -1; const char *e = getenv("LOOPSIM_FSTEP"); if (e) sscanf(e, "%ld:%lf", &s_ft, &s_flsb); }
        if ((long)pps == s_jt) phase += s_jns;
        double fstep = (s_ft > 0 && (long)pps >= s_ft) ? s_flsb : 0.0;
        double err_lsb = g_dac_fine - (req[i] + s_rw + fstep);
        /* THE TWO CHANNELS MUST AGREE, AND THEY DID NOT.
         *
         * This read -err_lsb, i.e. the frequency fell as the PWM rose, which
         * with the line below (the phase also falls as the PWM rises) makes the
         * phase rate and the frequency error the SAME sign. On this board they
         * are opposite, and two hardware-validated loops say so independently:
         *
         *   algo 11: freq_lsb = +polarity*e_freq  -> "positive e_freq (fast)
         *            then lowers PWM", so lowering PWM must lower frequency
         *   algo 12: the TIM2 trim is -f*lsb*0.5, whose convergence the 16.08
         *            storm demonstrated with -290/-224/-187 LSB steps walking
         *            f100 home from a high reading
         *
         * both of which require df/dPWM > 0, while the phase line below has
         * dphase/dPWM < 0 (that one IS measured, by the plant reconstruction).
         * So PWM up means frequency up and phase down: phase rate = -100 * f.
         *
         * Nothing before this used both channels at once — algorithm 12's TIM2
         * trim is gated well above the frequency errors these plants produce
         * and never fired — so the disagreement sat here unnoticed until the
         * Kalman filter took the frequency as a second measurement. */
        double dfreq   = +err_lsb * 319.5e-6;         /* Hz: PWM up, frequency up */
        phase += -err_lsb * K_NS_PER_S_PER_LSB;

        /* The picDIV, modelled — AND THE THIRD FLATTERING MODEL FOUND IN THIS
         * FILE, after the perfect TIM2 and the wrong rail voltage.
         *
         * It used to land the phase at gauss(300) — a few hundred nanoseconds
         * either side of zero, so an arm always recovered and every acquisition
         * test passed. The hardware does nothing of the kind. Seven arms across
         * the three captures of 01.09, phase read in the second after each:
         *
         *   -1554  -1431  -899   (21:00)
         *   -1641  -1441  -943   (17:12)
         *   -927                 (10:49, the one run that then worked)
         *
         * Every one negative, none near zero, spread -900 to -1650 ns against a
         * band of +/-1500. The divider re-syncs to the next 1PPS edge and the
         * phase lands most of a microsecond BELOW the ramp zero, so the loop
         * starts each attempt with a few hundred nanoseconds of margin at best -
         * and the 10:49 run survived only because it drew the shallowest of the
         * seven. A simulator that lands at zero cannot see any of that, which is
         * why none of the acquisition failures reproduced here.
         *
         * LOOPSIM_ARMOFS / LOOPSIM_ARMSD override the two numbers; the defaults
         * are the measured ones. A frozen detector stays frozen. */
        if (g_sim_evt & EVT_ARM_PICDIV) {
            g_sim_evt &= ~EVT_ARM_PICDIV;
            is_rail = false;                       /* the divider is synced now */
            if (!is_stuck) {
                if (land_Q > 0.0) {
                    /* whole steps of the divider's clock, from where the PPS
                     * actually fell - qErr and all - into (-L-Q, -L] */
                    double ps = phase + qerr[i > 0 ? i - 1 : 0];
                    double u = fmod(-land_L - ps, land_Q);
                    if (u < 0.0) u += land_Q;
                    arm_land = phase + (-land_L - u - ps);
                } else
                    arm_land = arm_ofs + gauss(arm_sd);
                arm_settle   = arm_settle_n;       /* the ramp reads its top... */
                arm_land_due = true;
                if (arm_settle <= 0) { phase = arm_land; arm_land_due = false; }
            }
            if (arms_seen == 0) first_arm = pps;
            arms_seen++;
        }
        /* While the divider is stopped the ramp is not measuring anything, but
         * what it reports is in band and looks like data. Then it lands.
         *
         * arm_settle_n is the number of RAIL cycles, and it has to be: the
         * first version decremented and landed in the same iteration, so
         * ARMSETTLE=n produced n-1 rails and a model asking for four gave
         * three. It reproduced nothing, because three is exactly what the
         * build-41 blank already covered. */
        bool settling = false;
        if (arm_settle > 0) {
            phase = arm_settle_ns + gauss(3.0);
            arm_settle--;
            settling = true;
        } else if (arm_land_due) {
            arm_land_due = false;
            phase = arm_land;
            /* The divider has synced, so the landing starts afresh whatever the
             * settle read. On a 3000 ns band the settle reading (1400 ns) is in
             * band and this changes nothing; on a narrower one it is past the
             * edge, set the rail below, and nothing ever cleared it again - the
             * harness kept a synced detector railed for ever (found in build 65,
             * LOOPSIM_LRN=1665). The board reads the rail during the settle and
             * the landing after it, as the 04.10 capture shows. */
            is_rail = false;
        }
        /* ...and it can rail AGAIN: the ramp only reads inside its own band, so
         * a landing (or a drift) past half the range is not a number, it is a
         * rail. Without this the harness let the loop keep reading a phase the
         * detector could not have produced. */
        if (!is_stuck && !is_rail && ramp_vs <= 0.0) {   /* the ramp model has its own ends */
            double half = 0.5 * (double)g_ltic.range_ns;
            if (phase > half || phase < -half) is_rail = true;
        }

        s_qerr_now = qerr[i];
        if (dstep > 0.0) dz += -(dz / dtau) + gauss(dstep);
        double meas = (is_stuck ? stuck : phase) + dz
                    + (nfile.empty() ? gauss(noise)
                                     : nfile[(i + (size_t)s_seed_start * 977u) % nfile.size()]);
        g_ltic_voltage = is_rail
                       ? 3.30f   /* past the 3.28 V rail check, so the firmware
                                  * sees NOTHING VALID — 3.27 was still inside
                                  * the band for a 3000 ns LRN and made this a
                                  * frozen-detector test wearing the wrong name */
                       : (float)(ZERO_OFFSET + (meas + s_qerr_now) / NS_PER_VOLT);
        s_qerr_corr = s_qerr_now;
        if (!is_rail && ramp_vs > 0.0) {
            double w = ramp_w0 + meas + s_qerr_now;
            g_ltic_voltage = (w > 0.0) ? (float)(ramp_vs * (1.0 - exp(-w / ramp_tau)))
                                       : (float)ramp_vs;          /* wrapped: the top */
            /* the divider stopped: the board reads near the top (3.117 V) */
            if (settling) g_ltic_voltage = (float)(ramp_vs - 0.033 + gauss2(0.003));
        }
        if (!is_rail && edge_n > 0.0 && (double)g_ltic_voltage < 3.0) {
            double a = (fabs(((double)g_ltic_voltage - ZERO_OFFSET) * NS_PER_VOLT) - 400.0) / 400.0;
            if (a > 1.0) a = 1.0;
            if (a > 0.0) g_ltic_voltage += (float)(gauss2(edge_n * a) / NS_PER_VOLT);
        }
        g_ltic_kept = false;
        if ((kept_p > 0.0 || kept_p0 > 0.0) && !is_rail && kept_v >= 0.0f && kept_run < 3
            && urand2() < (fabs(((double)g_ltic_voltage - ZERO_OFFSET) * NS_PER_VOLT) > 50.0 ? kept_p : kept_p0)) {
            g_ltic_kept    = true;
            g_ltic_voltage = kept_v;          /* the last reading, published again */
            s_qerr_corr    = kept_q;          /* ...with its own pulse's qErr */
        }
        kept_run = g_ltic_kept ? kept_run + 1 : 0;
        /* LOOPSIM_GATE=1: the firmware's outlier gate (ltic_read_fast() in
         * gpsdo_tasks.cpp), which this harness otherwise skips: a jump of more
         * than a quarter of the band is held back once, and the last accepted
         * value is published - as a valid reading - meanwhile. While the phase
         * sweeps fast (a pull-in from far out) it holds a stale reading for
         * as long as the sweep lasts. A railed detector reads ~3900 codes on
         * the board, not 3.30 V. */
        {
            static int s_gate = -1;
            if (s_gate < 0) { const char *e = getenv("LOOPSIM_GATE"); s_gate = (e && atoi(e)) ? 1 : 0; }
            if (s_gate) {
                static float last_ok = -1.0f, pending = -1.0f;
                float est = is_rail ? 3900.0f : (float)(g_ltic_voltage / 3.3f * 4096.0f);
                float thr = (float)(0.25 * (RANGE_NS / NS_PER_VOLT) * 4096.0 / 3.3);
                if (thr < 60.0f)  thr = 60.0f;
                if (thr > 400.0f) thr = 400.0f;
                float accepted;
                if (g_ltic_kept && last_ok >= 0.0f) accepted = last_ok;   /* held: the gate untouched */
                else if (last_ok < 0.0f || fabsf(est - last_ok) <= thr) { accepted = est; pending = -1.0f; }
                else if (pending >= 0.0f && fabsf(est - pending) <= thr) { accepted = est; pending = -1.0f; }
                else {
                    pending = est; accepted = last_ok;
                    /* held back: a kept reading, as the firmware counts it -
                     * with the board model only, so that without it this
                     * harness replays build 65's runs to the second */
                    if (board_model) { g_ltic_kept = true; s_qerr_corr = kept_q; }
                }
                last_ok = accepted;
                g_ltic_voltage = accepted / 4096.0f * 3.3f;
            }
        }
        kept_v = g_ltic_voltage;        /* what was published, for a kept second to repeat */
        kept_q = s_qerr_corr;

        /* TIM2, MODELLED AS THE COUNTER ACTUALLY IS.
         *
         * This used to hand the firmware `f` exactly, instantaneously and
         * without noise — a perfect frequency measurement every second, free.
         * No such thing exists. TIM2 counts whole cycles in a 1 s gate, so the
         * one-second figure is an INTEGER number of hertz; the 100 s average is
         * the mean of a hundred of those, which is where its 0.01 Hz resolution
         * comes from, and it is a BOXCAR — it describes the average frequency
         * over the last hundred seconds, so it lags the truth by fifty.
         *
         * None of that mattered while the frequency was a minor term. It
         * matters now that algorithm 13 takes it as a Kalman measurement: a
         * lagged, quantised number treated as a measurement of the frequency
         * NOW is a systematic error whenever the frequency is moving, which
         * overnight it always is. The old model made that invisible and made
         * algorithm 13 look 3x better than it measured on the bench. */
        {
            static double ring[1000]; static int rn = 0;
            double counted = (double)(long)(10000000.0 + dfreq + 0.5);  /* whole cycles */
            /* LOOPSIM_CNT=1: and the fraction carries over. A gate counts whole
             * cycles, but its edges fall at a moving phase of the counted clock,
             * so 10000000.47 Hz reads 10000000 and 10000001 in the ratio 53:47,
             * not 10000000 for ever as the rounding above makes it: that has a
             * dead zone of +/-0.5 Hz, inside which the 100 s average says
             * exactly zero. Opt-in, so the tables in README.md reproduce; the
             * cold-start runs (coldstart.sh) use it, as an offset of a few
             * tenths of a hertz is exactly what they are about. */
            {
                static int s_cnt = -1; static double s_cyc = 0.3;
                if (s_cnt < 0) { const char *e = getenv("LOOPSIM_CNT"); s_cnt = (e && atoi(e)) ? 1 : 0; }
                if (s_cnt) {
                    double before = floor(s_cyc);
                    s_cyc += dfreq;
                    counted = 10000000.0 + (floor(s_cyc) - before);
                }
            }
            ring[rn % 1000] = counted; rn++;
            auto mean_of = [&](int n) {
                if (rn < n) return 10000000.0;
                double a = 0.0; for (int k = 0; k < n; k++) a += ring[(rn - 1 - k) % 1000];
                return a / (double)n;
            };
            gFreq.avg10   = mean_of(10);
            gFreq.avg100  = mean_of(100);
            gFreq.avg1000 = mean_of(1000);
            gFreq.full10   = (rn >= 10);
            gFreq.full100  = (rn >= 100);
            gFreq.full1000 = (rn >= 1000);
            gFreq.instant_offset = (int16_t)(counted - 10000000.0);
        }
        gFreq.ppscount = pps;

        /* Algorithm 13 was prototyped here first and now lives in the
         * firmware, so it goes through adjustVctlPWM() like every other loop —
         * the harness must exercise the code that ships, not a copy of it. */
        mlacc_stats_t before; mlacc_get_stats(&before);
        double fine_before = g_dac_fine;
        /* LOOPSIM_FULL100=1: the loop runs only once the 100 s average is
         * full, as the control task runs it (gpsdo_control.cpp: adjust =
         * must_adjust && full100) - at boot and again after CT or LC flush
         * the counter. Without it algorithm 13 is called from the first
         * second, while it still reads the frequency from a one-second EMA,
         * and that path armed a 0.47 Hz cold start at ~14 s, before the EMA
         * had caught up - an arm the board never makes, and the reason this
         * harness first said such starts settle in minutes while the board
         * on 07.10 did not. Opt-in, so the tables in README.md reproduce;
         * coldstart.sh sets it. */
        static int s_f100 = -1;
        if (s_f100 < 0) { const char *e = getenv("LOOPSIM_FULL100"); s_f100 = (e && atoi(e)) ? 1 : 0; }
        /* LOOPSIM_HOLD=<t0>,<seconds>[,<rebase>] (build 72): a holdover in the
         * middle of the run, steered by a PERFECT holdover model - the DAC is
         * put on the code the plant needs, every second, so the phase stands
         * still - after which the loop takes over again. <rebase> 1 (the
         * default) tells the loop of each move as it is made, as
         * gpsdo_holdmodel.cpp does (algo_holdover_rebase() from put_pin(), so
         * that it is all there before the loop's next step, which on the
         * board runs before the model's tick); 0 does not, which is what a
         * loop with an absolute target (10, 11) then gets wrong: it puts back
         * the code from before the holdover. The dump (LOOPSIM_DUMP) shows it;
         * the report line adds the jump and the worst phase in the hour after. */
        static long s_h0 = -2, s_hd = 0; static int s_hrb = 1; static double s_hy0 = 0.0;
        if (s_h0 == -2) {
            s_h0 = -1;
            const char *e = getenv("LOOPSIM_HOLD");
            if (e && sscanf(e, "%ld,%ld,%d", &s_h0, &s_hd, &s_hrb) < 2) s_h0 = -1;
        }
        const bool in_hold = s_h0 >= 0 && (long)i >= s_h0 && (long)i < s_h0 + s_hd;
        if (s_h0 >= 0 && (long)i == s_h0) s_hy0 = g_dac_fine;
        if (in_hold) {
            const double before = g_dac_fine;
            g_dac_fine = req[i] + s_rw; pwm = (uint16_t)(g_dac_fine + 0.5);
            if (s_hrb) algo_holdover_rebase(g_dac_fine - before);
        }
        if (s_h0 >= 0 && (long)i == s_h0 + s_hd) {
            s_hold_end_i = i; s_hold_pre = g_dac_fine; s_hold_moved = g_dac_fine - s_hy0;
        }
        bool loop_runs = !(s_f100 && !gFreq.full100) && !in_hold;
        if (loop_runs && !s_loop_started) { s_loop_started = true; s_loop_start = i; }
        g_vctl_fine_valid = false;
        /* LOOPSIM_SWITCH=<t>:<algo> (build 79): from second <t> on, the loop
         * is <algo> - an operator's LA in the middle of a run, through the
         * same dispatcher. The report line adds what the outgoing loop's lock
         * verdict was at that second and how the first ten minutes went. */
        static long s_sw_t = -2; static int s_sw_algo = 0;
        if (s_sw_t == -2) {
            s_sw_t = -1;
            const char *e = getenv("LOOPSIM_SWITCH");
            if (e && sscanf(e, "%ld:%d", &s_sw_t, &s_sw_algo) != 2) s_sw_t = -1;
        }
        const bool switched = s_sw_t >= 0 && (long)i >= s_sw_t;
        if (s_sw_t >= 0 && (long)i == s_sw_t) {
            s_sw_locked = (algo == 11) ? g_lars_locked : (algo == 12) ? mlacc_locked()
                        : (algo == 13) ? kf_locked() : false;
            s_sw_pwm0 = g_dac_fine; s_sw_arms0 = arms_seen; s_sw_i = i;
        }
        uint16_t out = loop_runs ? adjustVctlPWM(pwm, pps, (uint8_t)(switched ? s_sw_algo : algo)) : pwm;
        /* Mirror the control task exactly: the fine value only reaches the pin
         * when the board HAS a sub-LSB path. */
        if (g_vctl_fine_valid && s_fine) { g_dac_fine = g_vctl_fine; pwm = (uint16_t)(g_dac_fine + 0.5); }
        else if (out != pwm)             { pwm = out; g_dac_fine = pwm; }
        if (s_hold_end_i != (size_t)-1 && i == s_hold_end_i) s_hold_jump = g_dac_fine - s_hold_pre;
        if (s_hold_end_i != (size_t)-1 && i >= s_hold_end_i && i < s_hold_end_i + 3600u && fabs(phase) > s_hold_maxph)
            s_hold_maxph = fabs(phase);
        if (getenv("LOOPSIM_TRACE13") && algo == 13) {
            kf_stats_t k; kf_get_stats(&k);
            /* BOTH lock verdicts, so the change to one of them can be counted
             * rather than argued about.
             *   lock  what kf_locked() says, which is what the status bar and
             *         the frequency digits now ask.
             *   ofrq  what they asked BEFORE: algorithm 13 was not in the
             *         per-algorithm list at all, so it fell through to the
             *         frequency-average branch written for algorithms 0-9.
             *         Reproduced here exactly, 10 000 s window included — this
             *         harness only carries 1000, so the long window can never
             *         fire and `ofrq` is the kindest possible version of the
             *         old rule. On a real board it was strictly worse. */
            bool ofrq = false;
            if (gFreq.full1000) { double e = gFreq.avg1000 - 10000000.0;
                                  ofrq = (e > -0.010 && e < 0.010); }
            if (ofrq && gFreq.full10) { double e10 = gFreq.avg10 - 10000000.0;
                                        if (e10 < -0.150 || e10 > 0.150) ofrq = false; }
            printf("t%5u true_ph %+8.2f  meas %+8.2f  x0 %+8.2f  x1 %+8.4f  "
                   "innov %+7.2f  sig %5.2f  hold %5u rej %4u arm %2u  "
                   "lock %d ofrq %d  pwm %.3f -> %.3f\n",
                   pps, phase, meas, (double)k.phase_ns, (double)k.freq_ns_s,
                   (double)k.innov_ns, (double)k.sigma_ns,
                   (unsigned)k.holdover_s, (unsigned)k.rejects, (unsigned)k.arms,
                   kf_locked() ? 1 : 0, ofrq ? 1 : 0,
                   fine_before, g_dac_fine);
        }
        if (trace) {
            mlacc_stats_t after; mlacc_get_stats(&after);
            if (algo == 12 && after.corrections != before.corrections)
                /* est is the accumulator's own estimate of the phase, the
                 * number the correction is computed from. Printed beside the
                 * TRUE phase so the normalisation can be checked rather than
                 * trusted: they must agree to within the noise, and a factor
                 * of two anywhere would be obvious at a glance. */
                printf("  t+%5u  corr %2u level %u  phase %+7.1f  est %+7.1f"
                       "  dq %+8.3f LSB  pwm %.3f -> %.3f\n",
                       pps, after.corrections, after.last_action,
                       phase, (double)after.est_ns,
                       g_dac_fine - fine_before, fine_before, g_dac_fine);
        }
        /* TIME TO ACQUIRE, which is the metric acquisition changes actually move
         * and which nothing here was measuring. Phase sd over the whole run is
         * dominated by however long the loop spent unlocked, so it scores a loop
         * that arms early and badly the same as one that waits and arms well -
         * and on hardware those are the difference between a night's data and a
         * dead capture. This is the last second at which the loop was NOT
         * settled; everything after it stayed in. */
        if (is_rail || phase > 100.0 || phase < -100.0) last_unsettled = pps;
        if (s_sw_i != (size_t)-1 && i >= s_sw_i && i < s_sw_i + 600u) {
            if (fabs(phase) > s_sw_maxph) s_sw_maxph = fabs(phase);
            if (fabs(g_dac_fine - s_sw_pwm0) > s_sw_maxdu) s_sw_maxdu = fabs(g_dac_fine - s_sw_pwm0);
        }
        rec.push_back(phase);
        detv.push_back(phase + dz);   /* the detector's view, less white noise */
        applied.push_back(g_dac_fine);
        wanted.push_back(req[i]);
        s_last_err_lsb = g_dac_fine - req[i];
    }

    /* ---- report, in the same terms the log analysis uses ---- */
    size_t n = rec.size();
    size_t skip = n / 8;                              /* let it settle */
    { const char *e = getenv("LOOPSIM_SKIP"); if (e) skip = (size_t)atoi(e); }
    double mu = 0.0; for (size_t i = skip; i < n; i++) mu += rec[i]; mu /= (n - skip);
    double v = 0.0;  for (size_t i = skip; i < n; i++) v += (rec[i]-mu)*(rec[i]-mu); v /= (n-skip);
    double dsum = 0.0; for (size_t i = skip+1; i < n; i++) { double d = rec[i]-rec[i-1]; dsum += d*d; }
    double floor_ns = sqrt(dsum / (2.0 * (n - skip - 1)));
    double slow = v - floor_ns*floor_ns; slow = (slow > 0) ? sqrt(slow) : 0.0;
    double lo = rec[skip], hi = rec[skip];
    for (size_t i = skip; i < n; i++) { if (rec[i] < lo) lo = rec[i]; if (rec[i] > hi) hi = rec[i]; }

    if (dump) {
        FILE *g = fopen(dump, "w");
        /* phase AND the applied control, because every question asked of this
         * harness since 12.09 has been about what the loop did to the PIN, and
         * a phase-only dump cannot answer it. */
        /* det: the phase as the detector sees it (its slow error included,
         * its white noise not) - what a bench log is scored against. */
        if (g) { fprintf(g, "t,phase,pwm,det\n");
                 for (size_t i = 0; i < n; i++)
                     fprintf(g, "%zu,%.3f,%.3f,%.3f\n", i, rec[i],
                             i < applied.size() ? applied[i] : 0.0,
                             i < detv.size() ? detv[i] : 0.0);
                 fclose(g); }
    }
    mlacc_stats_t ms; mlacc_get_stats(&ms);
    printf("algo %2d  %5zu s (%5zu scored)  mean %+7.2f  sd %6.2f  min %+7.1f  max %+7.1f"
           "  floor %4.2f  slow %6.2f", algo, n, n-skip, mu, sqrt(v), lo, hi, floor_ns, slow);
    if (algo == 12) printf("  corr %u zc %u arm %u lvl %u", ms.corrections, ms.zero_cross, ms.arms, ms.last_action);
    if (arms_seen) printf("  picDIV arms %u (first at t+%u s)", arms_seen, first_arm);
    printf("  settled after %u s", last_unsettled);
    if (s_sw_i != (size_t)-1)
        printf("  SWITCH at %zu s from a %s loop: first 600 s worst |phase| %.1f ns, DAC moved up to %.2f LSB, arms %u",
               s_sw_i, s_sw_locked ? "locked" : "unlocked", s_sw_maxph, s_sw_maxdu, arms_seen - s_sw_arms0);
    if (s_hold_end_i != (size_t)-1)
        printf("  HOLD: model moved %+.2f LSB, loop's first second %+.2f LSB, worst |phase| next hour %.1f ns",
               s_hold_moved, s_hold_jump, s_hold_maxph);
    /* Did the algorithm's own lock verdict ever form? A flag that is never set
     * looks exactly like a loop that never locks, and the consumer that would
     * have noticed — the correction statistics — reports a blank either way.
     * Printed for 12 and 13 because those are the two that publish one. */
    if (algo == 12) printf("  mlacc_locked %d", mlacc_locked() ? 1 : 0);
    if (algo == 13) printf("  kf_locked %d",    kf_locked()    ? 1 : 0);
    if (is_stuck) printf("  [detector frozen at %+.0f ns]", stuck);
    if (is_rail)  printf("  [detector STILL railed at the end]");
    if (!nfile.empty()) printf("  [measured detector noise, %zu samples]", nfile.size());
    if (dn > 0.0) printf("  [detector zero wanders %.1f ns, tau %.0f s]", dn, dtau);
    /* Rejections, because the 29.08 bench run threw away 11% of its readings
     * and the phase sd alone never said so. */
    /* HOW WELL DOES THE CONTROL FOLLOW WHAT THE OSCILLATOR ACTUALLY NEEDED?
     * The phase sd answers "how big is the error"; this answers "is the loop
     * tracking the slow trajectory or fighting it". On the bench the two
     * algorithms separate here far more clearly than on sd: over comparable
     * nights the applied-against-required correlation was 0.992 for algorithm
     * 11 and 0.942 for algorithm 13, on required spans within a LSB of each
     * other. Smoothed over 300 s, because the question is about the slow
     * trajectory and not about the per-second dither. */
    if (applied.size() > 1200) {
        size_t W = 300, m = applied.size() - W + 1;
        std::vector<double> a(m), b(m);
        double sa = 0, sb = 0;
        for (size_t k = 0; k < W; k++) { sa += applied[k]; sb += wanted[k]; }
        a[0] = sa / W; b[0] = sb / W;
        for (size_t k = 1; k < m; k++) {
            sa += applied[k+W-1] - applied[k-1];
            sb += wanted [k+W-1] - wanted [k-1];
            a[k] = sa / W; b[k] = sb / W;
        }
        double ma = 0, mb = 0;
        for (size_t k = 0; k < m; k++) { ma += a[k]; mb += b[k]; }
        ma /= m; mb /= m;
        double vaa = 0, vbb = 0, vab = 0, ve = 0;
        for (size_t k = 0; k < m; k++) {
            double da = a[k]-ma, db = b[k]-mb, e = (a[k]-b[k]) - (ma-mb);
            vaa += da*da; vbb += db*db; vab += da*db; ve += e*e;
        }
        printf("  track sd %.2f LSB r %.3f", sqrt(ve/m),
               (vaa > 0 && vbb > 0) ? vab/sqrt(vaa*vbb) : 0.0);
    }
    /* Actuator effort. The bench showed algorithm 13 moving the DAC 1.80 LSB per
     * second RMS where algorithm 11 moved 0.49 — over-actuation is the one
     * behavioural difference that survives every session, and phase sd never
     * showed it. */
    {
        double sq = 0.0, worst = 0.0; size_t m = 0, wat = 0;
        for (size_t i = skip + 1; i < applied.size(); i++) {
            double dd = applied[i] - applied[i-1]; sq += dd*dd; m++;
            if (fabs(dd) > worst) { worst = fabs(dd); wat = i; }
        }
        if (m) printf("  dPWM %.3f LSB/s", sqrt(sq / (double)m));
        /* THE WORST SINGLE SECOND, not only the RMS. An RMS over hours hides a
         * transient that lasts one second, and a one-second step is exactly
         * what shows up on a phase analyser as a spike: 17 LSB is 5.4e-10 on
         * this board. Both of the 12.09 findings - algorithm 11 thrashing while
         * formally unlocked, algorithm 13 kicking the DAC on a restart - are
         * invisible in the RMS and unmissable here. */
        if (m) printf("  worst %.0f LSB (t+%zu)", worst, wat);
    }
        /* The first minute on its own, which is where a restart transient lives
         * and where the run-long figures above average it away - the loop's
         * first minute, which with LOOPSIM_FULL100 starts at its first call. */
    {
        double worst = 0.0;
        size_t lim = s_loop_start + 60 < applied.size() ? s_loop_start + 60 : applied.size();
        for (size_t i = s_loop_start + 1; i < lim; i++) {
            double dd = fabs(applied[i] - applied[i-1]);
            if (dd > worst) worst = dd;
        }
        printf("  first60 worst %.0f LSB", worst);
    }
    if (algo == 13) { kf_stats_t k; kf_get_stats(&k);
                      /* THE RAILS, NOT JUST THE VALUE. Reporting Q alone made a
                       * reader compute Q/ceiling from a guessed R and conclude
                       * the clamp had leaked (02.09: "Q/ceiling = 1.19"). It
                       * had not - the guess was wrong. Print what the firmware
                       * actually held, and whether Q was against either rail. */
                      printf("  Q %.3e  Qmax %.3e  Qmin %.3e%s%s%s  Sf %.3e",
                             (double)k.q, (double)k.q_max, (double)k.q_min,
                             k.q_at_max ? " CEIL" : "", k.q_at_min ? " FLOOR" : "",
                             k.q_held ? " HELD" : "", (double)k.sf);
                      printf("  rej %u (%.1f%%)", (unsigned)k.rejects,
                             100.0 * (double)k.rejects / (double)n); }
    /* The symptom that started this: a loop that cannot see leaves the
     * oscillator off frequency, and the phase sd above says nothing about it. */
    printf("  fend %+.4f Hz", -s_last_err_lsb * 319.5e-6);
    printf("\n");
    /* ADEV at a few taus */
    printf("         ADEV:");
    for (int m = 16; m <= 4096; m *= 4) {
        if (n - skip < (size_t)(3*m)) break;
        double s = 0.0; int c = 0;
        for (size_t i = skip; i + 2*m < n; i++) {
            double d = rec[i+2*m] - 2*rec[i+m] + rec[i];
            s += d*d; c++;
        }
        printf("  %d:%.2e", m, sqrt(s/(2.0*c))/m*1e-9);
    }
    printf("\n");
    return 0;
}
