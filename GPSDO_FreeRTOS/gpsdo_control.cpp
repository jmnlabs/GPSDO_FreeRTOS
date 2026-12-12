/**
 * gpsdo_control.cpp — vControlTask — OCXO control loop
 *
 * Part of GPSDO v1.10.79rt
 * Author:   J. M. Niewiński
 * GitHub:   https://github.com/jmnlabs/GPSDO_FreeRTOS
 * Based on: GPSDO v0.06c by André Balsa
 * AI:       Claude Opus 5 (Anthropic), GLM-5.3 Max (Z.ai), Qwen3.8-Max
 *
 *
 * Handles the complete OCXO disciplining lifecycle:
 *   1. Warmup delay (configurable, default 300 s)
 *   2. Calibration: two-point (C), three-point Calibrate & Tune (CT), and
 *      LTIC self-calibration (LC)
 *   3. Periodic PWM DAC adjustment via the selected algorithm
 *   4. ADC readings (Vctl, Vcc, Vdd) with 10-sample moving average
 *   5. picDIV arm sequencing
 *   6. Automatic holdover on GPS fix loss / recovery
 */

#include "gpsdo_tz.h"
#include "gpsdo_config.h"
#include "gpsdo_dac.h"
#include "gpsdo_health.h"
#include "gpsdo_state.h"
#include "gpsdo_live_store.h"
#include "gpsdo_settings_store.h"
#include "gpsdo_algorithms.h"
#include "gpsdo_span.h"
#include "gpsdo_holdmodel.h"
#include "gpsdo_gnss.h"
#include "gpsdo_ubx_timtp.h"   /* g_qerr_enable: LC's sawtooth correction (build 79) */
#include <Arduino.h>
#include <string.h>

/* Shared with CLI task */
float g_pressure_offset = 1230.0f;   /* Pa, added to BMP280 raw pressure */
float g_altitude_offset = 0.0f;      /* m, added to the GPS altitude at display */
/* Resolved UTC→local offset in MINUTES. Minutes, not hours: India is
 * +5:30, Nepal +5:45, Chatham +12:45 — an hours-only offset misses those
 * silently. Written only by the tz_resolve() call in vControlTask; every
 * display path reads it. */
int16_t g_time_offset_min = 120;
bool   g_show_local_time = true;
bool   g_report_paused  = false;
bool   g_svin_enabled   = true;    /* true = run survey-in on timing module */
uint32_t g_svin_min_s   = 0u;      /* SVT, 0 = GPSDO_SVIN_MIN_SECS (build 72)   */
uint32_t g_svin_acc_mm  = 0u;      /* SVA, 0 = GPSDO_SVIN_ACC_LIMIT (build 72)  */

volatile bool     g_calib_active    = false;
volatile bool     g_test_mode       = false;   /* TEST (build 72): see gpsdo_state.h */
/* Which calibration is running — the status line names the procedure instead
 * of a generic "CAL", since C, CT and LC take very different times and a user
 * watching a long countdown should know which one they started. */
volatile uint8_t  g_calib_kind      = CALIB_NONE;
volatile uint16_t g_calib_remaining = 0;
volatile bool     g_warmup_active    = false;
volatile uint8_t  g_hold_why         = HOLD_WHY_FIX;   /* build 74: see gpsdo_state.h */
volatile bool     g_warmup_enable    = true;   /* WU 0/1, saved via ES FLAGS */
volatile bool     g_splash_enable    = true;   /* SPL 0/1, saved via ES FLAGS */
volatile uint16_t g_warmup_remaining = 0;
volatile bool     g_svin_active = false;
/* A survey-in that outlived our monitoring window. The receiver keeps
 * surveying on its own ("continuing anyway"), but g_svin_active is cleared, so
 * without this the operator would lose all sight of it. Set when the safety
 * timeout fires on a survey that WAS replying; cleared once the receiver
 * reports Time Mode (the survey's real completion signal). */
volatile bool     g_svin_background = false;
volatile bool     g_svin_pending = false;
volatile uint32_t g_svin_dur    = 0;   /* 32 bits (build 75): SVT to 86400 s */
volatile uint16_t g_svin_acc_m  = 0;
volatile uint32_t g_svin_now_mm = 0;   /* the same in mm, for the TFT below a metre (build 77) */

/* ----------------------------------------------------------------------
 * Automatic timezone from GPS position (TO A command)
 *
 * Civil timezones do not follow meridians, so a pure round(lon/15) rule
 * is wrong across most of Europe (e.g. eastern Poland at 23.6°E is CET,
 * not EET).  Approach:
 *
 *  Inside the European box (lat 35..72, lon −11..42) a compact rule set
 *  approximates the civil zones:
 *    lon < −7.5                       → UTC+0  (UK, IE, PT)
 *    lat 49..55  and lon < 24.3       → UTC+1  (Poland incl. eastern tip)
 *    lat ≥ 55    and lon ≥ 19.5       → UTC+2  (Baltics, Finland)
 *    lat < 49    and lon ≥ 22.6       → UTC+2  (RO, BG, GR)
 *    lon ≥ 26.5                       → UTC+2  (eastern edge)
 *    otherwise                        → UTC+1  (CET core)
 *  plus the EU DST rule: +1 h from the last Sunday of March 01:00 UTC
 *  to the last Sunday of October 01:00 UTC.
 *
 *  Outside Europe: round(lon/15) solar-zone estimate, no DST (DST rules
 *  vary too much worldwide to guess safely).
 * ---------------------------------------------------------------------- */

/* Day of week, Sunday = 0 (Zeller) — local copy, display task has its own */
static uint8_t tz_dow(uint8_t d, uint8_t m, uint16_t y)
{
    if (m < 3) { m += 12; y--; }
    return (uint8_t)((d + 13*(m+1)/5 + y + y/4 - y/100 + y/400 + 6) % 7);
}

/* EU DST: active between last Sun of March 01:00 UTC
 *                  and last Sun of October 01:00 UTC                    */
static bool tz_eu_dst(uint8_t day, uint8_t month, uint16_t year, uint8_t hour_utc)
{
    if (month < 3 || month > 10) return false;
    if (month > 3 && month < 10) return true;
    /* March and October both have 31 days; find last Sunday */
    uint8_t last_sun = 31 - tz_dow(31, month, year);
    if (month == 3)
        return (day > last_sun) || (day == last_sun && hour_utc >= 1);
    else /* October */
        return (day < last_sun) || (day == last_sun && hour_utc < 1);
}

/* Not static: gpsdo_tz.cpp dispatches here for TZ_MODE_AUTO_EU. Kept in
 * this file because it is the original implementation and its rule set is
 * documented above; the TZ module owns the newer POSIX path. */
int8_t tz_auto_offset_eu(float lat, float lon,
                         uint8_t day, uint8_t month, uint16_t year,
                         uint8_t hour_utc)
{
    /* European box: civil-zone rules + EU DST */
    if (lat >= 35.0f && lat <= 72.0f && lon >= -11.0f && lon <= 42.0f) {
        int8_t base;
        if      (lon < -7.5f)                          base = 0;
        else if (lat >= 49.0f && lat < 55.0f
                              && lon < 24.3f)          base = 1;  /* Poland */
        else if (lat >= 55.0f && lon >= 19.5f)         base = 2;  /* Baltic/FI */
        else if (lat <  49.0f && lon >= 22.6f)         base = 2;  /* RO/BG/GR  */
        else if (lon >= 26.5f)                         base = 2;
        else                                           base = 1;  /* CET core  */
        if (tz_eu_dst(day, month, year, hour_utc)) base++;
        return base;
    }
    /* Rest of world: solar zone, no DST guessing */
    int z = (int)((lon >= 0 ? lon + 7.5f : lon - 7.5f) / 15.0f);
    if (z >  14) z =  14;
    if (z < -12) z = -12;
    return (int8_t)z;
}

/* picDIV arm sequencing */
static uint32_t s_arm_started_ms  = 0;     /* timestamp of arm LOW edge      */
static bool     s_arm_active      = false; /* true while Arm pin is held LOW */
static bool     s_arm_wait_warned = false; /* one-shot no-fix warning        */

/* A GPS REFERENCE IS A FIX AND A PULSE (build 68). Up to build 67 "GPS is
 * there" meant gGps.pos_valid, for the auto-holdover and for arming the
 * picDIV alike. But a timing receiver in Time Mode reports a frozen, valid
 * position (see gpsdo_gps.cpp), and Zsolt Zsiros (ZsZs73) found in his fork
 * of this firmware that a board could leave holdover on that position with
 * the signal - and the pulse - still gone. The pulse is what disciplines, so
 * it is now asked for directly: gUpPpsMs is stamped by uptime_tick_pps() on
 * every pulse whose interval the OCXO measured as plausible, and by nothing
 * else (the uptime clock's holdover path does not touch it). */
#define REF_PPS_FRESH_MS   1500u  /* "this second's pulse": the uptime clock's own test */
#define REF_PPS_LOST_MS   10000u  /* no pulse for this long = reference lost, as POS_LOST_TIMEOUT_MS */
#define REF_RECOVER_MS    10000u  /* an unbroken run of pulses this long ends AUTO holdover */

static inline bool ref_pps_within(uint32_t ms)
{
    uint32_t last = gUpPpsMs;
    return last != 0u && (uint32_t)(millis() - last) < ms;
}

/* Simple integer moving average (N=10) without heap alloc */
typedef struct {
    int32_t  sum;
    int16_t  buf[10];
    uint8_t  idx;
    bool     full;
} MovAvg10_t;

static int16_t movavg_update(MovAvg10_t *m, int16_t v)
{
    if (m->full) m->sum -= m->buf[m->idx];
    m->buf[m->idx] = v;
    m->sum += v;
    m->idx = (m->idx + 1) % 10;
    if (m->idx == 0) m->full = true;
    return (int16_t)(m->sum / (m->full ? 10 : (m->idx == 0 ? 10 : m->idx)));
}

static MovAvg10_t s_avg_vctl = {0}, s_avg_vcc = {0}, s_avg_vdd = {0};

/* ---- Wait N seconds, yielding to RTOS ---------------------------------
 * During calibration the main control loop (which normally reads the Vctl
 * ADC and publishes PWM) is blocked here, so the displays would freeze on
 * stale PWM/Vctl.  We therefore publish the current PWM and sample the
 * Vctl ADC ourselves each second, keeping the displays live.            */
static void wait_secs_pwm(uint16_t n, uint16_t cur_pwm)
{
    /* vTaskDelayUntil keeps each step a true second apart — the ADC read and
     * any preemption would otherwise add to a plain vTaskDelay and make the
     * displayed countdown lag real time over a long calibration. */
    TickType_t wake = xTaskGetTickCount();
    while (n--) {
        /* countdown of the WHOLE procedure (set by the caller at start,
         * topped up when adaptive phases add time), not of this segment */
        if (g_calib_remaining > 0) g_calib_remaining--;
        /* Same ADC interlock as the main loop: suspend for the conversion
         * only, then publish under the usual mutex. */
        vTaskSuspendAll();
        int16_t cal_vctl = movavg_update(&s_avg_vctl,
                               (int16_t)analogRead(PIN_VCTL_ADC));
        xTaskResumeAll();
        if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            gCtrl.pwm_output   = cur_pwm;
            gCtrl.avg_vctl_adc = cal_vctl;
            xSemaphoreGive(xCtrlMutex);
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000));
    }
}


/* ---- Calibration routine ---------------------------------------------- */
static void do_calibration(void)
{
    OUT_SERIAL.println("Calibration started");
    g_calib_active = true;
    g_calib_kind   = CALIB_C;
    g_calib_remaining = 2u * OCXO_CALIB_SECS + 5u;   /* real total for displays */

    /* Set Vctl=1.5V */
    gpsdo_dac_write16(30720);
    OUT_SERIAL.print("Vctl=1.5V, waiting "); OUT_SERIAL.print(OCXO_CALIB_SECS); OUT_SERIAL.println("s");
    wait_secs_pwm(OCXO_CALIB_SECS, 30720);

    /* Snapshot frequency averages */
    double f1 = 0.0;
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gpsdo_calc_averages(&gFreq);
        f1 = gFreq.avg10;
        xSemaphoreGive(xFreqMutex);
    }
    OUT_SERIAL.print("f1="); OUT_SERIAL.println(f1, 2);

    /* Set Vctl=2.5V */
    gpsdo_dac_write16(51200);
    OUT_SERIAL.print("Vctl=2.5V, waiting "); OUT_SERIAL.print(OCXO_CALIB_SECS); OUT_SERIAL.println("s");
    wait_secs_pwm(OCXO_CALIB_SECS, 51200);

    double f2 = 0.0;
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gpsdo_calc_averages(&gFreq);
        f2 = gFreq.avg10;
        xSemaphoreGive(xFreqMutex);
    }
    OUT_SERIAL.print("f2="); OUT_SERIAL.println(f2, 2);

    /* Linear interpolation: PWM for 10 MHz */
    uint16_t new_pwm = DEFAULT_PWM_OUTPUT;
    if (f2 != f1) {
        double slope = (f2 - f1) / 20480.0;
        int32_t v = (int32_t)(30720.0 - (f1 - 10000000.0) / slope);
        if (v < 1)     v = 1;
        if (v > 65535) v = 65535;
        new_pwm = (uint16_t)v;
    }
    OUT_SERIAL.print("Calibrated PWM="); OUT_SERIAL.println(new_pwm);

    gpsdo_dac_write16(new_pwm);

    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gCtrl.pwm_output = new_pwm;
        xSemaphoreGive(xCtrlMutex);
    }
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gFreq.flush_requested = true;
        xSemaphoreGive(xFreqMutex);
    }
    /* Restart the loop, for the reason CT does (see do_calibrate_tune): the
     * loop's own copy of the code is still the one from before the
     * calibration, and its first steps would put that code back. */
    algo_request_restart();

    xEventGroupClearBits(xSysEvents, EVT_NEED_CALIBRATION);
    g_calib_active = false;
    g_calib_kind   = CALIB_NONE;
    g_calib_remaining = 0;

    /* Do NOT auto-arm the picDIV here: the discipline loop has not yet
     * converged after calibration, so the OCXO frequency still carries an
     * error and the picDIV phase would immediately start drifting from
     * GPS.  Arm manually (AP command) once the loop reports lock.        */
    OUT_SERIAL.println("Calibration done");
