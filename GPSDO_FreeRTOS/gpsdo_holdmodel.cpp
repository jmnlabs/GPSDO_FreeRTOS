/* ======================================================================
 * gpsdo_holdmodel.cpp — holdover steered by a learned model (build 72)
 *
 * Part of GPSDO v1.10.73rt
 *
 * See gpsdo_holdmodel.h for what it does and gpsdo_holdmodel_core.h for the
 * model. This file is the plumbing: blocks of 60 s from the control task, the
 * sensors, the gain from CT, the holdover itself, and the report.
 *
 * WHAT A BLOCK IS LEARNED FROM. Each control-task pass (200 ms) samples the
 * code on the pin, the BMP280's pressure and the chosen second input. A block
 * is learned only if every pass in it found algorithm 10-13 locked, no
 * holdover, no calibration and nothing being steered - that is, the code in
 * it is the loop's own answer to the oscillator. The inputs follow their
 * sensors whatever the loop is doing, so a holdover keeps them current.
 * ====================================================================== */
#include "gpsdo_config.h"
#include "gpsdo_holdmodel.h"
#include "gpsdo_holdmodel_core.h"
#include "gpsdo_state.h"
#include "gpsdo_dac.h"
#include "gpsdo_health.h"
#include "gpsdo_algorithms.h"
#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

uint8_t  g_hm_mode    = HM_MODE_AUTO;
uint8_t  g_hm_xsrc    = HM_X_BMP;
bool     g_hm_use_p   = true;
bool     g_hm_use_age = true;
uint16_t g_hm_tau_min = 120u;
uint16_t g_hm_mem_h   = 48u;

const char *hm_xsrc_name(uint8_t src)
{
    switch (src) {
        case HM_X_BMP:  return "BMP";
        case HM_X_AHT:  return "AHT";
        case HM_X_INA:  return "INA";
        case HM_X_LM75: return "LM75";
        default:        return "OFF";
    }
}

static volatile bool        s_reset_req = true;    /* first pass initialises */
static const char *volatile s_reset_why = 0;

void hm_request_reset(const char *why)
{
    s_reset_why = why;
    s_reset_req = true;
}

#ifdef GPSDO_LTIC

/* x.xxe-NN with the sign and the exponent's sign, by hand: this firmware does
 * not print floats through printf (gpsdo_cli.cpp, cli_frac_exp). */
static void fmt_sci(char *out, size_t n, double v)
{
    if (!isfinite(v) || v == 0.0) { snprintf(out, n, "0"); return; }
    const char sg = v < 0.0 ? '-' : '+';
    double a = fabs(v);
    int e = 0;
    while (a < 1.0)   { a *= 10.0; e--; }
    while (a >= 10.0) { a /= 10.0; e++; }
    char m[12];
    dtostrf(a, 1, 2, m);
    snprintf(out, n, "%c%se%d", sg, m, e);
}

static void fmt_fix(char *out, int dec, double v)
{
    dtostrf(v, 1, dec, out);
}

/* The second input's unit: the oven's current in mA, any of the thermometers
 * in degrees C. */
static const char *x_unit(void)
{
    return (g_hm_xsrc == HM_X_INA) ? "mA" : "C";
}

static hm_core_t s_m;

/* monotonic seconds: millis() wraps every 49.7 days, the model must not */
static bool     s_t_init = false;
static uint32_t s_t_last = 0;
static uint64_t s_ms64   = 0;

/* the block being collected */
static double   s_blk_t0 = 0.0;
static double   s_ysum = 0.0, s_psum = 0.0, s_xsum = 0.0;
static uint16_t s_yn = 0, s_pn = 0, s_xn = 0;
static bool     s_blk_learn = true;
static bool     s_blk_open  = false;

