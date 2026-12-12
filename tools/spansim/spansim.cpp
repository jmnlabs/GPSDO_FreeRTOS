/* Host simulation: does moving the span jumper keep the oscillator where it was?
 *
 * Driven by tools/spansim/run.sh — see there for why, and for the scenario.
 *
 * THE BOARD. Dan Wiering's V3 prototype, as measured: an ADR4540 (4.096 V)
 * feeding the AD5680, the level shifter dividing by 4.083 onto an offset, an
 * oscillator at 1.5967 Hz/V needing 3.1792 V on its EFC pin for 10 MHz, and
 * aging of 1.7e-10/day. Full span: V = c/65536 * 4.096. Reduced span:
 * V = 2.589 + c/65536 * 4.096/4.083. The offset 2.589 V is chosen so his
 * reported reduced code (38558) lands on 3.1792 V; nothing in the firmware
 * knows it, which is the point.
 *
 * THE LOOP. Algorithm 11 from gpsdo_algorithms.cpp, unmodified, on the LTIC
 * detector model algoswitch uses (1252 ns/V at 1.85 V, LPOL -1, 3 ns of white
 * phase noise) with LTC 60 / LFD 2 / LPF 5 as shipped. The frequency counter is
 * a true 10 s / 100 s running mean with 20 mHz of white noise per second, and a
 * flush empties it — the control task only steers once 100 s are in.
 *
 * CT is emulated at the point the real one finishes: K measured with a chosen
 * error, the null found, then exactly the calls do_calibrate_tune() makes. The
 * sweeps it drives are simulated too, with its timing and its failure exits, so
 * the phase takes the hit a real CT gives it and a failed CT costs what a real
 * one costs.
 *
 * THE GPS FIX is a switch (fix:0/1). Without one there is no 1PPS: no loop
 * step, no phase reading, and a CT fails its coarse gate.
 *
 * THE OPERATOR can hold (mh/md), type a code (sp:N — SP, which also tells the
 * span module), forget a position (clr:0|1 — SPAN CLR), and pin what PB14
 * reads regardless of the jumper (pb14:0|1, pb14:j to follow it again) — the
 * hand-wired bench where the shifter goes in or out before PB14 follows.
 *
 * A POWER CYCLE is a new process: statics start clean, the flash image and the
 * oscillator (its needed voltage, aging, any retrace) are carried in files. */
#include <Arduino.h>
#include <FreeRTOS.h>
#include <semphr.h>
#include <event_groups.h>
#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_algorithms.h"
#include "gpsdo_settings_store.h"
#include "gpsdo_span.h"
#include "gpsdo_health.h"
#include "gpsdo_flash_ring.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>
#include <string>

/* ---- the stubs' hooks ----------------------------------------------------- */
bool          g_sim_quiet = false;
double        g_sim_t     = 0.0;
unsigned long g_sim_ms    = 0;
unsigned long g_sim_evt   = 0;
/* s_pin14 is the JUMPER: it switches the EFC path. What PB14 reads is the
 * jumper only if its second pole is wired; unwired, the pull-up reads FULL. */
static int    s_pin14     = 1;                 /* jumper: 1 = FULL            */
static int    s_wired     = 1;
static int    s_pb14_pin  = -1;                /* pb14:0|1 pins the reading   */
static bool   s_nofix_at_boot = false;
int sim_digital_read(int p)
{
    if (p != PB14) return 0;
    if (s_pb14_pin >= 0) return s_pb14_pin;
    return s_wired ? s_pin14 : 1;
}