#ifdef GPSDO_PICDIV
    /* 'hit' is emitted only by algorithms 0 and 3-8, never by 10-13, so a generic
     * lock message would misdescribe some algorithms. The lock indication belongs
     * to the display and to CS, which know per-algorithm what it means; this
     * line only has to say WHEN to arm. */
    OUT_SERIAL.println("Tip: arm picDIV (AP) once the loop reports lock");
#endif
}

/* ======================================================================
 * CT helpers — one three-point measurement, and the shared failure exit.
 *
 * Both CT passes need the same settle/average/fit measurement, so it
 * lives here once instead of as two copies that could drift out of sync.
 * ====================================================================== */
/* THE SECOND PASS READS 100 s, NOT 10 s.
 *
 * avg10 is the TIM2 count over ten seconds divided by ten: 0.1 Hz steps, and
 * as the difference of two captures it carries a triangular error of up to one
 * step — sigma about 0.04 Hz. Over pass 2's 0.8 Hz that is some 7 % of K from
 * the counter alone, and the K it produced came in steps: a REDUCED-position
 * board read 0.8 or 0.9 Hz across its sweep (40873, 36331 and 37113 LSB/Hz)
 * and nothing in between. The 100 s mean has 0.01 Hz steps, for about
 * five more minutes on a board that needs the second pass at all. The window
 * is taken whole after the settle: the averages are flushed once the output
 * has settled, and the mean is read when 100 fresh seconds are in — a window
 * that reached back past the step would average two codes. */
#define CT_FINE_SECS   100u  /* the averaging window of a pass-2 point [s]    */
#define CT_FINE_SLACK   20u  /* the flush's two edges + a few missed PPS [s]  */

/* Pass 2's reading of one point, the output already settled: see
 * CT_FINE_SECS. False if 100 s of 1PPS did not arrive in time. */
static bool ct_read_fine(uint16_t pwm, double *f)
{
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) != pdTRUE) return false;
    gFreq.flush_requested = true;
    xSemaphoreGive(xFreqMutex);
    for (uint16_t s = 0; s < CT_FINE_SECS + CT_FINE_SLACK; s++) {
        wait_secs_pwm(1, pwm);
        bool done = false;
        if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            /* flush_requested clears when the relay task has flushed, and
             * full100 comes back only with the hundredth sample after that */
            if (!gFreq.flush_requested && gFreq.full100) {
                gpsdo_calc_averages(&gFreq);
                *f   = gFreq.avg100;
                done = true;
            }
            xSemaphoreGive(xFreqMutex);
        }
        if (done) return true;
    }
    return false;
}

static bool ct_measure3(uint16_t pa, uint16_t pb, uint16_t pc, bool fine,
                        double *K, double *b)
{
    const uint16_t pwm[3] = { pa, pb, pc };
    double f[3];
    for (int i = 0; i < 3; i++) {
        gpsdo_dac_write16(pwm[i]);
        OUT_SERIAL.print("CT: PWM="); OUT_SERIAL.print(pwm[i]);
        OUT_SERIAL.print(" settle "); OUT_SERIAL.print(OCXO_CALIB_SECS);
        OUT_SERIAL.println(fine ? "s, then a 100 s average" : "s");
        wait_secs_pwm(OCXO_CALIB_SECS, pwm[i]);
        f[i] = 0.0;
        if (fine) {
            if (!ct_read_fine(pwm[i], &f[i])) {
                OUT_SERIAL.println("CT: ERROR no 100 s average - 1PPS missing? Params unchanged.");
                return false;
            }
        } else if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            gpsdo_calc_averages(&gFreq);
            f[i] = gFreq.avg10;
            xSemaphoreGive(xFreqMutex);
        }
        OUT_SERIAL.print("CT: f"); OUT_SERIAL.print(i);
        OUT_SERIAL.print("="); OUT_SERIAL.println(f[i], 3);
    }

    /* Least-squares slope of f vs pwm over the three points */
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (int i = 0; i < 3; i++) {
        sx += pwm[i]; sy += f[i];
        sxx += (double)pwm[i] * pwm[i];
        sxy += (double)pwm[i] * f[i];
    }
    double denom = 3.0 * sxx - sx * sx;
    if (denom == 0.0) {
        OUT_SERIAL.println("CT: ERROR singular fit — aborting, params unchanged");
        return false;
    }
    *K = (3.0 * sxy - sx * sy) / denom;        /* Hz/LSB */
    *b = (sy - (*K) * sx) / 3.0;               /* intercept */
    return true;
}

/* Every CT failure exits the same way: put the loop's code back, drop the
 * event bit, leave the coefficients untouched. The message is the caller's
 * to print — it knows what went wrong, this only knows how to leave.
 *
 * THE LOOP'S CODE is the one CT found on the pin when it started, passed
 * in — not gCtrl.pwm_output, which wait_secs_pwm() keeps at the sweep point
 * for the displays; restoring that instead would leave the oscillator on
 * its last sweep code rather than where the loop had it. The averages
 * describe the sweep, so they go too, as after a CT that succeeds; the
 * loop's own state still describes the restored code, so it is not
 * restarted. */
static void ct_fail(double prev16)
{
    gpsdo_dac_write16f(prev16);
    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gCtrl.pwm_output = gpsdo_dac_last16();
        xSemaphoreGive(xCtrlMutex);
    }
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gFreq.flush_requested = true;
        xSemaphoreGive(xFreqMutex);
    }
    health_reset();   /* the restore is a jump, not a correction */
    xEventGroupClearBits(xSysEvents, EVT_NEED_TUNE);
    g_calib_active = false;
    g_calib_kind   = CALIB_NONE;
    g_calib_remaining = 0;
}

/* ======================================================================
 * do_calibrate_tune (CT command)
 *
 * Extended calibration that BOTH centres the PWM and derives the PID
 * coefficients for all algorithms from the measured plant gain.
 *
 * Procedure (deterministic: ~3 × OCXO_CALIB_SECS, and about eight minutes
 * more on gentle boards):
 *   1. Drive PWM to three points (1.5 / 2.0 / 2.5 V), settle, measure f.
 *   2. Least-squares slope → K [Hz/LSB] (the plant gain), plus the PWM
 *      that yields exactly 10 MHz.
 *   2b. If K is gentle (span-reduced EFC, external DAC with a divider),
 *      RE-MEASURE over a code spread centred on the fitted 10 MHz code:
 *      the fixed pass-1 spread is 20 480 LSB, which at e.g. 20 µHz/LSB
 *      swings the oscillator only 0.4 Hz — a small signal for the
 *      GPS-referenced averages to slope-fit, and the fit scattered 10-50%
 *      high on exactly such a board (a span-reduced V2 board, measured
 *      against a 6.5-digit DMM and a counter). The second pass swings the
 *      oscillator by CT_TARGET_SWING whatever the span, reads each point as
 *      a 100 s mean (CT_FINE_SECS), and stays CT_RAIL_GUARD clear of either
 *      rail. Its K replaces pass 1's.
 *   3. Compute coefficients from K:
 *        PLL (4,5,7): Kp = 0.40/K on frequency; Kd=2.0, Ki=0.02 on phase
 *        FLL (3,6):   Kp = 0.35/K; Ki = Kp/300; Kd = Kp·73
 *        NN  (9):     nn_max_step = 0.05/K
 *   4. Write g_pid[], show before/after.  Caller (CT) decides on ES save.
 *
 * No iterative tuning, no forced oscillation — safe to run any time.
 * ====================================================================== */
static void do_calibrate_tune(void)
{
    const uint16_t PWM_A = 30720;   /* 1.5 V */
    const uint16_t PWM_B = 39322;   /* 2.0 V */
    const uint16_t PWM_C = 51200;   /* 2.5 V */
    /* Below this K the fixed pass-1 spread stops being enough signal (see
     * the header). 0.12 mHz/LSB = a 2.5 Hz swing over pass 1's 20 480 LSB —
     * where a coarser plant (the original board, 0.32 mHz/LSB) swings 6.6 Hz
     * and never needs the second pass at all. */
    const double CT_SMALL_K       = 1.2e-4;
    /* Hz over the pass-2 spread, whatever the span: a spread fixed in LSB (as
     * pass 1 uses) does not stay proportional to the plant. On the FULL
     * position of a V3 board (K 1/11378 Hz/LSB) pass 1's 20 480 LSB is 1.8 Hz —
     * 1.3 V of EFC — against 0.8 Hz and 0.5 V on REDUCED: two different
     * stretches of an oscillator curve that need not be straight (1.41 Hz/V
     * measured over the one, 1.74 over the other, CT's resolution included),
     * and a K ratio that says as much about the curve as about the shifter.
     * A constant swing in hertz is a constant stretch of the curve around the
     * null, so both positions are measured on the same one. An LSB-based
     * spread would also need a floor for avg10's 0.1 Hz steps; pass 2 reads
     * CT_FINE_SECS (100 s) averages instead, so no such floor is needed. Pass
     * 2 runs only below CT_SMALL_K, so the spread is at least 0.8 / 1.2e-4 =
     * 6 667 LSB. */
    const double CT_TARGET_SWING  = 0.80;
    /* HOW FAR THE PASS-2 SWEEP MUST STAY OFF EITHER RAIL.
     *
     * A bottom-only guard (no top guard, relying on the high clamp merely
     * stopping the centre from going PAST 65535 - half) still lets the top
     * measurement point land on full code: on one board the fitted null landed
     * at 45 577 with half = 20 654, pulling the centre down to exactly
     * 65535 - half, with the top point sitting on full code. It measured
     * cleanly there — the three points were linear to the digit — but a
     * converter's output buffer is at its least linear against its own rail,
     * and a calibration that defines the plant gain is the last place to spend
     * the last LSB of range. Same guard at both ends closes that gap.
     *
     * Costs nothing in swing: the span is CT_TARGET_SWING / K either way, and
     * only the CENTRING moves. It can cost some centring — on that board the
     * sweep would then run 23 227 / 43 881 / 64 535 with the null 1699 LSB
     * above centre — which a three-point least-squares slope does not care
     * about as long as the plant is linear across the range, and if it is not
     * linear across the range then the slope was never the whole story anyway.
     *
     * The span cap above (60 000) is what guarantees the two clamps can both
     * be satisfied: they collide only past 65535 - 2*CT_RAIL_GUARD = 63 535. */
    const int32_t CT_RAIL_GUARD   = 1000;   /* LSB kept clear at BOTH ends */

    /* The span jumper has just moved and the move is still being debounced:
     * the active span is about to change under this measurement. Let the
     * control loop finish the switch first — the event bit stays set, so CT
     * runs on the next pass, in the right span, rather than running for
     * minutes and then being thrown away by the check below. */
    {
        static bool s_said = false;          /* once per wait, not per pass */
        if (span_pin_moved_since(span_active())) {
            if (!s_said) {
                OUT_SERIAL.println("CT: the span jumper has just moved - waiting for the switch");
                s_said = true;
            }
            return;
        }
        s_said = false;
    }

    OUT_SERIAL.println("CT: calibrate + auto-tune started (3 points)");
    g_calib_active = true;
    g_calib_kind   = CALIB_CT;
    /* Where the loop had the pin, for a CT that fails (ct_fail). */
    const double ct_prev = gpsdo_dac_last16f();
    /* The span the measurement belongs to. The control task does not poll the
     * jumper while CT runs, so a move during it is only noticed afterwards —
     * which is fine for the switch and fatal for the fit: three points taken
     * across two plants is a slope of neither. Checked after each pass. */
    const uint8_t ct_span = span_active();
    /* Seeds the countdown the same way C and LC do; without it the status bar
     * would sit at "Tune 0s" for the whole run. Three PWM points, each settling
     * for OCXO_CALIB_SECS, plus a few seconds for the averaging and the
     * arithmetic at the end. Topped up below if the gentle-plant second pass
     * runs. */
    g_calib_remaining = 3u * OCXO_CALIB_SECS + 5u;

    /* ---- pass 1: the fixed spread, a coarse K ---- */
    double K, b;
    if (!ct_measure3(PWM_A, PWM_B, PWM_C, false, &K, &b)) {
        ct_fail(ct_prev);
        return;
    }

    /* Coarse plausibility only — wide, because this K just has to be good
     * enough to size and centre the second pass. Genuine no-GPS / no-signal
     * runs (K near zero, or absurdly large) die here; everything else gets
     * measured properly before it is believed. */
    if (K < 5e-6 || K > 5e-3) {
        OUT_SERIAL.print("CT: ERROR K out of range (");
        OUT_SERIAL.print(K * 1000.0, 4);
        OUT_SERIAL.println(" mHz/LSB) — check GPS fix. Params unchanged.");
        ct_fail(ct_prev);
        return;
    }

    if (span_pin_moved_since(ct_span)) {
        OUT_SERIAL.println("CT: the span jumper moved during the measurement - discarded, params unchanged");
        ct_fail(ct_prev);
        return;
    }

    /* PWM for exactly 10 MHz: 10e6 = K·pwm + b */
    int32_t v = (int32_t)((10000000.0 - b) / K);
    if (v < 1)     v = 1;
    if (v > 65535) v = 65535;

    /* ---- pass 2: gentle plant — 0.8 Hz of swing, centred, 100 s means ---- */
    if (K < CT_SMALL_K) {
        double span = CT_TARGET_SWING / K;
        if (span > 60000.0) span = 60000.0;   /* stay off both rails */
        int32_t half = (int32_t)(span * 0.5);
        int32_t ctr  = v;
        int32_t lo_c = CT_RAIL_GUARD + half;
        int32_t hi_c = 65535 - CT_RAIL_GUARD - half;
        if (ctr < lo_c) ctr = lo_c;
        if (ctr > hi_c) ctr = hi_c;
        /* settle, then the flush's two edges and 100 fresh seconds */
        g_calib_remaining += 3u * (OCXO_CALIB_SECS + CT_FINE_SECS + 3u);
        OUT_SERIAL.print("CT: K small — second pass, 100 s averages (");
        OUT_SERIAL.print((int32_t)(ctr + half) - (int32_t)(ctr - half));
        /* Say which of the two it is: whether the rail clamp moved the sweep
         * off the fitted centre is the one case where knowing matters. */
        if (ctr != v) {
            OUT_SERIAL.print(" LSB, centre ");
            OUT_SERIAL.print(ctr);
            OUT_SERIAL.print(" held clear of the rail; fitted null ");
            OUT_SERIAL.print(v);
            OUT_SERIAL.println(")");
        } else {
            OUT_SERIAL.println(" LSB, centred on the fitted 10 MHz code)");
        }
        if (!ct_measure3((uint16_t)(ctr - half), (uint16_t)ctr,
                         (uint16_t)(ctr + half), true, &K, &b)) {
            ct_fail(ct_prev);
            return;
        }
        /* the null is refit from the pass-2 line, which is the accurate one */
        v = (int32_t)((10000000.0 - b) / K);
        if (v < 1)     v = 1;
        if (v > 65535) v = 65535;
    }
    uint16_t new_pwm = (uint16_t)v;

    if (span_pin_moved_since(ct_span)) {
        OUT_SERIAL.println("CT: the span jumper moved during the measurement - discarded, params unchanged");
        ct_fail(ct_prev);
        return;
    }

    /* FINAL sanity gate, on the K that will actually tune the loop. The
     * lower bound must accommodate NARROW-span EFC oscillators, which are
     * DESIRABLE — a smaller Hz/LSB means finer tuning resolution and is one
     * route to E-12 stability. One measured board reached 0.048 mHz/LSB
     * (K = 4.8e-5) with a ~1.05 V EFC span, which a coarser 0.1 mHz/LSB floor
     * would reject. Floor at 1e-5 (0.01 mHz/LSB ≈ 0.65 Hz full span): the
     * coarse gate above catches no-signal garbage before any K is believed,
     * and the second pass measures gentle plants with a real signal instead
     * of a scatter, so this floor need not also guard against noise on its
     * own. Upper 2e-3 kept for wide/non-linear parts. */
    if (K < 1e-5 || K > 2e-3) {
        OUT_SERIAL.print("CT: ERROR K out of range (");
        OUT_SERIAL.print(K * 1000.0, 4);
        OUT_SERIAL.println(" mHz/LSB) — check GPS fix / EFC span. Params unchanged.");
        ct_fail(ct_prev);
        return;
    }

    OUT_SERIAL.print("CT: K=");       OUT_SERIAL.print(K * 1000.0, 4);
    OUT_SERIAL.print(" mHz/LSB  PWM(10MHz)="); OUT_SERIAL.println(new_pwm);

    /* ---- derive coefficients from K ----
     * In algo_coeffs_from_k(), because a move of the span jumper has to
     * derive the same set from a stored K. The two locals are for the report
     * below, which is unchanged. */
    algo_coeffs_from_k(K);
    double kp_pll = 0.40 / K;
    double kp_fll = 0.35 / K;

    /* Note: algo 8 (hybrid) is tuned implicitly — it reads g_pid[6] and
     * g_pid[7], both updated above.  algo 9 (NN) uses fixed weights, so
     * only g_nn_max_step matters.  g_pid[8]/[9] Kp/Ki/Kd are left as-is
     * on purpose (unused by those algorithms). */

    OUT_SERIAL.println("CT: new coefficients —");
    OUT_SERIAL.print("  PLL(4,5,7) Kp="); OUT_SERIAL.print(kp_pll, 1);
    OUT_SERIAL.println(" Kd=2.0 Ki=0.02");
    OUT_SERIAL.print("  FLL(3,6)   Kp="); OUT_SERIAL.print(kp_fll, 1);
    OUT_SERIAL.print(" Ki=");             OUT_SERIAL.print(kp_fll / 300.0, 4);
    OUT_SERIAL.print(" Kd=");             OUT_SERIAL.println(kp_fll * 73.0, 0);
    OUT_SERIAL.print("  NN max_step=");   OUT_SERIAL.println(g_nn_max_step, 0);

    /* Apply centred PWM */
    gpsdo_dac_write16(new_pwm);
    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gCtrl.pwm_output = new_pwm;
        xSemaphoreGive(xCtrlMutex);
    }
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gFreq.flush_requested = true;
        xSemaphoreGive(xFreqMutex);
    }
    /* RESTART THE LOOP, EVERY TIME. CT has just put a new code on the pin,
     * and every loop keeps its own copy of where the pin should be —
     * algorithm 11's integrator, algorithm 10's absolute target — which
     * still holds the code from before the sweep. Left alone, the loop's
     * first steps after CT's 100 s flush steer back toward that old code and
     * undo the centring. Simulated with a CT that succeeds while the loop has
     * been running: without this, twenty minutes on the code sat 42 LSB off
     * CT's null at 1.0e-10, and the span pair learned from there put the next
     * jumper move 1.1e-10 off; with it, 1.2e-11 and 3.7e-12. In a build
     * without span sensing, a CT right after the jumper moved went back
     * toward the old code, 3.1e-8 off at worst; with the restart, 5.0e-9. The
     * restart is the one an algorithm change does, and it re-seeds every loop
     * from the live code, which is CT's null.
     *
     * Here, not in span_ct_done(): nothing about this depends on the span
     * jumper, and a build without GPSDO_SPAN_SENSE would compile that call
     * away and keep the defect. */
    algo_request_restart();

    xEventGroupClearBits(xSysEvents, EVT_NEED_TUNE);
    g_calib_active = false;
    g_calib_kind   = CALIB_NONE;
    g_calib_remaining = 0;
    /* Auto-save, like LC does. CT is a three-minute measurement of a hardware
     * fact (K, the Hz-per-LSB slope) from which every PID set is derived; losing
     * it to a power cut because nobody typed ES is a poor trade. Only the PID
     * group is written, so live loop tuning the operator may be experimenting
     * with elsewhere is left alone. */
    health_reset();   /* the step after calibration is a jump, not a correction */
    if (settings_save_partial(SET_PID)) {
        OUT_SERIAL.println("CT: done — coefficients auto-saved to flash ring.");
    } else {
        OUT_SERIAL.println("CT: done, but the auto-save FAILED — run 'ES PID' manually.");
    }
    /* And the span record: this K belongs to the position the jumper is in.
     * No-op on a build without span sensing, so CT there is exactly as it was. */
    span_ct_done(K, new_pwm);
}