/* the holdover */
static bool     s_hold_prev = false;
static bool     s_steer     = false;
static double   s_hold_t0   = 0.0;
static double   s_y_entry   = 0.0;   /* the code the loop's own state stands for */
static double   s_written   = 0.0;   /* what the model last put on the pin       */
static double   s_moved     = 0.0;   /* the model's move, handed to the loop     */
static double   s_next_note = 0.0;   /* the hourly line in a holdover            */

/* AFTER A HOLDOVER THE CODE IS NOT YET THE LOOP'S ANSWER. For up to 100 s the
 * loop does not run at all (a lost fix flushes the frequency average) and the
 * DAC sits where the holdover left it; then the loop pulls the time error
 * back with a deliberate frequency offset. Neither is the oscillator's need,
 * so nothing is learned for half an hour after a holdover ends. */
#define HM_SETTLE_S  1800.0
static double   s_settle_until = 0.0;
static bool     s_test_prev    = false;     /* TEST was on at the last tick (build 72) */

/* A SENSOR THAT FAILS TO A CONSTANT, OR A STEP NO WEATHER MAKES. A minute's
 * mean that differs from the one before by more than this is not used (the
 * input's lag keeps its value for that minute), and in a steered holdover it
 * stops the steering: steering from an input that cannot be believed is
 * worse than a frozen DAC. */
#define HM_JUMP_P   2.0      /* hPa in a minute */
#define HM_JUMP_T   2.0      /* degrees in a minute */
#define HM_JUMP_I  20.0      /* mA in a minute (the oven's current) */
/* Dan Wiering's 95 h (build 71) never came near: at most 0.18 hPa, 0.29 C
 * and 0.92 mA from one minute to the next. */
static double   s_lastp = 0.0, s_lastx = 0.0;
static bool     s_lastp_ok = false, s_lastx_ok = false;

/* The CT gain this build was compiled with - what g_pid[7].Kp holds until CT
 * has run (or after CR): no measurement, so no gain. Read when this file's
 * statics are initialised, before setup() recalls any settings; g_pid is
 * constant-initialised, so it already holds the compiled value then. */
static const double s_kp7_compiled = g_pid[7].Kp;

static double gain_per_lsb(void)
{
    /* CT stores 0.40/K as g_pid[7].Kp (see ltic_autotune()), K in Hz per LSB:
     * one LSB is K/10 MHz of fractional frequency. */
    const double kp = g_pid[7].Kp;
    if (!(kp > 100.0) || kp == s_kp7_compiled) return 0.0;
    const double lsb_per_hz = kp / 0.40;
    return 1.0 / (lsb_per_hz * (double)BASE_FREQ);
}

/* The BMP280's own pressure, without PO's offset: PO is set to make the
 * display read sea level, and a change to it is not weather. */
extern float g_pressure_offset;              /* Pa, gpsdo_control.cpp */

static bool read_p(double *p)
{
    if (!sensors_present(SENS_BMP)) return false;
    const double v = (double)g_bmp_pres - (double)g_pressure_offset / 100.0;
    if (!(v > 300.0 && v < 1100.0)) return false;
    *p = v;
    return true;
}

static bool read_x(double *x)
{
    double v;
    switch (g_hm_xsrc) {
        case HM_X_BMP:
            if (!sensors_present(SENS_BMP)) return false;
            v = (double)g_bmp_temp; if (!(v > -40.0 && v < 85.0)) return false; break;
        case HM_X_AHT:
            if (!sensors_present(SENS_AHT)) return false;
            v = (double)g_aht_temp; if (!(v > -40.0 && v < 85.0)) return false; break;
        case HM_X_INA:
            if (!sensors_present(SENS_INA)) return false;
            v = (double)g_ina_curr; if (!(v > 0.5 && v < 5000.0)) return false; break;
        case HM_X_LM75:
            if (!sensors_present(SENS_LM75)) return false;
            v = (double)g_lm75_temp; if (!(v > -55.0 && v < 125.0)) return false; break;
        default:
            return false;
    }
    *x = v;
    return true;
}