/* ---- symbols the linked units expect from the rest of the firmware -------- */
FreqData_t gFreq;
CtrlData_t gCtrl;
GpsData_t  gGps;                               /* pos_valid: the fix (fix:0/1) */
SemaphoreHandle_t xFreqMutex = 0, xCtrlMutex = 0, xGpsMutex = 0, xSerialMutex = 0, xWireMutex = 0;
EventGroupHandle_t xSysEvents = (EventGroupHandle_t)1;
float g_aht_temp = 25.0f, g_bmp_temp = 25.0f, g_aht_humi = 40.0f, g_bmp_pres = 1013.0f;
float g_ina_volt = 0.0f, g_ina_curr = 0.0f;
uint16_t g_freq_damp_win_dpll = 100, g_freq_damp_win_lock = 100;
float g_ltic_voltage = 1.85f;
volatile bool g_ltic_kept = false;   /* build 66: algorithm 13 reads it */
TeeSerial g_tee(Serial, Serial1);
bool  g_persist_valid = false, g_report_paused = false, g_svin_enabled = false;
volatile bool     g_calib_active = false;
volatile bool     g_test_mode = false;      /* TEST (build 72): not under test here */
volatile uint8_t  g_calib_kind = 0;
volatile uint16_t g_calib_remaining = 0;
volatile bool     g_warmup_active = false, g_warmup_enable = true, g_splash_enable = true;
extern "C" float ubx_timtp_correction_for_pps(uint32_t) { return 0.0f; }
volatile uint32_t g_qerr_paired = 0, g_qerr_unpaired = 0;
bool  g_qerr_enable = false;
float g_pressure_offset = 0.0f, g_altitude_offset = 0.0f;
bool  g_show_local_time = false;
uint8_t g_dac_path = 0, g_vsense_src = 0;
double g_dac_vref = 4.10, g_adc_vdiv = 2.0;
uint8_t g_tft_bl_pct = 100;
void backlight_set(uint8_t p) { g_tft_bl_pct = p; }
uint8_t gpsdo_dac_path_resolve(uint8_t w) { return w; }
/* Build 72: the holdover model and the GNSS settings ride in the settings
 * block, and a span move restarts the model. Their values, as the firmware
 * defaults them; the model itself is not part of this harness. */
#include "gpsdo_holdmodel.h"
#include "gpsdo_gnss.h"
uint8_t  g_hm_mode = HM_MODE_AUTO, g_hm_xsrc = HM_X_BMP;
bool     g_hm_use_p = true, g_hm_use_age = true;
uint16_t g_hm_tau_min = 120, g_hm_mem_h = 48;
unsigned g_sim_hm_resets = 0;
void hm_request_reset(const char *) { g_sim_hm_resets++; }
uint8_t g_gi_act = 0; bool g_gnss_elev_set = false; int8_t g_gnss_elev = 5;
uint8_t g_gnss_mincno = 0, g_gnss_sys = 0;
/* GSIG and the survey-in's limits (build 72, SVT/SVA), which the settings
 * record has carried since; without them this harness stopped linking. */
uint16_t g_gnss_sig = 0;
uint32_t g_svin_min_s = 0, g_svin_acc_mm = 0;
bool g_tp_set = false; int16_t g_tp_cable_ns = 0; int32_t g_tp_user_ns = 0;
#include "gpsdo_tz.h"
uint8_t  g_tz_mode = 0; int16_t g_tz_manual_min = 0; char g_tz_str[TZ_STR_MAX] = "";
TzSpec g_tz_spec;
int tz_parse(const char *, TzSpec *) { return 1; }
/* The live store, as far as the code is concerned: it keeps the last PWM and
 * boot applies it AFTER settings_recall(). Saved every 20 minutes when it has
 * moved, and on request — the hysteresis gpsdo_live_store.cpp uses. From build
 * 65 the slot also says which span its code is in (one byte after the code),
 * and span_begin() asks for it; a 2-byte slot is one from before. */
static bool    s_live_req  = false;
static bool    s_live_off  = false;            /* livestop: the power is going */
static uint8_t s_live_span = 0xFFu;
void live_store_request_save(void) { s_live_req = true; }
uint8_t live_store_code_span(void) { return s_live_span; }