#ifdef GPSDO_LTIC
/* ======================================================================
 * do_ltic_calibrate (LC command) — LTIC self-calibration
 *
 * Forces a small PWM offset so the OCXO runs slightly off-nominal; the phase
 * between GPS-1PPS and OCXO-1PPS then ramps linearly. The ramp RATE is known
 * from the TIM2 frequency error (df), so we never need an external reference:
 *
 *   phase_rate [ns/s] = df / BASE_FREQ * 1e9        (df = avg10 - BASE_FREQ)
 *
 * Within one ramp segment the TIC voltage also moves linearly with time, so a
 * least-squares fit of V(t) gives dV/dt, and:
 *
 *   ns_per_volt = phase_rate / (dV/dt)
 *
 * range_ns comes from the voltage span actually swept (Vmax-Vmin) × ns_per_volt.
 * zero_offset is approximated as the mid-scale voltage (the true phase-zero
 * crossing needs a separate alignment step; mid-scale is a safe starting point
 * the loop can refine). Every result is range-guarded; on any failure the PWM
 * is restored and the LTIC params are left unchanged.
 *
 * Runs in the control task (like CT) so PWM manipulation is safe. This only
 * fills the calibration fields (ns_per_volt, zero_offset, range_ns); the
 * phase-discipline loop (algo 10) then uses them.
 * ====================================================================== */

/* EVERY LC EXIT PUTS THE LOOP'S CODE BACK - on the pin AND in
 * gCtrl.pwm_output, which wait_secs_pwm() keeps at the sweep code for the
 * displays - as ct_fail() does for CT (build 65). Up to build 64 only the pin
 * was restored, so the loop's next step started from the sweep code: the
 * loop steps from gCtrl.pwm_output, and the fine path from the pin only while
 * the two agree to an LSB. That is ~190 LSB off at 6 ns/s on a FULL span, and
 * the live store's save after a passed LC kept it as the operating point. */
static void lc_restore(double prev16)
{
    gpsdo_dac_write16f(prev16);
    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gCtrl.pwm_output = gpsdo_dac_last16();
        xSemaphoreGive(xCtrlMutex);
    }
}

/* How long LC waits, after one arm, for the sweep to carry the phase into the
 * detector's band (build 68; see "ARM ONCE" below). 120 s is ~720 ns of sweep
 * at the target 6 ns/s and ~480 at the slowest accepted 4 ns/s. */
#define LC_RAMP_WAIT_S 120u

/* ---- LC MATHS (build 79) - pure; tools/hosttests/extract.py lifts it out --
 *
 * THE SWEEP RATE, MEASURED OVER THE TRANSIT ITSELF. Up to build 78 the rate
 * that turns dV/dt into ns/V was read once, from avg100, over the 110 s
 * window before the arm - a window that is not the transit, at a resolution
 * of 0.01 Hz, 1 ns/s at 10 MHz: +-8 % at the 6 ns/s target, as its own
 * comment says, and whatever the oscillator did between that window and the
 * sweep on top. Zsolt Zsiros (ZsZs73) measures it in his fork of this
 * firmware from the counter instead, over exactly the seconds the ramp was
 * read in: the cumulative TIM2 count at each validated pulse, less 10^7 per
 * second, is the phase the sweep has run, in whole 100 ns counts, and a line
 * through it over a ~250 s transit has a slope good to a fraction of a
 * percent. Taken from his fork as it stands, with this build's names; the
 * avg100 figure stays as the fallback, so a trace that fails a check leaves
 * LC exactly as it was.
 *
 * Relative pulse number and deviation, so no large, nearly equal counts are
 * ever subtracted in floating point. The trace refuses anything that could
 * pass for precision without being it: a counter not matching the validated
 * pulse it belongs to, a sequence that moves backwards or jumps, a step no
 * sweep makes. */
struct LcRatePoint {
    uint16_t pps;                   /* seconds since the first point        */
    int16_t  deviation;             /* counts over 10^7 per second, summed  */
};

struct LcRateTrace {
    LcRatePoint points[LTIC_CAL_SECS + 2u];
    uint64_t count0;
    uint32_t pps0;
    unsigned n, duplicates, missed;
    bool consistent;
    const char *fault;

    void reject(const char *reason) {
        consistent = false;
        if (!fault) fault = reason;
    }

    void start(uint64_t count, uint32_t pps, bool coherent) {
        count0 = count; pps0 = pps;
        n = duplicates = missed = 0;
        fault = nullptr;
        consistent = coherent && count != 0;
        if (!consistent) fault = "no consistent counter reading at the start";
        if (consistent) points[n++] = {0, 0};
    }

    void add(uint64_t count, uint32_t pps, bool coherent) {
        if (!consistent) return;
        if (!coherent) { reject("the counter was not at a validated pulse"); return; }
        if (count < count0 || pps < pps0) {
            reject("the counter or the pulse number went backwards"); return;
        }
        const uint32_t t = pps - pps0;
        if (t > 65535u) { reject("the pulse number jumped"); return; }
        const uint64_t nominal = (uint64_t)t * BASE_FREQ;
        const uint64_t actual  = count - count0;
        /* A jump must not pass for sub-count precision. A sweep is about
         * 0.06 counts a second; 10 counts a second between observations,
         * plus two of slack, is generous. */
        if ((actual >= nominal ? actual - nominal : nominal - actual) > 32767u) {
            reject("the count left the trace's range"); return;
        }
        const int32_t d = actual >= nominal ? (int32_t)(actual - nominal)
                                            : -(int32_t)(nominal - actual);
        const LcRatePoint &last = points[n - 1u];
        if (t < last.pps || (t == last.pps && d != last.deviation)) {
            reject("the counter moved without a pulse"); return;
        }
        if (t == last.pps) { ++duplicates; return; }
        /* AND NO STEP A SWEEP CANNOT MAKE. At LC's 4-9 ns/s the count gains
         * under a tenth of a count a second; the receiver's sawtooth moves an
         * edge by up to 0.2 of one; so between two whole counts a second
         * apart the step is -1, 0 or +1 - up to ~30 ns/s. The fork allowed
         * ten a second plus two, and a glitch of two counts mid-transit then
         * passed as sweep and moved the rate by a fifth (lcmaths_test). One
         * count, and one more for every three seconds between the two points,
         * refuses any extra or missing pair of cycles. */
        const int32_t step  = d - last.deviation;
        const int32_t limit = 1 + (int32_t)(t - last.pps) / 3;
        if (step < -limit || step > limit) {
            reject("the counter jumped during the transit"); return;
        }
        if (n >= LTIC_CAL_SECS + 2u) { reject("the trace is full"); return; }
        points[n++] = {(uint16_t)t, (int16_t)d};
    }
};

struct LcRateFit {
    double rate, rms_counts, peak_counts;   /* ns/s; counts */
    bool   valid;
};

static LcRateFit lc_rate_fit(const LcRatePoint *p, unsigned n)
{
    LcRateFit r = {};
    if (n < 3u || p[n - 1u].pps <= p[0].pps) return r;
    double st = 0.0, sd = 0.0;
    for (unsigned i = 0; i < n; ++i) { st += p[i].pps; sd += p[i].deviation; }
    const double mt = st / n, md = sd / n;
    double tt = 0.0, td = 0.0;
    for (unsigned i = 0; i < n; ++i) {
        const double x = p[i].pps - mt;
        tt += x * x; td += x * (p[i].deviation - md);
    }
    if (tt <= 0.0) return r;
    const double slope = td / tt;
    double sse = 0.0;
    for (unsigned i = 0; i < n; ++i) {
        const double e = p[i].deviation - md - slope * (p[i].pps - mt);
        sse += e * e;
        r.peak_counts = fmax(r.peak_counts, fabs(e));
    }
    r.rate = slope * (1.0e9 / (double)BASE_FREQ);
    r.rms_counts = sqrt(sse / n);
    r.valid = isfinite(r.rate) && isfinite(r.rms_counts);
    return r;
}

/* The two ends of the trace: the rate as total counts over total seconds,
 * once the trace is shown to cover the transit without a gap. */
