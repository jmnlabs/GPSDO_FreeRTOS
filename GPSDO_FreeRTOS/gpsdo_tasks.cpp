/**
 * gpsdo_tasks.cpp — Sensor, Display and Uptime tasks
 *
 * Part of GPSDO v1.10.79rt
 * Author:   J. M. Niewiński
 * GitHub:   https://github.com/jmnlabs/GPSDO_FreeRTOS
 * Based on: GPSDO v0.06c by André Balsa
 * AI:       Claude Opus 5 (Anthropic), GLM-5.3 Max (Z.ai), Qwen3.8-Max
 *
 *
 * vSensorTask   — reads AHT/BMP/INA sensors every 2 s under xWireMutex
 * vDisplayTask  — drives OLED, LCD, TFT, TM1637, serial report, and LEDs
 * vUptimeTask   — holdover-only uptime tick (the PPS drives it otherwise)
 *
 * Display update uses dirty-flag comparison per row — only changed rows
 * trigger I2C writes, minimising bus traffic.
 *
 * OLED: two alternating pages (GPS / sensors), version splash at boot,
 *       then local time clock (LMT:hh:mm:ss DAY) on row 0.
 * LCD:  frequency on line 0, UTC+uptime on line 1, 6-mode rotating
 *       view on line 2, PWM+trend+holdover on line 3.
 * Yellow LED: 4-state machine (off / on / slow pulse / fast pulse).
 */

#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_health.h"
#include "gpsdo_ubx_timtp.h"
#include "gpsdo_algorithms.h"   /* g_ltic (calibrated span) for the ADC outlier gate */
#include "gpsdo_dac.h"          /* g_adc_vdiv: every Vctl ADC reading is scaled by it */
#include "gpsdo_build.h"        /* g_fw_version: the name the displays show        */
#include "gpsdo_gnss.h"         /* gnss_rx_name(): the receiver in the boot list    */
#include <Arduino.h>
#include <string.h>
#include <math.h>
#include <Wire.h>

/* ----------------------------------------------------------------------
 * i2c_probe — robust device-presence check.
 *
 * Dual verification: address ACK (endTransmission == 0) AND a 1-byte
 * read-back (requestFrom > 0).  A lone ACK check is unreliable on some
 * STM32duino core versions, which can return 0 for absent devices and
 * produce false "OK" detections in the startup hardware report.
 * Caller must hold xWireMutex.
 * ---------------------------------------------------------------------- */
static bool i2c_probe(uint8_t addr)
{
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() != 0) return false;
    return Wire.requestFrom(addr, (uint8_t)1) > 0;
}

/* ---- Sensor data globals ---------------------------------------------- */
float  g_bmp_temp = 0.0f, g_bmp_pres = 0.0f;
float  g_aht_temp = 0.0f, g_aht_humi = 0.0f;
float  g_ina_volt = 0.0f, g_ina_curr = 0.0f;
float  g_lm75_temp = 0.0f;   /* LM75 [degC]; meaningful only while g_lm75_valid */
bool   g_lm75_valid = false; /* answered at boot and on the last reads (build 68) */

/* ---- Damping-window sizes (FA / FAD / FAL) -----------------------------
 *
 * NOT under GPSDO_LTIC, although only the LTIC loops read them. They are part
 * of the persisted settings block and the CLI prints and sets them
 * unconditionally, so with the detector compiled out gpsdo_settings_store.cpp and
 * gpsdo_cli.cpp still reference them and the LINK fails:
 *   undefined reference to `g_freq_damp_win_dpll'
 * from snapshot_full(), settings_recall(), settings_save_partial() and
 * dispatch(). Four bytes of RAM against a firmware that cannot be built
 * without a phase detector is not a trade worth making. */
uint16_t      g_freq_damp_win_dpll = 100; /* FAD: DPLL damping average window */
uint16_t      g_freq_damp_win_lock = 100; /* FAL: LOCK damping average window */

/* ---- LTIC globals (Lars TIC) ------------------------------------------ */
#ifdef GPSDO_LTIC
volatile bool g_ltic_must_read = false;
int16_t       g_ltic_adc_raw   = 0;
int16_t       g_ltic_adc_avg   = 0;
float         g_ltic_voltage   = 0.0f;
/* Whether g_ltic_voltage is this pulse's reading or the last one published
 * again (ltic_read_fast(): held back, or a burst not read at its edge).
 * Algorithm 13 takes no phase from a kept second (build 66). */
volatile bool g_ltic_kept      = false;
/* THE SAWTOOTH THAT BELONGS TO THIS PULSE, LATCHED AT THE PULSE.
 *
 * The serial report and the TFT phase row both derive dph from
 * g_qerr_ns and g_ltic_voltage. The report is gated on a change of
 * ppscount, so it always runs on the first wake after the pulse and
 * reads a matching pair. The TFT redraws on EVERY wake of
 * vDisplayTask, including a wake from the GPS parser after the
 * receiver's serial burst — which carries the next TIM-TP frame — has
 * been consumed. By then g_qerr_ns has advanced to the NEXT pulse
 * while g_ltic_voltage is still this pulse's ramp, so reading both at
 * draw time subtracts qErr(N+1) from phase(N).
 *
 * On this receiver successive qErr values are anti-correlated
 * (corr = -0.30, period near 2-3 s), so the wrong pulse's qErr ADDS
 * the sawtooth instead of removing it: subtracting the neighbouring
 * pulse has been measured to take an 11.46 ns residual to 13.6 ns,
 * worse than applying no correction at all.
 *
 * ltic_read_fast() runs within a millisecond of the PPS edge, before
 * the burst that carries the next frame, so g_qerr_ns there is still
 * this pulse's. Latch it once and let every reader use the latch: the two
 * paths then agree with each other and with the loop by construction,
 * whenever they happen to be drawn. */
static float  s_ltic_qerr_ns   = 0.0f;
/* ...and whether it WAS the receiver's (build 79). The latch holds 0 both
 * for "no qErr" and for a qErr of zero; the report prints this pair - the
 * one dph subtracted - and LC pairs it with the reading. */
static bool   s_ltic_qerr_ok   = false;
/* EACH READING AND ITS qErr, AS ONE (build 79). LC fits its ramp against a
 * time axis that the receiver's sawtooth has been taken out of, so it needs
 * the reading and the qErr latched with it from the same pulse - read in two
 * steps from another task, a publication between the steps would pair a
 * reading with its neighbour's qErr. The control task reads them through
 * ltic_reading_get(); seq says whether a reading is a new one. */
static ltic_reading_t s_ltic_reading;
void ltic_reading_get(ltic_reading_t *out)
{
    taskENTER_CRITICAL();
    *out = s_ltic_reading;
    taskEXIT_CRITICAL();
}

/* THE READ, BUILD 62: AT THE EDGE, ON A QUIET CHIP, WITHOUT analogRead().
 *
 * What build 61's LB showed on the board: one analogRead() takes 54.5 us,
 * not the ~19 this code had assumed, so its sixteen conversions ran from 64
 * to 942 us after the edge; the cap leaks with tau ~27-30 ms, not 5 (about
 * -0.08 codes per us at ~2300 codes); and the codes scatter 1.3-2.2 rms
 * about a straight line. Its line, read 200 us after the edge, sat ~20 ns
 * from where build 60's median had been, so every switch of LRM stepped the
 * phase by that much.
 *
 * And with the read that clean, a one-second spike of +10..16 ns stood out
 * on a grid of exactly 233.24 s all night - 28 of them, in both read modes.
 * That is the beat of the GPS second against the 1 ms RTOS tick, which on
 * this board runs 4.29 ppm off: once a beat the tick, and whatever it woke,
 * landed on the charge pulse, and the charge moved with it. No arithmetic on
 * the burst takes that out; the chip has to be quiet at the pulse.
 *
 * So the read now owns the chip around the edge:
 *   - vFreqRelayTask predicts the next edge from the last two captures (TIM2
 *     counts the OCXO, so the last second in its own ticks says where the
 *     next one ends, to a tick or so), sleeps until 1-3 ms before it and
 *     waits there with the scheduler held. LTIC_PRE_TICKS before the edge
 *     it masks every interrupt and polls the capture flag itself, and keeps
 *     them masked until LTIC_SETTLE_TICKS after it, when the pulse is long
 *     over: at the pulse the core is in that loop and nothing else - no
 *     tick, no task, no interrupt - runs. ~15 us a second, 35 at most;
 *   - the converter is driven through its registers (CMSIS, which the HAL is
 *     written on), not through analogRead(), which initialises it, resets it
 *     and stops its clock on every call: LTIC_EDGE_N conversions of
 *     ~1.4 us, the first LTIC_SETTLE_TICKS after the edge, ~90 us in all, at
 *     the sampling time (15 cycles) and clock (PCLK2/4) analogRead() uses.
 *     They run inside a FreeRTOS critical section, which holds the tick, the
 *     timers and the capture interrupt until the burst is done but not the
 *     serial ports or USB: in this core those sit above the RTOS's level, so
 *     a GPS at 115200 baud loses nothing (at the top rates `T` can set, a
 *     byte that ends inside the ~15 us around the edge could still overrun;
 *     the receiver's 1 Hz output is normally idle then). A conversion one of
 *     them stretched is left out of the line, as build 61 left out a
 *     stretched analogRead();
 *   - ~60 us before the edge it converts VREFINT once, with the 20 us
 *     sampling time VREFINT needs. Each conversion begins by sharing charge
 *     between the converter's ~4 pF sampling capacitor and the 1 nF node -
 *     0.4 % of whatever voltage that capacitor kept from its last
 *     conversion, up to ~9 codes. Whatever ran last (Vctl, Vcc, the last
 *     burst) no longer decides that; it is the same every second;
 *   - the line through the burst, against its TIM2 times, is read AT the
 *     edge, t = 0: the charge the pulse delivered, before any of it leaked.
 *     It depends neither on how fast the cap leaks - a Schottky's reverse
 *     current, which grows with temperature - nor on how long a conversion
 *     takes, and there is no reference time left to disagree about.
 *
 * When the edge cannot be caught that way - the first two after a boot, an
 * early or a missed edge, a wake-up held off too long, the GPS tunnel open -
 * the same burst is taken as soon as the capture interrupt has woken the
 * task, timed from the captured edge and read at t = 0 just the same; only
 * the pulse did not find a quiet chip. Such a reading is held back, as build
 * 61 held a late one: the last reading is kept, up to LTIC_HOLD_MAX seconds
 * in a row, and then late readings are used. A burst the line cannot stand
 * on is held the same way, then gives way to the burst's median, carried
 * back to the edge along the slope of the last line that stood (from no
 * further than 1 ms; beyond that, as it is); one that starts more than
 * LTIC_REACH_TICKS after its edge counts as such, and so does a burst the
 * converter never finished, which shows as 0 V, as it did before. A second
 * with no new edge (the 2 s timeout) gets the burst's median, as before.
 * LRM 0 is build 60's read, unchanged, for an A/B - and as each mode reads
 * the decay at a different time, an LC calibration belongs to the mode it
 * ran in. LB prints the last burst. */
#define LTIC_PRECHARGE_TICKS  600u  /* TIM2 ticks (60 us) before the edge: VREFINT              */
#define LTIC_PRE_TICKS        100u  /* every interrupt masked from 10 us before the edge...     */
#define LTIC_SETTLE_TICKS      50u  /* ...to 5 us after it, the first conversion                */
#define LTIC_WAIT_TICKS       200u  /* the edge awaited this long past its time (20 us)         */
#define LTIC_REACH_TICKS     3000u  /* a burst starting later is not read at its edge (300 us)  */
#define LTIC_CARRY_TICKS    10000u  /* nor its median carried back along a line from past 1 ms */
#define LTIC_FIT_SLACK          3u  /* ticks a conversion may run over the shortest            */
#define LTIC_FIT_MIN           16   /* conversions the line needs                               */
#define LTIC_FIT_OUTLIER     6.0f   /* codes off the line, at the least, to be dropped          */
#define LTIC_FIT_DROPS         20   /* conversions that may be dropped as off the line          */
#define LTIC_FIT_THIRD       6.0f   /* codes, at the least, every third conversion is off by... */
#define LTIC_FIT_THIRD_SIG   3.0f   /* ...and times the burst's noise, to be left out whole     */
#define LTIC_BEND_MAX        3.5f   /* codes at the edge a bend must differ from the board's by */
#define LTIC_BEND_TRACK        32   /* seconds the board's own bend is averaged over            */
#define LTIC_BEND_CLIP       1.0f   /* codes, at most, one burst counts for in that average     */
#define LTIC_BEND_WIN          15   /* the last bursts whose median it moves to, when that far  */
#define LTIC_QUIET_MS        150u   /* the CLI holds its output this long before an edge...     */
#define LTIC_QUIET_AFTER_MS    2u   /* ...until this long after it                              */
#define LTIC_HOLD_MAX           3   /* seconds in a row the last reading may be kept            */
#define LTIC_VREFINT_CH       17u   /* ADC1_IN17 on every STM32F4                               */
#define LTIC_ADC_GUARD       1000u  /* polls of one conversion before it is given up            */
#define LTIC_MASK_GUARD      1000u  /* polls with interrupts masked, should TIM2 stop          */
#define LTIC_SPIN_GUARD     50000u  /* polls with them enabled (~5-10 ms), likewise            */
static_assert(LTIC_EDGE_N >= LTIC_FIT_MIN && LTIC_EDGE_N >= LTIC_OVERSAMPLE && LTIC_EDGE_N <= 64,
              "ltic_burst_t.used is a 64-bit mask, and LRM 0 shares the burst's arrays");
static_assert(LTIC_ADC_CHANNEL < 10, "the pin's sampling time is set in SMPR2");

#if defined(ADC1_COMMON)
  #define LTIC_ADC_COMMON ADC1_COMMON
#elif defined(ADC123_COMMON)
  #define LTIC_ADC_COMMON ADC123_COMMON
#else
  #define LTIC_ADC_COMMON ADC
#endif

uint8_t g_ltic_read_mode = LTIC_READ_EDGE;  /* LRM */

/* The last burst, for LB, and the burst itself: the conversions are written
 * straight into it. Only FreqRelay writes it, no other task can preempt that
 * one, and it does not block between the burst and the end of the read; LB
 * copies it with the scheduler held. Static: FreqRelay's whole stack is 192
 * words (STACK_ISR_RELAY). */
static ltic_burst_t s_ltic_burst;

/* What became of every second since boot, for LB: why a reading was kept is
 * not visible in any one burst. Written by FreqRelay only, copied with the
 * scheduler held. */
static ltic_counts_t s_ltic_counts;

static uint32_t s_cap1, s_cap0;             /* the last two edges TIM2 captured  */
static bool     s_cap_ok;                   /* ...one second apart               */
static uint32_t s_tref;                     /* the burst's times count from this */
static int16_t  s_bvref = -1;               /* its VREFINT conversion, codes     */
static uint8_t  s_bn;                       /* its conversions                   */

/* Clock on, set up, powered up; ready t_STAB (3 us) later, VREFINT 10 us. */
static void ltic_adc_on(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    (void)RCC->APB2ENR;                          /* the clock runs before the first write */
    LTIC_ADC_COMMON->CCR = (LTIC_ADC_COMMON->CCR & ~ADC_CCR_ADCPRE)
                         | ADC_CCR_ADCPRE_0 | ADC_CCR_TSVREFE;     /* PCLK2/4, VREFINT on */
    ADC1->CR1   = 0u;                            /* 12 bits, no scan, no interrupts        */
    ADC1->SMPR1 = ADC1->SMPR1 | (7u << (3u * (LTIC_VREFINT_CH - 10u)));   /* VREFINT: 480 */
    ADC1->SMPR2 = (ADC1->SMPR2 & ~(7u << (3u * LTIC_ADC_CHANNEL)))
                | (1u << (3u * LTIC_ADC_CHANNEL));                 /* the pin: 15 cycles  */
    ADC1->SQR1  = 0u;                            /* one conversion per start               */
    ADC1->SQR3  = LTIC_ADC_CHANNEL;
    ADC1->CR2   = ADC_CR2_EOCS | ADC_CR2_ADON;
}

/* ...and left as analogRead() leaves it: reset, clock stopped. */
static void ltic_adc_off(void)
{
    ADC1->CR2 = 0u;
    RCC->APB2RSTR |=  RCC_APB2RSTR_ADCRST;
    RCC->APB2RSTR &= ~RCC_APB2RSTR_ADCRST;
    RCC->APB2ENR  &= ~RCC_APB2ENR_ADC1EN;
}

/* One conversion of the channel in SQR3: the code, or -1 if it never ends. */
static inline int32_t ltic_adc_conv(void)
{
    ADC1->CR2 = ADC_CR2_EOCS | ADC_CR2_ADON | ADC_CR2_SWSTART;
    for (uint32_t g = 0; !(ADC1->SR & ADC_SR_EOC); )
        if (++g > LTIC_ADC_GUARD) return -1;
    return (int32_t)(ADC1->DR & 0xFFFu);
}

/* VREFINT into the sampling capacitor, so that what the first conversion of
 * the pin shares with the node is the same every second. Interrupts may run:
 * none of them touches the converter. */
static int16_t ltic_precharge(void)
{
    ADC1->SQR3 = LTIC_VREFINT_CH;
    int32_t v = ltic_adc_conv();
    ADC1->SQR3 = LTIC_ADC_CHANNEL;
    return (int16_t)v;
}

/* The burst, in a critical section: LTIC_EDGE_N conversions of the pin, each
 * one's start kept in TIM2 ticks after `ref` and its length in ticks, into
 * the record LB prints. Returns how many were taken. */
static uint8_t ltic_burst(uint32_t ref)
{
    uint8_t n = 0;
    while (n < LTIC_EDGE_N) {
        uint32_t a = TIM2->CNT;
        int32_t  v = ltic_adc_conv();
        uint32_t b = TIM2->CNT;
        if (v < 0) break;
        uint32_t t = a - ref, d = b - a;
        s_ltic_burst.code[n] = (int16_t)v;
        s_ltic_burst.t[n]    = (uint16_t)(t > 65535u ? 65535u : t);
        s_ltic_burst.dur[n]  = (uint8_t)(d > 255u ? 255u : d);
        n++;
    }
    return n;
}

/* Spin, interrupts on and the scheduler held, until TIM2 reaches `at`.
 * 0 when it does, 1 if an edge came first (the capture interrupt stored a
 * new one), 2 if TIM2 does not get there. */
static int ltic_spin_to(uint32_t at)
{
    for (uint32_t g = 0; (int32_t)(TIM2->CNT - at) < 0; ) {
        if (g_pps_ccr3 != s_cap1) return 1;
        if (++g > LTIC_SPIN_GUARD) return 2;
    }
    return (g_pps_ccr3 == s_cap1) ? 0 : 1;
}

/* WAIT FOR THE EDGE AND TAKE THE BURST ON IT. vFreqRelayTask calls this in
 * place of waiting for the capture interrupt: true when the burst was taken
 * at the edge (whose interrupt has run since), false when the caller must
 * wait for the interrupt as before. LRM 0 never syncs, nor does an open GPS
 * tunnel, whose rate is the user's and may be far above 115200. */
bool ltic_edge_sync(void)
{
    if (g_ltic_read_mode != LTIC_READ_EDGE) return false;
    if (!s_cap_ok || g_pps_ccr3 != s_cap1 || (xEventGroupGetBits(xSysEvents) & EVT_TUNNEL_MODE)) {
        s_ltic_counts.untried++;
        return false;                            /* no second to go by, or an edge unread */
    }
    const uint32_t sec  = s_cap1 - s_cap0;       /* the last second, in OCXO ticks         */
    const uint32_t ms   = sec / 1000u;
    const uint32_t edge = s_cap1 + sec;          /* the next edge, to a tick or so         */
    const int32_t  rem  = (int32_t)(edge - TIM2->CNT);
    if (rem < 3 * (int32_t)ms || rem > (int32_t)sec) {
        s_ltic_counts.untried++;
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS((uint32_t)rem / ms - 1u));   /* wakes 1-3 ms before it */

    bool got = false;
    int  why;                                    /* 1 early, 2 TIM2 stuck, 3 missed */
    vTaskSuspendAll();
    ltic_adc_on();
    why = ltic_spin_to(edge - LTIC_PRECHARGE_TICKS);
    if (why == 0) {
        s_bvref = ltic_precharge();
        why = ltic_spin_to(edge - LTIC_PRE_TICKS);
        if (why == 0) {
            taskENTER_CRITICAL();                /* tick, timers, the capture: held */
            __disable_irq();                     /* ...and everything else          */
            if (g_pps_ccr3 == s_cap1) {          /* not slipped in before the mask  */
                uint32_t g = 0;
                while (!(TIM2->SR & TIM_SR_CC3IF)
                       && (int32_t)(TIM2->CNT - (edge + LTIC_WAIT_TICKS)) <= 0
                       && ++g <= LTIC_MASK_GUARD) { }
                if (TIM2->SR & TIM_SR_CC3IF) {   /* the edge, a poll or two ago */
                    s_tref = TIM2->CNT;
                    g = 0;
                    while ((int32_t)(TIM2->CNT - (s_tref + LTIC_SETTLE_TICKS)) < 0
                           && ++g <= LTIC_MASK_GUARD) { }
                    __enable_irq();              /* the pulse is over: serial and USB run */
                    s_bn = ltic_burst(s_tref);
                    got  = true;
                } else {
                    why = (g > LTIC_MASK_GUARD) ? 2 : 3;
                }
            } else {
                why = 1;
            }
            __enable_irq();
            taskEXIT_CRITICAL();                 /* ...and the capture interrupt runs here */
        }
    }
    if (got)           s_ltic_counts.caught++;
    else if (why == 1) s_ltic_counts.early++;
    else if (why == 2) s_ltic_counts.stuck++;
    else               s_ltic_counts.missed++;
    ltic_adc_off();
    xTaskResumeAll();
    return got;
}

/* THE COMMAND LINE KEEPS QUIET AROUND THE EDGE. On 04.10, with LB typed 70
 * times in under three minutes, the reading at the next edge came out +8..+20
 * ns high 30 times, and never otherwise: LB's ~3 kB were still going out on
 * the Bluetooth UART (57600 baud, ~0.5 s) when the edge came, and the bursts
 * taken then sat ~20 codes high. So the CLI holds its output from
 * LTIC_QUIET_MS before the next edge, predicted as for the burst, until
 * LTIC_QUIET_AFTER_MS after it: the Bluetooth UART's 512-byte buffer
 * (build_opt.h) is empty ~90 ms after the last line went in, and LRM 0's
 * read is over ~1 ms after the edge. Nothing is dropped; the text waits.
 * With no edge to predict from, no wait. Called by the CLI task: s_cap0 and
 * s_cap1 change once a second, and a pair read across that change fails
 * the range check, which lets one line through. */
bool ltic_quiet_now(void)
{
    const uint32_t c1 = s_cap1, c0 = s_cap0;
    if (!s_cap_ok) return false;
    const uint32_t sec = c1 - c0;
    if (sec <= FREQ_LOWER || sec >= FREQ_UPPER) return false;
    const int32_t ms = (int32_t)(sec / 1000u);
    const int32_t to = (int32_t)(c1 + sec - TIM2->CNT);       /* ticks to the next edge */
    return to < (int32_t)LTIC_QUIET_MS * ms && to > -(int32_t)LTIC_QUIET_AFTER_MS * ms;
}

/* The middle conversion - build 60's reading. */
static int16_t ltic_median(const int16_t *x, int n)
{
    static int16_t s[LTIC_EDGE_N];
    if (n <= 0) return 0;
    for (int i = 0; i < n; i++) {
        int16_t v = x[i];
        int j = i;
        while (j > 0 && s[j-1] > v) { s[j] = s[j-1]; j--; }
        s[j] = v;
    }
    return s[n / 2];
}

/* The median of v[0..n-1], which it sorts (by insertion: n is 64 at most). */
static float ltic_fmedian(float *v, int n)
{
    for (int i = 1; i < n; i++) {
        const float a = v[i];
        int j = i;
        while (j > 0 && v[j-1] > a) { v[j] = v[j-1]; j--; }
        v[j] = a;
    }
    return (n & 1) ? v[n / 2] : 0.5f * (v[n / 2 - 1] + v[n / 2]);
}

/* EVERY THIRD CONVERSION (build 71). On some bursts the conversions follow
 * each other every 16 2/3 ticks (on others every ~17.7: the converter runs
 * on the MCU's clock, not on the 10 MHz), and then every third one meets the
 * 10 MHz at the same point of its period. A detector that picks up the 10 MHz
 * edges - through a supply or a ground - then has one third of the burst off
 * by the same few codes: on Dan's board 17-30 codes high (24 and 28.10) or
 * 7.5 low (23.10), the other two thirds agreeing. Not a sine, which would
 * move all three in every burst: a burst half an hour after one of those had
 * no third off at all. Such a third pulls the line by a third of its offset -
 * by more at the edge when it fades along the burst - and swells the MAD of
 * the whole burst: on 24.10 one burst passed 13 codes high with every
 * conversion used, and one with a third 30 codes off had more than
 * LTIC_FIT_DROPS off the line one by one and was refused.
 *
 * So on the first line, before any conversion is dropped, each third's
 * residuals are taken by their median, and the third furthest from the mean
 * of the other two is left out whole if it is more than LTIC_FIT_THIRD codes
 * and LTIC_FIT_THIRD_SIG of the burst's noise from it - while those two
 * differ by no more than that, nor by more than half the distance (one third
 * off and the other two together, not three apart), and two in three of its
 * own conversions are at least half that distance out (the third off as a
 * whole, not a burst's glitches gathered in half of it). The noise is the MAD
 * about each third's own median, which the offset does not swell. Returns 1-3
 * (the third starting at conversion 0, 1 or 2), 0 for none, or -1 when a
 * third has fewer than LTIC_FIT_MIN/2 conversions to judge by; *off is the
 * furthest third's offset from the other two, in codes. What it cannot tell
 * apart: two thirds off together and one clean look like one third off the
 * other way, and the clean one is left out - the burst stands on the two, as
 * build 70's drops mostly had it stand too. */
static int ltic_third(const float *r, uint64_t use, int n, float *off)
{
    static float v[LTIC_EDGE_N];
    float gm[3];
    *off = 0.0f;
    for (int g = 0; g < 3; g++) {
        int c = 0;
        for (int i = g; i < n; i += 3) if ((use >> i) & 1u) v[c++] = r[i];
        if (c < LTIC_FIT_MIN / 2) return -1;
        gm[g] = ltic_fmedian(v, c);
    }
    int m = 0;
    for (int i = 0; i < n; i++) if ((use >> i) & 1u) v[m++] = fabsf(r[i] - gm[i % 3]);
    const float s = 1.4826f * ltic_fmedian(v, m);       /* the noise, the offsets aside */
    int w = 0; float wd = 0.0f;
    for (int g = 0; g < 3; g++) {
        const float a = gm[(g + 1) % 3], b = gm[(g + 2) % 3], o = gm[g] - 0.5f * (a + b);
        if (w == 0 || fabsf(o) > fabsf(*off)) { *off = o; wd = fabsf(a - b); w = g + 1; }
    }
    const float thr = fmaxf(LTIC_FIT_THIRD, LTIC_FIT_THIRD_SIG * s);
    if (fabsf(*off) <= thr) return 0;
    if (wd > fminf(thr, 0.5f * fabsf(*off))) return 0;    /* the other two disagree */
    const float mid = 0.5f * (gm[w % 3] + gm[(w + 1) % 3]);
    int c = 0, k = 0;
    for (int i = w - 1; i < n; i += 3)
        if ((use >> i) & 1u) { c++; if ((r[i] - mid) * *off > 0.5f * *off * *off) k++; }
    if (3 * k < 2 * c) return 0;                          /* not the whole third */
    return w;
}

/* THE LINE, READ AT THE EDGE. x against t (TIM2 ticks from the edge to each
 * conversion's start), and the line's value at t = 0 in lb->level. Float is
 * enough: the times are below 2^12, their sums below 2^18. Not inlined: its
 * frame then never stacks on analogRead()'s, which sets FreqRelay's peak.
 *
 * A conversion an interrupt stretched by more than LTIC_FIT_SLACK (d, its
 * length in ticks) is left out: when inside it the pin was sampled is not
 * known. OFF THE LINE is judged by medians, not by the rms, as in build 61:
 * two 20-code glitches inflate an rms enough to hide behind each other, and
 * four pull the whole line up. So the residuals are taken about their own
 * median, and the one furthest from it is dropped if it is more than
 * LTIC_FIT_OUTLIER and four MADs (median absolute deviations, scaled to a
 * sigma) out; then the line is refitted, up to LTIC_FIT_DROPS times.
 *
 * TWENTY (build 70; twelve from build 67, eight before). A detector that
 * picks up a square wave gets a pair of glitches at each of its edges: on
 * Dan's board 15-50 codes, the pairs about 21 us apart, four or five in a
 * 90-us burst - something outside the GPSDO switching at roughly 23 kHz.
 * Builds 67-69 put it down to the EFC PWM's carrier, which did run under EXT
 * until build 69 held that pin low (pwm_park() in gpsdo_dac.cpp); the pairs
 * stayed - 24 and 25.10, BL 100 too - and came and went with the time of
 * day (his solar inverter is the suspect). Eight drops refused a third of
 * his bursts (14.10); twelve read those, but a burst with six pairs or more
 * was still refused and the last reading kept - with whatever else is
 * refused as off the line, a fifth of his seconds over 57 hours (25.10).
 * Through this function, the two refused bursts he has sent that such pairs
 * filled (21.10, 25.10) read with 18 and 15 left out, within 0.2 codes of a
 * robust line, and the others he sent read as before. On synthetic bursts
 * (2 codes of noise, 13 to 18 glitches of 15-50 codes, four seeds of a
 * thousand) 947-1000 read within 5 codes, where twelve read 0-23. Of two
 * with every third conversion high - a 10 MHz pickup, 24.10 - one still has
 * 21 off the line and is refused; in the other the pickup fades along the
 * burst, the MAD swells with it and the whole burst passes, 13 codes high,
 * with twelve as with twenty (build 71 reads both, with that third left
 * out whole first: see ltic_third()). A clean burst drops none, so a board
 * without such a disturbance reads exactly as before (the author's: 63-64 of
 * 64 used). What twenty does not change: a burst with that many glitches may
 * now and then settle on a line a few codes off, because the MAD swells
 * with them, and it did so as often with twelve (0-94 in a thousand from 13
 * to 20 glitches, the same either way to within two). A burst begun while
 * the pulse was still dying away has up to 18 such conversions left out in
 * tools/lticsim's model and reads like a clean one (build 67: 200 bursts at
 * 1.5 codes of noise for each length up to twelve, 0.3-0.4 code median
 * error); past that its bend refuses it first, and so it does a pulse still
 * charging, as before.
 *
 * THE BEND (bend_gate, a burst taken at the edge). Read at the edge, the
 * line is carried ~50 us from the middle of the burst, and a curve in the
 * burst would be carried with it: a straight line through a parabola misses
 * it at t = 0 by (2.25 (tm/h)^2 - 0.75) q, where q is the mean residual of
 * the burst's first and last thirds less that of its middle third, tm the
 * burst's centre and h its half-length. This is for a burst unlike the
 * others - one begun before the pulse ended, or with a disturbance spread
 * across it. q is weighed against the burst's own noise, sqrt(4.5/m) of it,
 * taken from neighbouring conversions - which a curve hardly moves, where it
 * would swell the rms - so a burst is refused only if its bend is real (5
 * sigma) and worth LTIC_BEND_MAX at the edge.
 *
 * BOTH COUNTED FROM THE BOARD'S OWN BEND, bend_ref, not from none. Every
 * burst on the board bends: each conversion takes ~2.8 codes of the node's
 * charge (0.12 %), so a burst falls ~180 codes, across the converter's own
 * uneven codes, and 70 bursts caught by LB on 04.10 bent by -3.1 codes at the
 * median, spread 1.2. Counted from none, the tail of that was refused as if
 * bent - 7064 bursts in 61 380 s in build 63's counts, 11.5 %, each a
 * second of the last reading kept - while the bursts themselves looked like
 * the rest. Counted from bend_ref, none of the five LB had shown refused is,
 * and of all 70 at most one: the one a serial transmission had put ~20
 * codes high. ltic_read_fast() keeps bend_ref. A late burst is carried two
 * to four times as far, which magnifies its bend too, and it is held back
 * anyway, so it is not gated; lb->bend keeps the figure for LB either way. */
static bool __attribute__((noinline)) ltic_fit(const int16_t *x, const uint16_t *t, const uint8_t *d,
                                               int n, bool bend_gate, float bend_ref, ltic_burst_t *lb)
{
    static float rr[LTIC_EDGE_N];              /* residuals, by conversion */
    static float sr[LTIC_EDGE_N];              /* sorted, for the medians  */
    uint32_t dmin = 255u;
    for (int i = 0; i < n; i++) if (d[i] < dmin) dmin = d[i];
    uint64_t use = 0u;
    for (int i = 0; i < n; i++)
        if (d[i] <= dmin + LTIC_FIT_SLACK) use |= (uint64_t)1 << i;
    bool judged = false;                           /* the thirds, by ltic_third() */
    lb->third = -1; lb->third_off = 0.0f;
    for (int drop = 0; ; drop++) {
        int m = 0; float st = 0.0f, sx = 0.0f;
        for (int i = 0; i < n; i++)
            if ((use >> i) & 1u) { m++; st += (float)t[i]; sx += (float)x[i]; }
        if (m < LTIC_FIT_MIN) { lb->why = LTIC_WHY_FEW; return false; }
        float tm = st / (float)m, xm = sx / (float)m, stt = 0.0f, stx = 0.0f;
        for (int i = 0; i < n; i++)
            if ((use >> i) & 1u) {
                float dt = (float)t[i] - tm;
                stt += dt * dt; stx += dt * ((float)x[i] - xm);
            }
        if (!(stt > 0.0f)) { lb->why = LTIC_WHY_OTHER; return false; }   /* TIM2 not counting */
        float k  = stx / stt;                      /* codes per tick */
        float at = xm - k * tm;                    /* the line at the edge */
        float ss = 0.0f; int na = 0;
        for (int i = 0; i < n; i++)
            if ((use >> i) & 1u) {
                float r = (float)x[i] - (at + k * (float)t[i]);
                rr[i] = r; ss += r * r;
                int j = na++;
                while (j > 0 && sr[j-1] > r) { sr[j] = sr[j-1]; j--; }
                sr[j] = r;
            }
        float mr = (na & 1) ? sr[na / 2] : 0.5f * (sr[na / 2 - 1] + sr[na / 2]);
        float wr = 0.0f; int worst = -1; na = 0;
        for (int i = 0; i < n; i++)
            if ((use >> i) & 1u) {
                float a = fabsf(rr[i] - mr);
                if (a > wr) { wr = a; worst = i; }
                int j = na++;
                while (j > 0 && sr[j-1] > a) { sr[j] = sr[j-1]; j--; }
                sr[j] = a;
            }
        float mad = 1.4826f * ((na & 1) ? sr[na / 2] : 0.5f * (sr[na / 2 - 1] + sr[na / 2]));
        if (!judged) {                             /* the first line: every third conversion? */
            judged = true;
            lb->third = (int8_t)ltic_third(rr, use, n, &lb->third_off);
            if (lb->third > 0) {
                for (int i = lb->third - 1; i < n; i += 3) use &= ~((uint64_t)1 << i);
                drop = -1; continue;               /* the line again, without it: no drop spent */
            }
        }
        lb->level = at; lb->slope = k * 10.0f; lb->rms = sqrtf(ss / (float)m); lb->used = use;
        if (wr <= fmaxf(LTIC_FIT_OUTLIER, 4.0f * mad)) {
            float q3[3] = { 0.0f, 0.0f, 0.0f }, t0 = 0.0f, t1 = 0.0f, dd = 0.0f;
            int c3[3] = { 0, 0, 0 }, j = 0, ip = -1;
            for (int i = 0; i < n; i++)
                if ((use >> i) & 1u) {
                    int gi = (3 * j) / m;
                    if (j++ == 0) t0 = (float)t[i];
                    t1 = (float)t[i];
                    q3[gi] += rr[i]; c3[gi]++;
                    if (ip >= 0) { float e = rr[i] - rr[ip]; dd += e * e; }
                    ip = i;
                }
            float q  = 0.5f * (q3[0] / (float)c3[0] + q3[2] / (float)c3[2]) - q3[1] / (float)c3[1];
            float h  = 0.5f * (t1 - t0);
            float sn = sqrtf(dd / (2.0f * (float)(m - 1)));   /* noise, from neighbours */
            const float g = 2.25f * tm * tm / (h * h) - 0.75f;   /* q, as codes at the edge; > 1.5 */
            lb->bend = q * g;
            if (bend_gate && fabsf(q - bend_ref / g) > 5.0f * sn * sqrtf(4.5f / (float)m)
                && fabsf(lb->bend - bend_ref) > LTIC_BEND_MAX)
            {   lb->why = LTIC_WHY_BEND; return false; }          /* bent unlike the others */
            if (at > -0.5f && at < 4095.5f) return true;
            lb->why = LTIC_WHY_OTHER;              /* off the converter's scale */
            return false;
        }
        if (drop >= LTIC_FIT_DROPS) { lb->why = LTIC_WHY_OFF; return false; }   /* more off the line than that */
        use &= ~((uint64_t)1 << worst);            /* drop it and fit again */
    }
}