static void reinit(void)
{
    uint8_t use = 0;
    if (g_hm_use_age)            use |= HM_R_AGE;
    if (g_hm_use_p)              use |= HM_R_P;
    if (g_hm_xsrc != HM_X_NONE)  use |= HM_R_X;
    /* Floors under which an input has not moved enough to fit: 0.3 hPa,
     * 0.2 degrees, 1 mA (standard deviations over the model's memory). */
    const double varx = (g_hm_xsrc == HM_X_INA) ? 1.0 : 0.04;
    hm_core_init(&s_m, 60.0 * (double)g_hm_tau_min, 3600.0 * (double)g_hm_mem_h,
                 use, 0.09, varx);
    s_m.g = gain_per_lsb();
    s_blk_open = false;
    s_lastp_ok = s_lastx_ok = false;           /* the second input may be another one now */
}

/* NOT INLINED, the functions that print: each holds a line buffer of a
 * couple of hundred bytes, and folded into hm_tick() those would sit on the
 * control task's stack underneath hm_core_block() every minute. Apart, the
 * deepest paths are hm_tick() + hm_core_block() + make_pred() every minute,
 * and hm_tick() + hold_enter() + snprintf() once a holdover (see the
 * CHANGELOG for the measured frames). */

/* The lines this file prints, from the control task. Held back around the PPS
 * edge the way the CLI's are (ltic_quiet_now()), for at most 300 ms: in an MH
 * holdover the detector is still reading, and its log is what the holdover
 * test is judged by. */
static void say(const char *s)
{
    for (int i = 0; i < 300 && ltic_quiet_now(); i++) vTaskDelay(pdMS_TO_TICKS(1));
    OUT_SERIAL.println(s);
}

static void fmt_hms(char *out, size_t n, double s)
{
    const unsigned long t = (unsigned long)(s > 0.0 ? s : 0.0);
    snprintf(out, n, "%luh%02lum", t / 3600ul, (t / 60ul) % 60ul);
}

/* "+-0.20 us" from an rms in LSB*s, or "?" when the model cannot say. */
static void fmt_te(char *out, size_t n, double lsb_s)
{
    if (lsb_s < 0.0) { snprintf(out, n, "?"); return; }
    if (s_m.g > 0.0) {
        char v[16]; fmt_fix(v, 2, lsb_s * s_m.g * 1e6);
        snprintf(out, n, "+-%s us", v);
    } else {
        char v[16]; fmt_fix(v, 1, lsb_s / 3600.0);
        snprintf(out, n, "+-%s LSB*h (no CT)", v);
    }
}

/* EVERY MOVE IS HANDED TO THE LOOP AS IT IS MADE, not when the holdover ends.
 * The control task runs the loop's step before hm_tick(), so the pass that
 * ends a holdover steps the loop first: a move handed over at the end would
 * come one step late, and algorithms 10 and 11 would put back the code from
 * before the holdover in that step. Nothing consumes the hand-over while the
 * holdover lasts (the loop does not run), so it adds up to the whole move. */
static void put_pin(double v)
{
    const double before = s_written;
    gpsdo_dac_write16f(v);
    s_written = gpsdo_dac_last16f();
    algo_holdover_rebase(s_written - before);
    const uint16_t shown = gpsdo_dac_last16();
    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        gCtrl.pwm_output = shown;
        xSemaphoreGive(xCtrlMutex);
    }
}

__attribute__((noinline)) static void stop_steering(const char *why)
{
    if (!s_steer) return;
    s_steer = false;
    hm_core_hold_end(&s_m);
    char l[160], d[16];
    fmt_fix(d, 2, s_moved);
    snprintf(l, sizeof(l), "Holdover model: steering stopped (%s); the DAC stays where it is "
             "(model move %s LSB)", why, d);
    say(l);
}