static const char *lc_validate_endpoint(const LcRateTrace &trace,
                                        uint64_t count1, uint32_t pps1,
                                        unsigned elapsed, double &rate)
{
    if (!trace.consistent) return trace.fault ? trace.fault : "the counter trace is inconsistent";
    if (count1 <= trace.count0 || pps1 <= trace.pps0)
        return "the counter did not advance";
    const uint32_t span = pps1 - trace.pps0;
    if (span < 60u || span > elapsed + 1u || elapsed > span + 1u)
        return "the pulses counted do not match the transit's length";
    if (trace.n < 2u || trace.points[0].pps != 0u ||
        trace.points[trace.n - 1u].pps != span)
        return "an end of the trace is missing";
    if (trace.n * 100u < (span + 1u) * 95u)
        return "the trace has too few of the transit's seconds";
    for (unsigned i = 1; i < trace.n; ++i)
        if (trace.points[i].pps - trace.points[i - 1u].pps > 3)
            return "the trace has a gap";
    const uint64_t dc = count1 - trace.count0;
    const uint64_t nominal = (uint64_t)span * BASE_FREQ;
    const int64_t deviation = dc >= nominal ? (int64_t)(dc - nominal)
                                            : -(int64_t)(nominal - dc);
    if (deviation != trace.points[trace.n - 1u].deviation)
        return "the ends disagree with the trace";
    const double measured = (double)deviation * (1.0e9 / (double)BASE_FREQ) / span;
    if (!isfinite(measured) || fabs(measured) <= 0.1 || fabs(measured) >= 100.0)
        return "the rate is outside what a sweep can be";
    rate = measured;
    return nullptr;
}

/* The line through the trace, used only if it agrees with the ends to a
 * count, fits them to a count and has the same slope in both halves - a
 * nearly complete, coherent, constant-rate trace. Otherwise the ends stand.
 * The limits describe the counter, not the detector. */
static const char *lc_select_rate(const LcRateTrace &trace, unsigned span,
                                  double endpoint, double &rate)
{
    if (!trace.consistent || trace.n < 3u || span < 200u ||
        trace.points[0].pps != 0u || trace.points[trace.n - 1u].pps != span)
        return "the trace is short or incomplete";
    if (trace.n * 100u < (span + 1u) * 95u)
        return "the trace has too few of the transit's seconds";
    unsigned half = 0;
    for (unsigned i = 1; i < trace.n; ++i) {
        if (trace.points[i].pps - trace.points[i - 1u].pps > 3)
            return "the trace has a gap";
        if (trace.points[i].pps <= span / 2u) half = i;
    }
    const double count_ns = 1.0e9 / (double)BASE_FREQ;
    const double trace_endpoint = (double)trace.points[trace.n - 1u].deviation * count_ns / span;
    if (!isfinite(endpoint) || fabs(trace_endpoint - endpoint) > 1e-5)
        return "the ends disagree";
    const LcRateFit fit = lc_rate_fit(trace.points, trace.n);
    if (!fit.valid || fabs(fit.rate) <= 0.1 || fabs(fit.rate) >= 100.0 ||
        (fit.rate < 0.0) != (endpoint < 0.0) ||
        fabs(fit.rate - endpoint) > count_ns / span ||
        fabs(fit.rate - endpoint) > 0.10 * fabs(endpoint))
        return "the line disagrees with the ends";
    if (fit.rms_counts > 0.50 || fit.peak_counts > 1.25)
        return "the counts stray too far from the line";
    const LcRateFit first  = lc_rate_fit(trace.points, half + 1u);
    const LcRateFit second = lc_rate_fit(trace.points + half, trace.n - half);
    if (!first.valid || !second.valid ||
        fabs(first.rate - second.rate) > fmax(0.25, 0.05 * fabs(fit.rate)))
        return "the rate changed during the transit";
    rate = fit.rate;
    return nullptr;
}

/* THE RAMP FIT, WITH OR WITHOUT THE RECEIVER'S SAWTOOTH (build 79).
 *
 * The Vsat scan, the 0.632 Vsat anchor and the local slope of LC up to
 * build 78, as one function, so that it can be run twice on the same
 * samples. Every sample is read at a pulse edge that the receiver placed up
 * to ~10 ns off the true second, and it says so in qErr: the interval the
 * ramp turned into a voltage is the true one plus qErr (dph subtracts it).
 * At 6 ns/s that is a second and a half of the sweep, either way, at random -
 * noise in every sample. Zsolt Zsiros's fork takes it out of the time axis:
 * a sample belongs at t + qErr/r on the ideal ramp, r the sweep rate signed
 * the way the ramp runs. On his board it took the scatter about the fitted
 * curve from 7.31 to 4.34 mV (the example LC in his manual).
 *
 * use NULL: every sample; given: only those with use[i]. q NULL: the time
 * axis as it was; given: each sample at t + q[i]/rate_signed. Both NULL is
 * bit for bit what build 78 computed. rms_mv is the scatter about the fitted
 * curve in mV, taken in volts rather than in the linearised domain, so that
 * two fits of the same samples can be compared. */
typedef struct {
    double vsat;                    /* best Vsat of the scan, 0 none        */
    double a, b;                    /* -ln(1 - V/Vsat) = a + b t at it      */
    double anchor_v;                /* 0.632 Vsat, or the midpoint          */
    double dvdt;                    /* the local slope, V/s, 0 if none      */
    double rms_mv;                  /* scatter about the curve, -1 none     */
    int    anchor_n;                /* samples within the anchor window     */
    int    used;                    /* samples the fit was given            */
} lc_ramp_fit_t;

static lc_ramp_fit_t lc_fit_ramp(const float *s_v, const uint16_t *s_t, uint16_t cnt,
                                 const bool *use, const float *q, double rate_signed,
                                 float vlow, float vhigh, double span)
{
    lc_ramp_fit_t f = {};
    f.rms_mv = -1.0;
    const bool shift = (q != NULL && rate_signed != 0.0);
    #define LC_USE(i)  (use == NULL || use[i])
    #define LC_T(i)    (shift ? (double)s_t[i] + (double)q[i] / rate_signed : (double)s_t[i])
    for (uint16_t i = 0; i < cnt; i++) if (LC_USE(i)) f.used++;
    /* 1-D Vsat fit: minimise the residual of the linearised charge curve */
    double best_res = 1e300, best_vsat = 0.0, best_a = 0.0, best_b = 0.0;
    for (double vs = (double)vhigh + 0.01; vs <= 3.30; vs += 0.01) {
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int m = 0; bool ok = true;
        for (uint16_t i = 0; i < cnt; i++) {
            if (!LC_USE(i)) continue;
            double v = (double)s_v[i];
            if (v >= vs) { ok = false; break; }
            double y = -log(1.0 - v / vs), x = LC_T(i);
            sx += x; sy += y; sxx += x * x; sxy += x * y; m++;
        }
        if (!ok || m < 5) continue;
        double den = (double)m * sxx - sx * sx;
        if (fabs(den) < 1e-9) continue;
        double B = ((double)m * sxy - sx * sy) / den;
        double A = (sy - B * sx) / (double)m;
        double res = 0.0;
        for (uint16_t i = 0; i < cnt; i++) {
            if (!LC_USE(i)) continue;
            double v = (double)s_v[i];
            if (v >= vs) continue;
            double y = -log(1.0 - v / vs), x = LC_T(i);
            double e = y - (A + B * x); res += e * e;
        }
        if (res < best_res) { best_res = res; best_vsat = vs; best_a = A; best_b = B; }
    }
    f.vsat = best_vsat; f.a = best_a; f.b = best_b;
    /* anchor = 0.632·Vsat if the fit succeeded and it lies in the swept
     * band; otherwise the measured ramp midpoint */
    f.anchor_v = (double)vlow + 0.5 * span;   /* fallback */
    if (best_vsat > 0.0) {
        double a = 0.63212 * best_vsat;
        if (a >= (double)vlow + 0.05 && a <= (double)vhigh - 0.05) f.anchor_v = a;
    }
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (uint16_t i = 0; i < cnt; i++) {
        if (!LC_USE(i)) continue;
        if (fabs((double)s_v[i] - f.anchor_v) <= LTIC_ANCHOR_WIN_V) {
            double tt = LC_T(i), vv = (double)s_v[i];
            sx += tt; sy += vv; sxx += tt * tt; sxy += tt * vv; f.anchor_n++;
        }
    }
    double denom = (double)f.anchor_n * sxx - sx * sx;
    if (f.anchor_n >= 5 && fabs(denom) > 1e-9) {
        double dvdt = ((double)f.anchor_n * sxy - sx * sy) / denom;  /* V/s */
        if (fabs(dvdt) > 1e-6) f.dvdt = dvdt;
    }
    /* the scatter about the fitted curve, in the voltage domain - the
     * linearised domain stretches with Vsat, so two fits are compared here */
    if (best_vsat > 0.0) {
        double sse = 0.0; int m = 0;
        for (uint16_t i = 0; i < cnt; i++) {
            if (!LC_USE(i)) continue;
            const double pred = best_vsat * (1.0 - exp(-(best_a + best_b * LC_T(i))));
            const double e = (double)s_v[i] - pred;
            sse += e * e; m++;
        }
        if (m > 0) f.rms_mv = 1000.0 * sqrt(sse / (double)m);
    }
    #undef LC_USE
    #undef LC_T
    return f;
}
/* THE LARGEST LOCAL SLOPE THE ANCHOR CAN HAVE ON THIS TRANSIT, ns/V (build 79).
 *
 * On V = Vsat(1 - e^(-phi/tau)) the slope dphi/dV = tau/(Vsat - V) rises with
 * V. Over LC's band [a, b] - the 10 % and 90 % points of the swept span, the
 * stretch range_ns is measured over - its average is
 *     tau/(b - a) * ln((Vsat - a)/(Vsat - b)),
 * so the anchor's slope (at Va) over that average is
 *     r = (b - a) / ((Vsat - Va) * ln((Vsat - a)/(Vsat - b))),
 * whatever tau and the sweep rate are. A transit that runs well past the
 * anchor gives r < 1: 0.81 on the reference board (0.80..3.22 V, Vsat 3.29 V).
 * One that ends not far above it gives r > 1, and nothing is wrong:
 * Dan Wiering's V3, with the hold capacitor moved onto PA1, swept 0.98..2.43 V
 * in LC's 300 s (Vsat 3.04 V, tau 1.47 us at 6.00 ns/s - the counter gives
 * 6.003 over the transit), r = 1.12 - and its anchor slope, 1339.5 ns/V
 * against an average of 1172.6, 1.14 times it, was refused by build 78 as
 * impossible and replaced by the average: the detector's ns/V 12 % low. His
 * LC log is that one ramp, sample by sample, to a few mV all along the band;
 * the bound below keeps the slope (1569 ns/V).
 *
 * The bound is the average times the larger of 1 and r * LC_SLOPE_TOL: what the
 * ramp gives here, with room for the fit's own error (a straight line through
 * +-LTIC_ANCHOR_WIN_V of a curve, the Vsat scan's 10 mV steps, the ADC's
 * noise), and never tighter than build 78's bound - a slope that passed there
 * passes here. That floor is not only caution: real ramps are not exactly
 * exponential, and the reference board's good calibration (build 45) measured
 * 1.01 where r is 0.81. With no Vsat above the band, or an anchor not below
 * Vsat, the bound is the average alone, as before. r goes to *ratio, 0 when
 * there is none. */
#define LC_SLOPE_TOL  1.2
static double lc_slope_limit(double avg_nsv, double vsat, double anchor_v,
                             double vlow, double span, double *ratio)
{
    if (ratio) *ratio = 0.0;
    const double a = vlow + 0.10 * span, b = vlow + 0.90 * span;
    if (!(avg_nsv > 0.0) || !(span > 0.0) || !(vsat > b) || !(vsat > anchor_v))
        return avg_nsv;
    const double l = log((vsat - a) / (vsat - b));
    if (!(l > 0.0)) return avg_nsv;
    const double r = (b - a) / ((vsat - anchor_v) * l);
    if (ratio) *ratio = r;
    const double k = r * LC_SLOPE_TOL;
    return (k > 1.0) ? avg_nsv * k : avg_nsv;
}
/* ---- end of LC MATHS ---- */

#ifdef GPSDO_PICDIV
/* The GPS reference as LC's arms need it (build 68): a fix AND this second's
 * pulse, as the control task asks before its own arms (REF_PPS_FRESH_MS).
 * The divider syncs to the pulse, not to the position: armed on a valid but
 * frozen Time Mode position with no pulse, it would stop and stay stopped. */
static bool lc_ref_ok(void)
{
    bool fix = false;
    if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        fix = gGps.pos_valid;
        xSemaphoreGive(xGpsMutex);
    }
    return fix && ref_pps_within(REF_PPS_FRESH_MS);
}
#endif

static void do_ltic_calibrate(void)
{
    OUT_SERIAL.println("LC: LTIC self-calibration started");
    g_calib_active = true;
    g_calib_kind   = CALIB_LC;

    /* Real total for the display countdown: prep(≤64)+arm(4)+settle(30)
     * +dir-check(8)+df(~10)+sweep+finish(~5); adaptive phases top it up. */
    g_calib_remaining = 64u + 4u + 30u + 8u + 10u + LTIC_CAL_SECS + 5u;  /* rate-measurement iterations add 112 s each */

    /* Remember the current PWM so we can always restore it */
    uint16_t saved_pwm = DEFAULT_PWM_OUTPUT;
    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        saved_pwm = gCtrl.pwm_output;
        xSemaphoreGive(xCtrlMutex);
    }
    /* ...and the code on the pin, fraction included, for lc_restore(). */
    const double lc_prev = gpsdo_dac_last16f();

    /* ---- Prep phase: arm picDIV, then wait for the phase to settle near the
     * middle of the detector window before ramping. This removes the manual
     * "LA 7 / AP / wait for centre" steps an operator would otherwise do by
     * hand: a bad start (phase against a rail) is the main cause of poor
     * cals. ---- */
#ifdef GPSDO_PICDIV
    {
        /* Only arm with a GPS reference (picDIV syncs to 1PPS): a fix and
         * this second's pulse since build 68, see lc_ref_ok(). */
        bool fix_ok = lc_ref_ok();
        if (fix_ok) {
            OUT_SERIAL.println("LC: arming picDIV (sync to 1PPS)...");
            digitalWrite(PIN_PICDIV_ARM, LOW);          /* stop divider        */
            wait_secs_pwm(2, saved_pwm);                /* hold >1 s, PWM steady */
            digitalWrite(PIN_PICDIV_ARM, HIGH);         /* release: syncs on 1PPS */
            wait_secs_pwm(2, saved_pwm);                /* let output resume   */
        } else {
            OUT_SERIAL.println("LC: no GPS fix or no 1PPS — skipping picDIV arm (phase may be unsynced)");
        }
    }