/* ---- the DAC: a 24-bit code, as gpsdo_dac.cpp keeps it -------------------- */
static uint32_t s_code24 = 40000u << 8;
void     gpsdo_dac_write24(uint32_t v) { if (v > 0xFFFFFFu) v = 0xFFFFFFu; s_code24 = v; health_note_output((uint16_t)((v + 128u) >> 8)); }
void     gpsdo_dac_write16(uint16_t v) { s_code24 = (uint32_t)v << 8; health_note_output(v); }
void     gpsdo_dac_write16f(double v)  { double c = v * 256.0 + 0.5;          /* limits as gpsdo_dac.cpp */
                                        if (c < 256.0) c = 256.0; if (c > 65535.0 * 256.0) c = 65535.0 * 256.0;
                                        gpsdo_dac_write24((uint32_t)c); }
uint16_t gpsdo_dac_last16(void)        { return (uint16_t)((s_code24 + 128u) >> 8); }
double   gpsdo_dac_last16f(void)       { return (double)s_code24 / 256.0; }
uint32_t gpsdo_dac_last24(void)        { return s_code24; }
bool     gpsdo_dac_fine_available(void){ return true; }

/* ---- flash: newest record per type, with the ring's truncation rule ------- */
static std::map<int, std::vector<uint8_t>> s_flash;
static bool s_set_fail = false;                /* setfail: settings writes fail */
bool flash_ring_write(uint8_t t, const uint8_t *d, uint16_t n)
{
    if (s_set_fail && t == REC_SETTINGS) return false;
    s_flash[t].assign(d, d + n); return true;
}
uint16_t flash_ring_read_newest(uint8_t t, uint8_t *o, uint16_t maxlen)
{
    auto it = s_flash.find(t);
    if (it == s_flash.end()) return 0;
    uint16_t n = (uint16_t)it->second.size();
    if (n > maxlen) n = maxlen;               /* fr_read_newest() does exactly this */
    memcpy(o, it->second.data(), n);
    return n;
}
static void flash_load(const char *p)
{
    FILE *f = fopen(p, "rb"); if (!f) return;
    int t; unsigned n;
    while (fread(&t, sizeof t, 1, f) == 1 && fread(&n, sizeof n, 1, f) == 1) {
        std::vector<uint8_t> v(n); if (fread(v.data(), 1, n, f) != n) break; s_flash[t] = v;
    }
    fclose(f);
}
static void flash_save(const char *p)
{
    FILE *f = fopen(p, "wb"); if (!f) return;
    for (auto &kv : s_flash) { int t = kv.first; unsigned n = (unsigned)kv.second.size();
        fwrite(&t, sizeof t, 1, f); fwrite(&n, sizeof n, 1, f); fwrite(kv.second.data(), 1, n, f); }
    fclose(f);
}

/* ---- the board ------------------------------------------------------------- */
static const double S_HZV   = 1.5967;          /* oscillator, Hz per volt   */
static const double VREF    = 4.096;
static const double DIV     = 4.083;
static const double VOFF    = 2.589;
static const double V_NULL0 = 3.1792;          /* EFC volts for 10 MHz, t=0 */
static const double AGE_PD  = 1.7e-10;         /* fractional per day        */
static const double K_FULL  = S_HZV * VREF / 65536.0;
static const double K_RED   = K_FULL / DIV;

static double s_tabs = 0.0;                    /* absolute seconds, carried */
static double s_retrace = 0.0, s_retrace_t0 = 0.0;   /* fractional, decays   */
static double s_phase = 0.0;                   /* ns                        */
static unsigned s_seed = 12345u;
static double noise(double rms)
{
    s_seed = s_seed * 1103515245u + 12345u; double a = ((s_seed >> 16) & 0x7FFF) / 32767.0;
    s_seed = s_seed * 1103515245u + 12345u; double b = ((s_seed >> 16) & 0x7FFF) / 32767.0;
    if (a < 1e-9) a = 1e-9;
    return rms * sqrt(-2.0 * log(a)) * cos(6.283185307 * b);
}
static double v_null(void)                     /* what the oscillator needs */
{
    double frac = AGE_PD * s_tabs / 86400.0
                + s_retrace * exp(-(s_tabs - s_retrace_t0) / (6.0 * 3600.0));
    return V_NULL0 - frac * 1e7 / S_HZV;       /* aging UP needs LESS volts */
}
static double v_efc(double c16)
{
    return s_pin14 ? (c16 / 65536.0 * VREF) : (VOFF + c16 / 65536.0 * VREF / DIV);
}
static double f_err_hz(void) { return S_HZV * (v_efc(gpsdo_dac_last16f()) - v_null()); }