/* Apart from hm_tick() for the same reason as the four printers below. */
__attribute__((noinline)) static void stop_steering_jump(bool pressure, double jd)
{
    char w[64], d[16];
    fmt_fix(d, 2, jd);
    snprintf(w, sizeof(w), "the %s input jumped %s %s in a minute",
             pressure ? "pressure" : hm_xsrc_name(g_hm_xsrc), d,
             pressure ? "hPa" : x_unit());
    stop_steering(w);
}

/* Into the caller's buffer (>= 32 bytes): the control task and the CLI both
 * use it, and a shared static would be one task's words in the other's line. */
static const char *terms_text(char *b, uint8_t act)
{
    b[0] = '\0';
    if (act & HM_R_AGE) strcat(b, "ageing");
    if (act & HM_R_P)  { if (b[0]) strcat(b, ", "); strcat(b, "pressure"); }
    if (act & HM_R_X)  { if (b[0]) strcat(b, ", "); strcat(b, hm_xsrc_name(g_hm_xsrc)); }
    if (!b[0]) strcat(b, "offset only");
    return b;
}

__attribute__((noinline)) static void hold_enter(double t, uint8_t algo)
{
    s_hold_t0   = t;
    s_y_entry   = gpsdo_dac_last16f();
    s_written   = s_y_entry;             /* put_pin() hands over from here */
    s_moved     = 0.0;
    s_next_note = t + 3600.0;
    char l[200], a[24], b[24], c[24], d[24], tt[32];
    const char *why = 0;
    if (!(algo >= 10u && algo <= 13u))           why = "the loop is not 10-13";
    else if (g_hm_mode == HM_MODE_OFF)          why = "HM 0";
    else if (g_calib_active)                    why = "calibration running";
    else if (g_test_mode)                       why = "test mode";
    else if (!hm_core_trained(&s_m))            why = "still learning";
    else if (g_hm_mode == HM_MODE_AUTO && !hm_core_validated(&s_m))
        why = "its virtual holdovers have not yet beaten a frozen DAC";
    if (!why && hm_core_hold_begin(&s_m, t, s_y_entry)) {
        s_steer = true;
        put_pin(hm_core_hold_target(&s_m, t));
        s_moved = s_written - s_y_entry;
        fmt_te(a, sizeof(a), hm_core_te_rms(&s_m, 2.0 * 3600.0, true));
        fmt_te(b, sizeof(b), hm_core_te_rms(&s_m, 24.0 * 3600.0, true));
        fmt_te(c, sizeof(c), hm_core_te_rms(&s_m, 24.0 * 3600.0, false));
        fmt_fix(d, 1, s_m.nlearn / 60.0);
        snprintf(l, sizeof(l), "Holdover: the model steers the DAC (%s; learned %s h). "
                 "Expected time error %s at 2 h, %s at 24 h (frozen DAC: %s)",
                 terms_text(tt, s_m.act), d, a, b, c);
        say(l);
    } else {
        if (why && !strcmp(why, "still learning")) {
            fmt_fix(d, 1, s_m.nlearn / 60.0);
            snprintf(l, sizeof(l), "Holdover: DAC held where the loop left it "
                     "(model still learning: %s h of 24)", d);
        } else {
            /* In test mode the code is where the operator left it. */
            snprintf(l, sizeof(l), "Holdover: DAC held where %s (model: %s)",
                     (why && !strcmp(why, "test mode")) ? "it is" : "the loop left it",
                     why ? why : "not solved");
        }
        say(l);
        const double f2 = hm_core_te_rms(&s_m, 2.0 * 3600.0, false);
        if (f2 >= 0.0) {
            fmt_te(a, sizeof(a), f2);
            fmt_te(b, sizeof(b), hm_core_te_rms(&s_m, 24.0 * 3600.0, false));
            snprintf(l, sizeof(l), "  expected time error of a frozen DAC on this board: "
                     "%s at 2 h, %s at 24 h", a, b);
            say(l);
        }
    }
}