#endif

    /* Wait (up to ~60 s) for the phase voltage to land inside the central band
     * of the detector, so the ramp starts from a clean mid-range point and can
     * sweep both ways before wrapping. The target band is centre ± ¼ range. */
    /* SINGLE-PASS, ZERO-DEAD-TIME sweep. A sequence that settles before
     * sampling (settle 30 s + 10 s + a 20 s d1/d2 read, ~60 s of dead time)
     * lets the phase fly through the entire band (0.061→2.62 V) before
     * sampling begins, at the ~9 ns/s a fixed offset can land on (it adds to
     * whatever df the saved PWM already has) — the fit then sees only
     * saturation. Instead: re-arm picDIV (parks the phase at the
     * deterministic bottom), command the offset, and start sampling within
     * ~3 s. The exact rate is read AFTER the pass from clean avg100. */
    uint16_t ramp_pwm = saved_pwm;
    double lsbhz0 = (g_pid[7].Kp > 100.0) ? ((double)g_pid[7].Kp / 0.40) : 3000.0;
    /* commanded fallback offset: NEGATIVE, matching the sweep direction
     * (interval grows when the OCXO runs below 10 MHz) */
    int32_t cmd_off = (int32_t)(-0.06 * lsbhz0);
    bool rate_measured = false;            /* true once avg100 gave the rate */
    /* Fallback rate = the rate actually COMMANDED (cmd_off LSB -> Hz -> ns/s;
     * x100 because 1 Hz at 10 MHz is 100 ns/s). Replaced by the measured
     * value in the 110 s window below when that read is sane. */
    double phase_rate = (double)cmd_off / lsbhz0 * 100.0;
    {
        /* NOTE: the picDIV is NOT armed yet. The rate windows below need only
         * TIM2 (frequency), not the ramp — and every second spent measuring
         * lets the phase walk away from wherever it was. Seen on air: after
         * ~350 s of rate windows the picPPS had overtaken the GPS edge, the
         * interval became ~a full second and the ramp sat saturated at 3.22 V
         * for the whole collection. The arm is done AFTER the rate is set,
         * immediately before sampling, so the transit always starts at ~0. */
        /* --- Establish a KNOWN sweep rate, by measurement, not by faith ---
         *
         * The phase drifts at (f_ocxo − f_gps)/f_gps, so the sweep rate is
         * fixed by the OCXO's offset from 10 MHz at the ramp PWM. Two more direct
         * approaches get this wrong:
         *
         *  - trusting cmd_off/lsb_per_hz: lsb_per_hz comes from the algo-7
         *    PID and is a few percent off, so ns/V (∝ rate) drifted with it;
         *  - nulling a "baseline" read from avg100 before the ramp: avg100 is
         *    an average over the PREVIOUS 100 s, during which the discipline
         *    loop was still moving PWM. That baseline described history, not
         *    the present operating point — it swung ±0.2 Hz between runs and
         *    the nulling overshot by hundreds of LSB (rate came out 26–32
         *    ns/s instead of 4, so the window flew past in ~11 s and the fit
         *    had 5–7 points).
         *
         * Correct approach: hold PWM CONSTANT for a full 100 s window and read
         * avg100. That single number is the current offset, hence the exact
         * phase rate — no baseline, no lsb_per_hz. Then steer PWM to put the
         * rate near the target and verify with a second constant-PWM window.
         * The phase wraps freely during these windows; we ignore it and
         * re-arm picDIV before the sampling pass. */
        /* The 1k/1n ramp spans ~0–2000 ns before saturating, and avg100
         * quantises at 1 ns/s — so the sweep must be fast enough that the
         * quantisation is a small fraction of the rate (6 ns/s → ±8 %), yet
         * slow enough that the ~1500 ns usable window takes minutes, not
         * seconds (6 ns/s → ~250 s: fits the collection). */
        /* NEGATIVE target: with the pulse defined GPS-edge → next picPPS-edge,
         * an OCXO slightly BELOW 10 MHz delays each picPPS a bit more, so the
         * interval GROWS — after the arm (phase ≈ 0) the ramp then climbs
         * unambiguously from the bottom. 6 ns/s keeps the avg100 quantisation
         * (1 ns/s) at ±8 % and crosses the ~1.5 µs usable window in ~250 s. */
        const double RATE_TARGET = -6.0;     /* ns/s */
        const double RATE_MIN    = -9.0;     /* acceptance band (negative)   */
        const double RATE_MAX    = -4.0;

        uint16_t meas_pwm = saved_pwm;
        double   r        = 0.0;
        bool     r_ok     = false;

        /* Six tries, not three. The steer is proportional, so the rate closes on
         * the target geometrically — an observed run went -244, -57, -16 ns/s and
         * would have been one step short of the band at three iterations. Each
         * try costs 110 s, but a calibration that gives up just short of success
         * costs the whole run. */
        for (int iter = 0; iter < 6; iter++) {
            OUT_SERIAL.print("LC: measuring phase rate at PWM ");
            OUT_SERIAL.print((int)meas_pwm);
            OUT_SERIAL.println(" (110 s, constant)...");
            g_calib_remaining += 112u;
            gpsdo_dac_write16(meas_pwm);
            wait_secs_pwm(110, meas_pwm);

            r_ok = false;
            if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                gpsdo_calc_averages(&gFreq);
                if (gFreq.full100) {
                    double dev = gFreq.avg100 - (double)BASE_FREQ;
                    r = dev / (double)BASE_FREQ * 1.0e9;      /* ns/s */
                    r_ok = true;
                }
                xSemaphoreGive(xFreqMutex);
            }
            if (!r_ok) { OUT_SERIAL.println("LC: no 100 s average yet — retrying."); continue; }

            OUT_SERIAL.print("LC: phase rate "); OUT_SERIAL.print(r, 2);
            OUT_SERIAL.println(" ns/s");

            /* good enough to sweep with? */
            if (r >= RATE_MIN && r <= RATE_MAX) break;

            /* steer: Δf needed is (target − r) ns/s → Hz → LSB */
            double need_hz = (RATE_TARGET - r) / 100.0;       /* 1 ns/s = 10 mHz */
            int32_t dpwm   = (int32_t)(need_hz * lsbhz0);
            if (dpwm >  6000) dpwm =  6000;
            if (dpwm < -6000) dpwm = -6000;
            int32_t np = (int32_t)meas_pwm + dpwm;
            if (np > 65535) np = 65535; if (np < 1) np = 1;
            OUT_SERIAL.print("LC: steering PWM by "); OUT_SERIAL.print(dpwm);
            OUT_SERIAL.println(" LSB toward the target sweep rate");
            meas_pwm = (uint16_t)np;
        }

        if (r_ok && r >= RATE_MIN && r <= RATE_MAX) {
            phase_rate    = r;
            rate_measured = true;
            ramp_pwm      = meas_pwm;
        } else if (r_ok) {
            /* Ran out of tries but we DID measure, and meas_pwm already holds the
             * steered estimate for the target rate. Use it.
             *
             * Falling back to saved_pwm + cmd_off here instead assumes saved_pwm sits
             * at the lock point (rate ~0) so a fixed LSB offset buys a known rate.
             * That assumption fails whenever LC is run before the oscillator is
             * anywhere near 10 MHz: an observed run had saved_pwm at -244 ns/s,
             * converged the sweep to -16 ns/s at PWM 40341, then threw that away and
             * sampled at 32967 — back at -244 ns/s, where the phase crosses the whole
             * detector window between publications. Every arm attempt then landed on
             * the rail and the calibration aborted. Keeping the steered PWM preserves
             * the work. */
            ramp_pwm   = meas_pwm;
            phase_rate = RATE_TARGET;      /* steered for, not verified */
            OUT_SERIAL.print("LC: rate not verified in band (last ");
            OUT_SERIAL.print(r, 2);
            OUT_SERIAL.print(" ns/s) — proceeding at the steered PWM, assuming ");
            OUT_SERIAL.print(phase_rate, 2); OUT_SERIAL.println(" ns/s");
        } else {
            /* No usable measurement at all — fall back to the commanded offset
             * from the saved operating point, and say so plainly. */
            int32_t rp6 = (int32_t)saved_pwm + cmd_off;
            if (rp6 > 65535) rp6 = 65535; if (rp6 < 1) rp6 = 1;
            ramp_pwm   = (uint16_t)rp6;
            phase_rate = (double)cmd_off / lsbhz0 * 100.0;
            OUT_SERIAL.print("LC: no rate measurement — using commanded ");
            OUT_SERIAL.print(phase_rate, 2); OUT_SERIAL.println(" ns/s");
        }

        OUT_SERIAL.print("LC: sampling ramp at PWM "); OUT_SERIAL.print((int)ramp_pwm);
        OUT_SERIAL.print(", rate "); OUT_SERIAL.print(phase_rate, 2);
        OUT_SERIAL.println(rate_measured ? " ns/s (measured)" : " ns/s (commanded)");
        gpsdo_dac_write16(ramp_pwm);
#ifdef GPSDO_PICDIV
        /* ARM ONCE, THEN LET THE SWEEP CARRY THE PHASE IN (build 68).
         *
         * The flip-flop pair only produces a pulse for a POSITIVE interval
         * (GPS→picPPS): land on the wrong side and the ramp reads either the
         * bottom noise (~0.06 V) or, one step later, a full-second pulse
         * (3.28 V rail) — both seen on air. Up to build 67 this re-armed up
         * to six times until a landing fell inside the live band, on the
         * belief that a sync parks the phase on a RANDOM side of the GPS edge
         * (~50 % per try). It does not: the divider's edge sits on its own
         * instruction clock and a re-arm lands where the last one did, in
         * whole steps (build 66's board model, tools/loopsim LOOPSIM_LANDQ;
         * on the author's board ten landings within -830..-375 ns of the
         * zero, all in the band). A board whose landings sit below the band
         * failed all six tries alike, and each check came 5-6 s after the
         * release: 30-36 ns of sweep at 6 ns/s, against ~39 ns for the 0.10 V
         * floor (tau 1.14 us, Vsat 2.97 V), so even a landing right at the
         * edge failed every time.
         *
         * Zsolt Zsiros (ZsZs73) replaced the tries with a wait in his fork of
         * this firmware, and LC passes on his board. The sweep GROWS the
         * interval (RATE_TARGET above), so a landing below the band - on the
         * wrong side of the edge too - walks up into it: from -100 ns in
         * ~23 s at 6 ns/s, and LC_RAMP_WAIT_S reaches one ~440 ns on the
         * wrong side even at the slowest accepted 4 ns/s. A landing already
         * in the band goes on at once, as before; one below it now enters at
         * the bottom, so the transit below sees the whole ramp. The first
         * look stays 6 s after the release: while the divider is stopped the
         * ramp reads near its top (algorithm 13 blanks those seconds,
         * s_kf_ph_blank), and that is no landing. A second arm is kept for a
         * wait that runs out - a sync that did not take, or a build whose
         * transit falls. */
        {
            bool on_ramp = false, no_ref = false;
            for (int a = 0; a < 2 && !on_ramp; a++) {
                if (!lc_ref_ok()) { no_ref = true; break; }   /* nothing to sync to */
                if (a > 0) g_calib_remaining += 8u;
                OUT_SERIAL.print("LC: arming picDIV");
                OUT_SERIAL.println(a > 0 ? " again..." : "...");
                digitalWrite(PIN_PICDIV_ARM, LOW);
                wait_secs_pwm(2, ramp_pwm);
                digitalWrite(PIN_PICDIV_ARM, HIGH);
                wait_secs_pwm(6, ramp_pwm);      /* sync + first pulses settle */
                float v0 = g_ltic_voltage;
                OUT_SERIAL.print("LC: post-arm V = "); OUT_SERIAL.println(v0, 3);
                on_ramp = (v0 > 0.10f && v0 < 2.5f);
                if (!on_ramp)
                    OUT_SERIAL.println("LC: not on the ramp yet - waiting for the sweep to carry the phase in...");
                for (uint16_t s = 1; s <= LC_RAMP_WAIT_S && !on_ramp; s++) {
                    g_calib_remaining++;         /* the countdown waits with us */
                    wait_secs_pwm(1, ramp_pwm);
                    float v = g_ltic_voltage;
                    on_ramp = (v > 0.10f && v < 2.5f);
                    if (on_ramp || (s % 10u) == 0u) {
                        OUT_SERIAL.print("LC: ramp wait "); OUT_SERIAL.print((int)s);
                        OUT_SERIAL.print(" s, V = "); OUT_SERIAL.println(v, 3);
                    }
                }
            }
            if (!on_ramp) {
                OUT_SERIAL.println(no_ref
                    ? "LC: ERROR no GPS fix or no 1PPS to sync the picDIV to — aborting."
                    : "LC: ERROR the phase did not reach the ramp after two arms — check picARM / pulse path; aborting.");
                lc_restore(lc_prev);
                xEventGroupClearBits(xSysEvents, EVT_NEED_LTIC_CAL);
                g_calib_active = false; g_calib_kind = CALIB_NONE; g_calib_remaining = 0;
                return;
            }
            OUT_SERIAL.println("LC: on the ramp — collecting transit.");
        }