/* frequency counter: true running means */
static double s_fbuf[100]; static int s_fn = 0, s_fi = 0;
static void freq_push(double f)
{
    if (gFreq.flush_requested) { gFreq.flush_requested = false; s_fn = 0; s_fi = 0; }
    s_fbuf[s_fi] = f; s_fi = (s_fi + 1) % 100; if (s_fn < 100) s_fn++;
    double a10 = 0, a100 = 0; int n10 = s_fn < 10 ? s_fn : 10;
    for (int i = 0; i < s_fn; i++) { double v = s_fbuf[(s_fi - 1 - i + 100) % 100]; a100 += v; if (i < n10) a10 += v; }
    gFreq.avg10  = 10000000.0 + a10 / (n10 ? n10 : 1);
    gFreq.avg100 = 10000000.0 + a100 / (s_fn ? s_fn : 1);
    gFreq.avg1000 = gFreq.avg100;
    gFreq.full10 = (s_fn >= 10); gFreq.full100 = (s_fn >= 100); gFreq.full1000 = false;
}

/* the world in 200 ms slices (the control task's pass), and the PPS edge */
static uint32_t s_pps = 0;
static double   s_facc = 0.0;
static bool     s_pps_new = false;             /* gFreq.must_adjust          */
static void plant_sub(void)
{
    double fe = f_err_hz();
    s_phase += (+1.0) * fe * 100.0 * 0.2;      /* 1 Hz at 10 MHz = 100 ns/s */
    s_facc  += fe * 0.2;
    s_tabs += 0.2; g_sim_t += 0.2; g_sim_ms += 200;
}
static void plant_pps(void)
{
    if (!gGps.pos_valid) { s_facc = 0.0; return; }   /* no fix: no 1PPS at all */
    if (g_sim_evt & EVT_ARM_PICDIV) { s_phase = noise(300.0); g_sim_evt &= ~EVT_ARM_PICDIV; }
    double v = (double)g_ltic.zero_offset + (-1.0) * (s_phase + noise(3.0)) / (double)g_ltic.ns_per_volt;
    if (v < 0.01) v = 0.01; if (v > 3.29) v = 3.29;
    g_ltic_voltage = (float)v;
    freq_push(s_facc + noise(0.02));           /* the gate's mean over 1 s */
    s_facc = 0.0;
    gFreq.ppscount = ++s_pps;
    s_pps_new = true;
}
static void plant_second(void) { for (int k = 0; k < 5; k++) plant_sub(); plant_pps(); }

/* metrics since `mark` */
static bool   s_marked = false;
static double s_m_t0, s_m_fmax, s_m_pmax, s_m_lock_t, s_m_land = NAN;
static double s_m_f2, s_m_p2; static long s_m_n;   /* RMS from mark+600 s   */
static bool   s_m_unl;
static long   s_m_other;                        /* seconds on the other K       */
static bool on_other_k(void)                    /* this position has no K yet   */
{
    span_store_t st; span_store_get(&st);
    return st.k[span_active()] == 0.0f && st.k[span_active() ^ 1u] > 0.0f;
}
static void metrics_tick(void)
{
    if (!s_marked) return;
    double fe = fabs(f_err_hz()) / 1e7;
    if (fe > s_m_fmax) s_m_fmax = fe;
    if (fabs(s_phase) > s_m_pmax) s_m_pmax = fabs(s_phase);
    if (!g_lars_locked) s_m_unl = true;
    if (on_other_k()) s_m_other++;
    if (s_m_lock_t < 0 && s_m_unl && g_lars_locked) s_m_lock_t = g_sim_t - s_m_t0;
    if (g_sim_t - s_m_t0 >= 600.0) { s_m_f2 += fe * fe; s_m_p2 += s_phase * s_phase; s_m_n++; }
}