__attribute__((noinline)) static void hold_exit(double t)
{
    char l[140], h[16], d[16];
    fmt_hms(h, sizeof(h), t - s_hold_t0);
    if (s_steer || s_moved != 0.0) {
        /* The loop's state still stands for the code at the start of the
         * holdover; it has been told of every move as it was made (put_pin()),
         * so it takes over from where the model left the code. */
        fmt_fix(d, 2, s_moved);
        snprintf(l, sizeof(l), "Holdover over after %s: the model moved the DAC %s LSB; "
                 "the loop takes over from there", h, d);
        say(l);
    }
    s_steer = false;
    s_moved = 0.0;
    s_settle_until = t + HM_SETTLE_S;
    hm_core_hold_end(&s_m);
}

__attribute__((noinline)) static void hold_note(double t)
{
    char l[140], h[16], a[24], d[16];
    fmt_hms(h, sizeof(h), t - s_hold_t0);
    fmt_te(a, sizeof(a), hm_core_te_rms(&s_m, t - s_hold_t0, s_steer));
    if (s_steer) {
        fmt_fix(d, 2, s_moved);
        snprintf(l, sizeof(l), "Holdover %s: the model has moved the DAC %s LSB; "
                 "expected time error %s", h, d, a);
    } else {
        snprintf(l, sizeof(l), "Holdover %s (DAC held): expected time error %s", h, a);
    }
    say(l);
}