#endif
        /* NO picDIV re-arm here — and that is deliberate. The statistics do
         * not need a deterministic bottom start (that was a line-fit
         * requirement); min/max/wraps come from the phase sawing FREELY, and
         * it was sawing healthily during the rate windows above. On air, a
         * re-arm at this point was followed by the phase creeping at
         * ~0.05 ns/s in a 0.47 V band for the whole 300 s collection while
         * TIM2 said 2 ns/s — the detector was NOT seeing the same signal
         * after the re-arm/sync. Removing the re-arm removes the suspect
         * element and keeps the exact conditions under which the rate was
         * measured. */
        wait_secs_pwm(3, ramp_pwm);
    }


    /* =====================================================================
     * RAMP-TRANSIT CALIBRATION (architecture confirmed by oscilloscope
     * captures of the pulse and ramp):
     *
     *   The 74HC74 pair emits a PULSE whose width equals the phase interval
     *   between the GPS-PPS edge and the picDIV-PPS edge. That pulse charges
     *   C13 (1 nF) through D2+R8 (1 kΩ, τ≈1 µs) — the scope shows 0→1.75 V
     *   in ~600 ns. Vphase is read at the ramp PEAK, AT each PPS edge (a
     *   line through a burst taken just after it, extrapolated back to it;
     *   ltic_read_fast in vFreqRelayTask), and right after the read the
     *   firmware discharges the cap through PA1 (GPSDO_LTIC_ACTIVE_RESET),
     *   so each pulse charges it from 0 V. So Vphase is a RAMP
     *   phase interval: it rises with growing phase and SATURATES — it never
     *   wraps, and its usable range is a property of the RC, not of any
     *   clock period. Both earlier models (line fit; fixed-100 ns sawtooth)
     *   were wrong for this hardware.
     *
     *   With the sweep rate measured (constant-PWM windows above), the whole
     *   calibration is one transit:
     *       span   = Vhigh − Vlow            (observed, trimmed)
     *       t10,t90 = first crossings of 10 % / 90 % of the span
     *       range  = rate × (t90 − t10) / 0.8   [ns]
     *       nsv    = range / span
     *       zero   = Vlow + span/2
     * ================================================================== */
    static float    s_v[300];
    static uint16_t s_t[300];
    /* ...and beside each sample the receiver's sawtooth for the same pulse
     * (build 79, see lc_fit_ramp()): s_qok when the pair can be used - the
     * reading is a new one, this pulse's own, and its qErr the receiver's. */
    static float    s_q[300];
    static bool     s_qok[300];
    uint16_t cnt = 0, railed = 0, paired = 0;
    float v_prev = -1.0f, vlow = 3.3f, vhigh = 0.0f;
    int consec_rail = 0;
    bool saturated = false;

    /* The counter over the transit (build 79, see LcRateTrace): a point a
     * second, from TIM2's cumulative count when it matches the last
     * validated pulse. */
    static LcRateTrace rate_trace;
    rate_trace.start(0, 0, false);
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        rate_trace.start(gFreq.fcount64, gFreq.ppscount,
                         gFreqSnap.fcount64 == gFreq.fcount64 &&
                         gFreqSnap.ppscount == gFreq.ppscount);
        xSemaphoreGive(xFreqMutex);
    }
    unsigned ramp_elapsed = 0;
    ltic_reading_t rd;
    ltic_reading_get(&rd);
    uint32_t rd_seq = rd.seq;

    for (uint16_t t = 1; t <= LTIC_CAL_SECS; t++) {
        wait_secs_pwm(1, ramp_pwm);
        ramp_elapsed = t;
        if (rate_trace.consistent) {
            if (xSemaphoreTake(xFreqMutex, 0) == pdTRUE) {
                rate_trace.add(gFreq.fcount64, gFreq.ppscount,
                               gFreqSnap.fcount64 == gFreq.fcount64 &&
                               gFreqSnap.ppscount == gFreq.ppscount);
                xSemaphoreGive(xFreqMutex);
            } else {
                rate_trace.missed++;
            }
        }
        ltic_reading_get(&rd);
        const bool rd_new = (rd.seq != rd_seq);
        rd_seq = rd.seq;
        float v = rd.volts;
        if (v >= 3.28f || v <= 0.02f) {
            railed++;
            /* end-of-transit: sustained rail (either end) after real data */
            if (cnt >= 10 && ++consec_rail >= 8) { saturated = true; break; }
            v_prev = v; continue;
        }
        consec_rail = 0;
        if (v_prev >= 0.0f && fabsf(v - v_prev) <= 0.002f) continue;   /* dedup steps */
        bool stored = false;
        if (cnt < 300) {
            s_v[cnt] = v; s_t[cnt] = t;
            s_q[cnt]   = rd.qerr_ns;
            s_qok[cnt] = rd_new && !rd.kept && rd.qerr_ok;
            if (s_qok[cnt]) paired++;
            cnt++; stored = true;
        }
        if (v < vlow)  vlow  = v;
        if (v > vhigh) vhigh = v;
        v_prev = v;
        /* DIAGNOSTIC: print every sample (1/s) so a full exponential-model fit
         * can be done off-line. Dedup still feeds s_v[], so cnt is the
         * fit-array index; this raw stream catches every second including
         * flat ones the dedup skips. Revert to (t % 30u) after the model is
         * verified. */
        OUT_SERIAL.print("LC: t="); OUT_SERIAL.print((int)t);
        OUT_SERIAL.print("s V="); OUT_SERIAL.print(v, 3);
        OUT_SERIAL.print("V n="); OUT_SERIAL.print((int)cnt);
        /* ...and the pulse's qErr when it pairs, for the same off-line fit */
        if (stored && s_qok[cnt - 1]) { OUT_SERIAL.print(" q="); OUT_SERIAL.print(rd.qerr_ns, 1); }
        OUT_SERIAL.println();
    }
    if (railed > 0) {
        OUT_SERIAL.print("LC: note "); OUT_SERIAL.print((int)railed);
        OUT_SERIAL.println(" railed samples skipped");
    }
    OUT_SERIAL.print("LC: collected "); OUT_SERIAL.print((int)cnt);
    OUT_SERIAL.print(" samples"); OUT_SERIAL.println(saturated ? " (transit complete: top saturation)" : "");

    /* THE RATE THE TRANSIT RAN AT (build 79). The last pulse's count closes
     * the trace; its two ends give a rate, the line through it a better one
     * (lc_select_rate()), and the 100 s figure from before the arm stays when
     * the trace gives neither. */
    {
        uint64_t count1 = 0;
        uint32_t pps1   = 0;
        if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            count1 = gFreq.fcount64;
            pps1   = gFreq.ppscount;
            rate_trace.add(count1, pps1, gFreqSnap.fcount64 == count1 &&
                                         gFreqSnap.ppscount == pps1);
            xSemaphoreGive(xFreqMutex);
        } else {
            rate_trace.reject("the counter could not be read at the end");
        }
        double ends = 0.0, line = 0.0;
        const char *why_ends = lc_validate_endpoint(rate_trace, count1, pps1,
                                                    ramp_elapsed, ends);
        const char *why_line = why_ends ? why_ends
                             : lc_select_rate(rate_trace, (unsigned)(pps1 - rate_trace.pps0),
                                              ends, line);
        const double before = phase_rate;
        if (!why_ends) {
            phase_rate    = why_line ? ends : line;
            rate_measured = true;
            OUT_SERIAL.print("LC: sweep rate "); OUT_SERIAL.print(phase_rate, 3);
            OUT_SERIAL.print(" ns/s over "); OUT_SERIAL.print((int)(pps1 - rate_trace.pps0));
            OUT_SERIAL.print(" s, from the counter: ");
            if (why_line) { OUT_SERIAL.print("its two ends (the line through it: ");
                            OUT_SERIAL.print(why_line); OUT_SERIAL.print(")"); }
            else          { OUT_SERIAL.print("the line through it"); }
            OUT_SERIAL.print("; before the arm "); OUT_SERIAL.print(before, 2);
            OUT_SERIAL.println(" ns/s");
        } else {
            OUT_SERIAL.print("LC: the counter gave no sweep rate (");
            OUT_SERIAL.print(why_ends);
            OUT_SERIAL.print(") - keeping the one from before the arm, ");
            OUT_SERIAL.print(phase_rate, 2); OUT_SERIAL.println(" ns/s");
        }
    }

    if (cnt < LTIC_CAL_MIN_POINTS) {
        OUT_SERIAL.println("LC: ERROR too few points — aborting, params unchanged");
        lc_restore(lc_prev);
        xEventGroupClearBits(xSysEvents, EVT_NEED_LTIC_CAL);
        g_calib_active = false; g_calib_kind = CALIB_NONE; g_calib_remaining = 0;
        return;
    }

    double span = (double)(vhigh - vlow);
    /* Direction of the transit is a BUILD property: depending on which PPS
     * starts and which stops the pulse, a rising OCXO frequency can either
     * widen or SHRINK the interval (seen on air: V fell 0.485→0.378 at a
     * positive rate). Detect the trend and take the 10 %/90 % crossings in
     * that direction — the maths is symmetric. */
    bool falling = false;
    if (cnt >= 4) {
        float head = 0, tail = 0; uint16_t q = cnt / 4;
        for (uint16_t i = 0; i < q; i++)          head += s_v[i];
        for (uint16_t i = cnt - q; i < cnt; i++)  tail += s_v[i];
        falling = (tail < head);
    }
    float v10 = falling ? (vhigh - 0.10f * (float)span) : (vlow + 0.10f * (float)span);
    float v90 = falling ? (vhigh - 0.90f * (float)span) : (vlow + 0.90f * (float)span);
    uint16_t t10 = 0, t90 = 0;
    for (uint16_t i = 0; i < cnt; i++) {
        if (falling) {
            if (!t10 && s_v[i] <= v10) t10 = s_t[i];
            if (!t90 && s_v[i] <= v90) { t90 = s_t[i]; break; }
        } else {
            if (!t10 && s_v[i] >= v10) t10 = s_t[i];
            if (!t90 && s_v[i] >= v90) { t90 = s_t[i]; break; }
        }
    }
    if (falling)
        OUT_SERIAL.println("LC: falling transit (interval shrinks as frequency rises) — check LPOL sign");
    double range_ns = 0.0, nsv = 0.0, zero_off = (double)vlow + 0.5 * span;
    bool transit_ok = (t90 > t10) && (t90 - t10) >= 5;
    if (transit_ok && fabs(phase_rate) > 0.1)
        range_ns = fabs(phase_rate) * (double)(t90 - t10) / 0.8;

    /* --- Option D (universal): anchor at 0.632·Vsat + LOCAL-slope ns/V ----
     * ns/V from the whole-transit average (range/span) drifts ~20 % run to
     * run because the exponential ramp has no single slope and the arm parks
     * the phase at a random height. We instead read ns/V from the LOCAL slope
     * dV/dt in a narrow window around a fixed OPERATING POINT.
     *
     * That operating point is derived from the physics, not hard-coded. The
     * detector is an RC charge ramp, V(φ) = Vsat·(1 − e^(−φ/τ)), so the point
     * φ = τ — where V = Vsat·(1 − 1/e) = 0.632·Vsat — is a universal, per-board
     * anchor: the same fractional height on every exponential detector,
     * whatever its Vsat. (A fixed 1.85 V constant only works on detectors
     * whose Vsat happens to be near 2.93 V, since 0.632·Vsat ≈ 1.85 V there;
     * a detector with Vsat = 2.0 V would anchor at 1.26 V and a fixed 1.85 V
     * would miss its ramp entirely.)
     * We recover Vsat with a 1-D scan: for each candidate Vsat, linearise
     * y = −ln(1 − V/Vsat) against t and pick the Vsat with the lowest
     * regression residual; anchor = 0.632·Vsat. This makes LC fully
     * self-adapting per board with no configuration. Falls back to the ramp
     * midpoint if the fit fails. */
    int anchor_n = 0;
    double fit_vsat = 0.0;            /* the fit's Vsat, for the slope's bound */
    {
        /* The fit is lc_fit_ramp() (LC MATHS above): first as up to build 78,
         * on every sample; then (build 79), when nearly every sample has its
         * qErr and the rate was measured, on those samples twice - as they
         * are, and with the sawtooth taken out of the time axis - and the
         * second is used only if it leaves less scatter about the curve. */
        lc_ramp_fit_t fit = lc_fit_ramp(s_v, s_t, cnt, NULL, NULL, 0.0, vlow, vhigh, span);
        if (!g_qerr_enable) {
            OUT_SERIAL.println("LC: sawtooth correction off (SAW 0) - ramp fitted as read");
        } else if (!rate_measured || fabs(phase_rate) <= 0.1) {
            OUT_SERIAL.println("LC: sweep rate not measured - ramp fitted as read");
        } else if (paired < LTIC_CAL_MIN_POINTS || (unsigned)paired * 10u < (unsigned)cnt * 9u) {
            OUT_SERIAL.print("LC: only "); OUT_SERIAL.print((int)paired);
            OUT_SERIAL.print(" of "); OUT_SERIAL.print((int)cnt);
            OUT_SERIAL.println(" samples have their qErr - ramp fitted as read");
        } else {
            const double rate_signed = falling ? -fabs(phase_rate) : fabs(phase_rate);
            /* Each fit is a Vsat scan, seconds of soft-double log() on a ramp
             * that tops out low, at a priority above the GPS task; build 78
             * ran one. A pause between them lets the tasks below drain their
             * buffers, and with every sample paired the as-read fit above IS
             * the paired one, so it is not run again. */
            vTaskDelay(pdMS_TO_TICKS(50));
            const lc_ramp_fit_t raw = (paired == cnt) ? fit
                                    : lc_fit_ramp(s_v, s_t, cnt, s_qok, NULL, 0.0,
                                                  vlow, vhigh, span);
            if (paired != cnt) vTaskDelay(pdMS_TO_TICKS(50));
            const lc_ramp_fit_t cor = lc_fit_ramp(s_v, s_t, cnt, s_qok, s_q, rate_signed,
                                                  vlow, vhigh, span);
            const double cor_nsv = (cor.dvdt != 0.0) ? fabs(phase_rate) / fabs(cor.dvdt) : 0.0;
            const bool cor_ok = cor.vsat > 0.0 && cor.rms_mv >= 0.0 &&
                                (falling ? cor.dvdt < 0.0 : cor.dvdt > 0.0) &&
                                cor_nsv > 20.0 && cor_nsv < 5000.0;
            if (cor_ok && raw.rms_mv >= 0.0 && cor.rms_mv <= raw.rms_mv) {
                OUT_SERIAL.print("LC: sawtooth taken out of the ramp's time axis - ");
                OUT_SERIAL.print((int)paired); OUT_SERIAL.print(" samples, scatter ");
                OUT_SERIAL.print(raw.rms_mv, 2); OUT_SERIAL.print(" -> ");
                OUT_SERIAL.print(cor.rms_mv, 2); OUT_SERIAL.println(" mV");
                fit = cor;
            } else if (cor_ok) {
                OUT_SERIAL.print("LC: the sawtooth correction left more scatter (");
                OUT_SERIAL.print(raw.rms_mv, 2); OUT_SERIAL.print(" -> ");
                OUT_SERIAL.print(cor.rms_mv, 2); OUT_SERIAL.println(" mV) - ramp fitted as read");
            } else {
                OUT_SERIAL.println("LC: the sawtooth-corrected fit failed - ramp fitted as read");
            }
        }
        anchor_n = fit.anchor_n;
        fit_vsat = fit.vsat;
        if (fit.dvdt != 0.0) {
            nsv      = fabs(phase_rate) / fabs(fit.dvdt);
            zero_off = fit.anchor_v;                       /* anchored (measured) */
        }
        if (fit.vsat > 0.0) {
            OUT_SERIAL.print("LC: Vsat=");   OUT_SERIAL.print(fit.vsat, 3);
            OUT_SERIAL.print("V  anchor=");  OUT_SERIAL.print(fit.anchor_v, 3);
            OUT_SERIAL.print("V (0.632xVsat), scatter ");
            OUT_SERIAL.print(fit.rms_mv, 2); OUT_SERIAL.println(" mV");
        }
    }
    /* THE ANCHOR SLOPE IS BOUNDED BY THE TRANSIT.
     *
     * The two ns/V numbers this routine can produce are not interchangeable.
     * range_ns/span is the AVERAGE dφ/dV over the swept band; nsv above is the
     * LOCAL dφ/dV at the anchor. On the ramp this detector actually is —
     * V = Vsat(1 − e^(−φ/τ)) — dφ/dV = (τ/Vsat)·e^(φ/τ) rises with φ, so which
     * of the two is larger depends on where the transit lies. One that reaches
     * well past the anchor has its average taken above it, and the anchor's
     * slope is SMALLER (0.81 of it on an exponential for the geometry here:
     * Vsat 3.29 V, transit 0.80..3.22 V, averaged over its 10..90 % band as
     * range_ns is). One that ends not far above the anchor has its average
     * taken below it, and the anchor's slope is LARGER. Up to build 78
     * any slope above the average was refused as impossible; build 79 bounds
     * it by what the ramp gives over the band actually swept, lc_slope_limit()
     * in LC MATHS, which says how and is never tighter than the old bound. A
     * slope above THAT is not a slope this ramp can have: the
     * ±LTIC_ANCHOR_WIN_V window caught a disturbed stretch and the fit did not
     * converge.
     *
     * Using such a slope anyway is not harmless: it feeds the SATURATION
     * GUARD in ltic_phase_error_ns(), which sizes the usable band as
     * range_ns/ns_per_volt, so an inflated slope shrinks that band. A
     * fixed physical offset that normally sits inside it can then land
     * outside, reading as railed even though nothing moved, and trigger
     * algorithm 11's phase-capture bridge to re-arm the divider repeatedly
     * until a landing happens to fall back in range. (A right slope above the
     * average narrows it too, by no more than the bound allows: on Dan
     * Wiering's board from ±0.80 to ±0.70 V about the anchor, which on that
     * ramp is still -710..+1440 ns of phase.)
     *
     * So: keep the anchor (the Vsat fit runs over the whole transit and is
     * robust — repeat calibrations of the same detector agree to about
     * 1.2 mV) and replace only the slope, which is the one number fitted
     * from a handful of points. */
    if (nsv > 0.0 && span > 0.05 && range_ns > 0.0) {
        const double avg_nsv = range_ns / (double)span;
        double ratio = 0.0;
        const double lim = lc_slope_limit(avg_nsv, fit_vsat, zero_off, (double)vlow,
                                          span, &ratio);
        if (avg_nsv > 0.0 && nsv > lim) {
            OUT_SERIAL.print("LC: anchor slope ");   OUT_SERIAL.print(nsv, 1);
            OUT_SERIAL.print(" ns/V is above what the ramp gives over this transit (at most ");
            OUT_SERIAL.print(lim, 1);
            OUT_SERIAL.println(") — the local fit did not converge.");
            nsv = avg_nsv;
            anchor_n = 0;              /* report it as the average, not the anchor */
        } else if (avg_nsv > 0.0 && nsv > avg_nsv) {
            OUT_SERIAL.print("LC: anchor slope ");   OUT_SERIAL.print(nsv, 1);
            OUT_SERIAL.print(" ns/V is above the transit's average ");
            OUT_SERIAL.print(avg_nsv, 1);
            OUT_SERIAL.print(", as the ramp gives when the transit ends near the anchor (x");
            OUT_SERIAL.print(ratio, 2);
            OUT_SERIAL.println(") - kept.");
        }
    }
    if (nsv <= 0.0 && span > 0.05) {              /* fallback: whole-ramp avg */
        nsv = range_ns / span;
        OUT_SERIAL.println("LC: (anchor band not crossed — using range/span average)");
    }
    OUT_SERIAL.print("LC: transit "); OUT_SERIAL.print((int)t10);
    OUT_SERIAL.print("s -> "); OUT_SERIAL.print((int)t90);
    OUT_SERIAL.print("s at "); OUT_SERIAL.print(phase_rate, 2); OUT_SERIAL.println(" ns/s");

    g_ltic.ns_per_volt = (float)nsv;
    g_ltic.zero_offset = (float)zero_off;
    g_ltic.range_ns    = (float)range_ns;
    g_ltic.centre_v    = 0.0f;
    ltic_autotune();

    OUT_SERIAL.print("LC: ns_per_volt=");  OUT_SERIAL.print(nsv, 3);
    OUT_SERIAL.print("  zero_offset=");    OUT_SERIAL.print(zero_off, 4);
    OUT_SERIAL.print("V  span=");          OUT_SERIAL.print(span, 3);
    OUT_SERIAL.print("V  range_ns=");      OUT_SERIAL.print(range_ns, 1);
    if (anchor_n >= 5) {
        OUT_SERIAL.print("  (local slope, ");
        OUT_SERIAL.print(anchor_n); OUT_SERIAL.println(" pts @ anchor)");
    } else {
        OUT_SERIAL.println("  (range/span average)");
    }

    lc_restore(lc_prev);
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        gFreq.flush_requested = true;
        xSemaphoreGive(xFreqMutex);
    }
    xEventGroupClearBits(xSysEvents, EVT_NEED_LTIC_CAL);
    g_calib_active = false; g_calib_kind = CALIB_NONE; g_calib_remaining = 0;

    {
        bool span_sane = span > 0.30 && span <= 3.4;   /* ramp: expect ~1.5-3 V */
        bool nsv_sane  = nsv > 20.0 && nsv < 5000.0;
        if (span_sane && transit_ok && nsv_sane && rate_measured) {
            live_store_request_save();
            OUT_SERIAL.println("LC: PASSED — clean ramp transit at a measured rate; auto-saved to flash ring.");
        } else {
            OUT_SERIAL.print("LC: WEAK result — ");
            if (!span_sane)     OUT_SERIAL.print("voltage span too small; ");
            if (!transit_ok)    OUT_SERIAL.print("no clean 10-90% transit; ");
            if (!nsv_sane)      OUT_SERIAL.print("slope implausible; ");
            if (!rate_measured) OUT_SERIAL.print("sweep rate was not measured; ");
            OUT_SERIAL.println("check detector/RC, then re-run LC (not auto-saved).");
        }
    }
}
#endif /* GPSDO_LTIC */