/* the control task, one second of it: five passes of span_poll, one loop step */
static double s_cterr = 0.0;
static void do_ct(void);
static double s_live_t = 0.0; static uint16_t s_live_pwm = 0;
static void live_tick(void)
{
    if (s_live_off) return;
    if (s_live_req || (g_sim_t - s_live_t >= 1200.0 && gCtrl.pwm_output != s_live_pwm)) {
        uint16_t p = gCtrl.pwm_output;
        uint8_t  b[3] = { (uint8_t)(p & 0xFF), (uint8_t)(p >> 8), span_active() };
        flash_ring_write(REC_LIVE, b, sizeof b);
        s_live_req = false; s_live_t = g_sim_t; s_live_pwm = p;
    }
}
static void control_second(void)
{
    for (int k = 0; k < 5; k++) {              /* the task's 200 ms passes */
        uint8_t was = span_active();
        span_poll();
        if (s_marked && span_active() != was && isnan(s_m_land))
            s_m_land = f_err_hz() / 1e7;       /* where the remap put it   */
        if (g_sim_evt & EVT_NEED_TUNE) do_ct();
        plant_sub();
    }
    plant_pps();
    /* the control task's loop step, gated as it gates it */
    bool adjust = s_pps_new && gFreq.full100; s_pps_new = false;
    if (adjust && !gCtrl.holdover_mode && !g_calib_active) {
        const uint16_t was_pwm = gCtrl.pwm_output;
        uint16_t np = adjustVctlPWM(gCtrl.pwm_output, s_pps, gCtrl.active_algo);
        if (g_vctl_fine_valid) gpsdo_dac_write16f(g_vctl_fine); else if (np != gCtrl.pwm_output) gpsdo_dac_write16(np);
        gCtrl.pwm_output = gpsdo_dac_last16();
        health_watch_loop(was_pwm, gpsdo_dac_last16(), gCtrl.active_algo);   /* as the control task */
    }
    live_tick();
    metrics_tick();
}

/* CT, emulated: the sweeps do_calibrate_tune() drives, with its timing (both
 * spans here are gentle plants, so both passes: 3 points x OCXO_CALIB_SECS,
 * then 3 x (OCXO_CALIB_SECS + the 100 s mean and the two edges of its flush))
 * and its exits, then exactly the sequence it runs once its fit is done. The
 * fit itself is not simulated: K is the true one times (1 + cterr), and cterr
 * nan, or no fix during pass 1, is a fit that fails the coarse gate. */