/* THE BOARD'S OWN BEND, LEARNED ONLY FROM BURSTS THAT READ THE RAMP (build
 * 65). bend_ref follows the bend of every burst taken at the edge, the
 * refused ones too, so that a change in the board can be followed - and up to
 * build 64 that meant every burst, wherever it sat. A detector against its
 * rail is not a ramp: with the picDIV not yet synced, or the phase run out of
 * the window, the pulse is still on or the capacitor is held near the top,
 * and the burst falls ~160 codes in the first 50 us and then lies flat. Its
 * "bend" is +70 codes. On 04.10 build 64's first run (2.7 h) sat like that,
 * bend_ref climbed to +20, and each time the phase did cross the window its
 * bursts (-3 to -4, the board's own) were refused as bent unlike the board's:
 * the reading stood frozen for up to 7 s at a time, published as valid. The
 * night's capture shows the same in miniature: 150 s railed before the first
 * arm, then readings frozen for 3-4 s at a time over the next seven minutes,
 * while bend_ref came back down.
 *
 * So a burst teaches only if its line reads inside the band LC measured
 * (lo..hi, in codes: zero_offset +/- 0.55 of the swept span, the window
 * ltic_phase_error_ns() calls a valid phase; without LC, only the rails are
 * left out). Each still counts for no more than LTIC_BEND_CLIP, averaged over
 * LTIC_BEND_TRACK. Pure arithmetic, so tools/lticsim runs it as it is. */
static float ltic_bend_track(float ref, float bend, float level, float lo, float hi)
{
    if (!(level >= lo && level <= hi)) return ref;      /* off the ramp: nothing to learn */
    float e = bend - ref;
    if (e >  LTIC_BEND_CLIP) e =  LTIC_BEND_CLIP;
    if (e < -LTIC_BEND_CLIP) e = -LTIC_BEND_CLIP;
    return ref + e / (float)LTIC_BEND_TRACK;
}

/* THE BOARD'S BEND MOVES WITH ITS LEVEL (build 71). On the author's board
 * the bend is not one figure: it grows as the reading falls, by ~0.19 codes
 * per code (~0.23 per ns of phase; 26-27.10, from -5 codes near 2340 to +10
 * near 2280). Near lock that is nothing, but a step in the oscillator's
 * frequency takes the phase 60-100 ns away for minutes, and bend_ref follows
 * at a thirty-second of a code a second at most: between two LB prints 16
 * minutes apart, across the two steps of 27.10, 131 bursts were refused as
 * bent unlike the board's and 77 readings kept - while the loop was bringing
 * the phase back. A model of those minutes (each second's bend from the level
 * logged, as above, 1.5 codes of scatter, the gate as in ltic_fit()) refuses
 * twice that, 270-290; with what follows, 14-21.
 *
 * So the in-band bursts' bends also go into a ring of the last LTIC_BEND_WIN,
 * and when their median is more than LTIC_BEND_MAX from bend_ref, bend_ref
 * moves there at once (*moved). Otherwise it is followed as before, so once a
 * board's bend is found, and while it stays put, it reads as in build 70 (a
 * bend more than LTIC_BEND_MAX from none is found at the fifteenth burst,
 * where build 70 crept to it). In the same model with a level that does not
 * move, fifteen bursts' median never strayed that far in twelve hours at 2.1
 * codes of scatter (the author's), and 0-12 times at 3 codes, for ~1% more
 * bursts refused; eight bursts' median strayed 170-260 times, for 14-23%
 * more. An odd count, so the median is always one burst's bend, never the
 * midpoint of two. One odd burst moves it no further than before. */
typedef struct { float b[LTIC_BEND_WIN]; uint8_t n, i; } ltic_bend_win_t;
static float ltic_bend_follow(float ref, float bend, float level, float lo, float hi,
                              ltic_bend_win_t *w, bool *moved)
{
    *moved = false;
    if (!(level >= lo && level <= hi)) return ref;      /* off the ramp: nothing to learn */
    w->b[w->i] = bend;
    w->i = (uint8_t)((w->i + 1u) % LTIC_BEND_WIN);
    if (w->n < LTIC_BEND_WIN) w->n++;
    if (w->n == LTIC_BEND_WIN) {
        static float v[LTIC_BEND_WIN];                  /* not on the task's stack */
        for (int k = 0; k < LTIC_BEND_WIN; k++) v[k] = w->b[k];
        const float med = ltic_fmedian(v, LTIC_BEND_WIN);
        if (fabsf(med - ref) > LTIC_BEND_MAX) { *moved = true; return med; }
    }
    return ltic_bend_track(ref, bend, level, lo, hi);
}

/* The band ltic_bend_track() learns in, from g_ltic, in codes. */
static void ltic_band_codes(float *lo, float *hi)
{
    float vlo = 0.02f, vhi = 3.28f;                     /* the rails, as the phase is judged */
    if (g_ltic.range_ns > 1.0f && g_ltic.ns_per_volt > 1.0f) {
        float span_v = g_ltic.range_ns / g_ltic.ns_per_volt;
        float a = g_ltic.zero_offset - 0.55f * span_v;
        float b = g_ltic.zero_offset + 0.55f * span_v;
        if (a > vlo) vlo = a;
        if (b < vhi) vhi = b;
    }
    *lo = vlo * (4096.0f / 3.3f);
    *hi = vhi * (4096.0f / 3.3f);
}

/* For LB: a copy taken with the scheduler held, so it is one burst. */
void ltic_burst_get(ltic_burst_t *out)
{
    vTaskSuspendAll();
    *out = s_ltic_burst;
    xTaskResumeAll();
}

void ltic_counts_get(ltic_counts_t *out)
{
    vTaskSuspendAll();
    *out = s_ltic_counts;
    xTaskResumeAll();
}

/* ltic_read_fast — turn this second's burst into g_ltic_voltage, from
 * vFreqRelayTask, which the GPS-PPS capture woke or which caught the edge
 * itself (synced: ltic_edge_sync() above took the burst). Reduces the burst
 * to one number, applies an outlier gate and publishes - and only THEN, with
 * GPSDO_LTIC_ACTIVE_RESET, discharges the capacitor through the pin, so the
 * next pulse charges it from 0 V (see the end of this function). Nothing
 * drives the pin before or during the read: the charge being measured is
 * never touched. */
void ltic_read_fast(bool synced)
{
    ltic_burst_t *lb = &s_ltic_burst;
    /* The edge, as the capture interrupt stored it - not CCR3, which reading
     * would clear CC3IF with. The one the last read already had means no PPS
     * came (the 2 s timeout), and then there is no second to predict from. */
    const uint32_t cap   = g_pps_ccr3;
    const bool     fresh = (cap != s_cap1);
    if (fresh) {
        s_cap0 = s_cap1; s_cap1 = cap;
        const uint32_t d = s_cap1 - s_cap0;
        s_cap_ok = (d > FREQ_LOWER && d < FREQ_UPPER);
    } else {
        s_cap_ok = false;
    }
    int32_t lag = 0;                    /* the burst's clock, s_tref, after the edge */

    if (g_ltic_read_mode == LTIC_READ_MEDIAN) {
        /* LRM 0: BUILD 60's READ, UNCHANGED - fifty microseconds, then sixteen
         * analogRead()s, their median. The scheduler is held across them: PA1
         * is ADC1_IN1 and PIN_VCTL_ADC (PB1) is ADC1_IN9 - one converter - and
         * analogRead() reconfigures it on a shared handle, not reentrantly.
         * ControlTask holds the scheduler across its own conversions for the
         * same reason, which is also what keeps the converter free whenever
         * this task takes it through its registers. */
        s_tref = fresh ? cap : TIM2->CNT;
        vTaskSuspendAll();
        delayMicroseconds(50);
        for (int i = 0; i < LTIC_OVERSAMPLE; i++) {
            uint32_t a = TIM2->CNT;
            lb->code[i] = (int16_t)analogRead(PIN_LTIC_VPHASE);
            uint32_t b = TIM2->CNT, t = a - s_tref, d = b - a;
            lb->t[i]   = (uint16_t)(t > 65535u ? 65535u : t);
            lb->dur[i] = (uint8_t)(d > 255u ? 255u : d);
        }
        xTaskResumeAll();
        s_bn = LTIC_OVERSAMPLE; s_bvref = -1; synced = false;
    } else if (!synced) {
        /* LATE: the interrupt woke the task, ~15 us after the edge or more.
         * The same burst, now, timed from the captured edge. */
        vTaskSuspendAll();
        ltic_adc_on();
        delayMicroseconds(10);                     /* t_STAB, and VREFINT's start-up */
        s_bvref = ltic_precharge();
        taskENTER_CRITICAL();
        s_tref = fresh ? cap : TIM2->CNT;
        s_bn   = ltic_burst(s_tref);
        taskEXIT_CRITICAL();
        ltic_adc_off();
        xTaskResumeAll();
    } else {
        lag = (int32_t)(s_tref - cap);             /* the poll that saw the flag */
    }

    const int n = s_bn;
    const int16_t med = ltic_median(lb->code, n);
    lb->n = (uint8_t)n; lb->median = med; lb->vref = s_bvref;
    lb->sync = synced ? 1u : 0u; lb->fit = 0u; lb->used = 0u;
    lb->level = lb->slope = lb->rms = lb->bend = lb->third_off = 0.0f;
    lb->edge = fresh ? 1u : 0u; lb->why = LTIC_WHY_NONE; lb->third = -1;
    float est = (float)med;
    bool hold = false;
    static uint8_t s_hold = 0;           /* seconds in a row the last reading was kept */
    static float   s_k    = 0.0f;        /* the last line's slope, codes per tick      */
    static bool    s_k_ok = false;
    static float   s_bend_ref = 0.0f;    /* the board's own bend, codes at the edge    */
    static ltic_bend_win_t s_bend_win;   /* the last bursts' bends (build 71)          */
    lb->bend_ref = s_bend_ref;
    if (g_ltic_read_mode == LTIC_READ_MEDIAN) {
        lb->how = LTIC_HOW_MEDIAN;
    } else if (!fresh) {
        lb->how = LTIC_HOW_NOEDGE;                 /* nothing to read it at */
        s_ltic_counts.noedge++;
    } else {
        const bool known = n > 0 && lag >= 0 && lag < (int32_t)LTIC_PRE_TICKS;
        if (known)
            for (int i = 0; i < n; i++) lb->t[i] = (uint16_t)(lb->t[i] + lag);   /* from the edge */
        lb->edge = known ? 1u : 0u;
        const bool timed = known && lb->t[0] <= LTIC_REACH_TICKS;
        const bool ok = timed && ltic_fit(lb->code, lb->t, lb->dur, n, synced, s_bend_ref, lb);
        lb->fit = ok ? 1u : 0u;
        if (!timed) lb->why = (n == 0) ? LTIC_WHY_FEW : LTIC_WHY_OTHER;   /* none, or too late */
        /* The board's own bend, from every burst taken at the edge whose bend
         * was measured - the refused ones too, or a change in it could not be
         * followed - each counting for no more than LTIC_BEND_CLIP, so one
         * odd burst moves it by a few hundredths of a code. It starts from
         * none, as build 63 counted, not from the first burst, which may be
         * an odd one; a board's -3 is within half a code ~2 minutes on. Only
         * a burst whose line reads inside LC's band counts: see
         * ltic_bend_track() for what a railed detector did to it in build 64.
         * When the last LTIC_BEND_WIN such bursts bend, by their median, more
         * than LTIC_BEND_MAX away, it moves there at once: see
         * ltic_bend_follow() for a bend that moves with the level. */
        if (synced && timed && (ok || lb->why == LTIC_WHY_BEND)) {
            float lo, hi;
            bool moved;
            ltic_band_codes(&lo, &hi);
            s_bend_ref = ltic_bend_follow(s_bend_ref, lb->bend, lb->level, lo, hi,
                                          &s_bend_win, &moved);
            if (moved) s_ltic_counts.bendjump++;
        }
        if (lb->third > 0)                  s_ltic_counts.third++;
        if (ok)                             s_ltic_counts.line++;
        else if (lb->why == LTIC_WHY_FEW)   s_ltic_counts.few++;
        else if (lb->why == LTIC_WHY_OFF)   s_ltic_counts.off++;
        else if (lb->why == LTIC_WHY_BEND)  s_ltic_counts.bend++;
        else                                s_ltic_counts.other++;
        if (ok) {
            est = lb->level; s_k = lb->slope / 10.0f; s_k_ok = true;
        } else if (known && s_k_ok && lb->t[n - 1 - n / 2] <= LTIC_CARRY_TICKS) {
            /* The median sits at the middle conversion's time down the leak:
             * carried back to the edge along the last line's slope, it stays
             * on the scale the lines are on. Not from further than 1 ms, where
             * the leak's curve would cost more than a code or two. */
            est = (float)med - s_k * (float)lb->t[n - 1 - n / 2];
        }
        if (ok && synced)                { lb->how = LTIC_HOW_LINE; s_hold = 0; }
        else if (s_hold < LTIC_HOLD_MAX) { lb->how = LTIC_HOW_HELD; s_hold++; hold = true; }
        else                             lb->how = ok ? LTIC_HOW_LINE : LTIC_HOW_REFUSED;
    }
    if (!lb->edge && n > 0)                        /* no edge: times from the first conversion */
        for (int i = n - 1; i >= 0; i--) lb->t[i] = (uint16_t)(lb->t[i] - lb->t[0]);
    if (est < 0.0f)    est = 0.0f;        /* the gate's -1 means "none yet" */
    if (est > 4095.0f) est = 4095.0f;
    lb->seq = gFreqSnap.ppscount;
    g_ltic_adc_raw = (int16_t)lroundf(est);

    /* The gate, unchanged in what it does: in codes, on the estimate. With
     * LRM 0 the estimate is the median, a whole code, and every comparison
     * comes out exactly as it did in integers. */
    static float last_ok = -1.0f, pending = -1.0f;
    int16_t thr = 120;
    if (g_ltic.range_ns > 1.0f && g_ltic.ns_per_volt > 1.0f) {
        float span_v = g_ltic.range_ns / g_ltic.ns_per_volt;
        thr = (int16_t)(0.25f * span_v * 4096.0f / 3.3f);
        if (thr < 60)  thr = 60;
        if (thr > 400) thr = 400;
    }
    float accepted;
    bool  kept = false;                       /* the reading published is not this pulse's */
    if (hold && last_ok >= 0.0f) {
        accepted = last_ok; kept = true;      /* skipped: the gate untouched */
    } else if (last_ok < 0.0f || fabsf(est - last_ok) <= (float)thr) {
        accepted = est;  pending = -1.0f;
    } else if (pending >= 0.0f && fabsf(est - pending) <= (float)thr) {
        accepted = est;  pending = -1.0f;
    } else {
        pending = est;   accepted = last_ok; kept = true;
    }
    last_ok = accepted;
    lb->accepted = accepted;
    g_ltic_adc_avg = (int16_t)lroundf(accepted);
    g_ltic_kept    = kept;
    g_ltic_voltage = (accepted / 4096.0f) * 3.3f;

    /* THE SAWTOOTH GOES WITH THE READING IT BELONGS TO. A kept reading is an
     * earlier pulse's, so it keeps that pulse's qErr too. Build 62 latched the
     * new pulse's qErr against it, so in a second in which the receiver's
     * sawtooth jumped (by up to ~20 ns) the phase jumped with it for that
     * second: 55 such spikes in its first night. */
    if (kept) {
        s_ltic_counts.kept++;
        ubx_timtp_latch_keep(gFreqSnap.ppscount);
    } else {
        s_ltic_qerr_ok = g_qerr_enable && g_qerr_valid;   /* as the next line asks */
        s_ltic_qerr_ns = ubx_timtp_correction_ns();   /* this pulse's, latched */
        /* ...and tell the loop which pulse it belongs to, so it can use THIS
         * number instead of re-deriving one that measured 3x noisier. See
         * ubx_timtp_latch(). */
        ubx_timtp_latch(gFreqSnap.ppscount);
    }
    taskENTER_CRITICAL();
    s_ltic_reading.seq++;
    s_ltic_reading.volts   = g_ltic_voltage;
    s_ltic_reading.qerr_ns = s_ltic_qerr_ns;
    s_ltic_reading.qerr_ok = s_ltic_qerr_ok;
    s_ltic_reading.kept    = kept;
    taskEXIT_CRITICAL();

#ifdef GPSDO_LTIC_ACTIVE_RESET
    /* ACTIVE DISCHARGE, FOR BOTH DETECTOR VARIANTS. We read first (above),
     * THEN pulse PA1 low to zero the cap, then hand the pin straight back to
     * analogue input, so the next pulse charges it from a clean 0 V. This
     * runs once the reading is out, under a millisecond after the edge -
     * 0.65-0.88 ms on Dan Wiering's scope (08.12, build 78; this comment
     * said ~0.2 ms): it follows the fit, so it moves with the refits a burst
     * needs and with whatever else the processor does just after the pulse.
     * By then the pulse (about a microsecond at lock, ~3 us at the edge of
     * the band) has long ended and the burst is in, and the next pulse is
     * ~1 s away.
     *
     * The current-source front end has no leakage path and needs it outright.
     * Up to build 64 this comment said the classic RC Kaashoek detector must
     * NOT be driven low, as it "self-clears through leakage" and the low pulse
     * "corrupts the charge being measured". The second was never true of a
     * discharge made after the read. The first holds only while the leak is
     * fast: on a board without a bleed resistor (the author's has none; Lars'
     * original used 1 Mohm) the leak is most likely the Schottky's reverse
     * current and whatever the pin and the board add - tens of ms at 48 C
     * (the 1.4-1.5 ms "decay" LB prints is mostly the converter's own draw) -
     * and a Schottky's reverse current falls several-fold on a cold board,
     * which could leave part of one second's charge under the next reading.
     * With the discharge every reading starts from the same 0 V, whatever
     * the temperature. */
    pinMode(PIN_LTIC_VPHASE, OUTPUT);
    digitalWrite(PIN_LTIC_VPHASE, LOW);
    delayMicroseconds(LTIC_RESET_US);
    pinMode(PIN_LTIC_VPHASE, INPUT_ANALOG);
#endif
}

/* THE PHASE AS A DISPLAY MAY REPORT IT - ONE COPY, BECAUSE TWO DISAGREED.
 *
 * The panel and the serial report each derived dph from g_ltic_voltage
 * down their own path. One disagreement was over the sawtooth latch (see
 * s_ltic_qerr_ns above); the other, which this function exists to fix,
 * is over the BAND.
 *
 * ns_per_volt is a LOCAL slope. LC reads it in a narrow window around
 * the anchor it places at 0.632*Vsat, because the ramp is V = Vsat*(1 -
 * e^(-t/tau)) and an exponential has no single slope. Far from that
 * anchor the curve flattens and a linear reading UNDERSTATES the phase;
 * past Vsat the stop pulse has missed the window entirely and the cap
 * charges on to the supply rail, at which point the number means
 * nothing whatever. The 15%..85% band is where the local slope stays
 * within about a third of its anchor value.
 *
 * The panel refuses to print outside that band — it shows "ovf" — while
 * the serial report goes on printing a number. One recorded case: after
 * switching from algorithm 13 to algorithm 7, the phase parked at a
 * reported +1085 ns with Vphase at 2.946 V, above the 2.798 V top of
 * this detector's band; the panel showed ovf for most of an hour while
 * the log kept printing +1085 ns, and because the curve compresses near
 * the rail the true phase was LARGER than the number printed. A reading
 * that is wrong is recoverable; a reading that is wrong and looks calm
 * is not.
 *
 * Returns true when the reading is inside the band the calibration
 * covers. *ns_out is written whenever LC has run, so a caller that
 * wants the number anyway still has it — but it has been told.
 *
 * NOT the loop's guard. gpsdo_algorithms.cpp's railed_now tests a
 * hard-coded 3.28 V; on a detector saturating near 2.9 V that never
 * fires, so the filter still acts on readings this function calls out
 * of band. That disagreement is real and is its own repair, deliberately
 * not made here. */
static bool ltic_display_phase(double *ns_out)
{
    if (g_ltic.ns_per_volt <= 1.0f) return false;      /* LC has not run */
    double centre = (g_ltic.zero_offset > 0.001f)
                    ? (double)g_ltic.zero_offset : 0.22;
    double vsat_est = centre / 0.63212;                /* the anchor IS 0.632*Vsat */
    double v = (double)g_ltic_voltage;
    if (ns_out) {
        /* Same convention as the loop's ltic_phase_error_ns(), including the
         * receiver sawtooth - and the LATCHED qErr, not the live global, which
         * the burst carrying TIM-TP(N+1) has usually already overwritten by the
         * time a display is drawn. See s_ltic_qerr_ns. */
        *ns_out = (v - centre) * (double)g_ltic.ns_per_volt
                  - (double)s_ltic_qerr_ns;
    }
    return (v > 0.15 * vsat_est) && (v < 0.85 * vsat_est);
}

#endif /* GPSDO_LTIC */

/* ---- Sensor objects & safe compile-time fallbacks --------------------- */
#ifdef GPSDO_AHT10
  #include <Adafruit_AHTX0.h>
  static Adafruit_AHTX0 s_aht;
  static bool s_aht_ok = false;
#else
  static const bool s_aht_ok = false;
#endif

#ifdef GPSDO_BMP280_I2C
  #include <Adafruit_BMP280.h>
  static Adafruit_BMP280 s_bmp;
  static bool s_bmp_ok = false;
#else
  static const bool s_bmp_ok = false;
#endif

#ifdef GPSDO_INA219
  #include <Adafruit_INA219.h>
  static Adafruit_INA219 s_ina;
  static bool s_ina_ok = false;
#else
  static const bool s_ina_ok = false;
#endif

#ifdef GPSDO_LM75
  static bool s_lm75_ok = false;

/* LM75-family thermometer (build 68): LM75A/B, PCT2075, TMP75/175, TMP1075 -
 * any part with the LM75's temperature register, no library needed. The idea
 * is Zsolt Zsiros's (ZsZs73), whose fork of this firmware reads one.
 *
 * Register 0 is two bytes, MSB first, two's complement and LEFT-justified:
 * 9 significant bits on the original LM75 (or a TMP75/175 at its power-up
 * resolution), 11 on an LM75A, NXP's LM75B or a PCT2075, 12 on a TMP1075. So
 * the 16-bit word over 256 is degrees on every one of them, and nothing has
 * to be configured or known about which part it is. The two bytes are read
 * in two statements, because in one expression the order of the two
 * Wire.read() calls would be unspecified. A word none of these parts could
 * have sent is refused - the read counts as failed: one with any of its low
 * four bits set (none has more than 12 bits), or outside -55..125 (their
 * own range). That also keeps most other parts strapped to 0x48 from
 * passing for a thermometer - an INA219's configuration register reads
 * 0x399F - but not every one: a converter's result (an ADS1x15's, a
 * PCF8591's) can pass, an idle ADS1x15's 0x0000 as 0 degrees (see
 * gpsdo_config.h). Caller holds xWireMutex. */
static bool lm75_read(float *out_c)
{
    Wire.beginTransmission((uint8_t)GPSDO_LM75_ADDR);
    Wire.write((uint8_t)0x00);                        /* pointer: temperature */
    if (Wire.endTransmission() != 0) return false;
    if (Wire.requestFrom((uint8_t)GPSDO_LM75_ADDR, (uint8_t)2) != 2) return false;
    uint8_t msb = (uint8_t)Wire.read();
    uint8_t lsb = (uint8_t)Wire.read();
    if (lsb & 0x0Fu) return false;
    float c = (float)(int16_t)(((uint16_t)msb << 8) | (uint16_t)lsb) / 256.0f;
    if (!(c >= -55.0f && c <= 125.0f)) return false;
    *out_c = c;
    return true;
}
#else
  static const bool s_lm75_ok = false;
#endif

/* Set true by vSensorTask once all sensor detection has completed, so the
 * TFT boot splash (in vDisplayTask) can wait briefly for valid flags. */
static volatile bool s_sensors_probed = false;

/* Which sensors answered at boot (build 72), for the holdover model: it must
 * not fit a term to an input that is not there, and an absent sensor leaves
 * its value at 0, which is a perfectly good temperature. False for every
 * sensor until the probe is done. The LM75 is the exception that is asked
 * live: g_lm75_valid already says "answered at boot and lately". */
bool sensors_present(uint8_t which)
{
    if (!s_sensors_probed) return false;
    switch (which) {
        case SENS_BMP:  return s_bmp_ok;
        case SENS_AHT:  return s_aht_ok;
        case SENS_INA:  return s_ina_ok;
        case SENS_LM75: return g_lm75_valid;
        default:        break;
    }
    return false;
}

extern float g_pressure_offset;
extern float g_altitude_offset;

/* ======================================================================
 * vSensorTask — reads slow I2C sensors every 2 s
 * ====================================================================== */