/* ---- OCXO warmup ------------------------------------------------------ */
static void do_warmup(void)
{
    OUT_SERIAL.print("OCXO warming up, "); OUT_SERIAL.print(OCXO_WARMUP_SECS); OUT_SERIAL.println("s");
    g_warmup_active = true;
    /* vTaskDelayUntil (not vTaskDelay) so each tick is a true 1 s apart: the
     * ADC sampling below plus any preemption would otherwise be ADDED to the
     * delay, and the countdown would run slower than the clock — 300 displayed
     * seconds taking noticeably longer than 300 real ones. */
    TickType_t wake = xTaskGetTickCount();
    for (uint16_t i = OCXO_WARMUP_SECS; i > 0; i--) {
        g_warmup_remaining = i;
        /* Keep the analogue readings live while we wait. Warmup runs BEFORE the
         * control task's main loop, which is where Vctl/Vcc/Vdd are normally
         * sampled — so without this the displays showed 0.000 V for the whole
         * warmup (the ADC averages had never been filled). Same pattern as
         * wait_secs_pwm() uses during calibration. */
        vTaskSuspendAll();
        int16_t wu_vctl = movavg_update(&s_avg_vctl,
                              (int16_t)analogRead(PIN_VCTL_ADC));
#ifdef GPSDO_VCC
        int16_t wu_vcc  = movavg_update(&s_avg_vcc,
                              (int16_t)analogRead(PIN_VCC_DIV2));
#endif
#ifdef GPSDO_VDD
        int16_t wu_vdd  = movavg_update(&s_avg_vdd,
                              (int16_t)analogRead(AVREF));
#endif
        xTaskResumeAll();
        if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            gCtrl.avg_vctl_adc = wu_vctl;
#ifdef GPSDO_VCC
            gCtrl.avg_vcc_adc  = wu_vcc;
#endif
#ifdef GPSDO_VDD
            gCtrl.avg_vdd_adc  = wu_vdd;
#endif
            xSemaphoreGive(xCtrlMutex);
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(1000));
        if ((i % 30) == 0) {
            OUT_SERIAL.print(i); OUT_SERIAL.println("s remaining");
        }
    }
    g_warmup_remaining = 0;
    g_warmup_active = false;
    xEventGroupSetBits(xSysEvents, EVT_OCXO_WARM);
    OUT_SERIAL.println("OCXO warmup done");
}