static void ct_point(double code, bool *fix_all, bool fine)
{
    gpsdo_dac_write16f(code);
    const unsigned n = OCXO_CALIB_SECS + (fine ? 102u : 0u);
    for (unsigned i = 0; i < n; i++) { plant_second(); if (!gGps.pos_valid) *fix_all = false; }
}
/* a CT that fails: the loop's code back, the averages flushed (ct_fail) */
static void ct_fail_sim(void)
{
    g_sim_evt &= ~EVT_NEED_TUNE; g_calib_active = false;
    gpsdo_dac_write16(gCtrl.pwm_output);
    gFreq.flush_requested = true;
}
static void do_ct(void)
{
    if (span_pin_moved_since(span_active())) return;   /* as do_calibrate_tune() */
    uint8_t ct_span = span_active();
    g_calib_active = true;
    printf("      %8.0f  CT: started (%s)\n", g_sim_t, span_name(ct_span));
    const double K_true = s_pin14 ? K_FULL : K_RED;
    bool fix_all = gGps.pos_valid;
    const double pass1[3] = { 30720.0, 39322.0, 51200.0 };
    for (int p = 0; p < 3; p++) ct_point(pass1[p], &fix_all, false);
    if (isnan(s_cterr) || !fix_all) {           /* the coarse gate: ct_fail() */
        printf("      %8.0f  CT: ERROR K out of range - check GPS fix. Params unchanged.\n", g_sim_t);
        ct_fail_sim(); return;
    }
    if (span_pin_moved_since(ct_span)) {
        printf("      %8.0f  CT: the span jumper moved during the measurement - discarded\n", g_sim_t);
        ct_fail_sim(); return;
    }
    /* pass 2: 0.8 Hz of swing centred on the null, clear of both rails, no
     * floor (build 58), each point a 100 s mean after the settle */
    double cn = s_pin14 ? (v_null() / VREF * 65536.0) : ((v_null() - VOFF) / (VREF / DIV) * 65536.0);
    double half = 0.4 / K_true; if (half > 30000.0) half = 30000.0;
    double ctr = cn; if (ctr < 1000.0 + half) ctr = 1000.0 + half; if (ctr > 64535.0 - half) ctr = 64535.0 - half;
    for (int p = -1; p <= 1; p++) ct_point(ctr + p * half, &fix_all, true);
    if (span_pin_moved_since(ct_span)) {
        printf("      %8.0f  CT: the span jumper moved during the measurement - discarded\n", g_sim_t);
        ct_fail_sim(); return;
    }
    g_sim_evt &= ~EVT_NEED_TUNE;
    g_calib_active = false;
    double K = K_true * (1.0 + s_cterr);
    cn = s_pin14 ? (v_null() / VREF * 65536.0) : ((v_null() - VOFF) / (VREF / DIV) * 65536.0);
    uint16_t new_pwm = (uint16_t)(cn + 0.5);
    printf("      %8.0f  CT: K=%.5f mHz/LSB (true %.5f, %+.0f%%)  PWM(10MHz)=%u\n",
           g_sim_t, K * 1000.0, K_true * 1000.0, s_cterr * 100.0, new_pwm);
    algo_coeffs_from_k(K);
    gpsdo_dac_write16(new_pwm); gCtrl.pwm_output = new_pwm;
    gFreq.flush_requested = true;
    algo_request_restart();                     /* CT's own, every build (57) */
    settings_save_partial(SET_PID);
    health_reset();
    span_ct_done(K, new_pwm);
}

static void sim_putln(const char *l) { printf("      %8.0f  %s\n", g_sim_t, l); }

static void report(const char *tag)
{
    double fe = f_err_hz() / 1e7;
    span_store_t st; span_store_get(&st);
    printf("  %-8s t=%7.0f  %-7s code %8.1f  f %+.2e  phase %+8.1f ns  lock %d  Kp7 %.0f"
           "  K[F] %.3e K[R] %.3e  pair %u/%u  null %u/%u\n",
           tag, g_sim_t, s_pin14 ? "FULL" : "REDUCED", gpsdo_dac_last16f(), fe, s_phase,
           (int)g_lars_locked, g_pid[7].Kp, st.k[0], st.k[1], st.pair[0], st.pair[1],
           st.null[0], st.null[1]);
    if (s_marked) {
        char land[32] = "-";
        if (!isnan(s_m_land)) snprintf(land, sizeof land, "%+.2e", s_m_land);
        printf("           since mark: switch lands at f %s   max |f| %.2e   max |phase| %.0f ns"
               "   relock %s   on other K %ld s   RMS from +600 s: f %.2e phase %.1f ns\n",
               land, s_m_fmax, s_m_pmax,
               s_m_lock_t >= 0 ? (std::to_string((int)s_m_lock_t) + " s").c_str() : "not yet",
               s_m_other, s_m_n ? sqrt(s_m_f2 / s_m_n) : 0.0, s_m_n ? sqrt(s_m_p2 / s_m_n) : 0.0);
        s_marked = false;
    }
}