void hm_tick(void)
{
    const uint32_t now = millis();
    if (!s_t_init) { s_t_init = true; s_t_last = now; }
    s_ms64  += (uint32_t)(now - s_t_last);
    s_t_last = now;
    const double t = (double)s_ms64 / 1000.0;

    bool hold = false, have = false;
    uint8_t algo = 0;
    if (xSemaphoreTake(xCtrlMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        hold = gCtrl.holdover_mode;
        algo = gCtrl.active_algo;
        xSemaphoreGive(xCtrlMutex);
        have = true;
    }
    if (!have) return;                         /* busy: the next pass */

    if (s_reset_req) {
        s_reset_req = false;
        if (s_steer) stop_steering("the model was reset");
        const char *why = s_reset_why;
        s_reset_why = 0;
        reinit();
        if (why) {
            char l[96];
            snprintf(l, sizeof(l), "Holdover model: learning from scratch (%s)", why);
            say(l);
        }
    }

    /* ---- holdover in and out ---- */
    bool entered = false;
    if (hold && !s_hold_prev)      { hold_enter(t, algo); entered = true; }
    else if (!hold && s_hold_prev) hold_exit(t);
    s_hold_prev = hold;

    if (s_steer) {
        if (!(algo >= 10u && algo <= 13u)) stop_steering("the loop is not 10-13");
        else if (g_calib_active)           stop_steering("calibration running");
        else if (g_test_mode)              stop_steering("test mode");
        else if (g_hm_mode == HM_MODE_OFF) stop_steering("HM 0");
    }

    /* Test mode (TEST, build 72): the DAC is the operator's, so nothing is
     * learned while it lasts, nor in the half hour after it, as after a
     * holdover - the loop has to find its way back first. */
    const bool test = g_test_mode;
    if (s_test_prev && !test) {
        s_settle_until = t + HM_SETTLE_S;
        /* A holdover that goes on after TEST OFF: the model decides again,
         * from the code TEST OFF put back, as at the start of a holdover -
         * TEST ON stopped its steering, or the holdover began in the test. */
        if (hold && !entered && !s_steer) hold_enter(t, algo);
    }
    s_test_prev = test;

    /* ---- one sample of the block ---- */
    const bool learn_now = !hold && !s_steer && !g_calib_active && !test && t >= s_settle_until &&
                           algo >= 10u && algo <= 13u && health_loop_locked();
    if (!s_blk_open) {
        s_blk_open = true; s_blk_t0 = t;
        s_ysum = s_psum = s_xsum = 0.0; s_yn = s_pn = s_xn = 0;
        s_blk_learn = true;
    }
    const double y = gpsdo_dac_last16f();
    double p = 0.0, x = 0.0;
    s_ysum += y; s_yn++;
    if (read_p(&p)) { s_psum += p; s_pn++; }
    if (read_x(&x)) { s_xsum += x; s_xn++; }
    if (!learn_now) s_blk_learn = false;

    if (t - s_blk_t0 < HM_BLOCK_S) return;

    /* ---- the block is complete ---- */
    s_blk_open = false;
    s_m.g = gain_per_lsb();                    /* CT may have run since */
    bool p_ok = s_pn >= (s_yn / 2u) && s_pn > 0u;
    bool x_ok = s_xn >= (s_yn / 2u) && s_xn > 0u;
    const double pm = p_ok ? s_psum / s_pn : 0.0, xm = x_ok ? s_xsum / s_xn : 0.0;
    /* A jump from the last minute: this minute's value is not used, and the
     * next minute is judged against it, so a level that stays is taken. */
    const double jx = (g_hm_xsrc == HM_X_INA) ? HM_JUMP_I : HM_JUMP_T;
    const bool p_jump = p_ok && s_lastp_ok && fabs(pm - s_lastp) > HM_JUMP_P;
    const bool x_jump = x_ok && s_lastx_ok && fabs(xm - s_lastx) > jx;
    const double jd = p_jump ? pm - s_lastp : xm - s_lastx;
    s_lastp = pm; s_lastp_ok = p_ok;
    s_lastx = xm; s_lastx_ok = x_ok;
    if (p_jump) p_ok = false;
    if (x_jump) x_ok = false;
    /* 300 passes make a block; fewer than 240 means the task was held up
     * for long enough that the mean is not the minute's. */
    const bool learn = s_blk_learn && s_yn >= 240u;
    hm_core_block(&s_m, t, s_ysum / s_yn, y, pm, p_ok, xm, x_ok, learn);

    if (s_steer) {
        if (p_jump || x_jump) {
            stop_steering_jump(p_jump, jd);           /* see HM_JUMP_P */
        } else if (fabs(gpsdo_dac_last16f() - s_written) > 0.5) {
            /* Something else wrote the DAC since the model did - SP, a
             * sweep - and its word is the last one. */
            stop_steering("something else moved the DAC");
        } else if (g_test_mode) {
            /* TEST ON since the check at the top of this tick (build 72) */
            stop_steering("test mode");
        } else {
            put_pin(hm_core_hold_target(&s_m, t));
            s_moved = s_written - s_y_entry;
        }
    }
    if (hold && t >= s_next_note) {
        s_next_note = t + 3600.0;
        hold_note(t);
    }
}

const char *hm_state_word(void)
{
    if (s_steer)                       return "STEER";
    if (g_hm_mode == HM_MODE_OFF)      return "OFF";
    if (!hm_core_trained(&s_m))        return "LEARN";
    if (g_hm_mode == HM_MODE_AUTO && !hm_core_validated(&s_m)) return "CHECK";
    return "READY";
}

/* What the report needs, copied out with the scheduler held so that the
 * control task cannot change it halfway through a line. */
typedef struct {
    bool     solved, trained, validated, steer, hold;
    uint8_t  act, use;
    uint32_t nlearn, started, aborted;
    double   c[4], rms, g, p_lag, x_lag, moved, held_s;
    bool     lp_ok, lx_ok;
    double   msM[HM_NHOR], msF[HM_NHOR];
    uint16_t n[HM_NHOR];
    double   te_now_m, te_now_f;
    double   settle_s;
} hm_snap_t;

void hm_report(void (*putln)(const char *))
{
    static hm_snap_t s;
    vTaskSuspendAll();
    s.solved = s_m.solved; s.trained = hm_core_trained(&s_m);
    s.validated = hm_core_validated(&s_m);
    s.steer = s_steer; s.hold = s_hold_prev;
    s.act = s_m.act; s.use = s_m.use; s.nlearn = s_m.nlearn;
    s.started = s_m.sh_started; s.aborted = s_m.sh_aborted;
    for (int i = 0; i < 4; i++) s.c[i] = s_m.c[i];
    s.rms = s_m.rms; s.g = s_m.g; s.p_lag = s_m.p_lag; s.x_lag = s_m.x_lag;
    s.lp_ok = s_m.lp_ok; s.lx_ok = s_m.lx_ok;
    for (int h = 0; h < HM_NHOR; h++) { s.msM[h] = s_m.msM[h]; s.msF[h] = s_m.msF[h]; s.n[h] = s_m.n[h]; }
    s.moved = s_moved;
    s.held_s = s_hold_prev ? ((double)s_ms64 / 1000.0 - s_hold_t0) : 0.0;
    s.te_now_m = s.hold ? hm_core_te_rms(&s_m, s.held_s, true)  : -1.0;
    s.te_now_f = s.hold ? hm_core_te_rms(&s_m, s.held_s, false) : -1.0;
    s.settle_s = s_settle_until - (double)s_ms64 / 1000.0;
    xTaskResumeAll();

    char l[128], a[20], b[20], c[20], d[20], tt[32];
    static const char *const MODE[3] = { "0 (off: every holdover frozen)",
        "1 (auto: steers once its virtual holdovers beat a frozen DAC)",
        "2 (on: steers as soon as 24 h are learned)" };
    snprintf(l, sizeof(l), "Holdover model: HM %s", MODE[g_hm_mode <= 2 ? g_hm_mode : 1]);
    putln(l);
    fmt_fix(a, 1, s.nlearn / 60.0);
    snprintf(l, sizeof(l), "  state %s - learned %s h in lock (used after 24 h); memory %u h, input lag %u min",
             hm_state_word(), a, (unsigned)g_hm_mem_h, (unsigned)g_hm_tau_min);
    putln(l);
    snprintf(l, sizeof(l), "  inputs: ageing %s, pressure %s, second input %s",
             g_hm_use_age ? "on" : "off", g_hm_use_p ? "on" : "off", hm_xsrc_name(g_hm_xsrc));
    putln(l);
    if (g_test_mode) {
        snprintf(l, sizeof(l), "  learning off: test mode (TEST), and for %u min after TEST OFF",
                 (unsigned)(HM_SETTLE_S / 60.0));
        putln(l);
    } else if (!s.hold && s.settle_s > 0.0) {
        snprintf(l, sizeof(l), "  learning paused for %lu min more: after a holdover or a test the loop"
                 " is still taking the time error back", (unsigned long)(s.settle_s / 60.0) + 1ul);
        putln(l);
    }
    if (s.lp_ok || s.lx_ok) {
        /* Each value with its unit, and a missing one as a bare "-" (build
         * 72: the second input had no unit, and a missing pressure read
         * "- hPa"); with no second input, the pressure alone. */
        char pp[20] = "-", xx[20] = "-";
        if (s.lp_ok) { fmt_fix(pp, 2, s.p_lag); strcat(pp, " hPa"); }
        if (s.lx_ok) { fmt_fix(xx, 2, s.x_lag); strcat(xx, " "); strcat(xx, x_unit()); }
        if (g_hm_xsrc == HM_X_NONE)
            snprintf(l, sizeof(l), "  lagged now: pressure %s", pp);
        else
            snprintf(l, sizeof(l), "  lagged now: pressure %s, %s %s", pp, hm_xsrc_name(g_hm_xsrc), xx);
        putln(l);
    }
    if (!s.solved) {
        putln("  fit: none yet (nothing learned)");
    } else {
        fmt_fix(d, 2, s.rms);
        snprintf(l, sizeof(l), "  fit (%s), residual %s LSB rms:", terms_text(tt, s.act), d);
        putln(l);
        struct { uint8_t bit; int i; const char *unit; } T[3] = {
            { HM_R_AGE, 1, "/day" }, { HM_R_P, 2, "/hPa" },
            { HM_R_X, 3, (g_hm_xsrc == HM_X_INA) ? "/mA" : "/C" } };
        for (int k = 0; k < 3; k++) {
            if (!(s.act & T[k].bit)) continue;
            fmt_fix(a, 3, s.c[T[k].i]);
            if (s.g > 0.0) fmt_sci(b, sizeof(b), s.c[T[k].i] * s.g); else snprintf(b, sizeof(b), "?");
            snprintf(l, sizeof(l), "    %-9s %s LSB%s  = %s%s", k == 0 ? "ageing" : (k == 1 ? "pressure" : hm_xsrc_name(g_hm_xsrc)),
                     a, T[k].unit, b, T[k].unit);
            putln(l);
        }
    }
    /* Anything that stops the learning cuts a running virtual holdover short
     * (hm_core_block()): a lost lock, a holdover - MH too -, test mode, a
     * calibration, another algorithm. Build 72 said "by a lost lock" for all
     * of them, so an MH was counted as one. */
    snprintf(l, sizeof(l), "  virtual holdovers: %lu started, %lu cut short (lost lock, holdover, test or calibration)",
             (unsigned long)s.started, (unsigned long)s.aborted);
    putln(l);
    static const char *const HN[HM_NHOR] = { " 2 h", " 6 h", "12 h", "24 h" };
    for (int h = 0; h < HM_NHOR; h++) {
        if (s.n[h] == 0u) continue;
        const double vm = sqrt(s.msM[h]), vf = sqrt(s.msF[h]);
        if (s.g > 0.0) {
            fmt_fix(a, 3, vm * s.g * 1e6); fmt_fix(b, 3, vf * s.g * 1e6);
            snprintf(l, sizeof(l), "    after %s: model +-%s us, frozen DAC +-%s us  (%u)", HN[h], a, b, (unsigned)s.n[h]);
        } else {
            fmt_fix(a, 1, vm / 3600.0); fmt_fix(b, 1, vf / 3600.0);
            snprintf(l, sizeof(l), "    after %s: model +-%s, frozen DAC +-%s LSB*h  (%u)", HN[h], a, b, (unsigned)s.n[h]);
        }
        putln(l);
    }
    if (s.hold) {
        fmt_hms(a, sizeof(a), s.held_s);
        if (s.steer) {
            fmt_fix(b, 2, s.moved);
            snprintf(l, sizeof(l), "  IN HOLDOVER %s, the model steering: moved %s LSB so far", a, b);
        } else {
            snprintf(l, sizeof(l), "  IN HOLDOVER %s, DAC held", a);
        }
        putln(l);
        const double te = s.steer ? s.te_now_m : s.te_now_f;
        if (te >= 0.0) {
            if (s.g > 0.0) { fmt_fix(c, 2, te * s.g * 1e6); snprintf(l, sizeof(l), "    expected time error now +-%s us (1 sigma)", c); }
            else           { fmt_fix(c, 1, te / 3600.0);     snprintf(l, sizeof(l), "    expected time error now +-%s LSB*h", c); }
            putln(l);
        }
    }
}

#else  /* !GPSDO_LTIC */

/* Without the phase detector there is no algorithm 10-13 to learn from. */
void hm_tick(void) {}
const char *hm_state_word(void) { return "OFF"; }
void hm_report(void (*putln)(const char *))
{
    putln("Holdover model: needs algorithms 10-13, i.e. the phase detector (GPSDO_LTIC)");
}

#endif /* GPSDO_LTIC */