/* ---- Control task ----------------------------------------------------- */
void vControlTask(void *pvParameters)
{
    (void)pvParameters;

    /* ---- Warmup — runs whenever enabled (WU 1, default), even with a
     * valid EEPROM: a cold OCXO after power-on drifts thermally for
     * minutes regardless of stored settings, and the recalled PWM is
     * already applied, so the oven warms at its proper operating point.
     * Operators who restart often can disable with `WU 0` + `ES`. ---- */
    if (g_warmup_enable)
        do_warmup();
    else
        xEventGroupSetBits(xSysEvents, EVT_OCXO_WARM);

    /* ---- Calibration (skip if EEPROM had a stored value) ---- */
    if (!g_persist_valid)
        xEventGroupSetBits(xSysEvents, EVT_NEED_CALIBRATION);

    for (;;)
    {
        /* Calibration requested? */
        /* Test mode (TEST, build 72) runs no calibration: they move the DAC
         * and store what they find. One asked for waits for TEST OFF. */
        if (!g_test_mode && (xEventGroupGetBits(xSysEvents) & EVT_NEED_CALIBRATION))
            do_calibration();

        if (!g_test_mode && (xEventGroupGetBits(xSysEvents) & EVT_NEED_TUNE))
            do_calibrate_tune();

#ifdef GPSDO_LTIC
        if (!g_test_mode && (xEventGroupGetBits(xSysEvents) & EVT_NEED_LTIC_CAL))
            do_ltic_calibrate();
#endif

        /* ---- picDIV arm sequence ----------------------------------------
         *
         * Per picDIV spec (PD11/PD13/PD17): holding Arm (pin 4) LOW for
         * >1 s stops the divider; it then synchronizes its output to the
         * next rising edge of Sync (pin 5), which is wired to GPS 1PPS.
         *
         * Critical conditions checked here:
         *  1. A GPS reference must be present - a fix AND a pulse in the
         *     last 1.5 s (build 68; the fix alone before): with no 1PPS on
         *     Sync the divider stays stopped forever (dead output), and a
         *     valid position does not prove a pulse (see REF_PPS_FRESH_MS).
         *     Arming is deferred until both are back (event bit stays set).
         *  2. A dedicated bool flag (not the timestamp) tracks the Arm pulse,
         *     avoiding a stuck-LOW edge case at millis() wrap.
         *  3. Arm LOW duration: PICDIV_ARM_MS (1001 ms) checked on a
         *     200 ms loop → actual LOW time 1.0–1.2 s, per spec.
         *
         * NOTE on long-term sync: the picDIV output is phase-coherent
         * with the OCXO, not with GPS.  FLL algorithms (0,3,6) bound only
         * frequency — phase performs a random walk and the picDIV 1PPS
         * slowly drifts from GPS 1PPS.  Use a PLL algorithm (4,5,7) to
         * bound phase, or re-arm (AP) when drift accumulates.
         * ---------------------------------------------------------------- */
#ifdef GPSDO_PICDIV
        if (xEventGroupGetBits(xSysEvents) & EVT_ARM_PICDIV) {
            bool fix_ok = false;
            if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                fix_ok = gGps.pos_valid;
                xSemaphoreGive(xGpsMutex);
            }
            fix_ok = fix_ok && ref_pps_within(REF_PPS_FRESH_MS);
            if (fix_ok && !s_arm_active) {
                digitalWrite(PIN_PICDIV_ARM, LOW);
                s_arm_active     = true;
                s_arm_started_ms = millis();
                xEventGroupClearBits(xSysEvents, EVT_ARM_PICDIV);
                OUT_SERIAL.println("picDIV: armed (output stopped, waiting for 1PPS sync)");
            } else if (!fix_ok && !s_arm_wait_warned) {
                s_arm_wait_warned = true;   /* warn once, keep event bit set */
                OUT_SERIAL.println("picDIV: no GPS fix or no 1PPS - arming deferred until both are back");
            }
        }
        if (s_arm_active && (millis() - s_arm_started_ms) > PICDIV_ARM_MS) {
            digitalWrite(PIN_PICDIV_ARM, HIGH);
            s_arm_active      = false;
            s_arm_wait_warned = false;
            OUT_SERIAL.println("picDIV: arm released - output syncs on next 1PPS edge");
        }
#else
        /* No picDIV support compiled in — just clear the request */
        if (xEventGroupGetBits(xSysEvents) & EVT_ARM_PICDIV)
            xEventGroupClearBits(xSysEvents, EVT_ARM_PICDIV);
#endif

        /* ---- ADC readings ---- */
        {
            /* SCHEDULER SUSPENDED FOR THE CONVERSIONS. These share ADC1 with
             * the LTIC phase read on PA1, and the core's analogRead()
             * reconfigures the channel on a shared handle without any
             * interlock - see the note in ltic_read_fast(). Preempting
             * that read corrupts a phase measurement; being preempted here
             * corrupts this average, visibly: 1.800 V -> 1.620 V, exactly
             * 0.9x, which is one conversion returning zero into a 10-deep
             * moving average, seven times in one capture.
             *
             * Three conversions are ~165 µs (one analogRead() is ~55 µs) with
             * interrupts still enabled. The phase read cannot wait - it takes
             * the converter through its registers at the PPS edge itself - so
             * this side is the one that becomes atomic: it is never inside a
             * conversion when that task runs. */
            vTaskSuspendAll();
            int16_t raw;
            raw = (int16_t)analogRead(PIN_VCTL_ADC);
            int16_t avg_vctl = movavg_update(&s_avg_vctl, raw);
#ifdef GPSDO_VCC
            raw = (int16_t)analogRead(PIN_VCC_DIV2);
            int16_t avg_vcc = movavg_update(&s_avg_vcc, raw);
#else
            int16_t avg_vcc = 0;
#endif
#ifdef GPSDO_VDD
            raw = (int16_t)analogRead(AVREF);
            int16_t avg_vdd = movavg_update(&s_avg_vdd, raw);
#else
            int16_t avg_vdd = 0;
#endif
            xTaskResumeAll();
            if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                gCtrl.avg_vctl_adc = avg_vctl;
                gCtrl.avg_vcc_adc  = avg_vcc;
                gCtrl.avg_vdd_adc  = avg_vdd;
                xSemaphoreGive(xCtrlMutex);
            }
        }

        /* ---- Auto-holdover: engage on reference loss, disengage on recovery ----
         * Rules (evaluated every 200 ms loop tick). The reference is a fix AND
         * a pulse (REF_PPS_FRESH_MS above):
         *   Fix lost, or no pulse for REF_PPS_LOST_MS
         *             → holdover_mode=true,  holdover_auto=true   (engage)
         *   Fix back with an UNBROKEN run of pulses for REF_RECOVER_MS
         *             → holdover_mode=false, holdover_auto=false  (disengage)
         *               (only if holdover was set automatically; manual HO untouched)
         * The very first reference after boot is taken at once; only leaving
         * an automatic holdover waits for the run (build 68, after Zsolt
         * Zsiros's fork). "Unbroken": no gap between pulses longer than
         * REF_PPS_FRESH_MS, the fix present at each of them - so a pulse or
         * two from an antenna that is coming and going does not end the
         * holdover, and neither does a position without a pulse.
         *
         * Since a lost reference now costs a 10 s run to undo, a busy lock
         * must not look like one (build 68): a missed take of xGpsMutex keeps
         * the fix as last read, a tick that cannot read the holdover flags
         * changes nothing, and a change of the flags is reported - and the
         * state moved on - only once it has actually been made, so a busy
         * xCtrlMutex is simply tried again on the next tick. And a manual
         * holdover (MH) stays manual through a loss of the reference: it is
         * the operator's to end, not the recovery's (up to build 67 the loss
         * turned it into an automatic one, which the fix's return then
         * ended). */
        {
            static bool     prev_ref  = false;  /* the reference, last tick            */
            static bool     last_fix  = false;  /* the fix as last read                */
            static uint32_t rec_start = 0u;     /* first pulse of the returning run    */
            static uint32_t rec_last  = 0u;     /* its latest pulse; 0 = no run        */
            static bool     ho_gi     = false;  /* engaged by a GI fault alone         */
            static bool     ho_gr     = false;  /* engaged by a receiver restart (GR)  */
            if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                last_fix = gGps.pos_valid;
                xSemaphoreGive(xGpsMutex);
            }
            bool cur_fix = last_fix;
            uint32_t now_ms = millis();
            uint32_t pps_ms = gUpPpsMs;
            bool pps_ok = pps_ms != 0u && (uint32_t)(now_ms - pps_ms) < REF_PPS_LOST_MS;
            /* A GNSS integrity fault the operator chose with GI (build 72,
             * gpsdo_gnss.cpp) is a lost reference too: an open antenna, a
             * critical jammer or a spoofer can leave the fix and the pulse
             * looking perfectly healthy. It ends the way a loss does - a
             * returning run of 10 s, here without the fault in it. */
            const uint8_t gi = gnss_integrity_fault();
            /* So is a restart of the receiver (GR, build 72), from the ask
             * until it has been set up again: the pulse stops, and the first
             * ones back come from a receiver still starting. The holdover
             * ends as after a loss, on a returning run of 10 s that begins
             * once the restart is over. */
            const bool gr = gnss_restart_busy();
            bool ref_ok = cur_fix && pps_ok && gi == 0u && !gr;
            /* What the TFT says an automatic holdover is for (build 74): read
             * by it only while one is on, so set on every tick. */
            g_hold_why = gr ? HOLD_WHY_GR : gi != 0u ? HOLD_WHY_GI : !cur_fix ? HOLD_WHY_FIX
                       : !pps_ok ? HOLD_WHY_PPS : HOLD_WHY_BACK;
            bool have_flags = false, hold = false, auto_ho = false;
            if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                hold    = gCtrl.holdover_mode;
                auto_ho = gCtrl.holdover_auto;
                xSemaphoreGive(xCtrlMutex);
                have_flags = true;
            }
            if (!have_flags) {
                /* nothing this tick */
            } else if (!auto_ho) {
                rec_start = 0u; rec_last = 0u;
                if (prev_ref && !ref_ok) {
                    /* Reference just lost */
                    if (hold) {
                        OUT_SERIAL.println(!cur_fix ? "GPS fix lost — manual holdover kept"
                                         : !pps_ok  ? "GPS 1PPS lost — manual holdover kept"
                                         : gr       ? "GNSS receiver restart — manual holdover kept"
                                                    : "GNSS integrity fault — manual holdover kept");
                        prev_ref = false;
                    } else if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                        gCtrl.holdover_mode = true;
                        gCtrl.holdover_auto = true;
                        xSemaphoreGive(xCtrlMutex);
                        OUT_SERIAL.println(!cur_fix ? "GPS fix lost — auto-holdover engaged"
                                         : !pps_ok  ? "GPS 1PPS lost — auto-holdover engaged"
                                         : gr       ? "GNSS receiver restart — auto-holdover engaged"
                                                    : "GNSS integrity fault — auto-holdover engaged");
                        ho_gr = cur_fix && pps_ok && gr;
                        ho_gi = cur_fix && pps_ok && !gr;
                        prev_ref = false;
                    }
                } else if (!prev_ref && ref_ok) {
                    /* The first reference after boot, or one back during a
                     * manual holdover or after the operator's MD: nothing to
                     * disengage. */
                    OUT_SERIAL.println("GPS fix acquired");
                    prev_ref = true;
                }
            } else {
                /* Automatic holdover: count the returning run, pulse by pulse. */
                if (!cur_fix || !pps_ok) { ho_gi = false; ho_gr = false; }  /* more than the fault went */
                if (cur_fix && gi == 0u && !gr && pps_ms != 0u && pps_ms != rec_last) {
                    if (rec_last == 0u || (uint32_t)(pps_ms - rec_last) > REF_PPS_FRESH_MS)
                        rec_start = pps_ms;           /* a new run begins */
                    rec_last = pps_ms;
                }
                if (rec_last != 0u &&
                    (!cur_fix || gi != 0u || gr || (uint32_t)(now_ms - rec_last) > REF_PPS_FRESH_MS)) {
                    rec_start = 0u; rec_last = 0u;    /* the run broke */
                }
                if (rec_last != 0u && (uint32_t)(rec_last - rec_start) >= REF_RECOVER_MS) {
                    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                        if (gCtrl.holdover_auto) {
                            gCtrl.holdover_mode = false;
                            gCtrl.holdover_auto = false;
                        }
                        xSemaphoreGive(xCtrlMutex);
                        OUT_SERIAL.println(ho_gi ? "GNSS integrity fault gone — auto-holdover disengaged"
                                         : ho_gr ? "GNSS receiver back after the restart — auto-holdover disengaged"
                                                 : "GPS fix recovered — auto-holdover disengaged");
                        ho_gi = false; ho_gr = false;
                        prev_ref  = true;
                        rec_start = 0u; rec_last = 0u;
                    }                                 /* busy: next tick, same run */
                } else {
                    prev_ref = false;
                }
            }

            /* ---- Timezone: recompute the UTC→local offset.
             * Cheap (5 Hz, pure arithmetic) and re-run every pass so a DST
             * transition takes effect on its own, without a reboot. All
             * three modes land here; only AUTO_EU actually looks at the
             * position, but resolving centrally means g_time_offset_min has
             * exactly one writer. Manual mode needs no fix — the user gave
             * us the number. */
            if (cur_fix || g_tz_mode == TZ_MODE_MANUAL) {
                float lat = 0, lon = 0;
                uint8_t  gd = 0, gmo = 0, gh = 0, gmi = 0; uint16_t gy = 0;
                bool tvalid = (g_tz_mode == TZ_MODE_MANUAL);
                if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                    lat = gGps.lat;  lon = gGps.lon;
                    gd  = gGps.day;  gmo = gGps.month;
                    gy  = gGps.year; gh  = gGps.hours; gmi = gGps.mins;
                    tvalid = tvalid || gGps.valid;
                    xSemaphoreGive(xGpsMutex);
                }
                if (tvalid)
                    g_time_offset_min = tz_resolve(lat, lon, gd, gmo, gy, gh, gmi);
            }
        }

        /* ---- span jumper (PB14) ----
         * Before the loop step, on this task, so a move is remapped between two
         * corrections and never under one. Polled whether or not the loop is
         * running this second: a move in holdover still has to keep the voltage
         * on the EFC pin where it was. */
        /* Not in test mode (TEST, build 72): a jumper moved meanwhile is taken
         * up at TEST OFF, from the code put back then. */
        if (!g_test_mode) span_poll();

        /* ---- Frequency averaging ---- */
        {
            bool adjust = false;
            uint32_t pps = 0;
            uint8_t  algo = 0;
            uint16_t old_pwm = 0;
            bool holdover = false;
            bool test = false;         /* TEST: the loop off (build 72) */
            bool have_ctrl = false;

            /* THE CONTROL STATE FIRST, AND NO STEP WITHOUT IT (build 72). It
             * used to be read after the step was claimed, and a pass that
             * could not take the mutex went on with the initial values above:
             * code 0, algorithm 0, no holdover. That is a change of algorithm
             * to adjustVctlPWM() - a restart of the loop that was running -
             * and on one second in 429 a code computed from zero. Now such a
             * pass leaves must_adjust set, and the step is taken 200 ms
             * later. */
            if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                algo     = gCtrl.active_algo;
                old_pwm  = gCtrl.pwm_output;
                holdover = gCtrl.holdover_mode;
                /* With the code, under the same lock, as TEST sets and clears
                 * it: a step can then never start from a code TEST OFF has
                 * just put back. */
                test     = g_test_mode;
                xSemaphoreGive(xCtrlMutex);
                have_ctrl = true;
            }
            if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
                gpsdo_calc_averages(&gFreq);
                /* Not while a flush waits for its pulse (build 72): the
                 * averages are about to go - after TEST OFF they hold the
                 * test's codes, after a calibration or a span move codes
                 * that are no longer on the pin. */
                adjust = have_ctrl && gFreq.must_adjust && gFreq.full100 &&
                         !gFreq.flush_requested;
                pps    = gFreq.ppscount;
                if (adjust) gFreq.must_adjust = false;
                xSemaphoreGive(xFreqMutex);
            }

            /* Do NOT run the discipline loop while an LTIC/OCXO calibration
             * is sweeping PWM: LC drives its own known offset and measures
             * the phase response, so a simultaneous loop correction fights
             * the sweep and corrupts the slope/range (seen on air: running LC
             * under LA 10 gave rate ±1 ns/s and absurd range 1502/3518 ns).
             * g_calib_active is set for the whole LC/CT sequence. */
            if (adjust && !holdover && !test && !g_calib_active) {
                uint16_t new_pwm = adjustVctlPWM(old_pwm, pps, algo);
                if (g_test_mode) {
                    /* TEST ON came in while this step waited for the
                     * frequency data (build 72). The CLI runs below this task,
                     * so only a wait lets it in, and none comes between here
                     * and the DAC: the code TEST keeps is the loop's last.
                     * The step is dropped, and the trend it wrote goes back
                     * to TEST. */
                    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                        strncpy(gCtrl.trendstr, "TEST", sizeof(gCtrl.trendstr));
                        gCtrl.trendstr[sizeof(gCtrl.trendstr) - 1] = '\0';
                        xSemaphoreGive(xCtrlMutex);
                    }
                } else if (g_vctl_fine_valid && gpsdo_dac_fine_available()) {
                    /* FINE PATH. The algorithm computed a target below one
                     * 16-bit step, so write it whole rather than rounding it
                     * away. This is the only call site of the 21 that does —
                     * the sweeps, ramps, holdover steps and SP all state
                     * whole-LSB intents and go on using write16(). (The
                     * holdover model's writes, build 72, are the other one.)
                     *
                     * gCtrl.pwm_output is still the ROUNDED view, because it is
                     * what the displays, the telemetry line and the flash ring
                     * read. It is updated only when that view actually moves;
                     * a correction that changes nothing but the fraction still
                     * reaches the pin, it just does not make the display
                     * flicker between two codes for no reason. */
                    gpsdo_dac_write16f(g_vctl_fine);
                    uint16_t shown = gpsdo_dac_last16();
                    if (shown != old_pwm) {
                        if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                            gCtrl.pwm_output = shown;
                            xSemaphoreGive(xCtrlMutex);
                        }
                    }
                } else if (new_pwm != old_pwm) {
                    gpsdo_dac_write16(new_pwm);
                    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                        gCtrl.pwm_output = new_pwm;
                        /* trendstr is updated inside adjustVctlPWM via extern */
                        xSemaphoreGive(xCtrlMutex);
                    }
                }
                /* Where the loop found the code and where it has put it, for
                 * the rail-to-rail watch (build 65): here and not in the DAC
                 * layer that SP, CT and LC write through too, and with the
                 * code the step started from, so a code something else put
                 * there between two steps starts the watch afresh instead of
                 * counting as the loop's. See health_watch_loop(). */
                health_watch_loop(old_pwm, gpsdo_dac_last16(), algo);
            } else if (holdover && !test && algo == 9 && !g_calib_active) {
                /* Thermally compensated holdover (algo 9): steer PWM from
                 * the learned tempco. Runs on this 5 Hz path because with
                 * the antenna gone there is no PPS to gate on; the function
                 * itself rate-limits to ~1 Hz and no-ops until a tempco has
                 * been learned. */
                int16_t dp = nn_thermal_holdover_step();
                if (dp != 0 && !g_test_mode) {         /* TEST ON meanwhile: as above */
                    int32_t np = (int32_t)old_pwm + dp;
                    if (np < 0) np = 0; if (np > 65535) np = 65535;
                    gpsdo_dac_write16((uint16_t)np);
                    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                        gCtrl.pwm_output = (uint16_t)np;
                        xSemaphoreGive(xCtrlMutex);
                    }
                }
            }
        }

        /* ---- the holdover model (build 72) ----
         * After the loop step, so that a block samples the code this pass left
         * on the pin, and on this task, because in a holdover it is the model
         * that writes the DAC. See gpsdo_holdmodel.cpp. */
        hm_tick();

        vTaskDelay(pdMS_TO_TICKS(200));   /* re-check at 5 Hz */

        /* persist learned/calibration data to the flash ring with hysteresis
         * (no-op when the ring is disabled or nothing has changed enough) */
        if (!g_test_mode)                      /* TEST: nothing stored (build 72) */
            live_store_tick((uint32_t)millis());
    }
}