void vSensorTask(void *pvParameters)
{
    (void)pvParameters;

    /* ---- Hardware detection report (sensors) ----
     * Every optional I2C device reports both outcomes so the startup log
     * gives a complete picture of what was found on the bus.            */
#ifdef GPSDO_AHT10
    s_aht_ok = s_aht.begin();
    OUT_SERIAL.println(s_aht_ok ? "HW: AHT10/AHT20 sensor    OK  (I2C 0x38)"
                                : "HW: AHT10/AHT20 sensor    not found");
#endif
#ifdef GPSDO_BMP280_I2C
    s_bmp_ok = s_bmp.begin(0x77, 0x58);
    if (s_bmp_ok) {
        s_bmp.setSampling(Adafruit_BMP280::MODE_NORMAL,
                          Adafruit_BMP280::SAMPLING_X2,
                          Adafruit_BMP280::SAMPLING_X16,
                          Adafruit_BMP280::FILTER_X16,
                          Adafruit_BMP280::STANDBY_MS_500);
        OUT_SERIAL.println("HW: BMP280 sensor         OK  (I2C 0x77)");
    } else {
        OUT_SERIAL.println("HW: BMP280 sensor         not found");
    }
#endif
#ifdef GPSDO_INA219
    s_ina_ok = s_ina.begin();
    if (s_ina_ok) {
        s_ina.setCalibration_32V_1A();
        OUT_SERIAL.println("HW: INA219 sensor         OK  (I2C 0x40)");
    } else {
        OUT_SERIAL.println("HW: INA219 sensor         not found");
    }
#endif
#ifdef GPSDO_LM75
    /* Probed under the bus mutex, unlike the library sensors above: they
     * rely on finishing inside the 200 ms the display task waits before its
     * own I2C init, and a probe queued after them need not. No Wire.begin():
     * setup() has started the bus, and a begin() would put it back to
     * 100 kHz. ACK, a byte back AND a sane temperature: a bare ACK is not
     * proof on every core (see i2c_probe), and another part at 0x48 must not
     * pass for a thermometer (see lm75_read). */
    {
        float t = 0.0f;
        bool ok = false;
        if (xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
            ok = i2c_probe((uint8_t)GPSDO_LM75_ADDR) && lm75_read(&t);
            xSemaphoreGive(xWireMutex);
        }
        s_lm75_ok = ok;
        if (ok) { g_lm75_temp = t; g_lm75_valid = true; }
        /* One println, like the other HW: lines, with the address as it is
         * written in gpsdo_config.h, made text by the preprocessor - no
         * snprintf on this task's 384-word stack. */
        #define LM75_STR_(x) #x
        #define LM75_STR(x)  LM75_STR_(x)
        OUT_SERIAL.println(ok ? "HW: LM75 sensor           OK  (I2C " LM75_STR(GPSDO_LM75_ADDR) ")"
                              : "HW: LM75 sensor           not found (I2C " LM75_STR(GPSDO_LM75_ADDR) ")");
        #undef LM75_STR
        #undef LM75_STR_
    }
#endif

#ifdef GPSDO_LTIC
    /* Initialise PA1 as analog input */
    pinMode(PIN_LTIC_VPHASE, INPUT_ANALOG);
    /* Same interlock as everywhere else that touches ADC1: this one's value is
     * thrown away, but the conversion itself can still land in the middle of
     * ControlTask's and corrupt THAT. */
    vTaskSuspendAll();
    analogRead(PIN_LTIC_VPHASE);   /* dummy read to settle ADC mux */
    xTaskResumeAll();
    /* The first reading is the first PPS's, in vFreqRelayTask: the read is
     * timed from an edge, and that task is now its only caller. */
    /* NOT "OK": nothing here can tell a fitted ramp detector from a floating
     * pin. All this line may claim is that the firmware was built with the
     * detector path compiled in and PA1 configured for it — a board built
     * without the hardware reads this line as fine regardless. */
    OUT_SERIAL.println("HW: LTIC phase input      enabled (PA1) - needs the ramp detector hw");
#endif

    s_sensors_probed = true;   /* signal vDisplayTask the flags are valid */

    for (;;)
    {
#ifdef GPSDO_BMP280_I2C
        if (s_bmp_ok && xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            g_bmp_temp = s_bmp.readTemperature();
            float raw_pres = s_bmp.readPressure();
            g_bmp_pres = (raw_pres + g_pressure_offset) / 100.0f;
            xSemaphoreGive(xWireMutex);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
#endif
#ifdef GPSDO_AHT10
        if (s_aht_ok && xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            sensors_event_t hum, tmp;
            s_aht.getEvent(&hum, &tmp);
            g_aht_temp = tmp.temperature;
            g_aht_humi = hum.relative_humidity;
            xSemaphoreGive(xWireMutex);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
#endif
#ifdef GPSDO_INA219
        if (s_ina_ok && xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            g_ina_volt = s_ina.getBusVoltage_V();
            g_ina_curr = s_ina.getCurrent_mA();
            xSemaphoreGive(xWireMutex);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
#endif
#ifdef GPSDO_LM75
        /* A failed read keeps the last value for two more passes, then the
         * report says "---" (three misses: 6 s without an answer). */
        if (s_lm75_ok && xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            static uint8_t misses = 0;
            float t = 0.0f;
            bool ok = lm75_read(&t);
            xSemaphoreGive(xWireMutex);
            if (ok) { g_lm75_temp = t; g_lm75_valid = true; misses = 0; }
            else if (misses < 255u && ++misses >= 3u) g_lm75_valid = false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
#endif
#ifdef GPSDO_LTIC
        /* Vphase is read in vFreqRelayTask at the PPS edge itself
         * (ltic_edge_sync / ltic_read_fast). This 2 s loop is far too coarse
         * for a charge that leaks away within tens of ms, and an open-drain
         * discharge here would corrupt the charge being measured, so the
         * read/discharge is disabled; the flag is kept only for compatibility. */
        g_ltic_must_read = false;
#endif
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/* ======================================================================
 * Uptime — counted from the PPS, formatted on demand
 *
 * See the block comment on Uptime_t in gpsdo_state.h for the measurement that
 * motivated this and the reason the two writers need no lock.
 * ====================================================================== */
extern SemaphoreHandle_t xTwoHzSemaphore;

/* Seconds between MCU-clock checks. 1024 rather than 1000 so the ppm is a
 * shift, and long enough that the 1 ms resolution of millis() contributes
 * under 1 ppm to the result. */
#define UP_CLKCHK_S   1024u

/* Advance the clock one second on a VALIDATED PPS.
 *
 * Called from the frequency task at the point where ppscount is
 * incremented, i.e. only for a pulse whose interval the OCXO measured as
 * plausible. A spurious edge or a lost fix therefore does not move the
 * clock; the holdover path below picks it up 1.5 s later instead.
 *
 * When the clock last advanced, from EITHER path, in millis(). This is
 * the whole of the shared state: ONE anchor, not one per source.
 *
 * A separate holdover baseline, reset on every PPS, was tried and
 * rejected: a single missed pulse then drops a whole second, because
 * the holdover path wakes 1.5 s later, finds no baseline, starts a
 * fresh one and credits nothing — simulated at 2% of pulses missing
 * over an hour, that loses 77 seconds, worse than the free-running
 * counter it replaced. Anchoring both paths to the same instant fixes
 * it: the holdover path adds whole seconds measured FROM THE LAST ONE
 * COUNTED, wherever it came from, so a gap in the pulses is made up
 * rather than skipped, and the next pulse re-anchors the phase to GPS.
 *
 * The handover is also the one place a second can be counted TWICE:
 * holdover credits a second, the first pulse back arrives 300 ms later
 * and credits another, and one second of wall time has become two. A
 * second is worth crediting at most once, so require 750 ms since the
 * last one: no real pulse ever fails that, pulses being 1000 ms apart,
 * and exactly the one pulse that lands inside a holdover second does.
 * (500 ms was tried first and let the case through: a traced handover
 * put the holdover tick at 10501 ms and the first pulse at 11001,
 * exactly on the boundary.) */
static uint32_t s_up_last_ms = 0;

static inline void up_advance(uint32_t at_ms)
{
    gUpSecs++;
    s_up_last_ms = at_ms ? at_ms : 1u;   /* 0 is the "never" sentinel */
}

void uptime_tick_pps(void)
{
    uint32_t now = millis();
    if (s_up_last_ms == 0u || (uint32_t)(now - s_up_last_ms) >= 750u)
        up_advance(now);
    gUpPpsMs = now ? now : 1u;           /* 0 is reserved for "no PPS yet" */

    /* MCU clock against GPS, as a by-product. millis() runs on the same clock
     * as everything else the MCU times, and the PPS is the reference, so the
     * difference over a known number of pulses IS the ppm error. Reported by
     * the CLI; nothing in the loop uses it. */
    static uint32_t chk_ms      = 0;
    static uint32_t chk_cnt     = 0;
    static uint32_t chk_last_ms = 0;

    const uint32_t interval_ms = gUpPpsMs - chk_last_ms;
    const bool continuous =
        chk_last_ms != 0u &&
        interval_ms >= 900u &&
        interval_ms <= 1100u;

    chk_last_ms = gUpPpsMs;

    /* A pulse missing, or one taken too early or too late, spoils the window
     * it falls in: the window starts again from this pulse. The value of the
     * last complete window stays (build 79) - SW's figure is always that of
     * the last complete window anyway, and the next one replaces it. Clearing
     * it, as up to build 78, made SW say "measuring" for 17 minutes after a
     * pulse that was only handled late: a frequency task held up a few hundred
     * ms (a flash erase, say) gives intervals of 1300 and 700 ms. Agreed with
     * Zsolt Zsiros in the review of his PR #5. */
    if (chk_ms == 0u || !continuous) {
        chk_ms  = gUpPpsMs;
        chk_cnt = 0u;
        return;
    }
    if (++chk_cnt >= UP_CLKCHK_S) {
        uint32_t elapsed = gUpPpsMs - chk_ms;        /* MCU ms over 1024 GPS s */
        int32_t  err     = (int32_t)elapsed - (int32_t)(UP_CLKCHK_S * 1000u);
        gMcuPpm  = (err * 1000) / (int32_t)UP_CLKCHK_S;   /* err/1.024e6 * 1e6 */
        chk_ms   = gUpPpsMs;
        chk_cnt  = 0u;
    }
}

/* Format the counter. Pure function of gUpSecs — no shared state, no lock, so
 * the caller gets the value as it is at the moment it asks rather than as some
 * other task last left it. That is what removes the beat: the report task
 * calls this on the same PPS that advanced the counter. */
void uptime_snapshot(Uptime_t *out)
{
    uint32_t t = gUpSecs;

    uint32_t days  = t / 86400u; t -= days * 86400u;
    uint8_t  hours = (uint8_t)(t / 3600u); t -= (uint32_t)hours * 3600u;
    uint8_t  mins  = (uint8_t)(t / 60u);
    uint8_t  secs  = (uint8_t)(t - (uint32_t)mins * 60u);

    out->days  = (uint16_t)days;
    out->hours = hours;
    out->mins  = mins;
    out->secs  = secs;

    out->time_str[0] = '0' + hours / 10;
    out->time_str[1] = '0' + hours % 10;
    out->time_str[2] = ':';
    out->time_str[3] = '0' + mins  / 10;
    out->time_str[4] = '0' + mins  % 10;
    out->time_str[5] = ':';
    out->time_str[6] = '0' + secs  / 10;
    out->time_str[7] = '0' + secs  % 10;
    out->time_str[8] = '\0';

    /* Three digits is 2.7 years; clamp rather than print a wrapped number that
     * looks like a fresh boot. */
    uint32_t d = (days > 999u) ? 999u : days;
    out->days_str[0] = '0' + (char)(d / 100u);
    out->days_str[1] = '0' + (char)((d % 100u) / 10u);
    out->days_str[2] = '0' + (char)(d % 10u);
    out->days_str[3] = 'd';
    out->days_str[4] = '\0';
}

/* ======================================================================
 * vUptimeTask — HOLDOVER ONLY. The PPS advances the clock whenever there is
 * one; this task exists so that losing GPS stops the discipline, not the
 * clock.
 *
 * Counting here unconditionally, and dropping the second outright when the
 * uptime mutex was busy, was tried and rejected: a `continue` on a 5 ms
 * timeout left no record that a tick had been owed. There is no mutex here
 * to miss, and the catch-up loop below settles a backlog rather than
 * discarding it, so nothing here can silently drop a second.
 * ====================================================================== */
void vUptimeTask(void *pvParameters)
{
    (void)pvParameters;

    /* What is counted below is elapsed milliseconds, not a parity of 2 Hz
     * ticks: xTwoHzSemaphore is a BINARY semaphore, so a give that arrives
     * before the previous take is simply dropped, which would invert a
     * parity filter and shift the whole clock by half a second. Counting
     * elapsed time instead means a missed tick, a late tick or a doubled
     * tick all come out the same. */
    for (;;)
    {
        xSemaphoreTake(xTwoHzSemaphore, portMAX_DELAY);

        /* Before the PPS test below, not after: this loop skips its body
         * whenever the PPS has already counted the second, and the load
         * measurement must not skip with it. */
        cpu_second_tick();

        uint32_t last = gUpPpsMs;
        if (last != 0u && (millis() - last) < 1500u)
            continue;                     /* the PPS has this second */

        /* Holdover, or the first seconds of a cold boot. Count from the
         * crystal and remember when, so a long stall — a blocked task, a
         * flash erase — is made up rather than lost. */
        uint32_t now = millis();
        if (s_up_last_ms == 0u) {
            /* Cold boot, before anything has been counted: there is no elapsed
             * time to make up, so set the anchor and credit nothing. */
            s_up_last_ms = now ? now : 1u;
            continue;
        }
        /* Whole seconds since the last one counted, anchored to that instant so
         * the remainder is carried rather than discarded. A missed tick, a late
         * tick or a doubled tick all come out the same, and a task stalled for a
         * minute makes the minute up. */
        while ((int32_t)(now - s_up_last_ms) >= 1000)
            up_advance(s_up_last_ms + 1000u);
    }
}

/* ======================================================================
 * Serial report helpers
 *
 * All output is assembled into a static buffer (SBUF_SIZE bytes) and
 * flushed by report_write(), which writes it out in bounded chunks
 * rather than one blocking call (see below).
 * ====================================================================== */

#if defined(GPSDO_BLUETOOTH_PARALLEL)
  #define REPORT_SERIAL g_tee
#elif defined(GPSDO_BLUETOOTH)
  #define REPORT_SERIAL Serial2
#else
  #define REPORT_SERIAL Serial
#endif

/* 800, not 640 (build 72): the human report with everything on - TL 1,
 * algorithm 13 in a holdover, every sensor, the LM75 - comes to about 640
 * characters, and sa() below stops short of the end, so a report that long
 * lost its tail. */
#define SBUF_SIZE 800

/* What sa() leaves free at the end. The reports also write single characters
 * straight into the buffer - separators, the two-digit fields of s2(), the
 * line ends - and those are not bounded one by one. With the old margin of
 * two, a human report that had filled the buffer still wrote its three line
 * ends: four bytes past the end. The margin is now more than ALL the single
 * characters either report writes (37 in the tab report, 24 in the human
 * one), so no report can pass the end wherever it fills up; report_test
 * counts them in this file and fails if one is added past the margin. */
#define SBUF_TAIL 48

/* Append a C-string */
static int sa(char *buf, int pos, const char *s)
{
    while (*s && pos < SBUF_SIZE - SBUF_TAIL) buf[pos++] = *s++;
    return pos;
}

/* Append a decimal integer */
static int si(char *buf, int pos, int32_t v)
{
    static char tmp[14];
    ltoa((long)v, tmp, 10);
    return sa(buf, pos, tmp);
}

/* Append unsigned 64-bit */
/* Append a uint64_t in decimal.
 *
 * Up to build 79 this printed the high and the low 32-bit word side by side,
 * "%lu%010lu": hi * 10^10 + lo, where the number is hi * 2^32 + lo. Right only
 * below 2^32 - and the RD report's cumulative count (its fourth column) passes
 * that 429.5 s after boot, and from then on jumped by 10^10 - 2^32 =
 * 5 705 032 704 at every TIM2 overflow. Seen in Dan Wiering's LC log; only
 * the printout was wrong, the count itself never was. newlib-nano's printf
 * has no %llu, so the digits are made here, last one first. Static, as
 * before, to keep it off the stack of the task that prints the report. */
static int su64(char *buf, int pos, uint64_t v)
{
    static char tmp[21];                 /* 2^64 - 1 has 20 digits */
    int i = (int)sizeof(tmp) - 1;
    tmp[i] = '\0';
    do {
        tmp[--i] = (char)('0' + (unsigned)(v % 10u));
        v /= 10u;
    } while (v != 0u && i > 0);
    return sa(buf, pos, &tmp[i]);
}

/* Append double with given decimal places */
static int sd(char *buf, int pos, double v, int dec)
{
    /* dtostrf: Arduino-native, always safe with newlib-nano.
     * Width=-1 = minimum width (no padding). */
    static char tmp[32];
    dtostrf(v, -1, dec, tmp);
    return sa(buf, pos, tmp);
}

/* Append two-digit zero-padded uint8 */
static int s2(char *buf, int pos, uint8_t v)
{
    buf[pos++] = '0' + v / 10;
    buf[pos++] = '0' + v % 10;
    return pos;
}

/* Write a report without ever blocking the caller for long.
 *
 * STM32duino's USBSerial::write() loops while the transmit queue is full
 * for as long as the host is connected. A host that has enumerated the
 * CDC port but is not draining it — a closed terminal, a Windows box
 * that opened the port and walked away, a suspended `screen` session —
 * therefore stops the calling task dead, inside the write, after the
 * mutex is taken. The 30 ms mutex timeout does not help: the block is
 * on the far side of it.
 *
 * The task that calls this is vDisplayTask, which also drives the OLED,
 * the LCD, the TM1637 and the TFT, so the visible symptom of "USB
 * connected, host not reading" is that the DISPLAY FREEZES — which reads
 * as a crashed board and is nothing of the kind, matching a board that
 * ran fine until a USB cable went in.
 *
 * Asking availableForWrite() once and dropping the whole report when it
 * returned less than the report size was tried and rejected: the CDC
 * transmit queue is USB_FS_MAX_PACKET_SIZE *
 * CDC_TRANSMIT_QUEUE_BUFFER_PACKET_NUMBER = 64 * 2 = 128 bytes, the
 * report is 400+, so room was always less than n and no report ever
 * went out over USB CDC — while a UART with the 512-byte TX buffer of
 * build_opt.h happened to fit, making the failure look
 * configuration-dependent. (Two packets is the core's default; build_opt.h
 * has since raised it to 16, a 1024-byte queue, which the chunked write
 * below does not depend on.)
 *
 * So write in CHUNKS no larger than what the port says it can take now,
 * and give up on the remainder after the port's budget. A draining
 * host empties the 128-byte queue in well under a millisecond of
 * polling, so the whole report goes out in a few iterations; a host
 * that is not reading stalls the first chunk and the tail is dropped —
 * the intended behaviour, because telemetry is a live stream, not a
 * log, and the next report is a second away. HardwareSerial::write()
 * blocks rather than drops when its buffer fills, but a room-sized
 * chunk never asks it to.
 *
 * (On the first paragraph, as of build 68: in the current core "connected"
 * is CDC_connected() - configured, the host's DTR set and no transfer
 * stalled for more than 3 ms - so a host that stops polling releases
 * write() within ~3 ms, and with no terminal open it writes nothing at all.
 * A host that keeps reading slowly can still hold it, and older cores did
 * not make all of these checks.)
 *
 * TWO PORTS, TWO WRITES (build 68). With GPSDO_BLUETOOTH_PARALLEL the report
 * went through the tee, whose availableForWrite() takes a zero from one port
 * as no constraint from that side and answers with the other's room. From
 * the CDC a zero means a full queue, so the tee then wrote the chunk to BOTH
 * ports - USBSerial::write() into the full queue, for as long as it keeps
 * trying, with the Bluetooth copy waiting behind it. Found by Zsolt Zsiros
 * (ZsZs73) in his fork of this firmware. So each port is written on its own,
 * Bluetooth first, each with its own budget: 25 ms for the CDC, as before,
 * and 200 ms for the UART, which drains at its baud rate whoever is
 * listening (57600 baud: ~5.8 bytes/ms, so 200 ms carries a whole report
 * even behind a full buffer). The offset moves by what write() says it
 * took, not by what it was offered, and a write that takes NOTHING ends
 * that port's attempt at once: HardwareSerial never refuses a chunk that
 * fits its room, so a zero is a USBSerial with no host to send to (no DTR,
 * not configured) or a stalled transfer - retrying it would only burn the
 * budget, every second, on every board with nothing on its USB port. */
#define REPORT_USB_BUDGET_MS  25u
#define REPORT_BT_BUDGET_MS  200u
static bool report_write_one(Stream &port, const uint8_t *buf, int n,
                             uint32_t budget_ms)
{
    if (n <= 0) return true;
    uint32_t t0 = millis();
    int off = 0;
    while (off < n) {
        int room = port.availableForWrite();
        /* room == 0 is ambiguous: a FULL CDC queue reports 0, and so would a
         * port that cannot answer. Every port this firmware ships —
         * HardwareSerial, USBSerial, TeeSerial — answers properly, so treat
         * 0 as "full right now", yield, and let the budget decide. Never
         * blind-write the rest: on a full CDC queue USBSerial::write() loops
         * for as long as the host stays connected, which is the freeze this
         * wrapper exists to prevent. */
        if (room > 0) {
            int chunk = (room < (n - off)) ? room : (n - off);
            size_t took = port.write(buf + off, (size_t)chunk);
            if (took == 0) return false;    /* no host, or a stalled CDC */
            off += (int)took;
        } else {
            taskYIELD();
        }
        if (off < n && (millis() - t0) >= budget_ms)
            return false;               /* tail dropped, display must live */
    }
    return true;
}

static bool report_write(const uint8_t *buf, int n)
{
#if defined(GPSDO_BLUETOOTH_PARALLEL)
    /* g_tee is (Serial, Serial2): port_b() the Bluetooth UART, first, and
     * port_a() the USB CDC. */
    bool bt_ok  = report_write_one(g_tee.port_b(), buf, n, REPORT_BT_BUDGET_MS);
    bool usb_ok = report_write_one(g_tee.port_a(), buf, n, REPORT_USB_BUDGET_MS);
    return bt_ok && usb_ok;
#elif defined(GPSDO_BLUETOOTH)
    return report_write_one(REPORT_SERIAL, buf, n, REPORT_BT_BUDGET_MS);
#else
    return report_write_one(REPORT_SERIAL, buf, n, REPORT_USB_BUDGET_MS);
#endif
}

/* ---- Tab-delimited report -------------------------------------------- */
static void print_tab_report(const GpsData_t *g, const FreqSnap_t *f,
                              const CtrlData_t *c, const Uptime_t *u)
{
    static uint64_t line_no = 0;
    static char buf[SBUF_SIZE];
    int p = 0;

    p = su64(buf, p, ++line_no);                    buf[p++] = '\t';
    p = si  (buf, p, g->day);                       buf[p++] = '/';
    p = si  (buf, p, g->month);                     buf[p++] = '/';
    p = si  (buf, p, g->year);                      buf[p++] = ' ';
    p = s2  (buf, p, g->hours);                     buf[p++] = ':';
    p = s2  (buf, p, g->mins);                      buf[p++] = ':';
    p = s2  (buf, p, g->secs);                      buf[p++] = '\t';
    p = sa  (buf, p, u->days_str);                  buf[p++] = ' ';
    p = sa  (buf, p, u->time_str);                  buf[p++] = '\t';
    p = su64(buf, p, f->fcount64);                  buf[p++] = '\t';
    p = su64(buf, p, f->calcfreq64);                buf[p++] = '\t';
    /* AN AVERAGE THAT DOES NOT EXIST YET IS NOT ZERO.
     *
     * These five fields were printed unconditionally, but gpsdo_calc_averages()
     * only computes each one once its window has filled — before that they hold
     * the 0.0 they were initialised with. The human report has always gated
     * them on the same flags; this one did not, so the first 10, 100, 1000,
     * 10 000 and 20 000 seconds of every log carried a hard 0.0 in the
     * corresponding column. Plotted, that is not a gap: it is an oscillator
     * reading zero hertz, and it rescales the axis so that everything after it
     * is a flat line.
     *
     * An EMPTY FIELD is the fix rather than a sentinel number. The separators
     * still go down, so the column count never changes and anything already
     * parsing this file keeps working; gnuplot, pandas and every spreadsheet
     * read an empty field between two tabs as missing data, which is what it
     * is. A sentinel — nan, -1, 99999 — would have been one more value to
     * explain to whoever plots it next. */
    if (f->full10)    { p = sd(buf, p, f->avg10,    1); }  buf[p++] = '\t';
    if (f->full100)   { p = sd(buf, p, f->avg100,   2); }  buf[p++] = '\t';
    if (f->full1000)  { p = sd(buf, p, f->avg1000,  3); }  buf[p++] = '\t';
    if (f->full10000) { p = sd(buf, p, f->avg10000, 4); }  buf[p++] = '\t';
    if (f->full20000) { p = sd(buf, p, f->avg20000, 5); }  buf[p++] = '\t';
    p = si  (buf, p, g->sats);                      buf[p++] = '\t';
    /* Tab format keeps numeric HDOP (99.99 in Time Mode) for machine
     * parsing/plotting; the human-readable report shows HDOP:TIME. */
    p = sd  (buf, p, (double)g->hdop/100.0, 2);     buf[p++] = '\t';
    p = si  (buf, p, c->pwm_output);                buf[p++] = '\t';
    p = sd  (buf, p, (c->avg_vctl_adc/4096.0)*3.3*g_adc_vdiv, 3);  buf[p++] = '\t';
    p = sd  (buf, p, (c->avg_vcc_adc /4096.0)*3.3*2.0, 2);    buf[p++] = '\t';
    /* 0.000 with no reading (a build without GPSDO_VDD, the first pass after
     * boot): 1.21*4096/0 is infinite, and printed as a number it is garbage
     * in the column. The panels have had this test all along. */
    p = sd  (buf, p, (c->avg_vdd_adc > 0) ? (1.21*4096.0)/(double)c->avg_vdd_adc : 0.0, 3); buf[p++] = '\t';
    p = sd  (buf, p, g_bmp_temp, 1);                buf[p++] = '\t';
    p = sd  (buf, p, g_bmp_pres, 1);                buf[p++] = '\t';
    p = sd  (buf, p, g_aht_temp, 1);                buf[p++] = '\t';
    p = sd  (buf, p, g_aht_humi, 1);                buf[p++] = '\t';
    p = sd  (buf, p, g_ina_volt, 2);                buf[p++] = '\t';
    p = sd  (buf, p, g_ina_curr, 0);                buf[p++] = '\t';
#ifdef GPSDO_LTIC
    /* Vphase as 12-bit ADC value (matches André's original TIC column) */
    p = si(buf, p, g_ltic_adc_avg);
#else
    buf[p++] = '0';   /* TIC placeholder — GPSDO_LTIC not enabled */
#endif
    buf[p++] = '\r';  buf[p++] = '\n';

    if (xSemaphoreTake(xSerialMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        report_write((const uint8_t *)buf, p);
        xSemaphoreGive(xSerialMutex);
    }
}

/* ---- Human-readable report ------------------------------------------- */
static void print_human_report(const GpsData_t *g, const FreqSnap_t *f,
                                const CtrlData_t *c, const Uptime_t *u)
{
    static char buf[SBUF_SIZE];
    int p = 0;

    /* Uptime + UTC date and time */
    p=sa(buf,p,"Up: "); p=sa(buf,p,u->days_str); buf[p++]=' ';
    p=sa(buf,p,u->time_str);
    if (g->valid) {
        p=sa(buf,p,"  UTC: ");
        p=si(buf,p,g->day);   buf[p++]='/';
        p=si(buf,p,g->month); buf[p++]='/';
        p=si(buf,p,g->year);  buf[p++]=' ';
        p=s2(buf,p,g->hours); buf[p++]=':';
        p=s2(buf,p,g->mins);  buf[p++]=':';
        p=s2(buf,p,g->secs);
    }
    buf[p++]='\r'; buf[p++]='\n';

    /* GPS position */
    if (g->pos_valid) {
        p=sa(buf,p,"Lat: "); p=sd(buf,p,g->lat,6);
        p=sa(buf,p," Lon: "); p=sd(buf,p,g->lon,6);
        p=sa(buf,p," Alt: "); p=sd(buf,p,(double)g->alt + (double)g_altitude_offset,1);
        p=sa(buf,p,"m Sat:"); p=si(buf,p,g->sats);
        if (g->time_mode) { p=sa(buf,p," HDOP:TIME"); }
        else { p=sa(buf,p," HDOP:"); p=sd(buf,p,(double)g->hdop/100.0,2); }
        buf[p++]='\r'; buf[p++]='\n';
    } else {
        p=sa(buf,p,"GPS: no position fix yet\r\n");
    }

    /* Frequency */
    p=sa(buf,p,"Freq: ");
    if (f->calcfreq64 > 0) { p=su64(buf,p,f->calcfreq64); p=sa(buf,p," Hz"); }
    else                   { p=sa(buf,p,"---"); }
    if (f->full10)    { p=sa(buf,p,"  10s:");  p=sd(buf,p,f->avg10,   1); }
    if (f->full100)   { p=sa(buf,p," 100s:");  p=sd(buf,p,f->avg100,  2); }
    if (f->full1000)  { p=sa(buf,p,"  1ks:");  p=sd(buf,p,f->avg1000, 3); }
    if (f->full10000) { p=sa(buf,p," 10ks:");  p=sd(buf,p,f->avg10000,4); }
    buf[p++]='\r'; buf[p++]='\n';

    /* PWM / Vctl */
    p=sa(buf,p,"PWM:"); p=si(buf,p,c->pwm_output);
    p=sa(buf,p,"  Vctl:"); p=sd(buf,p,((double)c->avg_vctl_adc/4096.0)*3.3*g_adc_vdiv,3);
    p=sa(buf,p,"V");
    /* Test mode (TEST, build 72) before all: the loop is off, whatever else. */
    if (g_test_mode) p=sa(buf,p," TEST");
    else if (c->holdover_mode) p=sa(buf,p," [HOLDOVER]");
    /* The loop going from one end of the DAC to the other with no lock
     * between (build 65, health_watch_loop): in the trend word's place, one
     * token, so a parser that takes the last word of the line - the tuner -
     * shows it as it would any other state. */
    else if (health_rails_alarm()) p=sa(buf,p," RAILS");
    else { p=sa(buf,p," "); p=sa(buf,p,c->trendstr); }
    /* live self-learning telemetry: always shown when LRN is on, so the user
     * can see it is active even before it has gathered enough to act on */
    if (g_lrn_enable) {
        /* algorithm number + short name, so the log says which loop is learning */
        static const char *algo_name[] = {
            "primitive", "forced-drift", "random-walk", "FLL-PID-man",
            "PLL-PI-man", "PLL-PID-man", "FLL-PID-gen", "PLL-PID-gen",
            "hybrid-FLL-PLL", "NN-MLP", "LTIC-3stage", "LTIC-Lars",
            "multi-level", "kalman" };
        p=sa(buf,p,"\r\nLearn: algo="); p=si(buf,p,c->active_algo);
        p=sa(buf,p," (");
        p=sa(buf,p,(c->active_algo <= 13) ? algo_name[c->active_algo] : "?");
        p=sa(buf,p,")");

        if (c->active_algo == 11) {
            /* Algo 11 (LTIC-Lars) runs its own PI loop and does NOT use the LRN
             * feed-forward, so reporting drift/slope/damp here would be stale and
             * misleading. Show what actually steers it: the frequency scale in
             * use (auto from CT, or manual LG) and the filtered phase. */
            p=sa(buf,p," gain=");
            if (g_lars_gain_auto) p=sa(buf,p,"auto");
            else                  p=sd(buf,p,(double)g_lars.gain,3);
            p=sa(buf,p," scale="); p=sd(buf,p,(double)g_lars_scale,0);
            p=sa(buf,p," phase="); p=sd(buf,p,(double)g_lars_phase_filt,1);
            p=sa(buf,p,"ns "); p=sa(buf,p, g_lars_locked ? "LOCK" : "acq");
        } else if (c->active_algo == 12) {
            /* Algo 12 has no phase detector and no LRN feed-forward. What matters
             * is the raw count error it accumulates and which level last acted:
             * a low level means it is correcting often, a high one that it has
             * settled and is averaging for longer before touching anything. */
            /* static, NOT a local. The stack frame of this function is sized at
             * compile time, so a struct declared in a branch that never executes
             * still reserves its space on every call — and this runs inside
             * vDisplayTask, which also carries four snapshot structs and
             * TFT_eSPI's font rendering. Twenty bytes was enough to take the
             * display task over its stack and the symptom was a white screen:
             * the task died before tft.init() ever ran. Only this task calls it,
             * so static costs nothing and is safe. */
            static mlacc_stats_t m;
            mlacc_get_stats(&m);
            p=sa(buf,p," ph="); p=si(buf,p,(int)g_last_offset); p=sa(buf,p,"ns");
            p=sa(buf,p," level="); p=si(buf,p,(int)m.last_action);
            p=sa(buf,p," corr="); p=si(buf,p,(int)m.corrections);
            p=sa(buf,p," arm="); p=si(buf,p,(int)m.arms);
            p=sa(buf,p," sig="); p=si(buf,p,(int)m.sigma_ns); p=sa(buf,p,"ns");
            p=sa(buf,p," zc="); p=si(buf,p,(int)m.zero_cross);
            p=sa(buf,p," secs="); p=si(buf,p,(int)m.seconds);
            /* The loop's own estimate of the phase, appended AT THE END on
             * purpose: every reader of this line searches for its field rather
             * than counting them, but inserting one in the middle is still the
             * change that silently breaks somebody's regex. `ph` above is the
             * raw reading; this is what the accumulator believes after
             * averaging 2^level of them, and the gap between the two is the
             * noise the algorithm exists to remove. */
            p=sa(buf,p," est="); p=sd(buf,p,(double)m.est_ns,1); p=sa(buf,p,"ns");
        } else if (c->active_algo == 13) {
            /* Algo 13 (Kalman). What matters is the ESTIMATE, not this second's
             * reading: the phase and frequency the filter believes, how well it
             * believes the phase (sigma), and whether it is being fed at all.
             * static for the same stack reason as the algo-12 block above. */
            static kf_stats_t k;
            kf_get_stats(&k);
            p=sa(buf,p," ph="); p=sd(buf,p,(double)k.phase_ns,1); p=sa(buf,p,"ns");
            p=sa(buf,p," f="); p=sd(buf,p,(double)k.freq_ns_s * 1000.0,2);
            p=sa(buf,p,"ps/s sig="); p=sd(buf,p,(double)k.sigma_ns,2);
            p=sa(buf,p,"ns R="); p=sd(buf,p,(double)k.r_ns,2);
            p=sa(buf,p," rej="); p=si(buf,p,(int)k.rejects);
            /* The rate, not just the total: a gate quietly discarding a ninth
             * of the readings is the kind of thing a cumulative counter hides
             * for twelve hours. Only shown once it is worth looking at. */
            if (k.rej_pct >= 0.5f) { p=sa(buf,p,"("); p=sd(buf,p,(double)k.rej_pct,1); p=sa(buf,p,"%)"); }
            if (k.r_pinned) p=sa(buf,p," Rpin");
            /* KF in force of KC (build 69): a disturbance is being nulled. */
            if (k.dist) p=sa(buf,p," KF");
            if (k.arms) { p=sa(buf,p," arm="); p=si(buf,p,(int)k.arms); }
            if (k.holdover_s) { p=sa(buf,p," HOLD="); p=si(buf,p,(int)k.holdover_s);
                                p=sa(buf,p,"s"); }
        } else if (c->active_algo == 10) {
            /* Algo 10 (LTIC three-stage): its state is what this line has
             * room for. It does run on the LRN feed-forward too — the learned
             * drift and damping are applied in every state and learned in
             * LOCK (lrn_update_ef in ltic_three_stage), which is why LRN 0|1|R
             * matters here — and LRN with no argument prints them. */
            static const char *ltic_st[] = { "ACQ", "DPLL", "LOCK" };
            uint8_t st = g_ltic.state;
            p=sa(buf,p," state="); p=sa(buf,p,(st <= 2) ? ltic_st[st] : "?");
        } else {
            /* Algorithms 3-9 use the LRN self-learning feed-forward. */
            p=sa(buf,p," drift="); p=sd(buf,p,(double)g_lrn_drift,1);
            p=sa(buf,p,"LSB slope="); p=sd(buf,p,(double)g_lrn_slope_ns_s,3);
            p=sa(buf,p,"ns/s damp="); p=sd(buf,p,(double)g_lrn_damp,3);
            if (g_lrn_osc_period) { p=sa(buf,p," osc="); p=si(buf,p,g_lrn_osc_period);
                                    p=sa(buf,p,"s/"); p=sd(buf,p,(double)g_lrn_osc_amp_ns,1); p=sa(buf,p,"ns"); }
            else                  { p=sa(buf,p," (gathering)"); }
            if (c->active_algo == 9) {   /* NN learned oscillator tempco */
                p=sa(buf,p," tempco="); p=sd(buf,p,(double)g_nn_tempco,1);
                p=sa(buf,p,"LSB/C");
            }
        }
        /* qErr is shared: the sawtooth is removed from dph whatever is steering
         * (both LTIC branches subtract it), so the log must show what was
         * subtracted or the phase figure cannot be checked afterwards.
         *
         * THE LATCHED ONE (build 79). Up to build 78 this printed g_qerr_ns,
         * the receiver's newest - and the TIM-TP for the NEXT pulse often
         * lands before the report goes out. dph was right (it subtracts the
         * latch, s_ltic_qerr_ns), but the column beside it was a pulse ahead:
         * in 1 % of the seconds of a night on the author's V3 and in 7 of 35
         * in a capture of Dan Wiering's, and a log in which the two cannot be
         * matched cannot be checked. Without the detector there is no latch,
         * and the newest is what there is. */
        if (g_qerr_enable) {                          /* sawtooth correction */
#ifdef GPSDO_LTIC
            const bool  q_ok = s_ltic_qerr_ok;
            const float q_ns = s_ltic_qerr_ns;
#else
            const bool  q_ok = g_qerr_valid;
            const float q_ns = g_qerr_ns;
#endif
            p=sa(buf,p," qErr=");
            if (q_ok) { p=sd(buf,p,(double)q_ns,1); p=sa(buf,p,"ns"); }
            else      { p=sa(buf,p,"(wait)"); }
        }
    } else {
        p=sa(buf,p,"\r\nLearn: off");
    }
    buf[p++]='\r'; buf[p++]='\n';

    /* Sensors */
    p=sa(buf,p,"BMP:"); p=sd(buf,p,g_bmp_temp,1); p=sa(buf,p,"C ");
                         p=sd(buf,p,g_bmp_pres,1); p=sa(buf,p,"hPa  ");
    p=sa(buf,p,"AHT:"); p=sd(buf,p,g_aht_temp,1); p=sa(buf,p,"C ");
                         p=sd(buf,p,g_aht_humi,1); p=sa(buf,p,"%rH  ");
    p=sa(buf,p,"INA:"); p=sd(buf,p,g_ina_volt,2); p=sa(buf,p,"V ");
                         p=sd(buf,p,g_ina_curr,0); p=sa(buf,p,"mA");
#ifdef GPSDO_LTIC
    p=sa(buf,p,"  Vphase:"); p=sd(buf,p,(double)g_ltic_voltage,3); p=sa(buf,p,"V");
    /* Derived phase in ns, once LC has calibrated the detector — from the same
     * function the panel uses, so the two can no longer say different things
     * about the same instant. See ltic_display_phase(): it carries the zero,
     * the measured slope, the latched sawtooth AND the band the calibration
     * actually covers.
     *
     * "ovf" rather than a number, and the same word the panel prints. A log
     * line is read by scripts, and every one of them matches dph: followed by
     * digits — so out of band they now find no reading, which is the truth,
     * instead of a plausible number that is wrong in a known direction. The raw
     * Vphase sits immediately to its left and says which end it ran out of. */
    {
        double ph_ns = 0.0;
        bool ok = ltic_display_phase(&ph_ns);
        if (g_ltic.ns_per_volt > 1.0f) {
            p=sa(buf,p," dph:");
            if (ok) { p=sd(buf,p,ph_ns,1); p=sa(buf,p,"ns"); }
            else    { p=sa(buf,p,"ovf"); }
        }
    }
#endif
    /* CPU load, appended LAST on purpose: every reader of this line — the
     * tuner, the log scrapers — searches for its field rather than
     * anchoring at the end, but adding a field in the middle is still the
     * kind of change that silently breaks somebody's regex. The end is
     * free; the load itself is sampled in vUptimeTask, not here. */
    {
        uint8_t ld = cpu_load_pct();
        if (ld <= 100u) { p=sa(buf,p,"  CPU:"); p=si(buf,p,(int)ld); p=sa(buf,p,"%"); }
    }
    /* The LM75's temperature (build 68), after CPU for the same reason CPU
     * went last, and only on a board where the sensor answered at boot.
     * "---" once it has stopped answering, so a script reading LM75: and
     * digits finds no reading rather than the last good one. Three decimals:
     * an LM75A, NXP LM75B or PCT2075 steps in 1/8 of a degree, which they
     * carry exactly, and a TMP1075's 1/16 still prints as sixteen distinct
     * values (9-bit parts - the original LM75, a TMP75/175 as it powers up -
     * step in 1/2). The log should carry the step, not a rounding of it. */
    if (s_lm75_ok) {
        p=sa(buf,p,"  LM75:");
        if (g_lm75_valid) { p=sd(buf,p,(double)g_lm75_temp,3); p=sa(buf,p,"C"); }
        else              { p=sa(buf,p,"---"); }
    }
    /* Per-task breakdown, only when TL 1 asked for it. Appended to the sensor
     * line rather than given one of its own so a capture keeps one row per
     * second and the tuner's parser does not have to learn a new line. */
    if (g_cpu_task_line) {
        /* static for the same stack reason as the algo-12 and algo-13 blocks
         * above: the sensor task has 384 words and this is 96 bytes. */
        static cpu_task_t ct[CPU_TASKS_MAX];
        uint8_t n = cpu_tasks_get(ct, CPU_TASKS_MAX);
        if (n) {
            p=sa(buf,p,"  TL:");
            for (uint8_t i = 0; i < n; i++) {
                p=sa(buf,p," "); p=sa(buf,p,ct[i].name); p=sa(buf,p,"=");
                p=sd(buf,p,(double)ct[i].pct100 / 100.0, 2); p=sa(buf,p,"%");
            }
        }
    }
    buf[p++]='\r'; buf[p++]='\n';
    buf[p++]='\r'; buf[p++]='\n';

    if (xSemaphoreTake(xSerialMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        report_write((const uint8_t *)buf, p);
        xSemaphoreGive(xSerialMutex);
    }
}

/* SECONDS THE COUNTER COULD NOT USE (build 79).
 *
 * A report goes out only for a second whose TIM2 count came out within 500
 * of 10 MHz (gpsdo_freq.cpp), so a stretch of seconds that did not shows in
 * a log as a hole and nothing more - on the author's V3 on 08.12, twice, five
 * seconds each, before the detector railed and the divider had to be armed
 * again. Whether the 1PPS was missing or the 10 MHz into TIM2 was is the
 * whole question, and the hole cannot say. This line can: one interval of
 * ~6 s and ~60 000 000 counts is a missing pulse; five of ~1000 ms with
 * counts near nothing are a missing 10 MHz. Printed before the first report
 * after the hole, with the human report only (RD is read by programs). */
static void print_uncounted_note(const FreqUncounted_t *u)
{
    /* static, NOT a local: this runs inside vDisplayTask, whose frame is the
     * one that twenty bytes once took down (see the algo-12 block in
     * print_human_report). Only the display task calls it. */
    static char nb[176];
    int  n = snprintf(nb, sizeof(nb), "PPS: %lu interval%s not counted since the last report - TIM2 ",
                      (unsigned long)u->n, (u->n == 1u) ? "" : "s");
    if (n > 0 && n < (int)sizeof(nb))
        n += snprintf(nb + n, sizeof(nb) - (size_t)n,
                      (u->cnt_min == u->cnt_max) ? "%lu" : "%lu..%lu",
                      (unsigned long)u->cnt_min, (unsigned long)u->cnt_max);
    if (n > 0 && n < (int)sizeof(nb))
        n += snprintf(nb + n, sizeof(nb) - (size_t)n,
                      (u->ms_min == u->ms_max) ? " counts in %lu ms" : " counts in %lu..%lu ms",
                      (unsigned long)u->ms_min, (unsigned long)u->ms_max);
    if (n > 0 && n < (int)sizeof(nb))
        n += snprintf(nb + n, sizeof(nb) - (size_t)n,
                      " (expected 10000000 +-500 in about 1000 ms)\r\n");
    if (n <= 0) return;
    if (n >= (int)sizeof(nb)) n = (int)sizeof(nb) - 1;
    if (xSemaphoreTake(xSerialMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
        report_write((const uint8_t *)nb, n);
        xSemaphoreGive(xSerialMutex);
    }
}

/* ======================================================================
 * LCD 20x4 I2C  (PCF8574T expander, hd44780 library)
 *
 * Layout:
 *   Line 0: Frequency — right-justified, "F:  10000000.0000 Hz" (20 chars)
 *   Line 1: UTC time HH:MM:SS + uptime days
 *   Line 2: Rotating view — GPS coords / Sats+HDOP / AHT / INA / BMP
 *   Line 3: PWM + Vctl + trend  OR  PWM + Vctl + blinking [H] (holdover)
 *
 * Holdover indication: trend field on line 3 replaced by blinking '[H]'
 * at HOLDOVER_BLINK_MS rate.
 *
 * Dirty-flag caching: each line compared with previous content — I2C
 * write only for lines whose content changed.
 * ====================================================================== */
#ifdef GPSDO_LCD_20x4
  #include <Wire.h>
  #include <hd44780.h>
  #include <hd44780ioClass/hd44780_I2Cexp.h>

  static hd44780_I2Cexp lcd;
  static bool s_lcd_ok = false;
  static char lcd_prev[4][21];   /* previous content per row (20 chars + NUL) */

  /* Write row only if content changed */
  static void lcd_set_line(uint8_t row, const char *text)
  {
      char padded[21];
      int i = 0;
      while (text[i] && i < 20) { padded[i] = text[i]; i++; }
      while (i < 20) padded[i++] = ' ';
      padded[20] = '\0';

      if (memcmp(padded, lcd_prev[row], 20) == 0) return;
      memcpy(lcd_prev[row], padded, 21);

      lcd.setCursor(0, row);
      lcd.print(padded);
  }

#endif /* GPSDO_LCD_20x4 */

/* ======================================================================
 * OLED 128x64 I2C  (U8x8 library, 16 chars × 8 rows)
 *
 * Two alternating pages, switched every OLED_PAGE_SWITCH_SECS seconds:
 *
 *   Page A — GPS focus:
 *     Row 0: LMT:hh:mm:ss DAY      (local time + day; version shown 2 s at boot)
 *     Row 1: F 9999999.9999Hz      (frequency, best precision + Hz at pos 14-15)
 *     Row 2: La  dd.ddddd          (latitude  OR "GPS: acquiring")
 *     Row 3: Lo  dd.ddddd          (longitude OR "Sat: XX        ")
 *     Row 4: Al  175m Sat: 9       (alt+sats  OR BMP temp+pres)
 *     Row 5: Up 000d 00:00:00      (uptime)
 *     Row 6: 12:34:56  23.4C       (UTC time + AHT temperature)
 *     Row 7: PWM:40908 ___[H]      (PWM, trend, holdover blink)
 *
 *   Page B — sensors focus:
 *     Row 0: LMT:hh.mm.ss DAY      (same)
 *     Row 1: F 9999999.9999Hz      (frequency, Hz at pos 14-15)
 *     Row 2: BM:23.4C 1013hPa      (BMP280: temp 1dec + pressure 0dec, 16 chars)
 *     Row 3: AH:22.1C 45.3%rH     (AHT20: temp 1dec + humidity 1dec, 16 chars)
 *     Row 4: IN:12.05V  250mA     (INA219: voltage 2dec + current 0dec, 16 chars)
 *     Row 5: Sat:09 HDOP:0.90     (GPS quality indicators)
 *     Row 6: UTC:hh:mm:ss DAY      (UTC time + day of week)
 *     Row 7: PWM:40908 ___[H]      (same as page A)
 *
 * Holdover blink: letter 'H' toggled at col 15 of row 7, every
 * HOLDOVER_BLINK_MS ms. Written via oled_set_last_char() to avoid
 * invalidating the dirty-flag cache for the rest of row 7.
 *
 * On page switch: dirty flags cleared for rows 2–6 to force redraw.
 * Row 0 (static title) written only at init.
 * Rows 1 and 7 (frequency and PWM) are identical on both pages and
 * redraw only if their value changes.
 * ====================================================================== */
#ifdef GPSDO_OLED
  #include <U8x8lib.h>

  #if defined(GPSDO_OLED_SH1106)
    static U8X8_SH1106_128X64_NONAME_HW_I2C  s_oled(U8X8_PIN_NONE);
  #elif defined(GPSDO_OLED_SSD1306)
    static U8X8_SSD1306_128X64_NONAME_HW_I2C s_oled(U8X8_PIN_NONE);
  #elif defined(GPSDO_OLED_SSD1309)
    static U8X8_SSD1309_128X64_NONAME0_HW_I2C s_oled(U8X8_PIN_NONE);
  #endif

  static bool s_oled_ok = false;
  static char oled_prev[8][17];   /* previous content per row (16 chars + NUL) */

  /* Write row only if content changed */
  static void oled_set_line(uint8_t row, const char *text)
  {
      char padded[17];
      int i = 0;
      while (text[i] && i < 16) { padded[i] = text[i]; i++; }
      while (i < 16) padded[i++] = ' ';
      padded[16] = '\0';

      if (memcmp(padded, oled_prev[row], 16) == 0) return;
      memcpy(oled_prev[row], padded, 17);

      s_oled.setCursor(0, row);
      s_oled.print(padded);
  }

  /* Write only the last character of a row (column 15) without
   * dirtying the full row cache — used for holdover blink indicator. */
  static void oled_set_last_char(uint8_t row, char c)
  {
      oled_prev[row][15] = c;
      s_oled.setCursor(15, row);
      s_oled.print(c);
  }

  /* Invalidate dirty flags for rows first..last, forcing their redraw. */
  static void oled_invalidate_rows(uint8_t first, uint8_t last)
  {
      for (uint8_t r = first; r <= last; r++)
          memset(oled_prev[r], 0, sizeof(oled_prev[r]));
  }
#endif /* GPSDO_OLED */

/* ======================================================================
 * TFT SPI  (TFT_eSPI library, ILI9341 / ST7789 320x240, ILI9488 480x320)
 *
 * Landscape, hardware SPI1 (PA5/PA7), exclusive bus — no mutex needed (only
 * vDisplayTask touches it). The layout below is authored for 320x240 and
 * scaled up to 480x320 (ILI9488) at compile time via TFT_SX/TFT_SY/TFT_F
 * (see gpsdo_config.h). The ILI9488 path is UNTESTED — no panel on hand yet.
 *
 * Layout (landscape 320 x 240, scaled x1.5 wide / x1.33 tall for 480x320):
 *
 *  y=  0..23  ── header bar (navy):  "GPSDO v0.xx"      "LMT 14:32:45 Thu"
 *  y= 30..62  ── FREQUENCY, font 4 doubled, centred, colour-coded:
 *                  green  = locked (trend "hit")
 *                  white  = adjusting
 *                  orange = holdover
 *                  red    = no signal
 *  y= 70..151 ── info grid, font 2, two columns (left x=8, right x=168):
 *                  UTC:12:32:45 Thu  │  Sat: 9 HDOP:0.90
 *                  11/06/2026        │  Lat: 51.477811
 *                  Up 000d 02:15:33  │  Lon: -0.001475
 *                  Algo:5  hit       │  Alt: 47m
 *                  PWM:44653 V:1.97  │  IN:12.05V 250mA
 *                (480 panel only: the Alt cell is split and its right half
 *                 carries qErr, so the fix data sits together; Vcc — the 5 V
 *                 rail — then sits beside Vdd in the phase row below, so the
 *                 supplies sit together too. At 320 the Alt cell stays whole
 *                 and qErr stays in the phase row: Alt and qErr want ~168 px
 *                 there and the cell is 148.)
 *  y=156..195 ── sensor row, font 2:
 *                  BMP:23.4C 1013hPa │  AHT:22.1C 45.3%rH
 *                (480 panel: two rows, grouped by column rather than by
 *                 sensor — BMP and AHT take the left column, the phase field
 *                 and the supply rails the right:
 *                  BMP: 23.40 C 1013.25 hPa │ Vph: 3.077 V dph: +1390ns
 *                  AHT: 22.10 C    45.30 % rH │ Vcc: 4.98 V     Vdd: 3.29 V
 *                 Without LTIC the phase field is absent and its half stays
 *                 empty; the rails do not depend on it.)
 *  y=204..239 ── status bar, font 4, full width, colour-coded background:
 *                  green  "DISCIPLINED  FIX OK"
 *                  orange "HOLDOVER (manual)"
 *                  red    "HOLDOVER (fix lost)" / "WAITING FOR GPS FIX"
 *                An automatic holdover says what it is for (build 74, up to
 *                73 "fix lost" for all): "(fix lost)", "(1PPS lost)",
 *                "(GNSS restart)" while the receiver restarts, "(integrity)"
 *                for a GI fault, "(fix back)" for the 10 s it takes to end.
 *                A background survey-in appends itself to whichever line is
 *                showing — "DISCIPLINED  FIX OK SURVEY" ("SV" at 320) — and
 *                disappears when the receiver reaches Time Mode.
 *
 * Selective redraw: every value cell caches its previous string and is
 * redrawn only on change (setTextPadding clears the old glyphs).
 * ====================================================================== */
#ifdef GPSDO_TFT
  #include <TFT_eSPI.h>   /* pulls in Extensions/Sprite.h → TFT_eSprite */

  /* Forward declarations — implementations are further down this file */
  static const char *day_of_week_str(uint8_t day, uint8_t month, uint16_t year);
  static void apply_time_offset(uint8_t  utc_h,  uint8_t utc_m,  uint8_t utc_s,
                                uint8_t  utc_day, uint8_t utc_mon, uint16_t utc_yr,
                                uint8_t *lh, uint8_t *lm, uint8_t *ls,
                                uint8_t *ld, uint8_t *lmo, uint16_t *lyr);

  static TFT_eSPI s_tft;
  static bool     s_tft_ok = false;

  /* Colours (RGB565) */
  #define TFT_COL_BG      TFT_BLACK
  #define TFT_COL_HEADER  0x0A33u        /* dark navy           */
  #define TFT_COL_VALUE   TFT_WHITE      /* white — data values          */

  /* Frame/separator colour — white on both panels. Besides matching the big
   * panel, this is what lets the 1-bit data sprite carry the frame itself:
   * that sprite has exactly two colours (white and background), so a navy
   * frame could not be drawn into it and had to be repainted on the panel
   * after every push. White means frame and text go out together in one
   * atomic transfer. */
  #define TFT_COL_FRAME   TFT_WHITE
  #define TFT_COL_LOCK    0x07E0u        /* green                        */
  #define TFT_COL_FREQ    TFT_WHITE      /* white — frequency (green on lock) */
  #define TFT_COL_HOLD    0xFC60u        /* orange              */
  #define TFT_COL_TEST    0xF81Fu        /* magenta: TEST mode  */
  #define TFT_COL_ALERT   0xF800u        /* red                 */
  /* Yellow. Reserved: the SURVEY notice lives on the status bar instead,
   * where the text is black on a colour-coded band and needs no accent of
   * its own. Kept as a palette slot because the header sprite is 4-bit and
   * has fifteen spare entries anyway. */
#define TFT_COL_NOTICE  0xFFE0u        /* yellow              */
  #define TFT_COL_SINEL   0x3D7Fu        /* blue  (left wave)   */
  #define TFT_COL_SINER   0xFD80u        /* amber (right wave)  */

  /* ── Freq-band sprite (4-bit double buffer) ──────────────────────────────
   * The frequency readout and the busy message (SVIN/WARMUP/CAL) share the
   * band between the header separator (y=TFT_SY(22)) and the freq separator
   * (y=TFT_SY(58)). Drawing directly to the panel was tried and rejected:
   * setTextPadding erased ~16 k px (480×34) of background BEFORE each
   * redraw, and that erase-then-draw on the live panel flickered visibly
   * once per second.
   *
   * The 4-bit sprite erases + draws the whole band in RAM (invisible) then
   * pushes it to the panel in ONE continuous transfer. The separator and the
   * side rails are never touched, so the frame stays intact. Memory cost:
   *   480×36 × 0.5 B = 8.6 KB   (ILI9488)
   *   320×36 × 0.5 B = 5.8 KB   (ILI9341/ST7789)
   * Both sit well inside the 128 KB RAM of the F411.
   *
   * Palette (16 entries; only the ones we use are meaningful, the rest are
   * black). Indices map 1:1 to the RGB565 colours the band can show. */
  #define FREQ_SPR_Y       TFT_SY(22)                          /* top = header sep   */
  #define FREQ_SPR_H       (TFT_SY(58) - TFT_SY(22))           /* band height (px)   */

/* Right-edge anchor for the frequency reading (MR_DATUM), both panels.
 *
 * Centring the string on the small panel was tried and rejected. For the
 * nominal reading the two agree exactly — font 1 at size 3 is fixed-width
 * 18 px, so "10000000.0000 Hz" is 16 x 18 = 288 px and centring leaves
 * 16 px margins, which is where an anchor 16 px in from the right edge
 * puts it too. They part company only while the string is SHORTER,
 * during acquisition: centred, the decimal point walks sideways as
 * digits appear; anchored, it stays put and only the leading digits
 * move. That is why the big panel anchors too, identically. */
#if !defined(GPSDO_TFT_ILI9488)
  #define FREQ_ANCHOR_X    (TFT_W - 16)
#endif
#if defined(GPSDO_TFT_ILI9488)
  /* Right-edge anchor for the frequency reading (MR_DATUM) — 480×320 only.
   * The value places the nominal reading dead centre: "10000000.0000 Hz" is
   * 16 chars, FreeMonoBold24 is fixed-width at 28 px, so 448 px wide, and
   * (480 + 448) / 2 = 464 — i.e. 16 px in from the panel edge, mirroring the
   * 16 px of air the nominal string leaves on the left. Verified on-panel;
   * the small panel anchors the same way, at a different offset (see
   * FREQ_ANCHOR_X above). */
  #define FREQ_ANCHOR_X    464
#endif
  /* palette indices */
  #define PAL_BG       0    /* black   (band background)                  */
  #define PAL_WHITE    1    /* freq normal colour                         */
  #define PAL_LOCK     2    /* green   (LOCK)                             */
  #define PAL_HOLD     3    /* orange  (holdover / busy)                  */
  #define PAL_ALERT    4    /* red     (no signal / alert)                */
  /* Header sprite has its OWN palette (navy background, not black) — these
   * indices are not interchangeable with the PAL_* above. */
  #define HPAL_BG      0    /* navy    (header band background)           */
  #define HPAL_WHITE   1    /* white   (name, version, clock)             */
  static TFT_eSprite s_freq_sprite(&s_tft);
  static bool        s_freq_sprite_ok = false;   /* false → direct-draw fallback */

  /* ── Header + data sprites (anti-flicker) ────────────────────────────────
   * The header band (navy + white text) and the data area (grid rows + sensor
   * rows, white on black) also flickered: setTextPadding erased the whole
   * field width on the live panel before each redraw. The header LMT clock
   * is redrawn unconditionally every wake, and UTC/Uptime/Algo change every
   * second — so the flicker was constant.
   *
   * Two more sprites mirror these regions in RAM:
   *   s_hdr_sprite  4-bit  (navy bg needs a 2nd palette colour)
   *   s_data_sprite 1-bit  (all data values are white-on-black → 1 bit is
   *                         enough; halves the RAM cost vs 4-bit)
   * 1-bit sprites treat colour 0 as transparent on pushSprite, so the data
   * sprite only rewrites the glyph pixels, leaving separators untouched.
   *
   * Memory (480×320):
   *   header   480×29 × 0.5 B  =  6.8 KB
   *   data     480×192 / 8     = 11.2 KB   (1-bit)
   *   freq     480×48 × 0.5 B  = 11.2 KB   (already counted)
   *   total all sprites        ≈ 29.3 KB
   * Remaining for heap/bss: ~87 KB — comfortable. */
  #define DATA_SPR_Y   (TFT_SY(64) + TFT_YOFF)     /* top = first grid row */
  #define DATA_SPR_H   (TFT_SY(210) - DATA_SPR_Y)  /* to status separator  */
  static TFT_eSprite s_hdr_sprite(&s_tft);    /* header band */
  static TFT_eSprite s_data_sprite(&s_tft);   /* grid + sensor rows */
  static bool        s_hdr_sprite_ok  = false;
  static bool        s_data_sprite_ok = false;

  /* Grid geometry — authored for 320x240, scaled so the same layout fills a
   * 480x320 ILI9488. X/width via TFT_S (3/2), Y/height via TFT_SY (4/3),
   * since the panel aspect differs. Identity on the small panels.
   *
   * TFT_YOFF shifts every TEXT baseline 3 px DOWN, leaving the separator
   * frame where it is. GFXFF glyphs have no descenders in the all-caps/numeric
   * strings used here, so they sit optically high inside their band — a 3 px
   * nudge rebalances them visually. Separators/side rails are drawn at their
   * authored Y (they are the fixed frame, not content).
   *
   * The Y coordinates below are the TEXT BASELINE for each grid row (GFXFF
   * draws from the baseline; with TL_DATUM drawString offsets to the baseline
   * for us, so these are the top-of-cell reference points passed to
   * drawString). Rows are spaced by TFT_ROW_H, sized for GF_DATA:
   *   320×240  FreeSans 9pt   → ~15 px glyph, row 18 px
   *   480×320  FreeSans 12pt  → ~17 px glyph, row 24 px (TFT_SY(18)=24) */
  /* Baseline nudge for the GFX fonts on the big panel — they sit optically
   * high in their rows without it. The 320×240 build uses the classic fonts
   * the layout was authored against, which need no nudge. */
#if defined(GPSDO_TFT_ILI9488)
  #define TFT_YOFF        3             /* text baseline nudge down (px, authored) */
#else
  #define TFT_YOFF        0
#endif
  /* The LMT field's padding erase. TFT_eSPI fills a rectangle THIS WIDE ending
   * at the right-anchored text, so the header band from
   * (TFT_W - TFT_S(6) - HDR_LMT_PAD) rightwards belongs to the clock and
   * anything drawn there is wiped. Named once because the CPU field has to
   * stay clear of it, and two copies of the same constant in two files' worth
   * of geometry is how a one-pixel margin becomes a bug report. */
  #define HDR_LMT_PAD     TFT_S(130)
  #define TFT_ROW_H       TFT_SY(20)     /* GF_DATA row pitch — wider spacing (authored 320x240) */
  #define TFT_GRID_Y      (TFT_SY(64) + TFT_YOFF)   /* first grid row top   */
  #define TFT_COL_L       TFT_S(8)       /* left column x         */
  #define TFT_COL_R       TFT_S(168)     /* right column label x  */
  #define TFT_SENS_Y      (TFT_SY(172) + TFT_YOFF)  /* sensor row 1 top      */
  #define TFT_STATUS_Y    (TFT_SY(212) + TFT_YOFF)  /* status bar top (half-height bar) */

  /* Previous-value cache for selective redraw. One entry per drawn field, and
   * fields have been split into label+value repeatedly (AHT humidity, qErr,
   * dph, the INA current) so this has grown past the 16 it started at. Slot 22
   * is the 320×240 panel's "d:" label. Highest slot used must stay below the
   * bound: an out-of-range slot writes past the array with no diagnostic. */
  static char tft_prev[23][28];

  /* Dirty flag: set when any tft_val/tft_val_r writes to the data sprite.
   * The update loop pushes the sprite once at the end of the cycle, so all
   * cell changes in one frame go out in a single transfer. */
  static bool s_data_dirty = false;

  /* Draw a value string only when it changed.
   * slot: cache index, x/y: position, pad: text padding px, col: colour.
   * x/y/pad are passed already-scaled by callers (via TFT_S/grid constants);
   * text is drawn in the GF_DATA free font. Left-datum (TL): x is the left
   * edge of the field, padding fills rightward to erase the previous glyphs.
   *
   * Sprite path: draws to s_data_sprite (Y translated to sprite-local) and
   * sets s_data_dirty. Fallback: direct draw to the panel (flickers, but
   * works if heap was too low to create the sprite). */
  static void tft_val(uint8_t slot, int32_t x, int32_t y,
                      uint16_t pad, uint16_t col, const char *s)
  {
      if (strncmp(tft_prev[slot], s, sizeof(tft_prev[0]) - 1) == 0)
          return;
      strncpy(tft_prev[slot], s, sizeof(tft_prev[0]) - 1);
      tft_prev[slot][sizeof(tft_prev[0]) - 1] = '\0';
      if (s_data_sprite_ok) {
          TFT_FONT_DATA(s_data_sprite);
          s_data_sprite.setTextColor(TFT_WHITE, TFT_BLACK);
          s_data_sprite.setTextPadding(pad);
          s_data_sprite.setTextDatum(TL_DATUM);
          s_data_sprite.drawString(s, x, y - DATA_SPR_Y);
          s_data_dirty = true;
      } else {
          TFT_FONT_DATA(s_tft);
          s_tft.setTextColor(col, TFT_COL_BG);
          s_tft.setTextPadding(pad);
          s_tft.setTextDatum(TL_DATUM);
          s_tft.drawString(s, x, y);
      }
  }

  /* Right-anchored value: the string's RIGHT edge sits at x_right (TR_DATUM),
   * so a field whose width changes (e.g. Vdd 1 vs 2 decimals, or a qErr of
   * varying width to its left) stays pinned to the screen edge instead of
   * floating. Padding fills the field width leftward from the anchor. */
  /* Width of a string in the font tft_val() draws with. Used to place the
   * columns' right-hand alignment lines: every value in those rows is
   * fixed-width (dtostrf with explicit widths), so each row's string has a
   * constant width and therefore a constant right edge — but that edge follows
   * from the font's glyph metrics, which are not worth guessing at. This asks
   * the library instead. */
  static int16_t tft_text_w(const char *s)
  {
      if (s_data_sprite_ok) {
          TFT_FONT_DATA(s_data_sprite);
          return (int16_t)s_data_sprite.textWidth(s);
      }
      TFT_FONT_DATA(s_tft);
      return (int16_t)s_tft.textWidth(s);
  }

  static void tft_val_r(uint8_t slot, int32_t x_right, int32_t y,
                        uint16_t pad, uint16_t col, const char *s)
  {
      if (strncmp(tft_prev[slot], s, sizeof(tft_prev[0]) - 1) == 0)
          return;
      strncpy(tft_prev[slot], s, sizeof(tft_prev[0]) - 1);
      tft_prev[slot][sizeof(tft_prev[0]) - 1] = '\0';
      if (s_data_sprite_ok) {
          TFT_FONT_DATA(s_data_sprite);
          s_data_sprite.setTextColor(TFT_WHITE, TFT_BLACK);
          s_data_sprite.setTextPadding(pad);
          s_data_sprite.setTextDatum(TR_DATUM);
          s_data_sprite.drawString(s, x_right, y - DATA_SPR_Y);
          s_data_dirty = true;
      } else {
          TFT_FONT_DATA(s_tft);
          s_tft.setTextColor(col, TFT_COL_BG);
          s_tft.setTextPadding(pad);
          s_tft.setTextDatum(TR_DATUM);
          s_tft.drawString(s, x_right, y);
      }
  }

  /* One-time hardware init only (no layout — splash draws first) */
  static void tft_init(void)
  {
      /* Diagnostic marker — if this is the last serial message, the hang
       * is inside TFT_eSPI init(): check User_Setup.h pin config first. */
      OUT_SERIAL.println("TFT: init start (SPI1 PA5/PA7, CS=PB13 DC=PB12 RST=PB15)");
      vTaskDelay(pdMS_TO_TICKS(50));   /* let serial flush + bus settle */

      s_tft.init();
      s_tft.setRotation(1);              /* landscape (USB right) */
      s_tft.fillScreen(TFT_COL_BG);
      s_tft_ok = true;

      /* Create the freq-band 4-bit sprite (double buffer). If heap is too low
       * createSprite returns nullptr and we silently fall back to the old
       * direct-draw path (s_freq_sprite_ok stays false). The palette mirrors
       * the RGB565 band colours so the sprite shows the same hues as direct. */
      s_freq_sprite.setColorDepth(4);
      if (s_freq_sprite.createSprite(TFT_W, FREQ_SPR_H) != nullptr) {
          /* 16-entry palette mirroring the RGB565 band colours. Index order
           * matches the PAL_* macros. Unused slots stay 0 (= black = bg). */
          static const uint16_t freq_pal[16] = {
              TFT_COL_BG,    /* 0 PAL_BG    black   */
              TFT_COL_FREQ,  /* 1 PAL_WHITE white   */
              TFT_COL_LOCK,  /* 2 PAL_LOCK  green   */
              TFT_COL_HOLD,  /* 3 PAL_HOLD  orange  */
              TFT_COL_ALERT, /* 4 PAL_ALERT red     */
              0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
          };
          s_freq_sprite.createPalette(freq_pal);   /* FLASH const overload */
          s_freq_sprite_ok = true;
      }
      if (s_freq_sprite_ok)
          OUT_SERIAL.println("TFT: freq-band sprite (4-bit) created");
      else
          OUT_SERIAL.println("TFT: freq-band sprite FAILED — direct-draw fallback");

      /* Header-band 4-bit sprite: navy background (PAL_HEADER_BG) + white
       * text. Two palette entries are enough; the rest are black. */
      s_hdr_sprite.setColorDepth(4);
      if (s_hdr_sprite.createSprite(TFT_W, TFT_SY(22)) != nullptr) {
          static const uint16_t hdr_pal[16] = {
              TFT_COL_HEADER,  /* 0  navy (band background) */
              TFT_WHITE,       /* 1  white (header text)    */
              TFT_COL_NOTICE,  /* 2  yellow (spare)         */
              0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
          };
          s_hdr_sprite.createPalette(hdr_pal);
          s_hdr_sprite_ok = true;
      }
      if (s_hdr_sprite_ok)
          OUT_SERIAL.println("TFT: header sprite (4-bit) created");
      else
          OUT_SERIAL.println("TFT: header sprite FAILED — direct-draw fallback");

      /* Data-area 1-bit sprite: white-on-black only (all data values share
       * one colour). 1-bit pushSprite paints bit=1 as bitmap_fg and bit=0 as
       * bitmap_bg; set fg=white, bg=black so cleared pixels paint black-on-
       * black (invisible over the data area). Frame segments crossing the
       * sprite region are redrawn after each push. */
      s_tft.setBitmapColor(TFT_WHITE, TFT_COL_BG);
      s_data_sprite.setColorDepth(1);
      if (s_data_sprite.createSprite(TFT_W, DATA_SPR_H) != nullptr) {
          s_data_sprite_ok = true;
      }
      if (s_data_sprite_ok)
          OUT_SERIAL.println("TFT: data sprite (1-bit) created");
      else
          OUT_SERIAL.println("TFT: data sprite FAILED — direct-draw fallback");

#if defined(GPSDO_TFT_ILI9488)
      OUT_SERIAL.println("HW: TFT 480x320 ILI9488    enabled (SPI1, UNTESTED, write-only)");
#else
      OUT_SERIAL.println("HW: TFT 320x240            enabled (SPI1, write-only - not verifiable)");
#endif
  }

  /* Draw the static operating-screen layout (header + separators).
   * Called once after the splash, before the live update loop starts. */
  static void tft_draw_layout(void)
  {
      s_tft.fillScreen(TFT_COL_BG);
      memset(tft_prev, 0, sizeof(tft_prev));

      /* Header band — filled navy, product name/version left, LMT right. The
       * band height (0..22 authored) is sized for GF_HEAD (FreeSans 9/12pt). */
      s_tft.fillRect(0, 0, TFT_W, TFT_SY(22), TFT_COL_HEADER);
      TFT_FONT_HEAD(s_tft);
      s_tft.setTextColor(TFT_WHITE, TFT_COL_HEADER);
      s_tft.setTextPadding(0);
      s_tft.setTextDatum(TL_DATUM);
      {
          char hdr[24];
          snprintf(hdr, sizeof(hdr), "%s %s", PROGRAM_NAME, g_fw_version);
          s_tft.drawString(hdr, TFT_S(6), TFT_SY(3) + TFT_YOFF);
      }

      /* Frame separators. Authored (320×240) band boundaries, TFT_SY-scaled to
       * 480×320. Verified so GF_DATA rows never cross a separator on either
       * panel:
       *   header  0    .. 22
       *   freq    22   .. 58      (big FreeMonoBold, centred)
       *   grid    58   .. 168     (5 data rows, GF_DATA, wider pitch)
       *   sensors 168  .. 210     (2 sensor rows)
       *   status  212  .. bottom  (GF_STATUS bar, half height) */
      s_tft.drawFastHLine(0, TFT_SY(22),  TFT_W, TFT_COL_FRAME);   /* under header */
      s_tft.drawFastHLine(0, TFT_SY(58),  TFT_W, TFT_COL_FRAME);   /* under freq   */
      s_tft.drawFastHLine(0, TFT_SY(168), TFT_W, TFT_COL_FRAME);   /* under grid   */
      s_tft.drawFastHLine(0, TFT_SY(210), TFT_W, TFT_COL_FRAME);   /* over status  */
      /* Side rails close the data frame from the header edge to the status
       * separator, so the top corners wrap around the frequency. 1px white. */
      s_tft.drawFastVLine(0,         TFT_SY(22), TFT_SY(210) - TFT_SY(22), TFT_COL_FRAME);
      s_tft.drawFastVLine(TFT_W - 1, TFT_SY(22), TFT_SY(210) - TFT_SY(22), TFT_COL_FRAME);
      /* Vertical divider between the two data columns (grid + sensors), from
       * the freq separator down to the status separator. Only on the 480×320
       * panel: at 320×240 the classic-font columns run right up to the middle
       * and the divider cut through the text, so the small panel goes without.
       * On the big panel it's also drawn on the data sprite before each push. */
#if defined(GPSDO_TFT_ILI9488)
      s_tft.drawFastVLine(TFT_W/2, TFT_SY(58), TFT_SY(210) - TFT_SY(58), TFT_COL_FRAME);
#endif
  }

  /* Animated boot splash: credits first, then two phase-shifted sine waves
   * (blue above, amber below) whose phase converges until they coincide and
   * merge into a single green 10 MHz wave — a visual metaphor for GPS and
   * OCXO pulling into phase lock. A hardware checklist follows. Purely
   * cosmetic; runs once before the layout. Build 75: the waves as the
   * tuner's splash draws them, in 4.5 s; up to build 74 a fade, a slower
   * convergence, a halo and a hold took about 9 s. */
  /* Blend an RGB565 colour toward the background by factor a (0=background,
   * 1=full colour) — used for the splash wave fade-in. Channels are unpacked,
   * scaled and repacked. */
  static uint16_t tft_fade565(uint16_t c, float a)
  {
      if (a <= 0.0f) return TFT_COL_BG;
      if (a >= 1.0f) return c;
      uint16_t bg = TFT_COL_BG;
      int r  = (c  >> 11) & 0x1F, g  = (c  >> 5) & 0x3F, b  = c  & 0x1F;
      int rb = (bg >> 11) & 0x1F, gb = (bg >> 5) & 0x3F, bb = bg & 0x1F;
      r = rb + (int)((r - rb) * a);
      g = gb + (int)((g - gb) * a);
      b = bb + (int)((b - bb) * a);
      return (uint16_t)((r << 11) | (g << 5) | b);
  }

  /* An RGB565 colour f of the way from a to b (build 75): the waves blend
   * toward the lock green as they converge, as in the tuner. */
  static uint16_t tft_mix565(uint16_t a, uint16_t b, float f)
  {
      if (f <= 0.0f) return a;
      if (f >= 1.0f) return b;
      int ra = (a >> 11) & 0x1F, ga = (a >> 5) & 0x3F, ba = a & 0x1F;
      int rb = (b >> 11) & 0x1F, gb = (b >> 5) & 0x3F, bb = b & 0x1F;
      int r = ra + (int)((rb - ra) * f), g = ga + (int)((gb - ga) * f), bl = ba + (int)((bb - ba) * f);
      return (uint16_t)((r << 11) | (g << 5) | bl);
  }

  static void tft_splash(bool oled_ok, bool lcd_ok, bool ht_ok,
                         bool aht_ok, bool bmp_ok, bool ina_ok, bool lm75_ok)
  {
      (void)aht_ok; (void)bmp_ok; (void)ina_ok; (void)lm75_ok;  /* rows below are per build */
      s_tft.fillScreen(TFT_COL_BG);

      /* --- title/credits drawn FIRST; they persist through the animation.
       * Title sits at the frequency field's height so the splash and the live
       * screen share a visual anchor. --- */
      s_tft.setTextDatum(MC_DATUM);
      s_tft.setTextPadding(0);
      /* Subtitle only: the splash leads with "GPS Disciplined OCXO" raised
       * to the top.
       *
       * Font 4, not GFXFF: the splash needs nothing beyond the fonts the
       * operating screen already loads. Font 4 carries the full alphabet;
       * fonts 6/8 hold only 0-9 . : - a p m, so this text would collapse
       * to a single glyph in either. Fonts 1/2/4 are complete. */
      TFT_FONT_STATUS(s_tft);                   /* font 4 / GF_STATUS */
      s_tft.setTextColor(0x9CD3, TFT_COL_BG);   /* soft blue-grey */
      s_tft.drawString("GPS Disciplined OCXO", TFT_W/2, TFT_SY(28));
      /* Credits as fine print: classic font 1 (6×8) on both panels. The long
       * "inspired by…" line is ~270 px in font 1 — it fits 320 px, and on the
       * 480 panel it simply reads as fine print, which is what it is. */
      s_tft.setTextFont(1);
      s_tft.setTextSize(1);
      s_tft.setTextColor(0x8410, TFT_COL_BG);
      s_tft.drawString("jmnlabs + Claude, GLM-5.3, Qwen3.8 AI", TFT_W/2, TFT_SY(206));
      s_tft.drawString("inspired by STM32-GPSDO v0.06c by Andre Balsa",
                       TFT_W/2, TFT_SY(218));

      /* SPL 0 skips the animated boot sequence: title and credits, a brief
       * pause, done. SPL 1 (default) plays the two-oscillator wave
       * animation below. */
      if (!g_splash_enable) {
          vTaskDelay(pdMS_TO_TICKS(2000));
          return;
      }

      /* --- two phase-shifted waves converging to synchronism ---
       * As the tuner's splash draws them (build 75), over SPL_MS: the waves
       * fade up apart (the first 30 %), close on each other in place and in
       * phase while both blend toward the lock green (the next 50 %), and
       * hold as one green trace (the last 20 %). Timed by millis(), not by
       * frames, so that a slower panel shows the same thing in the same time.
       * While they only fade they do not move, so each step draws over the
       * last; once they move, the band is erased first. The wave band sits
       * below the title, clear of the credits. All geometry scales with
       * TFT_S(). */
      const int   yc      = TFT_SY(108); /* wave centre line              */
      const float SPL_AMP  = TFT_S(15); /* amplitude px                   */
      const float SPL_WCYC = 5.0f;      /* cycles across the screen       */
      const float SPL_PH0  = 2.5f;      /* initial phase offset [rad]     */
      const int   SPL_GAP  = TFT_S(12); /* upper wave initial offset up   */
      const int   SPL_GAPB = TFT_S(12) + TFT_S(30); /* lower wave offset down (extra 30px) */
      /* Convergence meets at the proportional midpoint of the two starts:
       * upper starts at yc-SPL_GAP, lower at yc+SPL_GAPB, so they merge at
       * yc + (SPL_GAPB - SPL_GAP)/2 rather than at yc. */
      const int   SPL_MEET = (SPL_GAPB - SPL_GAP) / 2;
      const int   STEP     = TFT_S(4);  /* x sampling step                */
      const uint32_t SPL_MS = 4500u;    /* the whole animation            */

      #define WAVE_Y(xx,yoff,ph) \
          (yc + (yoff) + (int)(SPL_AMP * sinf((float)(xx)/(float)TFT_W*6.2831853f*SPL_WCYC + (ph))))
      #define WAVE_BAND() \
          s_tft.fillRect(0, yc - (int)SPL_AMP - SPL_GAP - 4, TFT_W, \
                         (int)SPL_AMP*2 + SPL_GAP + SPL_GAPB + 8, TFT_COL_BG)

      const uint32_t t0 = millis();
      bool merged = false;
      for (;;) {
          const float t = (float)(millis() - t0) / (float)SPL_MS;   /* 0..1 */
          if (t >= 1.0f) break;
          const float fade = (t < 0.30f) ? t / 0.30f : 1.0f;
          const float conv = (t <= 0.30f) ? 0.0f : fminf(1.0f, (t - 0.30f) / 0.50f);
          if (conv >= 0.999f) {
              if (!merged) {
                  /* one green trace, 3 px, once they coincide */
                  WAVE_BAND();
                  int px0 = 0, py0 = WAVE_Y(0, SPL_MEET, 0.0f);
                  for (int x = STEP; x <= TFT_W; x += STEP) {
                      int y = WAVE_Y(x, SPL_MEET, 0.0f);
                      for (int th = -1; th <= 1; th++)
                          s_tft.drawLine(px0, py0+th, x, y+th, TFT_COL_LOCK);
                      px0 = x; py0 = y;
                  }
                  merged = true;
              }
              vTaskDelay(pdMS_TO_TICKS(20));
              continue;
          }
          /* each wave moves from its own start toward the shared meet point
           * SPL_MEET, the upper one's phase toward the lower one's */
          const int   gu = (int)(-SPL_GAP  + (SPL_MEET + SPL_GAP)  * conv);
          const int   gb = (int)( SPL_GAPB + (SPL_MEET - SPL_GAPB) * conv);
          const float ph = SPL_PH0 * (1.0f - conv);
          const float f  = conv * conv;     /* the blend, so the merge looks earned */
          const uint16_t colL = tft_fade565(tft_mix565(TFT_COL_SINEL, TFT_COL_LOCK, f), fade);
          const uint16_t colR = tft_fade565(tft_mix565(TFT_COL_SINER, TFT_COL_LOCK, f), fade);
          if (conv > 0.0f) WAVE_BAND();
          int ptx = 0, pty = WAVE_Y(0, gu, ph);
          int pbx = 0, pby = WAVE_Y(0, gb, 0.0f);
          for (int x = STEP; x <= TFT_W; x += STEP) {
              int ty = WAVE_Y(x, gu, ph);
              int by = WAVE_Y(x, gb, 0.0f);
              for (int th = 0; th <= 1; th++) {   /* 2px */
                  s_tft.drawLine(ptx, pty+th, x, ty+th, colL);
                  s_tft.drawLine(pbx, pby+th, x, by+th, colR);
              }
              ptx = x; pty = ty; pbx = x; pby = by;
          }
          vTaskDelay(pdMS_TO_TICKS(20));
      }
      #undef WAVE_BAND
      #undef WAVE_Y

      /* clear the wave band to make room for the checklist */
      s_tft.fillRect(0, yc - (int)SPL_AMP - SPL_GAP - 4, TFT_W,
                     (int)SPL_AMP*2 + SPL_GAP + SPL_GAPB + 8, TFT_COL_BG);

      /* --- hardware checklist (rows light up sequentially) ---
       * `show` reflects whether the device is COMPILED IN (#ifdef), so a
       * device absent from the build is omitted entirely rather than shown
       * as "not detected". `ok` reflects runtime detection: a compiled-in
       * device that wasn't found stays as an orange [ ]. OCXO/GPS are always
       * present. Each sensor built in has a row of its own (build 75; up to
       * build 74 one row for AHT, BMP and INA together, [x] when any of them
       * answered, and none for the LM75). */
#ifdef GPSDO_GPS_TIMING
      /* The receiver as the survey's check at boot found it (build 75; up to
       * build 74 "LEA timing (SVIN)" for every receiver, a ZED-F9T's too): its
       * name and its mode - without the mode if the row would be too wide. */
      static char gps_lbl[48];
      {
          const char *nm = gnss_rx_name();
          const char *mode = !g_svin_enabled      ? " (SVIN off)"
                           : gnss_rx_navigation() ? " navigation"
                           : nm                   ? " timing (SVIN)" : " (SVIN)";
          snprintf(gps_lbl, sizeof gps_lbl, "GPS   %s%s", nm ? nm : "timing receiver", mode);
          TFT_FONT_DATA(s_tft);
          if (s_tft.textWidth(gps_lbl) > TFT_W - TFT_S(72) - 4)
              snprintf(gps_lbl, sizeof gps_lbl, "GPS   %s", nm ? nm : "timing receiver");
      }
#endif
      struct { const char *label; bool ok; bool show; } rows[] = {
          { "OCXO  discipline loop", true,   true   },
#ifdef GPSDO_GPS_TIMING
          { gps_lbl,                 true,   true   },
#else
          { "GPS   NEO receiver",     true,  true   },
#endif
          /* TFT is write-only like the TM1637 — but the splash is being drawn
           * on it right now, so if you can read this it works: [x]. Label
           * shows the driver and resolution of the selected build. */
#if defined(GPSDO_TFT_ILI9488)
          { "TFT   ILI9488 480x320",  true,   true   },
#elif defined(GPSDO_TFT_ILI9341)
          { "TFT   ILI9341 320x240",  true,   true   },
#elif defined(GPSDO_TFT_ST7789)
          { "TFT   ST7789  320x240",  true,   true   },
#endif
          { "OLED  128x64",          oled_ok,
#ifdef GPSDO_OLED
                                              true
#else
                                              false
#endif
          },
          { "LCD   20x4",            lcd_ok,
#ifdef GPSDO_LCD_20x4
                                              true
#else
                                              false
#endif
          },
          { "HT16K33 clock",         ht_ok,
#ifdef GPSDO_HT16K33
                                              true
#else
                                              false
#endif
          },
          /* TM1637 is write-only (no detection possible), like the TFT — so
           * if it is compiled in we assume it works and show [x], same as
           * OCXO/GPS. The label reflects the 4- vs 6-digit build. */
#if defined(GPSDO_TM1637_6)
          { "TM1637 clock HH:MM:SS",  true,   true   },
#elif defined(GPSDO_TM1637)
          { "TM1637 clock HH:MM",     true,   true   },
#endif
#ifdef GPSDO_AHT10
          { "AHT10/20 temp/humidity", aht_ok, true   },
#endif
#ifdef GPSDO_BMP280_I2C
          { "BMP280 temp/pressure",   bmp_ok, true   },
#endif
#ifdef GPSDO_INA219
          { "INA219 supply V/I",      ina_ok, true   },
#endif
#ifdef GPSDO_LM75
          { "LM75  temperature",      lm75_ok, true  },
#endif
          /* LTIC is read-only (we sample its ADC, can't probe presence), so
           * show [x] when compiled in — like the TM1637/TFT. */
#ifdef GPSDO_LTIC
          { "LTIC  phase (PA1)",      true,   true   },
#endif
      };

      s_tft.setTextDatum(TL_DATUM);
      /* brief pause so the eye moves from the wave to the checklist before
       * the first item appears (otherwise the first rows are missed) */
      vTaskDelay(pdMS_TO_TICKS(600));

      /* Scrolling window (DAPU-style): rows reveal sequentially inside a
       * FIXED-HEIGHT window that ends above the credits, so the credits never
       * move and the list can be any length. Once the window is full, the
       * content scrolls up one line — the oldest row drops off the top and the
       * new row appears at the bottom, like a terminal. */
      const int LIST_TOP = TFT_SY(80);
      const int ROW_H    = TFT_SY(18);            /* GF_DATA row pitch (taller than the old font2) */
      const int WIN_ROWS = 6;                     /* visible rows; window ends ~192, credits at 214 */
      const int WIN_H    = WIN_ROWS * ROW_H;

      TFT_FONT_DATA(s_tft);                 /* checklist uses the data font */
      s_tft.setTextDatum(TL_DATUM);
      s_tft.setTextPadding(0);

      /* collect the rows that are actually shown */
      int shown_idx[16]; int n_shown = 0;
      for (unsigned i = 0; i < sizeof(rows)/sizeof(rows[0]) && n_shown < 16; i++)
          if (rows[i].show) shown_idx[n_shown++] = (int)i;

      int first_visible = 0;                       /* index into shown_idx of top window row */
      for (int r = 0; r < n_shown; r++) {
          /* if this row would fall below the window, scroll up by one */
          if (r - first_visible >= WIN_ROWS) {
              first_visible = r - WIN_ROWS + 1;
              s_tft.fillRect(0, LIST_TOP, TFT_W, WIN_H, TFT_COL_BG);   /* clear window */
              /* redraw the rows now inside the window */
              for (int k = first_visible; k <= r; k++) {
                  int idx = shown_idx[k];
                  int yy  = LIST_TOP + (k - first_visible) * ROW_H;
                  uint16_t col = rows[idx].ok ? TFT_COL_LOCK : TFT_COL_HOLD;
                  s_tft.setTextColor(col, TFT_COL_BG);
                  s_tft.drawString(rows[idx].ok ? "[x]" : "[ ]", TFT_S(36), yy);
                  s_tft.setTextColor(TFT_COL_VALUE, TFT_COL_BG);
                  s_tft.drawString(rows[idx].label, TFT_S(72), yy);
              }
          } else {
              /* still filling the window: just draw the new row at its slot */
              int idx = shown_idx[r];
              int yy  = LIST_TOP + (r - first_visible) * ROW_H;
              uint16_t col = rows[idx].ok ? TFT_COL_LOCK : TFT_COL_HOLD;
              s_tft.setTextColor(col, TFT_COL_BG);
              s_tft.drawString(rows[idx].ok ? "[x]" : "[ ]", TFT_S(36), yy);
              s_tft.setTextColor(TFT_COL_VALUE, TFT_COL_BG);
              s_tft.drawString(rows[idx].label, TFT_S(72), yy);
          }
          vTaskDelay(pdMS_TO_TICKS(650));   /* sequential reveal / scroll cadence */
      }

      vTaskDelay(pdMS_TO_TICKS(1800));       /* final hold before operating screen */
  }

  /* Where the CPU reading goes in the header, and whether it fits at all.
   *
   * It sits on the centre line of the bar, between the name on the left
   * and the clock on the right. Centring at TFT_W/2 can clip into the
   * clock's own glyphs on the 480 panel, and centring in the nominal gap
   * (anchor minus HDR_LMT_PAD) leaves the text visibly off-centre because
   * that padding reserves more room than the clock's glyphs actually use.
   *
   * Both draw paths put CPU down last, so nothing erases it afterwards;
   * the only thing it must not touch is the clock's glyphs, and their
   * left edge is the anchor less the MEASURED width of the string being
   * shown — not the padding, which is not the obstacle. Between the name
   * and that edge there is room for the centre line on both panels, so
   * that is where it goes, with the gap centre kept only as a fallback
   * for a header that is too crowded to hold it there.
   *
   * The erase band is sized to the widest field ("CPU 100%"), not to the
   * gap, so a shorter reading centred on the same x sits wholly inside
   * it. Every width is asked of the font rather than assumed — the two
   * panels do not even use the same face (classic font 2 vs GFXFF). If
   * the slot cannot hold the string, draw nothing: a clipped number is
   * worse than none.
   *
   * TFT_eSprite derives from TFT_eSPI, so one helper serves the sprite
   * path and the direct-draw fallback, and both measure with the font
   * they have set. */
  static bool hdr_cpu_slot(TFT_eSPI &o, const char *cs, const char *clk,
                           int *cx, int *pad)
  {
      char hdr[24];
      snprintf(hdr, sizeof(hdr), "%s %s", PROGRAM_NAME, g_fw_version);
      int left  = TFT_S(6) + o.textWidth(hdr);      /* right edge of the name   */
      int right = TFT_W - TFT_S(6) - o.textWidth(clk);  /* left edge of the CLOCK'S GLYPHS */
      /* The widest reading this field can ever show, so the erase covers the
       * previous value whatever it was and never has to grow to the gap. */
      int w = o.textWidth("CPU 100%");
      { int wn = o.textWidth(cs); if (wn > w) w = wn; }
      int p  = w + TFT_S(6);
      int c  = TFT_W / 2;
      if (c - p / 2 < left + TFT_S(4) || c + p / 2 > right - TFT_S(4)) {
          /* The centre line will not hold it on this panel with this clock.
           * Fall back to the middle of what is actually free. */
          if (right - left < p + TFT_S(8)) return false;
          c = (left + right) / 2;
      }
      *cx  = c;
      *pad = p;
      return true;
  }

  /* Per-second update — called from vDisplayTask main loop.
   *
   * IS THE LOOP ACTUALLY LOCKED?
   *
   * One verdict, two consumers: the colour of the frequency digits and
   * the status bar below them. Computed once so the two cannot disagree
   * — green here means green there, by construction rather than by both
   * being written the same way twice.
   *
   * Green must mean a TRUSTWORTHY, CURRENT lock — not the echo of a long
   * averaging window (a 1000 s average keeps showing ~10 MHz for minutes
   * after discipline is lost, e.g. when LTIC drops to ACQ). */
  static bool tft_loop_locked(const FreqSnap_t *f, const CtrlData_t *c)
  {
      /* Test mode (TEST, build 72): no loop runs, so nothing is locked,
       * whatever the averages or the filter's last verdict still say - the
       * digits never turn green under the TEST bar. */
      if (g_test_mode) return false;
      bool locked = false;
      if (c->active_algo == 10 || c->active_algo == 11 ||
          c->active_algo == 12) {
          /* All three loops publish an authoritative live state and use the
           * same trend vocabulary, so green comes ONLY from the trend — no
           * long-average fallback. A loop missing from this list falls
           * through to the frequency-average branch below, which has no
           * lock state of its own: for the first several minutes after boot
           * neither the 10 000 s nor the 1000 s average yet exists, so a
           * fallen-through loop reads as unlocked however it is actually
           * doing.
           *
           * CORR and ZC count as locked. They are one-second states that mean
           * the loop is DOING ITS JOB — this algorithm corrects on a schedule
           * as a form of self-test, which is the same reasoning that keeps
           * them from resetting s_mla_quiet in the loop itself. Without this
           * the digits would blink white once per correction. */
          locked = (strncmp(c->trendstr,"LOCK",4) == 0);
          if (!locked && c->active_algo == 12)
              locked = (strncmp(c->trendstr,"CORR",4) == 0) ||
                       (strncmp(c->trendstr,"ZC",2)   == 0);
#ifdef GPSDO_LTIC
      } else if (c->active_algo == 13) {
          /* The Kalman loop (13) never emits "LOCK": its trend vocabulary is
           * KAL / REJ / KEPT / NOPH / ARM / WAIT / NoCT / NoPL, so it needs
           * its own verdict rather than the strncmp("LOCK") test above.
           *
           * The verdict comes from the filter itself, computed where the
           * filter knows it — see the "IS THE LOOP LOCKED?" derivation in
           * gpsdo_algorithms.cpp: detector-fed, estimated phase inside the
           * LC-measured band, and a covariance small enough for that
           * estimate to mean anything. */
          locked = kf_locked();
          /* " ___" is TEST OFF's word, as at boot (build 72): no step since,
           * so the filter's verdict is still the one from before the test. */
          if (strcmp(c->trendstr, " ___") == 0) locked = false;
#endif
      } else {
          /* algos 0-9: no live lock flag exists ("hit" is rare), so the
           * long-window criterion stays, but it must be BACKED by the fast
           * 10 s average still sitting near 10 MHz — losing discipline now
           * kills the green in ~10 s, not minutes. */
          if      (f->full10000) { double e = f->avg10000 - 10000000.0;
                                   locked = (e > -0.001 && e < 0.001); }
          else if (f->full1000)  { double e = f->avg1000  - 10000000.0;
                                   locked = (e > -0.010 && e < 0.010); }
          if (locked && f->full10) {
              /* ONE FULL COUNT, not half of one.
               *
               * The 10 s average is a cycle count over ten seconds, so its
               * granularity is 0.1 Hz and it can only ever read a multiple of
               * that. A threshold of 50 mHz is therefore HALF A COUNT: it does
               * not mean "within 50 mHz", it means "the counter must read
               * exactly 10 000 000", so a single count either way kills the
               * green.
               *
               * 0.15 Hz is one count plus half a count of margin: a one-count
               * wobble passes, and a genuine loss of discipline — which is many
               * counts, and is what this guard exists to catch — still fails
               * it. The alternative, testing avg100 against 50 mHz, is
               * meaningful on ITS grid (10 mHz) but responds in 100 s where the
               * point of this guard is to kill the green in about ten. */
              double e10 = f->avg10 - 10000000.0;
              if (e10 < -0.150 || e10 > 0.150) locked = false;  /* stale echo */
          }
          if (strncmp(c->trendstr,"hit",3) == 0) locked = true;
      }
      return locked;
  }

  static void tft_update(const GpsData_t *g, const FreqSnap_t *f,
                         const CtrlData_t *c, const Uptime_t *u,
                         bool aht_ok, bool bmp_ok, bool ina_ok)
  {
      char s[28];

      /* ---- header right: LMT clock + day ---- */
      if (g->valid) {
          uint8_t lh, lm, ls, ld, lmo; uint16_t lyr;
          apply_time_offset(g->hours, g->mins, g->secs,
                            g->day, g->month, g->year,
                            &lh, &lm, &ls, &ld, &lmo, &lyr);
          snprintf(s, sizeof(s), "LMT %02d:%02d:%02d %s",
                   lh, lm, ls, day_of_week_str(ld, lmo, lyr));
      } else {
          snprintf(s, sizeof(s), "LMT --:--:-- ---");
      }
      if (s_hdr_sprite_ok) {
          /* ── sprite path: erase band in RAM, redraw both fields, one push ──
           * The whole header band is rebuilt each wake (product name is static
           * but cheap to redraw) so the LMT erase happens invisibly in RAM. */
          s_hdr_sprite.fillSprite(HPAL_BG);
          TFT_FONT_HEAD(s_hdr_sprite);
          s_hdr_sprite.setTextColor(HPAL_WHITE, HPAL_BG);
          /* product name left */
          {
              char hdr[24];
              snprintf(hdr, sizeof(hdr), "%s %s", PROGRAM_NAME, g_fw_version);
              s_hdr_sprite.setTextDatum(TL_DATUM);
              s_hdr_sprite.setTextPadding(0);
              s_hdr_sprite.drawString(hdr, TFT_S(6), TFT_SY(3) + TFT_YOFF);
          }
          /* LMT right-anchored. Drawn BEFORE the CPU field on purpose: with a
           * padding of TFT_S(130) TFT_eSPI erases a band running from
           * (anchor - padding) rightwards to the anchor — 276..471 on the 480
           * panel — which reaches well past the clock's own glyphs and into the
           * space the CPU reading sits in. Whether it reaches far enough to eat
           * a glyph depends on font metrics nobody should have to predict, so
           * the order answers it instead: CPU goes down last and carries no
           * padding of its own here (the whole band is rebuilt in RAM each
           * second), so neither field can erase the other. */
          s_hdr_sprite.setTextDatum(TR_DATUM);
          s_hdr_sprite.setTextPadding(HDR_LMT_PAD);
          s_hdr_sprite.drawString(s, TFT_W - TFT_S(6), TFT_SY(3) + TFT_YOFF);

          /* CPU last, on the centre line of the bar — see hdr_cpu_slot(). The
           * whole band is rebuilt in RAM each second, so this needs no padding
           * of its own; drawing it after the clock also means the clock's erase
           * can never reach it, whatever the two widths turn out to be.
           * 255 = not measured yet (the first second after boot): draw nothing
           * rather than a lie. */
          {
              uint8_t ld = cpu_load_pct();
              if (ld <= 100u) {
                  char cs[12];
                  int cx, pad;
                  snprintf(cs, sizeof(cs), "CPU %u%%", (unsigned)ld);
                  if (hdr_cpu_slot(s_hdr_sprite, cs, s, &cx, &pad)) {
                      s_hdr_sprite.setTextDatum(TC_DATUM);
                      s_hdr_sprite.setTextPadding(0);
                      s_hdr_sprite.drawString(cs, cx, TFT_SY(3) + TFT_YOFF);
                  }
              }
          }

          s_hdr_sprite.pushSprite(0, 0);
      } else {
          /* ── direct-draw fallback ── */
          TFT_FONT_HEAD(s_tft);
          s_tft.setTextColor(TFT_WHITE, TFT_COL_HEADER);
          s_tft.setTextDatum(TR_DATUM);
          s_tft.setTextPadding(HDR_LMT_PAD);
          s_tft.drawString(s, TFT_W - TFT_S(6), TFT_SY(3) + TFT_YOFF);
          /* CPU on the centre line, with a padding sized to the widest reading
           * the field can show so it erases its own previous value — 100% is
           * wider than 66% — and stops well short of the name and the clock. */
          {
              uint8_t ld = cpu_load_pct();
              if (ld <= 100u) {
                  char cs[12];
                  int cx, pad;
                  snprintf(cs, sizeof(cs), "CPU %u%%", (unsigned)ld);
                  if (hdr_cpu_slot(s_tft, cs, s, &cx, &pad)) {
                      s_tft.setTextDatum(TC_DATUM);
                      s_tft.setTextPadding(pad);
                      s_tft.drawString(cs, cx, TFT_SY(3) + TFT_YOFF);
                  }
              }
          }
      }
      s_tft.setTextDatum(TL_DATUM);

      /* ---- frequency, font 4 size 2, centred, colour-coded ----
       * Lock detection is algorithm-independent: based on the actual
       * deviation of the best available average from 10 MHz, since most
       * algorithms never emit the "hit" trend string (algos 3-5 only on
       * an exact 0.0 PID output, 6-9 never).  Thresholds:
       *   10000-s window: |e| ≤ 1.0 mHz  (1e-10)
       *    1000-s window: |e| ≤ 10  mHz  (1e-9)                          */
      {
          uint16_t fcol = TFT_COL_FREQ;   /* white by default; green on lock */
          bool locked = false;
          bool busy = (g_svin_active || g_warmup_active || g_calib_active);
          /* busy↔normal mode change: invalidate the cache so the next draw
           * fires. With the sprite the old band-wipe + separator touch-up are
           * gone — fillSprite(PAL_BG) erases the whole band in RAM and the
           * separators/side rails are never inside the sprite, so they stay. */
          static bool tft_prev_busy = false;
          if (tft_prev_busy != busy) {
              tft_prev_busy = busy;
              tft_prev[0][0] = '\0';
          }
          if (busy) {
              /* One phrasing for every long-running procedure: a spelled-out
               * name, then its progress figure. A short code like "CAL" is
               * ambiguous — C, CT and LC take very different times, so the
               * name says which one is running.
               *
               * The two figures differ in kind: warmup and the calibrations
               * count DOWN (seconds left), while survey-in counts UP — the
               * receiver reports elapsed time, and completion also depends on
               * accuracy, so a "remaining" figure would be a guess. The "+/-"
               * marks the accuracy so the pair reads unambiguously. The label
               * is "Survey" rather than "Survey-in" so the worst case (a
               * poor-signal fix: four-digit seconds AND three-digit metres)
               * still fits the 320-px panel in font 4. */
              if (g_svin_active && g_svin_now_mm && g_svin_now_mm < 1000u)
                  /* below a metre in millimetres (build 77): a long survey
                   * ends at a few centimetres, which whole metres showed as
                   * "+/-0m". Five-digit seconds with three-digit millimetres
                   * still fit the panel in font 4. */
                  snprintf(s, sizeof(s), "Survey %us +/-%umm",
                           (unsigned)g_svin_dur, (unsigned)g_svin_now_mm);
              else if (g_svin_active)
                  snprintf(s, sizeof(s), "Survey %us +/-%um",
                           (unsigned)g_svin_dur, (unsigned)g_svin_acc_m);
              else if (g_warmup_active)
                  snprintf(s, sizeof(s), "OCXO warmup %us",
                           (unsigned)g_warmup_remaining);
              else {
                  const char *what = (g_calib_kind == CALIB_CT) ? "Tune"
                                   : (g_calib_kind == CALIB_LC) ? "LTIC cal"
                                                                : "Calibrate";
                  snprintf(s, sizeof(s), "%s %us", what,
                           (unsigned)g_calib_remaining);
              }
              fcol = TFT_COL_HOLD;
          } else {
          /* The verdict comes from tft_loop_locked(), shared with the status
           * bar below so the two cannot disagree. This else branch continues
           * to the `#undef FW` below — it carries the whole not-busy path,
           * not just this line. */
          locked = tft_loop_locked(f, c);

          if      (c->holdover_mode) fcol = TFT_COL_HOLD;
          else if (locked)           fcol = TFT_COL_LOCK;

          /* Two panels, two ways of holding the reading still.
           *
           * 320×240 pads the value to a 14-char field: with a fixed-width
           * font that makes the WHOLE string a constant width regardless of
           * how many decimals the averaging window shows, so the centred text
           * has nothing to shift. (Monospace alone is not enough — it holds
           * the digits steady relative to each other, but a string that loses
           * a character still gets re-centred, moving every glyph half a
           * character sideways.)
           *
           * 480×320 leaves the value unpadded and anchors the string by its
           * right edge instead (FREQ_ANCHOR_X) — same result, "Hz" nailed
           * down, and verified on that panel. */
#if defined(GPSDO_TFT_ILI9488)
          #define FW 1
#else
          #define FW 14
#endif
          if      (f->full10000) { static char ff[16]; dtostrf(f->avg10000,FW,4,ff); snprintf(s,sizeof(s),"%s Hz",ff); }
          else if (f->full1000)  { static char ff[16]; dtostrf(f->avg1000, FW,3,ff); snprintf(s,sizeof(s),"%s Hz",ff); }
          else if (f->full100)   { static char ff[16]; dtostrf(f->avg100,  FW,2,ff); snprintf(s,sizeof(s),"%s Hz",ff); }
          else if (f->full10)    { static char ff[16]; dtostrf(f->avg10,   FW,1,ff); snprintf(s,sizeof(s),"%s Hz",ff); }
          else if (f->calcfreqint > 0) { snprintf(s,sizeof(s),"%*ld Hz",FW,(long)f->calcfreqint); }
          else { snprintf(s,sizeof(s),"no signal"); fcol = TFT_COL_ALERT; }
          #undef FW
          }

          /* colour participates in cache key */
          static uint16_t prev_fcol = 0;
          if (prev_fcol != fcol) { tft_prev[0][0] = '\0'; prev_fcol = fcol; }

          /* draw only when the displayed string or colour actually changed */
          if (strncmp(tft_prev[0], s, sizeof(tft_prev[0])-1) != 0) {
              strncpy(tft_prev[0], s, sizeof(tft_prev[0])-1);

              if (s_freq_sprite_ok) {
                  /* ── sprite path: erase+draw in RAM, one push to panel ── */
                  s_freq_sprite.fillSprite(PAL_BG);
                  /* Font per panel, exactly as the direct path: the sprites are
                   * created on BOTH panels, so hard-coding GF_* here would have
                   * kept the 320×240 build on the GFX faces regardless of the
                   * TFT_FONT_* macros. */
                  if (busy) TFT_FONT_STATUS(s_freq_sprite);
                  else      TFT_FONT_FREQ_ON(s_freq_sprite);
                  /* map RGB565 colour → palette index */
                  uint8_t pidx = (fcol == TFT_COL_LOCK)  ? PAL_LOCK
                               : (fcol == TFT_COL_HOLD)  ? PAL_HOLD
                               : (fcol == TFT_COL_ALERT) ? PAL_ALERT
                               : PAL_WHITE;
                  s_freq_sprite.setTextColor(pidx, PAL_BG);
                  /* text Y in sprite-local coords (screen Y − sprite top).
                   * On the 480×320 panel the big GF_FREQ glyph sits a touch
                   * low in the band; nudge it up 4 px for optical centring. */
#if defined(GPSDO_TFT_ILI9488)
                  int sy_local = (TFT_SY(40) + TFT_YOFF - 4) - FREQ_SPR_Y;
#else
                  int sy_local = (TFT_SY(40) + TFT_YOFF) - FREQ_SPR_Y;
#endif
                  /* Right-anchored (see FREQ_ANCHOR_X), both panels. Busy
                   * messages keep MC_DATUM: they are prose, not a column of
                   * digits, and there is nothing in them to line up. */
                  if (busy) {
                      s_freq_sprite.setTextDatum(MC_DATUM);
                      s_freq_sprite.drawString(s, TFT_W/2, sy_local);
                  } else {
                      s_freq_sprite.setTextDatum(MR_DATUM);
                      s_freq_sprite.drawString(s, FREQ_ANCHOR_X, sy_local);
                  }
                  if (!busy) TFT_FONT_FREQ_OFF(s_freq_sprite);
                  /* FREQ_SPR_Y is TFT_SY(22) — the sprite's first row lands
                   * exactly on the header separator, so the push would wipe it.
                   * Draw it into the sprite instead (PAL_WHITE is in the
                   * palette): line and text then go out in the same transfer,
                   * with nothing to repaint afterwards. The side rails need the
                   * same treatment — fillSprite clears the whole band, so
                   * without them the frame simply vanished either side of the
                   * frequency and the rails appeared not to meet the header
                   * line. */
                  s_freq_sprite.drawFastHLine(0, 0, TFT_W, PAL_WHITE);
                  s_freq_sprite.drawFastVLine(0,         0, FREQ_SPR_H, PAL_WHITE);
                  s_freq_sprite.drawFastVLine(TFT_W - 1, 0, FREQ_SPR_H, PAL_WHITE);
                  s_freq_sprite.pushSprite(0, FREQ_SPR_Y);
              } else {
                  /* ── direct-draw fallback (no sprite / low heap) ── */
                  if (busy) TFT_FONT_STATUS(s_tft);
                  else      TFT_FONT_FREQ_ON(s_tft);
                  s_tft.setTextColor(fcol, TFT_COL_BG);
                  s_tft.setTextPadding(TFT_S(316));
                  if (busy) {
                      s_tft.setTextDatum(MC_DATUM);
                      s_tft.drawString(s, TFT_W/2, TFT_SY(40) + TFT_YOFF);
                  } else {
                      s_tft.setTextDatum(MR_DATUM);
                      s_tft.drawString(s, FREQ_ANCHOR_X, TFT_SY(40) + TFT_YOFF);
                  }
                  if (!busy) TFT_FONT_FREQ_OFF(s_tft);
                  /* the wide padding fill spills past the freq separator and
                   * the side rails — redraw them after each update */
                  s_tft.drawFastHLine(0, TFT_SY(58), TFT_W, TFT_COL_FRAME);
                  s_tft.drawFastVLine(0,         TFT_SY(23), TFT_SY(58) - TFT_SY(23), TFT_COL_FRAME);
                  s_tft.drawFastVLine(TFT_W - 1, TFT_SY(23), TFT_SY(58) - TFT_SY(23), TFT_COL_FRAME);
              }
          }
          s_tft.setTextDatum(TL_DATUM);
      }

      /* ---- info grid, left column ---- */
      if (g->valid)
          snprintf(s,sizeof(s),"UTC: %02d:%02d:%02d %s", g->hours,g->mins,g->secs,
                   day_of_week_str(g->day,g->month,g->year));
      else snprintf(s,sizeof(s),"UTC: --:--:--");
      tft_val(1, TFT_COL_L, TFT_GRID_Y+0*TFT_ROW_H, TFT_S(156), TFT_COL_VALUE, s);

      if (g->valid) snprintf(s,sizeof(s),"DATE: %02d/%02d/%04d", g->day,g->month,g->year);
      else          snprintf(s,sizeof(s),"DATE: --/--/----");
      tft_val(2, TFT_COL_L, TFT_GRID_Y+1*TFT_ROW_H, TFT_S(156), TFT_COL_VALUE, s);

      snprintf(s,sizeof(s),"Uptime: %s %s", u->days_str, u->time_str);
      tft_val(3, TFT_COL_L, TFT_GRID_Y+2*TFT_ROW_H, TFT_S(156), TFT_COL_VALUE, s);

      snprintf(s,sizeof(s),"Algo: %u %s", c->active_algo, c->trendstr);
      tft_val(4, TFT_COL_L, TFT_GRID_Y+3*TFT_ROW_H, TFT_S(156), TFT_COL_VALUE, s);

#if defined(GPSDO_TFT_ILI9488)
      /* One right-hand alignment line per column, measured once.
       *
       * The left column reads down to "hPa" on the BMP row and the right column
       * to "ns" on the phase row: those are the widest strings in their columns,
       * so the eye already takes their right edges as the columns' edges. The
       * remaining fields are pulled onto those lines instead of being left to
       * stop wherever their own text happens to run out.
       *
       * Measured, not estimated. Every value in these rows is fixed-width
       * (dtostrf with explicit widths), so each string has a constant width and
       * a constant right edge — but that edge follows from the font's glyph
       * metrics, which are not the sort of thing to guess at. The sample strings
       * use '0' for every digit: FreeSans digits are tabular, so a zero measures
       * exactly as wide as any other, so this is the real edge.
       * Computed on first use: these strings change their digits, never their
       * shape. */
      static int16_t align_L = 0, align_R = 0;
      if (align_L == 0) {
          align_L = TFT_COL_L + tft_text_w("BMP: 00.00 C 0000.00 hPa");
          align_R = TFT_COL_R + tft_text_w("Vph: 0.000 V dph: +0000ns");
      }
#endif

      { static char fv[8];
        double vctl = ((double)c->avg_vctl_adc / 4096.0) * 3.3 * g_adc_vdiv;
        dtostrf(vctl, 5, 3, fv);
#if defined(GPSDO_TFT_ILI9488)
        /* Split, so "Vct: 1.970 V" can sit on the alignment line while
         * "PWM:" stays with the other labels at the column's left edge. As
         * one string only one of those two could be true.
         *
         * Both carry padding. Zero padding looks safe here because "%5u" and
         * dtostrf(5,3) are fixed-width, but fixed character count is not
         * fixed pixel width in a proportional font: without padding the last
         * PWM digit keeps fragments of the digit before it.
         *
         * Sized by measurement rather than assumption, like the rows below:
         * the value's pad is its own widest form, the label's is the rest of
         * the space up to it, so the two tile the row exactly and cannot
         * overlap. */
        static int16_t vct_w = 0;
        if (vct_w == 0) vct_w = tft_text_w("Vct: 0.000 V");
        snprintf(s,sizeof(s),"PWM: %5u", c->pwm_output);
        tft_val(5, TFT_COL_L, TFT_GRID_Y+4*TFT_ROW_H,
                (uint16_t)(align_L - vct_w - TFT_COL_L), TFT_COL_VALUE, s);
        snprintf(s,sizeof(s),"Vct: %s V", fv);
        tft_val_r(19, align_L, TFT_GRID_Y+4*TFT_ROW_H,
                  (uint16_t)vct_w, TFT_COL_VALUE, s);
#else
        snprintf(s,sizeof(s),"PWM:%5u Vct:%sV", c->pwm_output, fv);
        tft_val(5, TFT_COL_L, TFT_GRID_Y+4*TFT_ROW_H, TFT_S(156), TFT_COL_VALUE, s);
#endif
      }

      /* ---- info grid, right column ---- */
      if (g->pos_valid) {
          if (g->time_mode) {
              snprintf(s,sizeof(s),"Sat: %2d HDOP: TIME", g->sats);
          } else {
              static char fhd[8]; dtostrf((double)g->hdop/100.0,4,2,fhd);
              snprintf(s,sizeof(s),"Sat: %2d HDOP: %s", g->sats, fhd);
          }
      } else snprintf(s,sizeof(s),"Sat: %2d no fix", g->sats);
      tft_val(6, TFT_COL_R, TFT_GRID_Y+0*TFT_ROW_H, TFT_S(148), TFT_COL_VALUE, s);

      if (g->pos_valid) { static char fl[12]; dtostrf(g->lat,10,6,fl);
          snprintf(s,sizeof(s),"Lat: %s",fl); }
      else snprintf(s,sizeof(s),"Lat: ---");
      tft_val(7, TFT_COL_R, TFT_GRID_Y+1*TFT_ROW_H, TFT_S(148), TFT_COL_VALUE, s);

      if (g->pos_valid) { static char fn[12]; dtostrf(g->lon,10,6,fn);
          snprintf(s,sizeof(s),"Lon: %s",fn); }
      else snprintf(s,sizeof(s),"Lon: ---");
      tft_val(8, TFT_COL_R, TFT_GRID_Y+2*TFT_ROW_H, TFT_S(148), TFT_COL_VALUE, s);

      if (g->pos_valid) snprintf(s,sizeof(s),"Alt:  %dm",(int)(g->alt + g_altitude_offset));
      else              snprintf(s,sizeof(s),"Alt: ---");
#if defined(GPSDO_TFT_ILI9488)
      snprintf(s,sizeof(s), g->pos_valid ? "Alt:  %d m" : "Alt: ---",
               (int)(g->alt + g_altitude_offset));
      /* Alt gives up the right half of its field to qErr. Grouping is the whole
       * point: qErr is the receiver's own report on its 1PPS, so it belongs
       * with the fix data, which then leaves the row below free to hold Vcc
       * beside Vdd — supplies together, GPS together. This row is where the
       * space was: ~134 px of slack after the altitude, so the split costs
       * nothing the grid was using.
       *
       * Label and value are two fields, not one string. Right-anchoring the
       * whole thing nailed "ns" down but then dragged "qErr:" along with the
       * digits — the label belongs to the slot, not to the value. So the label
       * sits at its slot's left edge and never moves, the value keeps a right
       * anchor so the unit stays put, and only the gap between them changes.
       * This is how the Vph/dph row has always behaved: fixed label,
       * fixed-width value.
       *
       * All three paddings tile the original Alt field exactly and must not
       * overlap. TFT_eSPI fills background rightward from a TL_DATUM anchor and
       * leftward from a TR_DATUM one, so if two fills met, every repaint would
       * erase the neighbour's tail:
       *     Alt     TFT_S(70) = 105 px   252..357   ("Alt:  175 m" ~88 px)
       *     qErr:   TFT_S(30) =  45 px   357..402   ("qErr:"       ~41 px)
       *     value   TFT_S(48) =  72 px   402..474   ("+12.3ns"     ~63 px)
       * 105 + 45 + 72 = 222 = TFT_S(148), the width the field had as one cell.
       * The label carries padding only so that it erases itself when SAW goes
       * off and its string becomes empty.
       *
       * The 320 panel keeps the field undivided and leaves qErr in the sensor
       * row below: at 8 px per character the two strings want ~168 px there and
       * the cell is 148. */
      tft_val(9, TFT_COL_R, TFT_GRID_Y+3*TFT_ROW_H, TFT_S(70), TFT_COL_VALUE, s);
  #ifdef GPSDO_LTIC
      /* Guarded like the row it came from: qErr only ever shows under algo 10,
       * which is the LTIC algorithm, so without that hardware these two fields
       * would repaint an empty slot once a second forever. */
      {
          bool saw = g_qerr_enable;   /* what dph has had removed, whatever the algo */
          if (saw && g_qerr_valid) {
              /* Always a sign and a fixed-width magnitude, so the digits don't
               * shuffle sideways when qErr crosses zero — otherwise the '-'
               * appears and disappears and shifts everything after it. */
              double q = (double)g_qerr_ns;
              char sign = (q < 0.0) ? '-' : '+';
              static char fq[8]; dtostrf(fabs(q), 4, 1, fq);  /* width 4: " 9.9" */
              snprintf(s, sizeof(s), "%c%sns", sign, fq);
          } else if (saw) {
              snprintf(s, sizeof(s), "---");
          } else {
              s[0] = '\0';
          }
          tft_val  (17, TFT_COL_R + TFT_S(70),  TFT_GRID_Y+3*TFT_ROW_H,
                    TFT_S(30), TFT_COL_VALUE, saw ? "qErr:" : "");
          tft_val_r(14, TFT_COL_R + TFT_S(148), TFT_GRID_Y+3*TFT_ROW_H,
                    TFT_S(48), TFT_COL_VALUE, s);
      }
  #endif
#else
      snprintf(s,sizeof(s), g->pos_valid ? "Alt:%dm" : "Alt:---",
               (int)(g->alt + g_altitude_offset));
      tft_val(9, TFT_COL_R, TFT_GRID_Y+3*TFT_ROW_H, TFT_S(64), TFT_COL_VALUE, s);
  #ifdef GPSDO_LTIC
      {   /* Guarded like the row it came from: qErr only ever shows under the
           * LTIC algorithms, so without that hardware this would repaint an
           * empty slot once a second forever. */
          bool saw = g_qerr_enable;   /* what dph has had removed, whatever the algo */
          if (saw && g_qerr_valid) {
              /* Fixed-width magnitude and an always-present sign, so the digits
               * do not shuffle sideways when qErr crosses zero. */
              double q = (double)g_qerr_ns;
              char sign = (q < 0.0) ? '-' : '+';
              static char fq[8]; dtostrf(fabs(q), 4, 1, fq);  /* width 4: " 9.9" */
              snprintf(s, sizeof(s), "%c%sns", sign, fq);
          } else if (saw) {
              snprintf(s, sizeof(s), "---");
          } else {
              s[0] = '\0';
          }
          /* LABEL AND VALUE ARE TWO FIELDS. Anchoring them as a single
           * right-anchored string keeps "ns" still but drags "qEr:" left and
           * right as the digits change width. The label belongs to the slot,
           * not to the value — exactly what the 480 branch above does.
           *
           * The label carries padding of its own so that it erases itself when
           * SAW goes off and its string becomes empty. Paddings are MEASURED
           * widths of each field's widest form, not 8 px per character — font 2
           * is proportional and the two disagree by a fifth:
           *     Alt     TFT_S(64) = 64 px   168..232   ("Alt:1750m"  60)
           *     "qEr:"  TFT_S(26) = 26 px   232..258   ("qEr:"       25)
           *     value   TFT_S(56) = 56 px   258..314   ("+123.4ns"   56)
           * 64 + 26 + 56 = 146 = TFT_COL_R..314, so the three fills tile the
           * row exactly and none erases its neighbour's edge.
           *
           * The anchor is 314, not the cell's own 316: it is the alignment
           * line this panel already uses for Vdd (TFT_W - TFT_S(6)), and dph
           * and the INA current are pinned to it too, so the four right edges
           * form one column instead of four near-misses. */
          tft_val  (17, TFT_COL_R + TFT_S(64), TFT_GRID_Y+3*TFT_ROW_H,
                    TFT_S(26), TFT_COL_VALUE, saw ? "qEr:" : "");
          tft_val_r(14, TFT_COL_R + TFT_S(146), TFT_GRID_Y+3*TFT_ROW_H,
                    TFT_S(56), TFT_COL_VALUE, s);
      }
  #endif
#endif

#if defined(GPSDO_TFT_ILI9488)
      /* Split so the current lands on the right column's alignment line,
       * level with the "ns" above it. Both fields need padding: each
       * collapses to a shorter form when the sensor is missing, and a
       * shrinking string leaves its old tail behind otherwise.
       *
       * Both dtostrf widths are sized for the LONGEST form, not the usual
       * one, because dtostrf's width is a MINIMUM, not a field size: ask
       * for five and "12.050" still prints six. Get that wrong and the
       * text after the number jumps a digit's width the moment the value
       * crosses a power of ten — exactly what the pressure field did below
       * 1000 hPa.
       *   voltage 6: "12.050" / " 4.920", either side of 10 V.
       *   current 7: "1250.00" / " 178.00": a DOCXO's oven can pull over
       *     an amp on warm-up, and the point of this field is to watch that.
       *
       * The split is measured, not apportioned. align_R was measured from
       * the phase row's whole string, so the current's widest form is the
       * only other number needed and the two then tile the row exactly.
       * That matters more here than elsewhere: at 1250 mA the two fields
       * want ~211 px of the 219 available, so there is no room for a
       * constant that guesses wrong. */
      { static char fv[10],fi[10];
        static int16_t ina_ma_w = 0;
        if (ina_ma_w == 0) ina_ma_w = tft_text_w("0000.00 mA");
        if (ina_ok) {
            dtostrf(g_ina_volt,6,3,fv); dtostrf(g_ina_curr,7,2,fi);
            snprintf(s,sizeof(s),"INA: %s V",fv);
        } else {
            snprintf(s,sizeof(s),"INA: ---");
        }
        tft_val(10, TFT_COL_R, TFT_GRID_Y+4*TFT_ROW_H,
                (uint16_t)(align_R - ina_ma_w - TFT_COL_R), TFT_COL_VALUE, s);
        if (ina_ok) snprintf(s,sizeof(s),"%s mA",fi);
        else        s[0] = '\0';
        tft_val_r(20, align_R, TFT_GRID_Y+4*TFT_ROW_H,
                  (uint16_t)ina_ma_w, TFT_COL_VALUE, s);
      }
#else
      /* TWO FIELDS, so the current lands on this panel's right-hand alignment
       * line — the same 314 that Vdd, qErr and dph are anchored to. As one
       * string its right edge was wherever the text happened to end (309 with
       * today's readings) and it moved whenever a digit was gained or lost.
       *
       * The paddings are the MEASURED widths of each field's widest form, not
       * 8 px per character — font 2 is proportional, and the difference is not
       * small: "INA:4.920V" measures 68 px where counting characters says 80.
       *     voltage  TFT_S(76) = 76 px   168..244   ("INA:12.050V" 76)
       *     current  TFT_S(70) = 70 px   244..314   ("1250.00mA"   69)
       * 76 + 70 = 146 = TFT_COL_R..314, so the two fills tile the row exactly
       * and neither erases the other's edge.
       *
       * Both widest forms, not today's: dtostrf's width is a MINIMUM, so a
       * 12 V supply prints six characters where 4.9 V prints five, and a
       * DOCXO's oven pulls past 1000 mA on warm-up and prints seven. Sizing
       * for the usual reading is what makes a field eat its neighbour the one
       * time it matters.
       *
       * The space after the colon is gone — that is the 6 px that decides
       * whether the 12 V form fits, and it also puts this row in step with
       * "Alt:", "Vph:", "Vcc:" and "Vdd:", none of which carries one. */
      { static char fv[10],fi[10];
        if (ina_ok) { dtostrf(g_ina_volt,5,3,fv);
                      snprintf(s,sizeof(s),"INA:%sV",fv); }
        else          snprintf(s,sizeof(s),"INA:---");
        tft_val(10, TFT_COL_R, TFT_GRID_Y+4*TFT_ROW_H,
                TFT_S(76), TFT_COL_VALUE, s);
        if (ina_ok) { dtostrf(g_ina_curr,6,2,fi);
                      snprintf(s,sizeof(s),"%smA",fi); }
        else          s[0] = '\0';
        tft_val_r(20, TFT_COL_R + TFT_S(146), TFT_GRID_Y+4*TFT_ROW_H,
                  TFT_S(70), TFT_COL_VALUE, s);
      }
#endif

      /* ---- sensor row ---- */
      /* ft/fp declared at function scope so the split-field path below (which
       * lives outside the bmp_ok block) can still see them. */
      static char ft[8], fp[10];
      if (bmp_ok) {
          /* Pressure width is 7 (480) / 6 (320), not 6 / 5. dtostrf's width is a
           * MINIMUM, not a field size: "1013.25" overruns a 6 and prints seven
           * characters, while "999.87" fits and prints six. So every time the
           * weather dropped below 1000 hPa the string lost a character and the
           * whole tail — "hPa" included — slid one digit left. Asking for the
           * width the four-digit form actually needs pads the three-digit form
           * with a leading space instead, and the unit stops moving.
           *
           * This is also what the left column's alignment line is measured
           * against ("BMP: 00.00 C 0000.00 hPa"), so below 1000 hPa the field
           * was not even reaching its own line. */
#if defined(GPSDO_TFT_ILI9488)
          dtostrf(g_bmp_temp,5,2,ft); dtostrf(g_bmp_pres,7,2,fp);
#else
          dtostrf(g_bmp_temp,4,1,ft); dtostrf(g_bmp_pres,6,1,fp);
#endif
      }
#if defined(GPSDO_TFT_ILI9488)
      /* On 480×320 BMP is split like AHT/Vct: label+temp left-anchored,
       * pressure right-anchored to align_L so "hPa" sits exactly on the
       * column's alignment line (same edge as "% rH" below and "V" in Vct
       * above). A single right-anchored string would drift instead:
       * dtostrf pads short numbers with a SPACE (narrower than a '0' in
       * FreeSans), so below 10°C or 1000 hPa the whole tail would shift
       * left of align_L. Right-anchoring the pressure+unit alone keeps
       * that drift invisible: the string's right edge is pinned no matter
       * what its left pad is.
       *
       * Padding: temp slot is the gap from TFT_COL_L to the pressure slot's
       * left start. Pressure slot pad TFT_S(70) covers "0000.00 hPa" (~95
       * px). align_L − TFT_COL_L ≈ 234, so temp gets ~139 and pressure ~95. */
      {
          const int16_t pres_pad = TFT_S(70);
          const int16_t pres_x   = align_L;
          const int16_t temp_pad = (uint16_t)(pres_x - pres_pad - TFT_COL_L);
          if (bmp_ok) {
              snprintf(s,sizeof(s),"BMP: %s C",ft);
          } else {
              snprintf(s,sizeof(s),"BMP: ---");
          }
          tft_val(11, TFT_COL_L, TFT_SENS_Y, temp_pad, TFT_COL_VALUE, s);
          if (bmp_ok) {
              snprintf(s,sizeof(s),"%s hPa",fp);
          } else {
              snprintf(s,sizeof(s),"");
          }
          tft_val_r(19, pres_x, TFT_SENS_Y, pres_pad, TFT_COL_VALUE, s);
      }
#else
      if (bmp_ok) {
          /* ft/fp from the function-scope declaration above */
          snprintf(s,sizeof(s),"BMP: %sC %shPa",ft,fp);
      }
      else snprintf(s,sizeof(s),"BMP: ---");
      tft_val(11, TFT_COL_L, TFT_SENS_Y, TFT_S(156), TFT_COL_VALUE, s);
#endif

      if (aht_ok) { static char ft[8],fh[8];
          dtostrf(g_aht_temp,4,2,ft); dtostrf(g_aht_humi,4,2,fh);
#if defined(GPSDO_TFT_ILI9488)
          /* temp left-anchored in the right column; humidity right-anchored to
           * the screen edge (like Vdd) so the "% rH" stays pinned. Draw them
           * as two separate slots so neither floats when the other changes. */
          snprintf(s,sizeof(s),"AHT: %s C",ft);
#else
          snprintf(s,sizeof(s),"AHT: %sC %s%%rH",ft,fh);
#endif
      }
      else {
#if defined(GPSDO_TFT_ILI9488)
          snprintf(s,sizeof(s),"AHT: ---");
#else
          snprintf(s,sizeof(s),"AHT: ---");
#endif
      }
#if defined(GPSDO_TFT_ILI9488)
      /* AHT sits in the LEFT column of the second sensor row, directly
       * under BMP: the two environmental sensors share a column and the
       * electrical fields — phase, then the supply rails — share the
       * other. Vph/dph is drawn further down in this file because the
       * phase field has to stay inside the LTIC guard; source order and
       * screen order part company here.
       *
       * Temp left-anchored, humidity right-anchored to align_L so the
       * "% rH" stays pinned. Two separate slots, so neither floats when the
       * other changes width. Padding: temp TFT_S(70) = 105 px covers
       * "AHT: 25.50 C" (~103); humidity TFT_S(60) = 90 px covers "45.50 %
       * rH" (~88). They fill 12..117 and 147..237, and the 30 px between is
       * written by neither, so it stays background.
       *
       * The right anchor is align_L — the same line "hPa" ends on in the
       * row above and "Vct: … V" ends on further up, so the column has one
       * edge rather than three near-misses. That also keeps it clear of
       * Vcc, which starts at 252 in the next column. */
      { const int16_t rh_pad = TFT_S(60);            /* fits "45.30 % rH" */
        tft_val(12, TFT_COL_L, TFT_SENS_Y + TFT_ROW_H,
                (uint16_t)(align_L - rh_pad - TFT_COL_L), TFT_COL_VALUE, s);
        if (aht_ok) { static char fh[8]; dtostrf(g_aht_humi,4,2,fh);
            snprintf(s,sizeof(s),"%s %% rH",fh);
            tft_val_r(16, align_L, TFT_SENS_Y + TFT_ROW_H,
                      (uint16_t)rh_pad, TFT_COL_VALUE, s);
        } else {
            tft_val_r(16, align_L, TFT_SENS_Y + TFT_ROW_H,
                      (uint16_t)rh_pad, TFT_COL_VALUE, "");
        }
      }
#else
      /* AHT joins BMP in the left column, one row below it — environmental
       * sensors together, phase data on the right. Same grouping as the 480.
       * "AHT: 50.0C 11.7%rH" is 18 ch = 144 px at 8 px per character, inside
       * the 156 px left cell with room to spare; it was already fitting the
       * narrower 148 px right cell it came from. */
      tft_val(12, TFT_COL_L, TFT_SENS_Y + TFT_ROW_H, TFT_S(156), TFT_COL_VALUE, s);
#endif

#ifdef GPSDO_LTIC
      /* ---- LTIC phase row (only when the TIC hardware is built in) ----
       * Shows the latched TIC voltage, and — once LC has calibrated the
       * detector — the derived phase in ns. Phase is measured RELATIVE to
       * the calibrated zero_offset (the mid-point of the swept band), not
       * from 0 V, and uses the MEASURED ns_per_volt from LC, mirroring the
       * loop's own ltic_phase_error_ns(). A compile-time constant in its
       * place would read nothing once calibrated (zero_offset unknown at
       * compile time) or, if set anyway, would simply be wrong. */
      {
          static char fv[8]; dtostrf((double)g_ltic_voltage, 5, 3, fv);
          const bool cal = (g_ltic.ns_per_volt > 1.0f);
          /* ns_per_volt is a LOCAL slope: LC reads it in a narrow window
           * around the anchor it places at 0.632*Vsat, because the ramp is
           * V = Vsat*(1 - e^(-phase/tau)) and an exponential has no single
           * slope. Far from that anchor the curve flattens and the linear
           * reading understates the phase; past Vsat the stop pulse has
           * simply missed the window and the cap charges on to the supply
           * rail, at which point the number means nothing whatever.
           *
           * That saturated state is not hypothetical: it can sit rock-steady
           * at a plausible reading while the true phase is unknown, and looks
           * no different from a valid one unless the raw voltage is also
           * checked against Vsat. A reading that is wrong is recoverable; a
           * reading that is wrong and looks calm is not.
           *
           * Vsat is not stored — LC fits it, places the anchor and discards
           * it — but the anchor IS 0.632*Vsat by construction, so zero_offset
           * recovers it. The 15%..85% band is where the local slope stays
           * within about a third of its anchor value.
           *
           * The loop's own guard (railed_now, gpsdo_algorithms.cpp) tests a
           * hard-coded 3.28 V; on a detector saturating near 2.9 V that never
           * fires, so it gives no protection here.
           *
           * All of this lives in ltic_display_phase(), which the serial
           * report calls too, so this row and that line cannot disagree
           * about the same instant.
           *
           * The sawtooth comes out there too, and not gated on the algorithm:
           * ubx_timtp_correction_ns() returns 0 unless SAW is on and a fresh
           * qErr exists — the sawtooth is the receiver's, not the loop's, so
           * it is removed whatever is steering. This is what makes dph usable
           * under algorithms 3-9, which never call the loop's phase path at
           * all: a frequency-only loop holds frequency but has no mechanism
           * to correct an accumulated phase offset, so a settled reading
           * there is a memory of the last transient, not a live property of
           * the oscillator. */
          double ns = 0.0;
          const bool in_band = ltic_display_phase(&ns);

          /* The formatted phase, for BOTH panels.
           *
           * The decimal appears only below 100 ns: the 320 cuts a 55 px pad for
           * this field and its own comment warns that a five-digit reading
           * would overrun the label, and "+1234.5ns" is two characters past
           * that. Below 100 the widest form "-99.9ns" is exactly the seven
           * characters the field was measured for, and in the locked regime —
           * the only place a tenth of a nanosecond is worth reading — the
           * decimal is always there.
           *
           * dtostrf, not "%.1f": this file uses no float conversions in
           * snprintf anywhere, deliberately, because they need Float printf
           * enabled in the IDE and print "?" when it is not. dtostrf is
           * Arduino-native and always safe. It emits no leading "+", so the
           * sign is prepended to keep the field's width constant either way. */
          char phs[14], phb[12];
          if (cal) {
              if (ns > -100.0 && ns < 100.0) {
                  dtostrf(ns, -1, 1, phb);
                  snprintf(phs, sizeof(phs), "%s%sns", (ns >= 0.0) ? "+" : "", phb);
              } else {
                  snprintf(phs, sizeof(phs), "%+ldns",
                           (long)(ns < 0.0 ? ns - 0.5 : ns + 0.5));
              }
          } else {
              phs[0] = '\0';
          }

#if defined(GPSDO_TFT_ILI9488)
          /* FIRST sensor row, RIGHT column — swapped with AHT so the
           * environmental sensors share the left column and the electrical
           * fields the right, with the supply rails directly beneath.
           *
           * Split into label and value, like qErr and Vdd: the label holds the
           * column's left edge, "ns" is pinned to the column's right-hand
           * alignment line, and only the gap between them moves. Drawn as one
           * string the tail wandered — "%+4ld" is four characters wide for a
           * three-digit reading and five for a four-digit one, so "ns" hopped
           * sideways every time the phase crossed 1000, which is precisely when
           * one is watching it.
           *
           * "dph", not "dPh", to match "Vph" beside it: same shape, same case.
           *
           * The split is measured, not apportioned by eye. align_R was itself
           * measured from the whole string, so the label's own width is the only
           * other number needed and the two then tile the field exactly — no
           * constant has to assume how wide FreeSans renders "Vph: 0.000 V dph:".
           * Guessing here is what makes fields overlap and eat each other's
           * edges on repaint, and the guesses in this file have not had a good
           * record.
           *
           * Both fields need their padding: each collapses to a shorter form —
           * the value to nothing at all — when LC has not calibrated the ramp,
           * and a shrinking string leaves its tail behind otherwise. The label's
           * pad equals its own widest form, which is exactly what erases "dph:"
           * when the reading falls back to bare volts. */
          /* ONE DECIMAL WHILE IT FITS, WHOLE NANOSECONDS ABOVE THAT.
           *
           * The serial report has always printed dph to one decimal and the
           * panel printed it whole, which was invisible while the readings were
           * hundreds of nanoseconds and glaring once the loop settled to single
           * digits: the log said -5.2 and the panel said -5.
           *
           * The decimal cannot simply be added, because both phase fields are
           * sized to the string "+0000ns" — the 480 measures align_R from it,
           * the 320 cuts a 55 px pad for it and its own comment warns that a
           * five-digit reading would overrun the label. "+1234.5ns" is two
           * characters past that. So the decimal appears only below 100 ns,
           * where the widest form "-99.9ns" is exactly the seven characters the
           * field was measured for, and above it the format falls back to the
           * whole numbers the pad was cut for. In the locked regime — which is
           * where a tenth of a nanosecond is worth reading at all — the decimal
           * is always there.
           *
           * dtostrf, not "%.1f": this file uses no float conversions in
           * snprintf anywhere, deliberately, because they need Float printf
           * enabled in the IDE and print "?" when it is not. dtostrf is
           * Arduino-native and always safe. It emits no leading "+", so the
           * sign is prepended to keep the field's width constant either way. */
          static int16_t ph_lab_w = 0;
          if (ph_lab_w == 0) ph_lab_w = tft_text_w("Vph: 0.000 V dph:");
          const int16_t ns_pad = (int16_t)(align_R - TFT_COL_R - ph_lab_w);
          snprintf(s, sizeof(s), cal ? "Vph: %s V dph:" : "Vph: %s V", fv);
          tft_val(13, TFT_COL_R, TFT_SENS_Y,
                  (uint16_t)ph_lab_w, TFT_COL_VALUE, s);
          /* "ovf" rather than a dimmed colour: tft_val only repaints when the
           * STRING changes, and out of band the value is pinned — so a colour
           * would never get applied in exactly the case it was meant for. The
           * raw Vph sits beside it and says which end it ran out of. */
          if (cal && in_band) snprintf(s, sizeof(s), "%s", phs);
          else if (cal)       snprintf(s, sizeof(s), "ovf");
          else                s[0] = '\0';
          tft_val_r(21, align_R, TFT_SENS_Y,
                    (uint16_t)ns_pad, TFT_COL_VALUE, s);
#else
          /* Right column, top sensor row — the place the 480 puts it.
           *
           * TWO FIELDS, NOT ONE STRING, for the reason the 480 states: a single
           * right-anchored string nails the unit down but drags the label along
           * with the digits. Vph keeps its slot's left edge and never moves;
           * the phase keeps a right anchor so "ns" stays put; only the gap
           * between them changes.
           *
           * It would not fit as one string either: at 8 px per character
           * "Vph:1.951V dph:+110ns" is 21 ch = 168 px, and this cell is only
           * 148.
           *
           * THREE fields, not two: the label has its own slot. Counted at 8 px
           * per character the row seemed to want 168 px of a 148 px cell;
           * measured, "Vph:1.951V" is 70 px rather than 80 and a bare "d:" is
           * 10 rather than 16, so the row has 20 px more than character-
           * counting credited it with. Font 2 is proportional; counting
           * characters overstates width by about a fifth.
           *
           * The paddings tile the row exactly, so no fill erases a neighbour:
           *     Vph    TFT_S(73) = 73 px   168..241   ("Vph:1.951V"  70)
           *     "dp:"  TFT_S(18) = 18 px   241..259   ("dp:"         17)
           *     phase  TFT_S(55) = 55 px   259..314   ("+1030ns"     51)
           * 73 + 18 + 55 = 146 = TFT_COL_R..314, the alignment line Vdd, qErr
           * and the INA current all sit on.
           *
           * The value's pad is sized for a FOUR-digit phase, which is what the
           * detector's unambiguous range allows and what this field was sized
           * for when it was one cell. A five-digit reading would be 59 px and
           * would overrun the label — if LC ever calibrates a range that wide,
           * this pad and the label's have to be re-cut, not left to find out.
           *
           * Vph's pad is its own width plus 3, which is what puts "d:" three
           * pixels off the "V" — Vph is fixed-width (dtostrf 5,3 spans
           * 0.000..9.999), so that gap is a constant, not today's coincidence.
           *
           * The label follows CAL, like the value: with the detector
           * uncalibrated there is no phase to label, and its own padding is
           * what erases it. */
          snprintf(s, sizeof(s), "Vph:%sV", fv);
          tft_val(13, TFT_COL_R, TFT_SENS_Y, TFT_S(73), TFT_COL_VALUE, s);
          tft_val(22, TFT_COL_R + TFT_S(73), TFT_SENS_Y,
                  TFT_S(18), TFT_COL_VALUE, cal ? "dp:" : "");
          /* No width specifier any more: the field is right-anchored, so the
           * digits end in the same place whether or not the string is padded,
           * and a fixed width would fight the variable-length decimal form. */
          snprintf(s, sizeof(s), "%s", phs);
          tft_val_r(21, TFT_COL_R + TFT_S(146), TFT_SENS_Y,
                    TFT_S(55), TFT_COL_VALUE, s);
#endif
      }
#endif /* GPSDO_LTIC — the phase row ends here */

      /* Supply rails: Vcc (the 5 V input, halved by a divider on PA0) and Vdd
       * (the MCU's own 3.3 V, from VREFINT: 1.21 V * 4096 / adc).
       *
       * Deliberately OUTSIDE the LTIC guard above. Neither rail has anything
       * to do with the TIC hardware, and gating Vdd on it would hide the
       * reading on any board without a TIC, which still has a 3.3 V rail
       * worth watching. The two share this row's right half — the left half
       * is the phase field, which simply stays empty without LTIC.
       *
       * Drawn as separate fields rather than one string, so neither shifts as
       * the other's width changes: Vcc is left-aligned in the R column, Vdd is
       * anchored to the right screen edge (TR_DATUM), same as the LMT clock. */
      {
          static char fv[8];
          float vdd = (c->avg_vdd_adc > 0)
                    ? (float)((1.21 * 4096.0) / (double)c->avg_vdd_adc) : 0.0f;
#if defined(GPSDO_TFT_ILI9488)
  #ifdef GPSDO_VCC
          /* Same conversion as the telemetry line: the divider halves the rail
           * and the ADC reference is the nominal 3.3 V. Vdd beside it is derived
           * from VREFINT and is the honest figure for that reference — if this
           * ever has to be a measurement rather than an indication, scale by the
           * measured Vdd instead of the nominal and the two will stop disagreeing
           * by ~0.5%. */
          if (c->avg_vcc_adc > 0) {
              /* Three decimals, like Vctl and the INA voltage — the divider
               * halves the rail, so the ADC's own LSB is worth ~1.6 mV at the
               * input and the third digit is carrying real information rather
               * than dressing up noise. */
              static char fc[10];
              dtostrf((double)c->avg_vcc_adc / 4096.0 * 3.3 * 2.0, 5, 3, fc);
              /* The label follows the jumper (VS), not the pin: same divider,
               * same scaling, different subject. Calling a 4.1 V reference
               * "Vcc" would read as a supply that had half collapsed. */
              snprintf(s, sizeof(s), "%s: %s V",
                       (g_vsense_src == VSENSE_VREF) ? "Vref" : "Vcc", fc);
          } else {
              snprintf(s, sizeof(s), "%s: ---",
                       (g_vsense_src == VSENSE_VREF) ? "Vref" : "Vcc");
          }
          tft_val(18, TFT_COL_R, TFT_SENS_Y + TFT_ROW_H,
                  TFT_S(75), TFT_COL_VALUE, s);
  #endif
          /* Vdd at full precision: Vcc's field ends at 364 and this padding
           * starts at 369, so the two background fills never meet. */
          dtostrf(vdd, 4, 2, fv);
          snprintf(s, sizeof(s), "Vdd: %s V", fv);
          tft_val_r(15, TFT_W - TFT_S(6), TFT_SENS_Y + TFT_ROW_H,
                    TFT_S(66), TFT_COL_VALUE, s);
#else
          /* The two supply rails share this row, the same arrangement the 480
           * uses.
           *
           * The arithmetic, on MEASURED glyph widths rather than 8 px per
           * character — font 2 is proportional and counting characters
           * overstates it by about a fifth:
           *     "Vcc:4.920V"  70 px   168..240   (pad 72)
           *     "Vdd:3.29V"   62 px   240..314   (pad 74, right-anchored)
           * 72 + 74 = 146 = TFT_COL_R..314, so the two fills tile the row
           * exactly. Neither carries a space after its colon — that space is
           * what the third decimal below is paid for with.
           *
           * Vcc cannot outgrow its field: the divider halves the rail and the
           * ADC reference is 3.3 V, so the reading saturates at 6.6 V and the
           * integer part is always one digit. */
  #ifdef GPSDO_VCC
          if (c->avg_vcc_adc > 0) {
              /* Three decimals, the same as the 480 and as Vctl. The digit is
               * worth having: the divider halves the rail, so one ADC LSB is
               * ~1.6 mV at the input and the third decimal carries real
               * information rather than dressing up noise. */
              static char fc[10];
              dtostrf((double)c->avg_vcc_adc / 4096.0 * 3.3 * 2.0, 5, 3, fc);
              /* See the note on the 480x320 panel: the label follows VS. */
              snprintf(s, sizeof(s), "%s:%sV",
                       (g_vsense_src == VSENSE_VREF) ? "Vref" : "Vcc", fc);
          } else {
              snprintf(s, sizeof(s), "%s:---",
                       (g_vsense_src == VSENSE_VREF) ? "Vref" : "Vcc");
          }
          tft_val(18, TFT_COL_R, TFT_SENS_Y + TFT_ROW_H, TFT_S(72), TFT_COL_VALUE, s);
  #endif
          dtostrf(vdd, 4, 2, fv);
          snprintf(s, sizeof(s), "Vdd:%sV", fv);
          tft_val_r(15, TFT_W - TFT_S(6), TFT_SENS_Y + TFT_ROW_H,
                    TFT_S(74), TFT_COL_VALUE, s);
#endif
      }

      /* ---- push the data sprite if any cell changed this cycle ----
       * 1-bit pushSprite paints every pixel (bit=1 → bitmap_fg=white, bit=0 →
       * bitmap_bg=black), so the whole sprite region is rewritten on the panel.
       * To avoid erase-then-draw flicker on the frame, the frame lines that
       * pass through the data region are drawn ON the sprite (in white) before
       * the push, so frame + text go out together in one atomic transfer.
       * Separators above/below the sprite (freq sep y=58, status sep y=210)
       * are just outside the sprite top/bottom edges and are never touched. */
      if (s_data_sprite_ok && s_data_dirty) {
          /* Draw frame segments on the sprite (sprite-local Y = screen Y − top).
           * Lines are drawn in white (non-zero → bit 1) so they show as a white
           * frame on the panel — flicker-free, because frame + text go out in
           * one atomic push. Side rails run the full sprite height; the sensor
           * separator crosses horizontally. The freq/status separators are just
           * outside the sprite top/bottom and are never touched. */
          s_data_sprite.drawFastVLine(0,         0, DATA_SPR_H, TFT_WHITE); /* left rail  */
          s_data_sprite.drawFastVLine(TFT_W - 1, 0, DATA_SPR_H, TFT_WHITE); /* right rail */
#if defined(GPSDO_TFT_ILI9488)
          /* Centre divider: 480 only — at 320 the columns reach the middle and
           * the line would cut through the text. */
          s_data_sprite.drawFastVLine(TFT_W/2,   0, DATA_SPR_H, TFT_WHITE);
#endif
          int grid_sep_local = TFT_SY(168) - DATA_SPR_Y;  /* sensor separator */
          s_data_sprite.drawFastHLine(0, grid_sep_local, TFT_W, TFT_WHITE);
          s_data_sprite.pushSprite(0, DATA_SPR_Y);
          s_data_dirty = false;
      }

      /* ---- status bar (full redraw only on state change) ---- */
      {
          /* WHAT THIS BAR IS ALLOWED TO CLAIM.
           *
           * It asks tft_loop_locked() — the same verdict that colours the
           * frequency digits directly above it, with thresholds that are
           * measured rather than guessed. The band and the digits therefore
           * cannot disagree: green here means green there, by construction.
           *
           * BAD NEWS TRAVELS FASTER THAN GOOD, BUT NEITHER TRAVELS INSTANTLY.
           * That verdict is a one-second thing and it can flicker: the
           * stale-echo guard sits on a 0.1 Hz grid, so a single count of
           * wobble drops it for one sample. The digits live with that because
           * a character changing colour is cheap; repainting the whole
           * coloured band is not, and a band alternating between green and
           * amber is worse than either colour alone.
           *
           * So both directions wait, asymmetrically. Believing a LOSS takes
           * two consecutive samples, which is enough to ignore the one-sample
           * grid wobble the 0.15 Hz threshold was widened for and still shows
           * a real loss of discipline within two seconds. Believing a GAIN
           * takes five, because a bar that has just gone green and might go
           * amber again is worth nothing to anybody. Reacting instantly to bad
           * news is wrong for the same reason the digits needed the wider
           * threshold: one count of jitter is not a fault. */
          #define STATUS_LOCK_DWELL   5u
          #define STATUS_UNLOCK_DWELL 2u
          static uint8_t s_lock_run   = 0;
          static uint8_t s_unlock_run = 0;
          static bool    s_bar_locked = false;
          if (tft_loop_locked(f, c)) {
              s_unlock_run = 0;
              if (s_lock_run < STATUS_LOCK_DWELL) s_lock_run++;
              if (s_lock_run >= STATUS_LOCK_DWELL) s_bar_locked = true;
          } else {
              s_lock_run = 0;
              if (s_unlock_run < STATUS_UNLOCK_DWELL) s_unlock_run++;
              if (s_unlock_run >= STATUS_UNLOCK_DWELL) s_bar_locked = false;
          }

          /* States, in the order they outrank each other:
           *   7 test mode        TEST: the loop off, the DAC by hand (build 72)
           *   3 auto holdover    the reference lost (g_hold_why says how)
           *   2 manual holdover  the operator froze it; likewise
           *   0 no fix           there is nothing to discipline against
           *   4 warm-up          the oscillator is not ready to be judged
           *   5 calibrating      C, CT or LC is deliberately moving the output
           *   6 acquiring        fix good, loop not converged
           *   1 disciplined      fix good, loop converged                     */
          uint8_t st;
          if      (g_test_mode)                          st = 7;
          else if (c->holdover_mode && c->holdover_auto) st = 3;
          else if (c->holdover_mode)                     st = 2;
          else if (!g->pos_valid)                        st = 0;
          else if (g_warmup_active)                      st = 4;
          else if (g_calib_active)                       st = 5;
          else if (s_bar_locked)                         st = 1;
          else                                           st = 6;

          /* A survey-in that outlived our monitor window is still running inside
           * the receiver, and nothing else on screen would say so. It rides on
           * the status text rather than owning a slot of its own: this bar
           * repaints its entire background before drawing, so an extra word
           * costs nothing and cannot be clipped by a neighbour's padding — which
           * is precisely what defeated it as a separate header field.
           *
           * g_svin_background already means the right thing: set at the survey
           * timeout, and only if the receiver was actually replying, then
           * cleared the moment Time Mode arrives. */
          /* Why an automatic holdover is on (build 74: g_hold_why, from the
           * holdover step). A restart has no survey to speak of, and the
           * longest text, "(GNSS restart)", leaves no room for one at 320. */
          const uint8_t why = (st == 3u) ? (uint8_t)(g_hold_why & 7u) : 0u;
          const bool svin = g_svin_background && !(st == 3u && why == HOLD_WHY_GR);

          /* The survey state must be part of the redraw key. Keyed on `st`
           * alone, the bar would hold its old text until the fix state happened
           * to change — which, once disciplined, could be hours. And so must
           * the holdover's reason (build 74). */
          static uint8_t prev_key = 0xFF;
          const uint8_t key = (uint8_t)(st | (svin ? 0x10u : 0u) | (uint8_t)(why << 5));
          if (key != prev_key) {
              prev_key = key;
              uint16_t bg; const char *base;
              switch (st) {
                  case 7:  bg = TFT_COL_TEST;  base = "TEST MODE  LOOP OFF";   break;
                  case 1:  bg = TFT_COL_LOCK;  base = "DISCIPLINED  FIX OK";   break;
                  case 2:  bg = TFT_COL_HOLD;  base = "HOLDOVER (manual)";     break;
                  case 3:  bg = TFT_COL_ALERT;
                           base = why == HOLD_WHY_GR   ? "HOLDOVER (GNSS restart)"
                                : why == HOLD_WHY_GI   ? "HOLDOVER (integrity)"
                                : why == HOLD_WHY_PPS  ? "HOLDOVER (1PPS lost)"
                                : why == HOLD_WHY_BACK ? "HOLDOVER (fix back)"
                                                       : "HOLDOVER (fix lost)";
                           break;
                  case 4:  bg = TFT_COL_HOLD;  base = "OCXO WARMUP";           break;
                  case 5:  bg = TFT_COL_HOLD;  base = "CALIBRATING";           break;
                  /* Amber, not green: the fix is good and the loop is working,
                   * but it has not arrived. The countdown or the phase figure
                   * above says how far along it is; this says which half of
                   * the story you are in. */
                  case 6:  bg = TFT_COL_HOLD;  base = "ACQUIRING  FIX OK";     break;
                  default: bg = TFT_COL_ALERT; base = "WAITING FOR GPS FIX";   break;
              }
              /* Full word on the 480, abbreviated on the 320. The longest line
               * plus " SURVEY" measures ~365 px of the 470 available in
               * FreeSansBold12pt, but ~338 px of only 312 in font 4. */
#if defined(GPSDO_TFT_ILI9488)
              static const char SVIN_SUFFIX[] = " SURVEY";
#else
              static const char SVIN_SUFFIX[] = " SV";
#endif
              char txt[40];
              snprintf(txt, sizeof(txt), "%s%s", base, svin ? SVIN_SUFFIX : "");
              /* Fill the whole band from the separator to the screen bottom so
               * no dead colour strip is left below the text (the old fixed
               * TFT_SY(36) height left a gap on the taller 480×320 panel). */
              s_tft.fillRect(0, TFT_STATUS_Y, TFT_W, TFT_H - TFT_STATUS_Y, bg);
              TFT_FONT_STATUS(s_tft);
              s_tft.setTextDatum(MC_DATUM);
              s_tft.setTextColor(TFT_BLACK, bg);
              s_tft.setTextPadding(0);
              /* Vertical placement in the band. MC_DATUM centres the font's
               * glyph BOX, but these labels are all-caps — so the ~4 px of
               * descender space at the bottom of the box is entirely empty
               * while the caps butt up near the top, and the visible ink ends
               * up sitting high in the bar. Nudging down 2 px centres what the
               * eye actually sees. There is room: with no descenders the ink
               * stops ~3 px short of the screen edge even after the nudge.
               * 480×320 is left as-is — verified good on-panel. */
#if defined(GPSDO_TFT_ILI9488)
              #define STATUS_TEXT_NUDGE 0
#else
              #define STATUS_TEXT_NUDGE 2
#endif
              s_tft.drawString(txt, TFT_W/2,
                               (TFT_STATUS_Y + TFT_H) / 2 + STATUS_TEXT_NUDGE);
              s_tft.setTextDatum(TL_DATUM);
          }
      }
  }
#endif /* GPSDO_TFT */


#if defined(GPSDO_TM1637) || defined(GPSDO_TM1637_6) || defined(GPSDO_HT16K33)
/* ======================================================================
 * The LED clocks while a procedure runs (build 73): its name in the first
 * three digits and a spinner on the fourth - the lowercase-'o' chase
 * G->C->D->E that "CAL" has always had:
 *
 *   OuP  the OCXO warm-up          Sur  survey-in
 *   CAL  C (PWM/frequency)         Ctu  CT (K and the PID)
 *   LC   LC (the phase detector)
 *
 * Up to build 72 the warm-up and the survey-in ran a wave across every digit
 * and every calibration said CAL, so the clock could not tell them apart.
 * Segment bits a..g are bits 0..6 on both clocks - the TM1637 library's
 * SEG_A..SEG_G and the HT16K33 backpack's own order - so one frame serves
 * both. The order is the one the clocks always had: the warm-up, then the
 * survey-in, then a calibration. Returns false when none is running; a
 * 6-digit TM1637 leaves its last two digits blank.
 * ====================================================================== */
static bool led_busy_frame(uint8_t d[4])
{
    static const uint8_t spin[4]  = { 0x40, 0x04, 0x08, 0x10 };  /* g, c, d, e */
    static const uint8_t w_oup[3] = { 0x3F, 0x1C, 0x73 };        /* O u P */
    static const uint8_t w_sur[3] = { 0x6D, 0x1C, 0x50 };        /* S u r */
    static const uint8_t w_cal[3] = { 0x39, 0x77, 0x38 };        /* C A L */
    static const uint8_t w_ctu[3] = { 0x39, 0x78, 0x1C };        /* C t u */
    static const uint8_t w_lc[3]  = { 0x38, 0x39, 0x00 };        /* L C   */
    const uint8_t *w;
    if      (g_warmup_active) w = w_oup;
    else if (g_svin_active)   w = w_sur;
    else if (g_calib_active)  w = (g_calib_kind == CALIB_CT) ? w_ctu
                                : (g_calib_kind == CALIB_LC) ? w_lc : w_cal;
    else return false;
    d[0] = w[0]; d[1] = w[1]; d[2] = w[2];
    d[3] = spin[(millis() / 200u) % 4u];   /* the task wakes every 150 ms meanwhile */
    return true;
}
#endif


/* ======================================================================
 * TM1637
 *
 * GPSDO_TM1637_6 — 6-digit: HH.MM.SS, the points blink on even seconds
 * GPSDO_TM1637   — 4-digit: HH:MM,    colon blinks on even seconds
 * ====================================================================== */
#if defined(GPSDO_TM1637) || defined(GPSDO_TM1637_6)
  #include <TM1637Display.h>
  #define TM_CLK PA8
  #define TM_DIO PB4
  #ifdef GPSDO_TM1637_6
    static TM1637Display s_tm(TM_CLK, TM_DIO, 6);
  #else
    static TM1637Display s_tm(TM_CLK, TM_DIO, 4);
  #endif

  /* TM1637 write cache. The TM1637 protocol is software bit-banged (~5–8 ms
   * for a full 6-digit write at the default bit delay), and the display task
   * wakes ~every 150 ms during spinner animations. Without a cache each
   * wake would re-push identical segments and burn milliseconds for nothing.
   * tm_set() compares against the last pattern and only bit-bangs on a real
   * change, so a spinner that only advances every 200 ms costs one transfer
   * per frame, not one per wake. */
  static uint8_t s_tm_prev[6] = { 0xFF,0xFF,0xFF,0xFF,0xFF,0xFF };
  static bool    s_tm_prev_valid = false;
  static void tm_set(const uint8_t *seg, uint8_t n)
  {
      if (s_tm_prev_valid && n <= sizeof(s_tm_prev) &&
          memcmp(s_tm_prev, seg, n) == 0)
          return;                       /* identical — skip the bit-bang */
      s_tm.setSegments(seg, n);
      if (n <= sizeof(s_tm_prev)) { memcpy(s_tm_prev, seg, n); s_tm_prev_valid = true; }
  }
  /* Any showNumberDec* path writes digits directly (bypassing tm_set), so it
   * must invalidate the cache or a following identical setSegments would be
   * wrongly skipped. Call after each showNumberDec*. */
  static inline void tm_cache_invalidate(void) { s_tm_prev_valid = false; }

  /* ---- TM1637 status segment patterns ------------------------------
   *
   * mid_dashes  — displayed at startup / waiting for GPS fix
   *               All digits show a single middle horizontal bar (segment G).
   *               Communicates "device alive but no time data yet".
   *
   * low_oooo_s  — displayed when GPS fix is lost
   *               All digits show a lowercase 'o' (segments C,D,E,G).
   *               Communicates "searching for GPS fix".
   *
   * Both arrays are declared for the maximum digit count (6); the
   * setSegments() call passes m_digitCount as length so the correct
   * number of digits is always written regardless of 4 or 6 digit mode.
   * -------------------------------------------------------------------- */
  static const uint8_t mid_dashes[] = {
      SEG_G, SEG_G, SEG_G, SEG_G, SEG_G, SEG_G   /* - - - - - - */
  };
  static const uint8_t low_oooo_s[] = {
      SEG_C | SEG_D | SEG_E | SEG_G,   /* o */
      SEG_C | SEG_D | SEG_E | SEG_G,   /* o */
      SEG_C | SEG_D | SEG_E | SEG_G,   /* o */
      SEG_C | SEG_D | SEG_E | SEG_G,   /* o */
      SEG_C | SEG_D | SEG_E | SEG_G,   /* o */
      SEG_C | SEG_D | SEG_E | SEG_G    /* o */
  };
  /* What runs - OuP, Sur, CAL, Ctu, LC - comes from led_busy_frame()
   * above, shared with the HT16K33 (build 73). */
#endif

/* ======================================================================
 * HT16K33 — 4-digit 7-segment clock display with colon, I2C (addr 0x70)
 *
 * Self-contained minimal driver (no external library).  Targets the
 * common Adafruit-style 0.56" clock backpack and its AliExpress clones:
 * display RAM layout — digits at addresses 0,2,6,8; colon at address 4
 * (bit 1).  Shows HH:MM, colon blinks each second, "oooo" when no fix.
 *
 * Shares the I2C bus → every transaction is wrapped in xWireMutex by
 * the caller (vDisplayTask).
 * ====================================================================== */
#ifdef GPSDO_HT16K33
  #include <Wire.h>

  /* 7-segment encoding: bit0=A .. bit6=G */
  static const uint8_t ht_digit[10] = {
      0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
  };
  #define HT_SEG_o    0x5C            /* lowercase o = c+d+e+g */
  #define HT_SEG_dash 0x40            /* dash = segment g (middle bar) */
  static bool s_ht_ok = false;

  static bool ht_cmd(uint8_t cmd)
  {
      Wire.beginTransmission(HT16K33_I2C_ADDR);
      Wire.write(cmd);
      return Wire.endTransmission() == 0;
  }

  /* Write 4 digit patterns + colon state to display RAM; true if ACKed */
  static bool ht_write(uint8_t d0, uint8_t d1, uint8_t d2, uint8_t d3,
                       bool colon)
  {
      Wire.beginTransmission(HT16K33_I2C_ADDR);
      Wire.write((uint8_t)0x00);          /* RAM address 0 */
      Wire.write(d0); Wire.write((uint8_t)0x00);
      Wire.write(d1); Wire.write((uint8_t)0x00);
      Wire.write((uint8_t)(colon ? 0x02 : 0x00));  /* addr 4: colon */
      Wire.write((uint8_t)0x00);
      Wire.write(d2); Wire.write((uint8_t)0x00);
      Wire.write(d3); Wire.write((uint8_t)0x00);
      return Wire.endTransmission() == 0;
  }

  /* HT16K33 write cache (build 67), as the TM1637 has one. The display task
   * wakes about seven times a second during an animation and twice a second
   * otherwise, and most of those wakes would re-send the frame the display
   * already shows: a 12-byte transfer, ~1.2 ms at the bus's 100 kHz, and a
   * turn on the I2C bus the sensors share. A frame is four digit patterns and
   * the colon. Only a write the display ACKed is remembered, so a refused one
   * is tried again on the next wake. And every HT_REFRESH_MS the chip is set
   * up again (oscillator on, display on, brightness - harmless on a running
   * chip) and the frame re-sent whatever it holds: a backpack that browned
   * out comes back with its oscillator and display off and its RAM blank, and
   * a RAM write alone would leave it dark. So it is lit again within seconds
   * - in any mode, the clock's included, whose frame changes every second -
   * instead of staying dark until a restart, as it did before. */
  #define HT_REFRESH_MS 10000u
  static uint8_t  s_ht_prev[5];
  static bool     s_ht_prev_ok = false;
  static uint32_t s_ht_prev_ms = 0;
  static uint32_t s_ht_init_ms = 0;
  static bool ht_due(const uint8_t f[5])
  {
      uint32_t now = millis();
      return !s_ht_prev_ok || memcmp(s_ht_prev, f, 5) != 0 ||
             (uint32_t)(now - s_ht_prev_ms) >= HT_REFRESH_MS ||
             (uint32_t)(now - s_ht_init_ms) >= HT_REFRESH_MS;
  }
  static void ht_show(const uint8_t f[5])        /* caller holds xWireMutex */
  {
      if (!s_ht_prev_ok || (uint32_t)(millis() - s_ht_init_ms) >= HT_REFRESH_MS) {
          ht_cmd(0x21);                                 /* oscillator on        */
          ht_cmd(0x81);                                 /* display on, no blink */
          ht_cmd(0xE0 | (HT16K33_BRIGHTNESS & 0x0F));   /* brightness           */
          s_ht_init_ms = millis();
      }
      s_ht_prev_ok = ht_write(f[0], f[1], f[2], f[3], f[4] != 0u);
      if (s_ht_prev_ok) { memcpy(s_ht_prev, f, 5); s_ht_prev_ms = millis(); }
  }
  static inline void ht_frame(uint8_t f[5], uint8_t d0, uint8_t d1,
                              uint8_t d2, uint8_t d3, bool colon)
  {
      f[0] = d0; f[1] = d1; f[2] = d2; f[3] = d3; f[4] = colon ? 1u : 0u;
  }

  /* Init: oscillator on, display on, brightness; returns true if ACKed */
  static bool ht_init(void)
  {
      if (!ht_cmd(0x21)) return false;             /* oscillator on      */
      ht_cmd(0x81);                                 /* display on, no blink */
      ht_cmd(0xE0 | (HT16K33_BRIGHTNESS & 0x0F));   /* brightness         */
      /* Show "----" at startup, matching the TM1637 (mid_dashes) — both LED
       * clocks now signal "alive, waiting for GPS" the same way. (The
       * no-fix-during-operation indicator stays "oooo", set elsewhere.) */
      ht_write(HT_SEG_dash, HT_SEG_dash, HT_SEG_dash, HT_SEG_dash, false);
      return true;
  }
#endif /* GPSDO_HT16K33 */

extern int16_t g_time_offset_min;
extern bool   g_show_local_time;
extern volatile bool     g_calib_active;
extern volatile uint16_t g_calib_remaining;
extern volatile bool     g_warmup_active;
extern volatile uint16_t g_warmup_remaining;
extern volatile bool     g_svin_active;
extern volatile uint32_t g_svin_dur;
extern volatile uint16_t g_svin_acc_m;

/* -----------------------------------------------------------------------
 * day_of_week_str — Zeller's congruence → 3-letter English abbreviation.
 * Returns pointer to a static string: "Mon","Tue","Wed","Thu","Fri","Sat","Sun".
 * Handles the Gregorian calendar correctly for any date 2000-2099.
 * ----------------------------------------------------------------------- */
static const char *day_of_week_str(uint8_t day, uint8_t month, uint16_t year)
{
    static const char * const names[7] = {
        "Sun","Mon","Tue","Wed","Thu","Fri","Sat"
    };
    /* Zeller: shift Jan/Feb to month 13/14 of prior year */
    int m = month, y = (int)year;
    if (m < 3) { m += 12; y--; }
    int k = y % 100;
    int j = y / 100;
    int h = ((int)day + (13*(m+1))/5 + k + k/4 + j/4 - 2*j) % 7;
    if (h < 0) h += 7;
    /* h: 0=Sat,1=Sun,2=Mon,...,6=Fri → map to Sun=0 */
    static const int zeller_to_sun[7] = {6, 0, 1, 2, 3, 4, 5};
    return names[zeller_to_sun[h]];
}

/* -----------------------------------------------------------------------
 * apply_time_offset — add g_time_offset_min minutes to UTC h:m:s, adjusting
 * the date if that crosses midnight in either direction.
 *
 * Minutes, not hours: half-hour zones (India +5:30, Chatham +12:45) shift
 * the minutes field too, so an hours-only offset could never be right
 * there. Working in total minutes-from-midnight keeps the wrap arithmetic
 * a plain loop instead of a tangle of ifs.
 * ----------------------------------------------------------------------- */
static uint8_t days_in(uint8_t mon, uint16_t yr)
{
    static const uint8_t dim[13] = { 0, 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (mon < 1 || mon > 12) return 30;      /* garbage in — don't index off the end */
    uint8_t d = dim[mon];
    /* Proper leap rule, not just yr%4: 2100 is not a leap year, and this
     * firmware may well outlive the assumption. */
    if (mon == 2 && ((yr % 4 == 0 && yr % 100 != 0) || yr % 400 == 0)) d = 29;
    return d;
}

static void apply_time_offset(uint8_t  utc_h,  uint8_t utc_m,  uint8_t utc_s,
                               uint8_t  utc_day, uint8_t utc_mon, uint16_t utc_yr,
                               uint8_t *lh, uint8_t *lm, uint8_t *ls,
                               uint8_t *ld, uint8_t *lmo, uint16_t *lyr)
{
    int32_t tot  = (int32_t)utc_h * 60 + utc_m + g_time_offset_min;
    int8_t  dday = 0;
    while (tot <    0) { tot += 1440; dday--; }
    while (tot >= 1440) { tot -= 1440; dday++; }

    *lh = (uint8_t)(tot / 60);
    *lm = (uint8_t)(tot % 60);
    *ls = utc_s;
    *ld = utc_day; *lmo = utc_mon; *lyr = utc_yr;

    if (dday > 0) {
        (*ld)++;
        if (*ld > days_in(*lmo, *lyr)) {
            *ld = 1;
            if (++(*lmo) > 12) { *lmo = 1; (*lyr)++; }
        }
    } else if (dday < 0) {
        if (*ld > 1) {
            (*ld)--;
        } else {
            if (*lmo > 1) (*lmo)--; else { *lmo = 12; (*lyr)--; }
            *ld = days_in(*lmo, *lyr);
        }
    }
}

/* LTIC globals (defined in this file; referenced here for clarity) */
#ifdef GPSDO_LTIC
  /* g_ltic_voltage is defined as a global in this translation unit */
  /* g_ltic_adc_avg is also defined in this translation unit        */
#endif

/* ======================================================================
 * vDisplayTask
 *
 * Woken by vFreqRelayTask notification (~1 Hz per PPS) or after 1100 ms
 * fallback timeout. In tunnel mode, GpsTask sends the notification every
 * 1 s so all displays keep refreshing.
 * ====================================================================== */
void vDisplayTask(void *pvParameters)
{
    (void)pvParameters;

    /* ---- Hardware init ---- */

#ifdef GPSDO_OLED
    /*
     * OLED init — must hold xWireMutex.
     *
     * Root cause of TM1637 + OLED conflict:
     *   s_oled.begin() calls Wire.begin() which configures the STM32 hardware
     *   I2C peripheral. Without the mutex, vSensorTask (higher priority) can
     *   be mid-transaction on the same I2C peripheral. The resulting collision
     *   locks the I2C peripheral in a busy state — Wire hangs indefinitely,
     *   DisplayTask never reaches the TM1637 update code below, and the LED
     *   display appears completely dead.
     *
     *   The fix mirrors the LCD init pattern: short delay so the first sensor
     *   cycle finishes, then acquire the mutex before touching Wire.
     */
    vTaskDelay(pdMS_TO_TICKS(200));
    if (xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        s_oled.begin();               /* also calls Wire.begin()           */
        /* u8x8.begin() does not verify the display is present — probe the
         * bus ourselves so the HW report reflects reality.               */
        s_oled_ok = i2c_probe(0x3C);
        if (s_oled_ok) {
            s_oled.clear();
            memset(oled_prev, 0, sizeof(oled_prev));
            /* Character-mode boot splash (U8x8, no graphics buffer):
             *   rows 0-1: big "GPSDO" via draw2x2String (uses a 2x2 font)
             *   row3: version   row5: sine accent   row7: footer
             * Replaced by the live clock once oled_splash_done. */
            s_oled.setFont(u8x8_font_chroma48medium8_r);
            s_oled.draw2x2String(3, 0, "GPSDO");        /* 10 cols, centred in 16 */
            { char vl[17]; int vlen = (int)strlen(g_fw_version);
              int vcol = (16 - vlen) / 2; if (vcol < 0) vcol = 0;
              s_oled.drawString(vcol, 3, g_fw_version); (void)vl; }
            s_oled.drawString(0, 5, "~~~~~~~~~~~~~~~~");
            s_oled.drawString(1, 7, "jmnlabs+AI");   /* 10 ch, fits 16 col */
            /* Row 0 not cached → forced redraw to clock after splash */
        }
        xSemaphoreGive(xWireMutex);
        OUT_SERIAL.println(s_oled_ok ? "HW: OLED 128x64           OK  (I2C 0x3C)"
                                     : "HW: OLED 128x64           not found");
    } else {
        OUT_SERIAL.println("HW: OLED 128x64           init failed (I2C mutex timeout)");
    }
#endif /* GPSDO_OLED */

#ifdef GPSDO_LCD_20x4
    /* LCD init — must hold xWireMutex.
     *
     * vSensorTask has higher priority and starts using Wire before
     * vDisplayTask reaches this point. Without the mutex, lcd.begin()
     * collides with an ongoing I2C transaction → hd44780_I2Cexp fails
     * to detect the PCF8574T address → begin() returns non-zero → LCD
     * is marked not found even though hardware is present.
     *
     * Sequence:
     *   1. Short delay so vSensorTask finishes its first sensor read cycle.
     *   2. Acquire xWireMutex with generous timeout.
     *   3. Run lcd.begin() + backlight() under mutex.
     *   4. Release mutex, then do a separate guarded lcd_set_line() for
     *      the title row (lcd_set_line itself does NOT acquire the mutex —
     *      caller is responsible, matching the pattern used in the main loop).
     */
    vTaskDelay(pdMS_TO_TICKS(200));   /* let sensor task finish first I2C cycle */
    if (xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        int lcd_status = lcd.begin(20, 4);
        s_lcd_ok = (lcd_status == 0);
        if (s_lcd_ok) {
            lcd.backlight();
            memset(lcd_prev, 0, sizeof(lcd_prev));
        }
        xSemaphoreGive(xWireMutex);
    }
    if (s_lcd_ok) {
        /* 4-line boot splash (centred in 20 cols), held ~3 s:
         *   line0:  ====================
         *   line1:       GPSDO  vX.XX
         *   line2:  GPS Disciplined OCXO
         *   line3:  jmnlabs  +  AI x3
         * lcd_set_line uses I2C → guard with the Wire mutex.            */
        if (xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            char l[21];
            lcd_set_line(0, "====================");
            /* "  GPSDO vX.YY.NNrt" — two leading spaces, suffix not cut:
             * 18 of the 20 columns, so a three-digit build still fits */
            snprintf(l, sizeof(l), "  GPSDO %s", g_fw_version);
            lcd_set_line(1, l);
            lcd_set_line(2, "GPS Disciplined OCXO");
            lcd_set_line(3, " jmnlabs  +  AI x3   ");
            xSemaphoreGive(xWireMutex);
        }
        vTaskDelay(pdMS_TO_TICKS(4500));
        /* Clear cache so the operating screen redraws all four lines */
        memset(lcd_prev, 0, sizeof(lcd_prev));
        OUT_SERIAL.println("HW: LCD 20x4              OK  (I2C expander)");
    } else {
        OUT_SERIAL.println("HW: LCD 20x4              not found (check I2C addr / wiring)");
    }
#endif

#if defined(GPSDO_TM1637) || defined(GPSDO_TM1637_6)
    /*
     * TM1637 init — must run AFTER any I2C library init (OLED, LCD).
     *
     * Root cause of TM1637 dead when LCD is enabled:
     *   hd44780_I2Cexp::begin() calls Wire.begin() which calls
     *   HAL_I2C_MspInit() → GPIO_Init for the I2C SCL/SDA pins.
     *   On STM32F411, I2C3 uses PA8 (SCL) and PC9 (SDA).
     *   If Wire is mapped to I2C3 in the board variant, Wire.begin()
     *   reconfigures PA8 from GPIO to AF4 (I2C3_SCL open-drain).
     *   TM1637 CLK is on PA8 — the pin is no longer GPIO-controllable.
     *   Result: TM1637 bit-bang produces no valid signal → blank display.
     *
     *   Even if Wire uses I2C1 (PB8/PB9), the explicit re-init below is
     *   a zero-cost safety measure that guarantees TM1637 pins are GPIO
     *   regardless of what any preceding I2C library init may have done.
     *
     * Fix: explicitly re-assert PA8 and PB4 as GPIO INPUT (open-drain
     * with pull-up, matching the TM1637 protocol's idle state) immediately
     * before the first TM1637 call.  This mirrors what the TM1637Display
     * constructor does and cannot conflict with any I2C peripheral because
     * the mutex is not held here.
     */
    pinMode(TM_CLK, INPUT);       /* PA8 → GPIO input (open-drain idle HIGH) */
    pinMode(TM_DIO, INPUT);       /* PB4 → GPIO input (open-drain idle HIGH) */
    digitalWrite(TM_CLK, LOW);    /* pre-load LOW so OUTPUT drive is LOW      */
    digitalWrite(TM_DIO, LOW);
    delayMicroseconds(500);       /* let pins settle after possible AF→GPIO transition */

    s_tm.setBrightness(TM1637_BRIGHTNESS);   /* 0..7 — see gpsdo_config.h */
    s_tm.clear();
    /* Show mid_dashes immediately — communicates "device alive, no GPS yet" */
    s_tm.setSegments(mid_dashes);
    OUT_SERIAL.println("HW: TM1637 clock display  enabled (GPIO PA8/PB4, write-only - not verifiable)");
#endif

#ifdef GPSDO_TFT
    /* TFT on exclusive SPI1 — no mutex needed, init directly */
    tft_init();
#endif


#ifdef GPSDO_HT16K33
    /* HT16K33 shares I2C — init under Wire mutex.
     * Wire.begin() here is a safety net for builds where no other I2C
     * device initialised the bus first; calling it twice is harmless.
     * i2c_probe gives a reliable presence check before configuring.    */
    if (xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        Wire.begin();
        s_ht_ok = i2c_probe(HT16K33_I2C_ADDR) && ht_init();
        xSemaphoreGive(xWireMutex);
    }
    OUT_SERIAL.println(s_ht_ok ? "HW: HT16K33 clock display OK  (I2C 0x70)"
                               : "HW: HT16K33 clock display not found");
#endif

#ifdef GPSDO_TFT
    /* All detection done — play the boot splash with the real hardware
     * checklist, then draw the operating-screen layout. */
    if (s_tft_ok) {
        /* Wait up to 1 s for vSensorTask to finish probing, so the
         * checklist reflects the sensors too (cosmetic only). */
        for (int w = 0; w < 100 && !s_sensors_probed; w++)
            vTaskDelay(pdMS_TO_TICKS(10));

        bool oled_ok = false, lcd_ok = false, ht_ok = false;
        bool aht_ok = false, bmp_ok = false, ina_ok = false, lm75_ok = false;
#ifdef GPSDO_OLED
        oled_ok = s_oled_ok;
#endif
#ifdef GPSDO_LCD_20x4
        lcd_ok = s_lcd_ok;
#endif
#ifdef GPSDO_HT16K33
        ht_ok = s_ht_ok;
#endif
#ifdef GPSDO_AHT10
        aht_ok = s_aht_ok;
#endif
#ifdef GPSDO_BMP280_I2C
        bmp_ok = s_bmp_ok;
#endif
#ifdef GPSDO_INA219
        ina_ok = s_ina_ok;
#endif
#ifdef GPSDO_LM75
        lm75_ok = s_lm75_ok;
#endif
        tft_splash(oled_ok, lcd_ok, ht_ok, aht_ok, bmp_ok, ina_ok, lm75_ok);
        tft_draw_layout();
    }
#endif


    /* ---- State for alternating displays ---- */
#ifdef GPSDO_OLED
    uint8_t  oled_page         = 0;              /* 0 = GPS focus, 1 = sensors */
    uint32_t oled_page_counter = 0;              /* PPS ticks on current page  */
    bool     oled_splash_done  = false;          /* true after 4.5-s version splash */
    uint32_t oled_splash_ms    = millis();       /* timestamp of OLED init       */
#endif

#ifdef GPSDO_LCD_20x4
    uint8_t  lcd_line2_mode    = 0;              /* 0-4: current line 2 view   */
    uint32_t lcd_line2_counter = 0;              /* PPS ticks on current view  */
    /* Holdover blink state for LCD line 3 */
    bool     lcd_hold_blink    = false;
    uint32_t lcd_hold_last     = 0;
#endif

    /* ---- Holdover blink state (shared by OLED) ---- */
    bool     holdover_blink_state = false;
    uint32_t holdover_blink_last  = 0;

    for (;;)
    {
        /* Wait for PPS notification from FreqRelayTask, or fall through
         * after a timeout so the display doesn't freeze without GPS. The
         * timeout is SHORT while a LED spinner animation is running
         * (warmup / survey-in / calibration), because those animations step
         * their frame every 200 ms (millis()/200) and the task only redraws
         * when it wakes — at the normal 1100 ms PPS cadence the spinner would
         * update just once a second and look like it's "skipping" / running
         * ~5x too slow. During an animation we wake ~every 150 ms so the
         * spinner is smooth; otherwise we keep the slow 1100 ms cadence (the
         * clock only changes once a second, so there's nothing to gain from
         * waking faster, and it keeps the display task cheap). */
        bool anim_active = g_warmup_active || g_svin_active || g_calib_active;
        uint32_t notified = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(anim_active ? 150 : 1100));

        /* FULL PASS OR LED-ONLY (build 67). The quick wakes are for the LED
         * spinners and nothing else, but up to build 66 every one of them ran
         * the whole task: the TFT header rebuilt and pushed, the OLED and LCD
         * redrawn - six or seven times a second, to show what changes once.
         * Measured on the author's board (three night logs, b65 and b66): CPU
         * 55-56 % through survey-in against 27 % after it, this task 41-49 %
         * of the processor against 24 %. The LED write itself is the small
         * part: ~1.2 ms on the HT16K33, 5-8 ms bit-banged on a 6-digit TM1637.
         *
         * So a wake that no notification caused, during an animation, steps
         * the LED displays and nothing else. A notification (the PPS from
         * FreqRelay, a time sentence from the GPS task) still runs the full
         * pass, and so does any wake 1.1 s after the last full one - the
         * cadence a board without a PPS has always had - so nothing waits
         * longer for its update than it did. Outside an animation every wake
         * is a full pass, exactly as before. The flags are read again after
         * the wait: an animation that ended during it must not leave its
         * screen up for another second. */
        static uint32_t s_full_ms   = 0;
        static bool     s_full_seen = false;
        anim_active = g_warmup_active || g_svin_active || g_calib_active;
        bool full = (notified != 0u) || !anim_active || !s_full_seen ||
                    (uint32_t)(millis() - s_full_ms) >= 1100u;
        if (full) { s_full_ms = millis(); s_full_seen = true; }

        /* ---- Snapshot shared state ---- */
        FreqSnap_t snap_f;
        GpsData_t  snap_g;
        CtrlData_t snap_c;
        Uptime_t   snap_u;

        /* Copied from the control task's snapshot only when xCtrlMutex is taken
         * within its 5 ms timeout; otherwise snap_c keeps this previous value
         * instead of the fresh memset's zero. A missed take is a timeout, not
         * an error — it happens whenever the control task is part-way through
         * its own update — but every consumer below needs a valid frame: the
         * yellow LED reads its holdover state from it, the status bar reads
         * the algorithm number and lock verdict, and trendstr reaches the
         * serial report and the LCD, where an unterminated string would make
         * sa() read past the buffer looking for a terminator that isn't there.
         *
         * Falling back to zero on a miss would be safe but untrue: algorithm
         * 0, PWM 0, no holdover and an empty trend, asserted once in a while
         * at random, is exactly the kind of wrong that gets believed. The
         * last good copy is both safe and honest — the state it describes is
         * one second stale, which every reader on this task already assumes
         * of all three snapshots. snap_c is memset every pass regardless, so
         * the very first pass, before any copy exists, is defined rather than
         * merely unlikely to be reached. */
        static CtrlData_t s_last_c;
        static bool       s_last_c_ok = false;

        memset(&snap_f, 0, sizeof(snap_f));
        memset(&snap_g, 0, sizeof(snap_g));
        memset(&snap_c, 0, sizeof(snap_c));

        if (xSemaphoreTake(xFreqMutex,   pdMS_TO_TICKS(5)) == pdTRUE) { snap_f = gFreqSnap; xSemaphoreGive(xFreqMutex); }
        if (xSemaphoreTake(xGpsMutex,    pdMS_TO_TICKS(5)) == pdTRUE) { snap_g = gGps;      xSemaphoreGive(xGpsMutex); }
        if (xSemaphoreTake(xCtrlMutex,   pdMS_TO_TICKS(5)) == pdTRUE) {
            snap_c = gCtrl;
            xSemaphoreGive(xCtrlMutex);
            s_last_c    = snap_c;
            s_last_c_ok = true;
        } else if (s_last_c_ok) {
            snap_c = s_last_c;
        }
        uptime_snapshot(&snap_u);   /* pure function of the counter; no lock */

        /* ---- Yellow LED state machine ----
         *
         * State | Condition                            | Behaviour
         * ------+--------------------------------------+----------------------
         * OFF   | No GPS fix, not in holdover          | LED off (LOW)
         * ON    | Fix OK, no holdover                  | LED on steady (HIGH)
         * SLOW  | Manual holdover (user MH)            | 1000 ms pulse
         * FAST  | Fix lost during operation,           | 200 ms pulse
         *       | auto-holdover engaged                |
         *
         * When fix returns after auto-holdover, control task clears
         * holdover_auto and holdover_mode → LED transitions back to ON.
         *
         * Manual holdover outranks the fix: with the fix lost during a manual
         * hold, the frozen output is the only thing holding the oscillator,
         * so the OFF test asks about holdover of either kind, not fix alone —
         * as it does in the status bar. */
        {
            static uint32_t led_blink_last = 0;
            static bool     led_blink_state = false;
            uint32_t now_ms = millis();

            bool fix     = snap_g.pos_valid;
            bool hold    = snap_c.holdover_mode;
            bool hold_auto = snap_c.holdover_auto;

            if (!fix && !hold) {
                /* No fix and not holding: nothing to indicate */
                digitalWrite(PIN_YELLOW_LED, LOW);   /* OFF */
                led_blink_state = false;
            } else if (fix && !hold) {
                /* Fix acquired, disciplined mode */
                digitalWrite(PIN_YELLOW_LED, HIGH);  /* ON steady */
                led_blink_state = false;
            } else if (hold && !hold_auto) {
                /* Manual holdover — slow pulse 1000 ms */
                if ((now_ms - led_blink_last) >= LED_SLOW_BLINK_MS) {
                    led_blink_last  = now_ms;
                    led_blink_state = !led_blink_state;
                    digitalWrite(PIN_YELLOW_LED, led_blink_state ? HIGH : LOW);
                }
            } else {
                /* Auto-holdover (fix lost during operation) — fast pulse 200 ms */
                if ((now_ms - led_blink_last) >= LED_FAST_BLINK_MS) {
                    led_blink_last  = now_ms;
                    led_blink_state = !led_blink_state;
                    digitalWrite(PIN_YELLOW_LED, led_blink_state ? HIGH : LOW);
                }
            }
        }

        /* ---- Serial report (skipped when paused via RP command, and —
         * without Bluetooth — muted during GPS tunnel so telemetry never
         * pollutes the NMEA/UBX stream on the shared USB port; with BT the
         * report lives on Serial2 and does not clash with the USB bridge) */
        EventBits_t bits = xEventGroupGetBits(xSysEvents);
#ifndef GPSDO_BLUETOOTH
        bool tunnel_mute = (bits & EVT_TUNNEL_MODE) != 0;
#else
        bool tunnel_mute = false;
#endif
        if (!g_report_paused && !tunnel_mute) {
            /* Emit the serial report ONCE PER PPS. vDisplayTask is notified
             * from two ~1 Hz sources — the frequency relay (per PPS) and the
             * GPS parser (per time sentence) — so with a fix it wakes twice a
             * second. The display refresh below still runs on every full pass
             * (every notified wake - see FULL PASS OR LED-ONLY above); only
             * the serial line is gated, on a change of the PPS counter, so
             * each PPS produces exactly one report line. */
            static uint32_t s_last_report_pps = 0xFFFFFFFFu;
            if (snap_f.ppscount != s_last_report_pps) {
                s_last_report_pps = snap_f.ppscount;
                /* Taken at every report, printed with the human one: what
                 * it says is "since the last report" (build 79). static for
                 * the display task's stack, as nb in print_uncounted_note(). */
                static FreqUncounted_t unc;
                if (freq_take_uncounted(&unc) && !(bits & EVT_REPORT_TAB))
                    print_uncounted_note(&unc);
                if (bits & EVT_REPORT_TAB)
                    print_tab_report  (&snap_g, &snap_f, &snap_c, &snap_u);
                else
                    print_human_report(&snap_g, &snap_f, &snap_c, &snap_u);
            }
        }

        /* ==============================================================
         * OLED update
         * ============================================================== */
#ifdef GPSDO_OLED
        if (full && s_oled_ok && xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
            char line[18];

            /* ---- Page switch ---- */
            if (++oled_page_counter >= OLED_PAGE_SWITCH_SECS) {
                oled_page_counter = 0;
                oled_page         = oled_page ^ 1u;   /* toggle 0↔1 */
                /* Invalidate rows 2–6 so they redraw for the new page */
                oled_invalidate_rows(2, 6);
            }

            /* ---- Row 0: version splash (2 s) then LMT clock + day ----
             * Splash: firmware version shown for 4500 ms after init.
             * Normal: "LMT:hh:mm:ss DAY" — local time + 3-letter day name (16 chars).
             * Format: "LMT:" (4) + "hh:mm:ss" (8) + " " (1) + "DAY" (3) = 16. */
            if (!oled_splash_done) {
                if ((millis() - oled_splash_ms) >= 4500UL) {
                    oled_splash_done = true;
                    /* The splash used draw2x2String (a 2x tile-doubled font)
                     * for the big GPSDO across rows 0-1, plus rows 3/5/7.
                     * clear() alone sometimes leaves tile remnants, so:
                     *   1. restore the normal 8x8 font (undo 2x2 state),
                     *   2. clear the whole panel,
                     *   3. blank every one of the 8 text rows explicitly,
                     *   4. invalidate the full row cache so the operating
                     *      screen redraws each row from scratch. */
                    if (xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                        s_oled.setFont(u8x8_font_chroma48medium8_r);
                        s_oled.clear();
                        for (uint8_t r = 0; r < 8; r++) {
                            s_oled.setCursor(0, r);
                            s_oled.print("                ");  /* 16 spaces */
                        }
                        xSemaphoreGive(xWireMutex);
                    }
                    memset(oled_prev, 0, sizeof(oled_prev));
                }
                /* Still showing splash — don't touch row 0 */
            } else {
                /* LMT clock — computed every second */
                char row0[17];
                if (snap_g.valid) {
                    uint8_t lh, lm, ls, ld, lmo;
                    uint16_t lyr;
                    apply_time_offset(snap_g.hours, snap_g.mins, snap_g.secs,
                                      snap_g.day,   snap_g.month, snap_g.year,
                                      &lh, &lm, &ls, &ld, &lmo, &lyr);
                    const char *dow = day_of_week_str(ld, lmo, lyr);
                    snprintf(row0, sizeof(row0), "LMT:%02d:%02d:%02d %s",
                             lh, lm, ls, dow);
                } else {
                    snprintf(row0, sizeof(row0), "LMT:--:--:-- ---");
                }
                oled_set_line(0, row0);
            }

            /* ---- Row 1: frequency (identical on both pages) ----
             * Layout (16 chars): F + 13-char right-justified number + Hz
             *   Hz lands on positions 14-15 (last 2 chars of the 16-char row).
             *   e.g. "F 9999999.9999Hz"  (dtostrf width=13, 4 decimals)
             *        "F  9999999.999Hz"  (3 decimals)
             *        "F     10000000Hz"  (integer fallback) */
            if (g_svin_active)
                snprintf(line,sizeof(line),"F SVIN%3us %2um", (unsigned)g_svin_dur, (unsigned)g_svin_acc_m);
            else if (g_warmup_active)
                snprintf(line,sizeof(line),"F WARMUP %3us  ", (unsigned)g_warmup_remaining);
            else if (g_calib_active)
                snprintf(line,sizeof(line),"F  CAL %3us    ", (unsigned)g_calib_remaining);
            else if (snap_f.full10000)
                { static char ff[15]; dtostrf(snap_f.avg10000,13,4,ff); snprintf(line,sizeof(line),"F%sHz",ff); }
            else if (snap_f.full1000)
                { static char ff[15]; dtostrf(snap_f.avg1000, 13,3,ff); snprintf(line,sizeof(line),"F%sHz",ff); }
            else if (snap_f.full100)
                { static char ff[15]; dtostrf(snap_f.avg100,  13,2,ff); snprintf(line,sizeof(line),"F%sHz",ff); }
            else if (snap_f.full10)
                { static char ff[15]; dtostrf(snap_f.avg10,   13,1,ff); snprintf(line,sizeof(line),"F%sHz",ff); }
            else if (snap_f.calcfreqint > 0)
                { char ft[13]; ltoa(snap_f.calcfreqint,ft,10); snprintf(line,sizeof(line),"F%13sHz",ft); }
            else
                snprintf(line,sizeof(line),"F  no signal    ");
            oled_set_line(1, line);

            /* ---- Rows 2–6: page-dependent content ---- */
            if (oled_page == 0) {

                /* PAGE A: GPS position focus */
                if (snap_g.pos_valid) {
                    /* Row 2: latitude */
                    { static char ff[14]; dtostrf(snap_g.lat,10,5,ff); snprintf(line,sizeof(line),"La%s",ff); }
                    oled_set_line(2, line);
                    /* Row 3: longitude */
                    { static char ff[14]; dtostrf(snap_g.lon,10,5,ff); snprintf(line,sizeof(line),"Lo%s",ff); }
                    oled_set_line(3, line);
                    /* Row 4: altitude + satellites */
                    { static char fa[8]; dtostrf(snap_g.alt,5,0,fa); snprintf(line,sizeof(line),"Al%sm Sat:%2d",fa,snap_g.sats); }
                    oled_set_line(4, line);
                } else {
                    snprintf(line,sizeof(line),"GPS: acquiring  ");  oled_set_line(2,line);
                    snprintf(line,sizeof(line),"Sat: %2d         ",snap_g.sats); oled_set_line(3,line);
                    { static char ft[6],fp[7]; dtostrf(g_bmp_temp,4,1,ft); dtostrf(g_bmp_pres,5,0,fp); snprintf(line,sizeof(line),"BM:%sC%shPa",ft,fp); }
                    oled_set_line(4, line);
                }
                /* Row 5: uptime */
                snprintf(line,sizeof(line),"Up %s %s",snap_u.days_str,snap_u.time_str);
                oled_set_line(5, line);
                /* Row 6 (Page A): UTC date in dd/mm/yyyy format (10 chars).
                 * Date fits comfortably in 16 chars with no overflow risk.
                 * Time moved to Page B row 6; temperature shown on row 4 fallback. */
                if (snap_g.valid)
                    snprintf(line, sizeof(line), "%02d/%02d/%04u",
                             snap_g.day, snap_g.month, snap_g.year);
                else
                    snprintf(line, sizeof(line), "--/--/----");
                oled_set_line(6, line);

            } else {

                /* PAGE B: sensors + date focus */
                /* Row 2: BMP280 */
                /* BM: + temp(4,1) + C + pres(5,0) + hPa = 3+4+1+5+3 = 16 chars */
                { static char ft[6],fp[7]; dtostrf(g_bmp_temp,4,1,ft); dtostrf(g_bmp_pres,5,0,fp); snprintf(line,sizeof(line),"BM:%sC%shPa",ft,fp); }
                oled_set_line(2, line);
                /* Row 3: AHT */
                /* AH: + temp(4,1) + C + humi(5,1) + %rH = 3+4+1+5+3 = 16 chars */
                { static char ft[6],fh[7]; dtostrf(g_aht_temp,4,1,ft); dtostrf(g_aht_humi,5,1,fh); snprintf(line,sizeof(line),"AH:%sC%s%%rH",ft,fh); }
                oled_set_line(3, line);
                /* Row 4: INA219 */
                /* IN: + volt(5,2) + V + curr(5,0) + mA = 3+5+1+5+2 = 16 chars */
                { static char fv[7],fi[7]; dtostrf(g_ina_volt,5,2,fv); dtostrf(g_ina_curr,5,0,fi); snprintf(line,sizeof(line),"IN:%sV%smA",fv,fi); }
                oled_set_line(4, line);
                /* Row 5: satellites + HDOP */
                { static char fh[6];
                  if (snap_g.time_mode) {
                      snprintf(line,sizeof(line),"Sat:%2d HDOP:TIME",snap_g.sats);
                  } else {
                      dtostrf((double)snap_g.hdop/100.0,4,2,fh);
                      snprintf(line,sizeof(line),"Sat:%2d HDOP:%s",snap_g.sats,fh);
                  } }
                oled_set_line(5, line);
                /* Row 6 (Page B): UTC time + day of week.
                 * Format: "UTC:hh:mm:ss DAY" — exactly 16 chars.
                 * "UTC:" (4) + "hh:mm:ss" (8) + " " (1) + "DAY" (3) = 16. */
                if (snap_g.valid) {
                    const char *dow = day_of_week_str(snap_g.day, snap_g.month, snap_g.year);
                    snprintf(line, sizeof(line), "UTC:%02d:%02d:%02d %s",
                             snap_g.hours, snap_g.mins, snap_g.secs, dow);
                } else {
                    snprintf(line, sizeof(line), "UTC:--:--:-- ---");
                }
                oled_set_line(6, line);
            }

            /* ---- Row 7: PWM + trend (both pages) ----
             * First 15 chars: PWM and trend text.
             * Col 15 is reserved for holdover blink 'H' — managed separately. */
            {
                char pwm_line[17];
                snprintf(pwm_line, sizeof(pwm_line), "PWM:%5u %s",
                         snap_c.pwm_output, snap_c.trendstr);
                int llen = (int)strlen(pwm_line);
                while (llen < 15) pwm_line[llen++] = ' ';
                pwm_line[15] = ' ';   /* placeholder for blink char */
                pwm_line[16] = '\0';
                oled_set_line(7, pwm_line);
            }

            /* ---- Holdover blink: row 7, col 15 ----
             * 'H' blinks at HOLDOVER_BLINK_MS — manual holdover (user MH)
             * 'A' blinks at HOLDOVER_BLINK_MS — auto-holdover (fix lost)
             * 'T' blinks at HOLDOVER_BLINK_MS — test mode (TEST, build 72) */
            {
                uint32_t now_ms = millis();
                if (g_test_mode || snap_c.holdover_mode) {
                    char blink_ch = g_test_mode ? 'T' : snap_c.holdover_auto ? 'A' : 'H';
                    if ((now_ms - holdover_blink_last) >= HOLDOVER_BLINK_MS) {
                        holdover_blink_last  = now_ms;
                        holdover_blink_state = !holdover_blink_state;
                        oled_set_last_char(7, holdover_blink_state ? blink_ch : ' ');
                    }
                } else {
                    if (holdover_blink_state) {
                        holdover_blink_state = false;
                        oled_set_last_char(7, ' ');
                    }
                }
            }

            xSemaphoreGive(xWireMutex);
        }
#endif /* GPSDO_OLED */

        /* ==============================================================
         * LCD 20x4 update
         *
         * Line 0: frequency
         * Line 1: UTC HH:MM:SS + uptime days
         * Line 2: rotating sensor/GPS view
         * Line 3: PWM + Vctl + trend (or blinking [H] holdover)
         * ============================================================== */
#ifdef GPSDO_LCD_20x4
        if (full && s_lcd_ok && xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(30)) == pdTRUE) {
            char line[22];

            /* ---- Line 0: frequency ----
             * Layout (20 chars): "F:" + 15-char right-justified number + " Hz"
             *   full10000: "F:  10000000.0000 Hz"
             *   full1000:  "F:   10000000.000 Hz"
             *   full100:   "F:    10000000.00 Hz"
             *   full10:    "F:     10000000.0 Hz"
             *   integer:   "F:       10000000 Hz"  (right-justified in 15 chars + space + Hz) */
            if (g_svin_active)
                snprintf(line,sizeof(line),"F: SVIN %3us acc%2um", (unsigned)g_svin_dur, (unsigned)g_svin_acc_m);
            else if (g_warmup_active)
                snprintf(line,sizeof(line),"F: OCXO WARMUP %3us ", (unsigned)g_warmup_remaining);
            else if (g_calib_active)
                snprintf(line,sizeof(line),"F: CALIBRATING %3us ", (unsigned)g_calib_remaining);
            else if (snap_f.full10000)
                { static char ff[16]; dtostrf(snap_f.avg10000,15,4,ff); snprintf(line,sizeof(line),"F:%s Hz",ff); }
            else if (snap_f.full1000)
                { static char ff[16]; dtostrf(snap_f.avg1000, 15,3,ff); snprintf(line,sizeof(line),"F:%s Hz",ff); }
            else if (snap_f.full100)
                { static char ff[16]; dtostrf(snap_f.avg100,  15,2,ff); snprintf(line,sizeof(line),"F:%s Hz",ff); }
            else if (snap_f.full10)
                { static char ff[16]; dtostrf(snap_f.avg10,   15,1,ff); snprintf(line,sizeof(line),"F:%s Hz",ff); }
            else if (snap_f.calcfreqint > 0)
                { char ft[13]; ltoa(snap_f.calcfreqint,ft,10); snprintf(line,sizeof(line),"F:%15s Hz",ft); }
            else
                snprintf(line,sizeof(line),"F: no signal        ");
            lcd_set_line(0, line);

            /* ---- Line 1: UTC time + uptime days ---- */
            /* Format: "UTC:HH:MM:SS Up000d" = 19 chars */
            if (snap_g.valid)
                snprintf(line,sizeof(line),"UTC:%02d:%02d:%02d Up %s",
                         snap_g.hours,snap_g.mins,snap_g.secs,snap_u.days_str);
            else
                snprintf(line,sizeof(line),"UTC:--:--:-- Up %s",snap_u.days_str);
            lcd_set_line(1, line);

            /* ---- Line 2: rotating view ----
             * Modes: 0=GPS coords, 1=Sats+HDOP, 2=Date+day, 3=AHT, 4=INA, 5=BMP
             * Skips unavailable modes automatically. */
            if (++lcd_line2_counter >= LCD_LINE2_SWITCH_SECS) {
                lcd_line2_counter = 0;
                /* Advance to next available mode */
                for (uint8_t attempt = 0; attempt < 6; attempt++) {
                    lcd_line2_mode = (lcd_line2_mode + 1) % 6;
                    bool avail = false;
                    if (lcd_line2_mode == 0) avail = snap_g.pos_valid;
                    if (lcd_line2_mode == 1) avail = snap_g.pos_valid;
                    if (lcd_line2_mode == 2) avail = snap_g.valid;
                    if (lcd_line2_mode == 3) avail = s_aht_ok;
                    if (lcd_line2_mode == 4) avail = s_ina_ok;
                    if (lcd_line2_mode == 5) avail = s_bmp_ok;
                    if (avail) break;
                }
            }

            switch (lcd_line2_mode) {
                case 0: /* GPS coordinates + sats */
                    if (snap_g.pos_valid) {
                        static char fl[8], fn[8];
                        dtostrf(snap_g.lat,6,3,fl); dtostrf(snap_g.lon,7,3,fn);
                        snprintf(line,sizeof(line),"La:%s Lo:%s S:%2d",fl,fn,snap_g.sats);
                    } else {
                        snprintf(line,sizeof(line),"GPS:no fix          ");
                    }
                    break;
                case 1: /* Satellites + HDOP */
                    if (snap_g.pos_valid && snap_g.time_mode) {
                        snprintf(line,sizeof(line),"Sats:%2d  HDOP:TIME  ",snap_g.sats);
                    } else if (snap_g.pos_valid) {
                        static char fhd[6]; dtostrf((double)snap_g.hdop/100.0,4,2,fhd);
                        snprintf(line,sizeof(line),"Sats:%2d  HDOP:%s",snap_g.sats,fhd);
                    } else {
                        snprintf(line,sizeof(line),"Sats:%2d  HDOP:-.--",snap_g.sats);
                    }
                    break;
                case 2: /* Date + day of week + local time hh:mm (20 chars) */
                    /* Format: "DD/MM/YYYY DAY hh:mm" */
                    if (snap_g.valid) {
                        uint8_t lh, lm, ls, ld, lmo;
                        uint16_t lyr;
                        apply_time_offset(snap_g.hours, snap_g.mins, snap_g.secs,
                                          snap_g.day,   snap_g.month, snap_g.year,
                                          &lh, &lm, &ls, &ld, &lmo, &lyr);
                        const char *dow = day_of_week_str(ld, lmo, lyr);
                        snprintf(line,sizeof(line),"%02d/%02d/%04d %s %02d:%02d",
                                 ld, lmo, (int)lyr, dow, lh, lm);
                    } else {
                        snprintf(line,sizeof(line),"--/--/---- --- --:--");
                    }
                    break;
                case 3: /* AHT */
                    if (s_aht_ok) {
                        static char ft[6],fh[6];
                        dtostrf(g_aht_temp,4,1,ft); dtostrf(g_aht_humi,4,1,fh);
                        snprintf(line,sizeof(line),"AHT:%sC %s%%rH",ft,fh);
                    } else {
                        snprintf(line,sizeof(line),"AHT: not found      ");
                    }
                    break;
                case 4: /* INA219 */
                    if (s_ina_ok) {
                        static char fv[6],fi[7];
                        dtostrf(g_ina_volt,4,2,fv); dtostrf(g_ina_curr,5,0,fi);
                        snprintf(line,sizeof(line),"INA:%sV %smA",fv,fi);
                    } else {
                        snprintf(line,sizeof(line),"INA: not found      ");
                    }
                    break;
                case 5: /* BMP280 */
                default:
                    if (s_bmp_ok) {
                        static char ft[6],fp[7];
                        dtostrf(g_bmp_temp,4,1,ft); dtostrf(g_bmp_pres,5,1,fp);
                        snprintf(line,sizeof(line),"BMP:%sC %shPa",ft,fp);
                    } else {
                        snprintf(line,sizeof(line),"BMP: not found      ");
                    }
                    break;
            }
            lcd_set_line(2, line);

            /* ---- Line 3: PWM + Vctl + indicator (20 chars) ----
             *
             * Layout: "PWM:XXXXX V:X.XX IND"
             *   "PWM:" = 4, pwm = 5, " V:" = 3, vctl = 4, " " = 1, ind = 3
             *   Total = 20 chars exactly (Vctl stays 0.00..3.30 = 4 chars max)
             *
             * Indicator field (cols 17-19, 3 chars):
             *   Normal mode:   first 3 chars of trendstr (no leading space).
             *     Examples: "hit", "f+ ", "p- ", "FLL", "PLL", "HYB", "NN+", "___"
             *   Manual holdover: "[H]" blinks with "   " at HOLDOVER_BLINK_MS rate.
             *   Auto-holdover:   "[A]" blinks with "   " at HOLDOVER_BLINK_MS rate. */
            {
                static char fv_str[7];
                double vctl = ((double)snap_c.avg_vctl_adc / 4096.0) * 3.3 * g_adc_vdiv;
                dtostrf(vctl, 4, 2, fv_str);   /* always 4 chars for 0.00..3.30 V */

                /* Build indicator string (exactly 3 chars + NUL) */
                char ind[4];
                if (g_test_mode || snap_c.holdover_mode) {
                    /* Update blink timer — independent of display refresh rate */
                    uint32_t now_ms = millis();
                    if ((now_ms - lcd_hold_last) >= HOLDOVER_BLINK_MS) {
                        lcd_hold_last  = now_ms;
                        lcd_hold_blink = !lcd_hold_blink;
                    }
                    /* TST: test mode (TEST, build 72) */
                    const char *htag = g_test_mode ? "TST" : snap_c.holdover_auto ? "[A]" : "[H]";
                    strcpy(ind, lcd_hold_blink ? htag : "   ");
                } else {
                    lcd_hold_blink = false;   /* reset when leaving holdover */
                    /* trendstr is always 4 chars, no leading space — display first 3 */
                    snprintf(ind, sizeof(ind), "%-3.3s", snap_c.trendstr);
                }

                snprintf(line, sizeof(line), "PWM:%5u V:%s %s",
                         snap_c.pwm_output, fv_str, ind);
                lcd_set_line(3, line);
            }

            xSemaphoreGive(xWireMutex);
        }
#endif /* GPSDO_LCD_20x4 */

        /* ==============================================================
         * TFT 240x320 update (SPI1 — exclusive bus, no mutex). Full passes
         * only: see "FULL PASS OR LED-ONLY" at the top of the loop.
         * ============================================================== */
#ifdef GPSDO_TFT
        if (full && s_tft_ok)
            tft_update(&snap_g, &snap_f, &snap_c, &snap_u,
                       s_aht_ok, s_bmp_ok, s_ina_ok);
#endif


        /* ==============================================================
         * TM1637 clock update
         *
         * Updates only when GPS time is valid (snap_g.valid).
         * In tunnel mode gGps retains the last valid time, so TM1637
         * continues showing it without freezing.
         * ============================================================== */
#if defined(GPSDO_TM1637) || defined(GPSDO_TM1637_6)
        /* On the very first loop iteration, re-assert TM1637 GPIO state.
         * This catches any late Wire.begin() calls (e.g. from hd44780
         * auto-detect rescanning the bus on the first real LCD update)
         * that might reconfigure PA8 after the init block ran. */
        {
            static bool tm_pins_ok = false;
            if (!tm_pins_ok) {
                tm_pins_ok = true;
                pinMode(TM_CLK, INPUT);
                pinMode(TM_DIO, INPUT);
                digitalWrite(TM_CLK, LOW);
                digitalWrite(TM_DIO, LOW);
                delayMicroseconds(500);
                s_tm.clear();
                tm_set(mid_dashes, TM1637_MAX_DIGITS);
            }
        }
        /* No GPS position fix → 'oooo'; fix → time; a procedure → its name
         * and a spinner (led_busy_frame(), build 73).
         * pos_valid (not valid) is the true "GPS locked" indicator:
         * valid turns true on the first NMEA time sentence, before any
         * position lock, so it would show a stale 00:00:00. */
        uint8_t busy[4];
        if (g_test_mode) {
            /* test mode (TEST, build 72): "tESt" - the loop is off */
            uint8_t tt[TM1637_MAX_DIGITS];
            memset(tt, 0, sizeof(tt));
            tt[0] = SEG_D | SEG_E | SEG_F | SEG_G;              /* t */
            tt[1] = SEG_A | SEG_D | SEG_E | SEG_F | SEG_G;      /* E */
            tt[2] = SEG_A | SEG_C | SEG_D | SEG_F | SEG_G;      /* S */
            tt[3] = SEG_D | SEG_E | SEG_F | SEG_G;              /* t */
            tm_set(tt, TM1637_MAX_DIGITS);
        } else if (led_busy_frame(busy)) {
            /* OuP / Sur / CAL / Ctu / LC and the spinner on digit 4; the
             * 6-digit module's last two digits stay blank */
            uint8_t w[TM1637_MAX_DIGITS];
            memset(w, 0, sizeof(w));
            memcpy(w, busy, sizeof(busy));
            tm_set(w, TM1637_MAX_DIGITS);
        } else if (!snap_g.pos_valid) {
            tm_set(low_oooo_s, TM1637_MAX_DIGITS);
        } else {
            /* Local time in minutes, so half-hour zones land on the right
             * minute digits too — these displays show hh:mm. */
            int h = snap_g.hours, mi = snap_g.mins;
            if (g_show_local_time) {
                int32_t tmin = (int32_t)h * 60 + mi + g_time_offset_min;
                while (tmin <    0) tmin += 1440;
                while (tmin >= 1440) tmin -= 1440;
                h = (int)(tmin / 60); mi = (int)(tmin % 60);
            }
#ifdef GPSDO_TM1637_6
            /* 6-digit: HH.MM.SS, the points blink on even seconds.
             *
             * Dots mask 0b01010000: showDots() reads the mask from its MSB,
             * one bit per visual digit, so bits 6 and 4 light the decimal
             * points of visual digits 1 and 3 (registers 1 and 5 through the
             * digitMap 2,1,0,5,4,3) - the points after the hours and after the
             * minutes. That is the right mask for the author's module, which
             * has a decimal point on every digit and no colon (checked on it,
             * build 73). A module that wires a colon to the points of
             * registers 0 and 3 would want 0b00100100 instead (visual digits
             * 2 and 5), the library header's "HH:MM:SS"; up to build 72 this
             * comment called that one right, while the code used this one.
             */
            long t = (long)h * 10000L + (long)mi * 100L + snap_g.secs;
            if ((snap_g.secs & 1) == 0)
                s_tm.showNumberDecEx(t, 0b01010000, true);
            else
                s_tm.showNumberDec(t, true);
            /* The clock wrote the digits itself (build 72): without this a
             * status frame that matches the cache - tESt in a second test,
             * oooo at a second loss of the fix - was skipped and the clock
             * stayed frozen, as the 4-digit branch already knew. */
            tm_cache_invalidate();
#else
            /* 4-digit: HHMM, colon blinks on even seconds */
            long t = (long)h * 100L + mi;
            if ((snap_g.secs & 1) == 0)
                s_tm.showNumberDecEx(t, 0b01000000, true);
            else
                s_tm.showNumberDec(t, true);
            tm_cache_invalidate();   /* clock wrote digits directly */
#endif
        } /* else snap_g.valid */
#endif /* TM1637 */

        /* ==============================================================
         * HT16K33 clock update — HH:MM, colon blinks each second
         *
         * Same status logic as TM1637: "oooo" while searching for a fix, the
         * name of a running procedure with a spinner, time once pos_valid.
         * Local time per g_show_local_time / TO.
         * I2C bus shared → wrapped in xWireMutex.
         * ============================================================== */
#ifdef GPSDO_HT16K33
        if (s_ht_ok)
        {
            /* The frame first, the bus only when it is due (ht_due: changed,
             * or not refreshed for HT_REFRESH_MS) - build 67. */
            uint8_t fr[5];
            uint8_t hbusy[4];          /* not "busy": the TM1637's is in scope */
            if (g_test_mode) {
                /* test mode (TEST, build 72): "tESt" - t=d,e,f,g E=a,d,e,f,g S=a,c,d,f,g */
                ht_frame(fr, 0x78, 0x79, 0x6D, 0x78, false);
            } else if (led_busy_frame(hbusy)) {
                /* OuP / Sur / CAL / Ctu / LC and the spinner on digit 4,
                 * colon off (led_busy_frame(), build 73) */
                ht_frame(fr, hbusy[0], hbusy[1], hbusy[2], hbusy[3], false);
            } else if (!snap_g.pos_valid) {
                ht_frame(fr, HT_SEG_o, HT_SEG_o, HT_SEG_o, HT_SEG_o, false);
            } else {
                /* As above: minutes, so +5:30 zones show correctly. */
                int h = snap_g.hours, mi = snap_g.mins;
                if (g_show_local_time) {
                    int32_t t = (int32_t)h * 60 + mi + g_time_offset_min;
                    while (t <    0) t += 1440;
                    while (t >= 1440) t -= 1440;
                    h = (int)(t / 60); mi = (int)(t % 60);
                }
                ht_frame(fr, ht_digit[h / 10],  ht_digit[h % 10],
                         ht_digit[mi / 10], ht_digit[mi % 10],
                         (snap_g.secs & 1) == 0);   /* colon on even seconds */
            }
            if (ht_due(fr) &&
                xSemaphoreTake(xWireMutex, pdMS_TO_TICKS(20)) == pdTRUE)
            {
                ht_show(fr);
                xSemaphoreGive(xWireMutex);
            }
        }
#endif /* GPSDO_HT16K33 */

    } /* for(;;) */
}