/* ---- the persistent oscillator -------------------------------------------- */
static void plant_load(const char *p)
{
    FILE *f = fopen(p, "r"); if (!f) return;
    if (fscanf(f, "%lf %lf %lf %u", &s_tabs, &s_retrace, &s_retrace_t0, &s_seed) != 4) s_tabs = 0;
    fclose(f);
}
static void plant_save(const char *p)
{
    FILE *f = fopen(p, "w"); if (!f) return;
    fprintf(f, "%.3f %.6e %.3f %u\n", s_tabs, s_retrace, s_retrace_t0, s_seed); fclose(f);
}

/* the board as the bench left it: LTIC calibrated, LPOL -1, algo 11, LTC 60 */
static void board_defaults(void)
{
    g_ltic.ns_per_volt = 1252.0f; g_ltic.zero_offset = 1.85f; g_ltic.range_ns = 1880.0f;
    g_ltic.polarity = -1; g_ltic.acq_threshold_ns = 100.0f;
    g_lars.time_const_s = 60; g_lars.filter_div = 2; g_lars.gain = 0.0f;
    g_lars.lock_ns_lim = 100; g_lars.lock_factor = 5;
    gCtrl.active_algo = 11; gCtrl.holdover_mode = false;
    strcpy(gCtrl.trendstr, "    ");
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage: spansim flash plant legacy|boot cmds...\n"); return 2; }
    const char *flash = argv[1], *plant = argv[2];
    bool legacy = !strcmp(argv[3], "legacy") || !strcmp(argv[3], "legacy_red");
    bool legacy_red = !strcmp(argv[3], "legacy_red");
    flash_load(flash); plant_load(plant);
    g_sim_t = 0.0;
    int a = 4;
    /* setup tokens: the world before power-on */
    for (; a < argc; a++) {
        if      (!strncmp(argv[a], "pin:", 4))     s_pin14 = atoi(argv[a] + 4);
        else if (!strncmp(argv[a], "retrace:", 8)) { s_retrace = atof(argv[a] + 8); s_retrace_t0 = s_tabs; }
        else if (!strncmp(argv[a], "cterr:", 6))   s_cterr = atof(argv[a] + 6);
        else if (!strcmp(argv[a], "unwired"))      s_wired = 0;
        else if (!strcmp(argv[a], "nofix"))        s_nofix_at_boot = true;
        else break;
    }
    board_defaults();
    gGps.pos_valid = !s_nofix_at_boot;

    if (legacy) {
        /* A settings record exactly as a build before this one wrote it: CT run
         * in FULL (K +2 %), the code at the full-span null. 380 bytes, the pad
         * after vsense_src zero — memset by the old snapshot, never written. */
        if (legacy_red) {                       /* CT run in REDUCED, K -5 % */
            algo_coeffs_from_k(K_RED * 0.95);
            gCtrl.pwm_output = (uint16_t)((v_null() - VOFF) / (VREF / DIV) * 65536.0 + 0.5);
        } else {
            algo_coeffs_from_k(K_FULL * 1.02);
            gCtrl.pwm_output = (uint16_t)(v_null() / VREF * 65536.0 + 0.5);
        }
        settings_save();
        auto &r = s_flash[REC_SETTINGS];
        r.resize(380); r[377] = r[378] = r[379] = 0;
        g_pid[7].Kp = 1000.0;                   /* forget: boot must recall it */
    }

    /* ---- setup(): the order the sketch uses ---- */
    gCtrl.pwm_output = DEFAULT_PWM_OUTPUT;
    g_persist_valid = settings_recall();
    board_defaults();                           /* bench values, not the test's subject */
    {   uint8_t b[3]; uint16_t n = flash_ring_read_newest(REC_LIVE, b, sizeof b);
        if (n >= 2) gCtrl.pwm_output = (uint16_t)(b[0] | (b[1] << 8));
        s_live_span = (n >= 3 && b[2] <= SPAN_REDUCED) ? b[2] : 0xFFu; }
    span_begin();
    gpsdo_dac_write16(gCtrl.pwm_output);
    s_live_pwm = gCtrl.pwm_output;
    printf("      boot: jumper %s, settings %s, firmware span %s, code %u, f %+.2e\n",
           s_pin14 ? "FULL" : "REDUCED", g_persist_valid ? "recalled" : "none",
           span_sense_compiled() ? span_name(span_active()) : "-",
           gCtrl.pwm_output, f_err_hz() / 1e7);
    s_phase = noise(300.0);                     /* picDIV re-armed at power-on */

    for (; a < argc; a++) {
        const char *c = argv[a];
        if      (!strncmp(c, "run:", 4))   { long n = atol(c + 4); for (long i = 0; i < n; i++) control_second(); }
        else if (!strncmp(c, "flip:", 5)) { s_pin14 = atoi(c + 5);
                                             printf("      %8.0f  ** jumper -> %s\n", g_sim_t, s_pin14 ? "FULL" : "REDUCED"); }
        else if (!strncmp(c, "cterr:", 6)){ s_cterr = atof(c + 6); }
        else if (!strcmp(c, "ct"))         { g_sim_evt |= EVT_NEED_TUNE; }
        else if (!strcmp(c, "wire"))       { s_wired = 1; printf("      %8.0f  ** PB14 wired to the jumper\n", g_sim_t); }
        else if (!strncmp(c, "pb14:", 5)) { s_pb14_pin = (c[5] == 'j') ? -1 : atoi(c + 5);
                                             if (s_pb14_pin < 0) printf("      %8.0f  ** PB14 follows the jumper again\n", g_sim_t);
                                             else printf("      %8.0f  ** PB14 held %s, whatever the jumper does\n", g_sim_t, s_pb14_pin ? "high" : "low"); }
        else if (!strcmp(c, "livestop"))   { s_live_off = true;
                                             printf("      %8.0f  ** the live store writes no more (the power is going)\n", g_sim_t); }
        else if (!strcmp(c, "setfail"))    { s_set_fail = true;
                                             printf("      %8.0f  ** settings writes fail from here\n", g_sim_t); }
        else if (!strcmp(c, "mh"))         { gCtrl.holdover_mode = true;  printf("      %8.0f  ** MH (holdover)\n", g_sim_t); }
        else if (!strcmp(c, "md"))         { gCtrl.holdover_mode = false; printf("      %8.0f  ** MD (disciplined)\n", g_sim_t); }
        else if (!strncmp(c, "sp:", 3))   { gCtrl.pwm_output = (uint16_t)atoi(c + 3);   /* as the SP handler */
                                             gpsdo_dac_write16(gCtrl.pwm_output); span_note_manual();
                                             printf("      %8.0f  ** SP %u\n", g_sim_t, gCtrl.pwm_output); }
        else if (!strncmp(c, "clr:", 4))  { span_clear((uint8_t)atoi(c + 4));
                                             printf("      %8.0f  ** SPAN CLR %s\n", g_sim_t, span_name((uint8_t)atoi(c + 4))); }
        else if (!strncmp(c, "fix:", 4))  { gGps.pos_valid = atoi(c + 4) != 0;
                                             printf("      %8.0f  ** GPS fix %s\n", g_sim_t, gGps.pos_valid ? "acquired" : "lost"); }
        else if (!strcmp(c, "trend"))      { printf("      %8.0f  trend '%s', on the other position's K %d\n", g_sim_t, gCtrl.trendstr, (int)on_other_k()); }
        else if (!strcmp(c, "mark"))       { s_marked = true; s_m_t0 = g_sim_t; s_m_fmax = 0; s_m_pmax = 0; s_m_lock_t = -1;
                                             s_m_land = NAN; s_m_f2 = s_m_p2 = 0; s_m_n = 0; s_m_unl = false; s_m_other = 0; }
        else if (!strcmp(c, "report"))     { report("state"); }
        else if (!strcmp(c, "span"))       { span_report(sim_putln); }   /* the SPAN command */
        else { fprintf(stderr, "unknown command %s\n", c); return 2; }
    }
    flash_save(flash); plant_save(plant);
    return 0;
}
