/* ======================================================================
 * gpsdo_holdmodel_core.h — the holdover model, hardware-independent part
 *
 * Part of GPSDO v1.10.77rt
 *
 * WHAT IT IS FOR
 * --------------
 * In lock the loop writes, minute by minute, the control code the oscillator
 * needed at that moment. That record is the measurement: the code drifts with
 * the oscillator's ageing and with whatever its environment does to it. This
 * model learns that drift from the code while the loop is locked, and in
 * holdover it keeps writing what the code would have been, instead of leaving
 * it where the loop last put it. It is the idea of HP's SmartClock (three days
 * of learning, then steering from the model) and of the "automatic OCXO aging
 * and temperature coefficient measurement" of the Jackson Labs units.
 *
 * THE MODEL
 * ---------
 *     code(t) = a + b*t + cP*P_lag(t) + cX*X_lag(t)
 *
 *   t      days                       - ageing, a straight line
 *   P_lag  pressure, hPa              - through a first-order lag
 *   X_lag  temperature (or the oven   - the same lag
 *          current), whichever source
 *          the operator chose
 *
 * Pressure is in it because it measured as the strongest single term on Dan
 * Wiering's board (b71, 95 h in lock): r = -0.90 against the code, -0.92 in the
 * 8-16 h band where the semi-diurnal atmospheric tide lives and temperature
 * has little power, about -3..-6 codes per hPa (~1e-11/hPa). An ageing term
 * fitted without it did WORSE than a frozen code (4.1 against 2.1 us rms after
 * 24 h), because a straight line through one or two days of weather is not
 * ageing. With it, the virtual holdovers on that log came out 0.87 us rms
 * after 24 h against 2.09 for the frozen code.
 *
 * Fitted by exponentially weighted least squares on sufficient statistics: no
 * history is stored, the weight of a minute decays with its age (mem_s), so a
 * gap in the learning discounts what came before it by exactly its length.
 *
 * VIRTUAL HOLDOVERS
 * -----------------
 * Every few hours, while locked and trained, a "shadow" holdover starts: the
 * prediction it would steer, and the frozen code the firmware held before this
 * build, are both integrated against the code the loop actually wrote. After
 * 2, 6, 12 and 24 h each gives a time error. Those are this board's own,
 * measured holdover figures: the model steers a real holdover only after its
 * shadows have beaten the frozen code (hm_core_validated), and the figures are
 * what the holdover report quotes as the expected time error.
 *
 * Units: codes are 16-bit DAC LSB (with fraction); time in seconds. A time
 * error in LSB*s becomes seconds through g, the fractional frequency of one
 * LSB (from CT); with g unknown the model still works, it just cannot say
 * microseconds.
 * ====================================================================== */
#ifndef GPSDO_HOLDMODEL_CORE_H
#define GPSDO_HOLDMODEL_CORE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HM_BLOCK_S        60.0            /* one learning sample = 60 s mean   */
#define HM_NHOR           4               /* 2, 6, 12, 24 h                    */
#ifndef HM_NSHADOW
#define HM_NSHADOW        9               /* 24 h / 3 h + one spare            */
#endif
#define HM_RING           10              /* last ten minutes, for the anchor  */
#ifndef HM_TRAIN_BLOCKS
#define HM_TRAIN_BLOCKS   1440u           /* 24 h of learned minutes           */
#endif
#ifndef HM_SHADOW_EVERY_S
#define HM_SHADOW_EVERY_S (3.0 * 3600.0)  /* a virtual holdover every 3 h      */
#endif
#define HM_STAT_N         32u             /* running mean, then a 1/32 EMA     */

/* Regressor bits, for `use` and `act`. The intercept is always in. */
enum { HM_R_AGE = 1u, HM_R_P = 2u, HM_R_X = 4u };

extern const double HM_HORIZON_S[HM_NHOR];

/* A prediction frozen at one moment: an anchor and a set of coefficients. */
/* Floats where a float is enough - a code of 24300 still resolves 0.002 LSB,
 * about 5e-15 - and doubles for the times and the integrals, so that nine of
 * these stay under 600 bytes. */
typedef struct {
    double  t_a;         /* anchor time, s                                   */
    float   y_a;         /* anchor code, LSB                                 */
    float   p_a, x_a;    /* lagged inputs at the anchor                      */
    float   c[4];        /* [1] LSB/day, [2] LSB/hPa, [3] LSB per unit of X  */
    uint8_t act;         /* which of them are in                             */
} hm_pred_t;

typedef struct {
    hm_pred_t p;
    double    t_start;
    double    accM, accF;/* integral of (model - truth), (frozen - truth)    */
    float     y_frozen;  /* the code the old firmware would have held        */
    uint8_t   next_h;    /* next horizon to record                           */
    bool      on;
} hm_shadow_t;

typedef struct {
    /* configuration */
    double   tau_s;      /* input lag time constant                          */
    double   mem_s;      /* forgetting horizon                               */
    double   varp_min;   /* least pressure variance worth a term, hPa^2      */
    double   varx_min;   /* the same for X, in X's units^2                   */
    double   g;          /* fractional frequency per LSB; 0 = unknown        */
    uint8_t  use;        /* regressors allowed                               */
    /* lagged inputs */
    bool     lp_ok, lx_ok;
    double   p_lag, x_lag;
    bool     have_prev;
    double   t_prev;
    /* learning */
    bool     ref_set;
    bool     pref, xref;     /* p0 / x0 taken                                */
    double   t0, p0, x0;
    double   S[4][4], sy[4], syy, w;
    double   t_learn;
    uint32_t nlearn;
    /* the solution */
    bool     solved;
    uint8_t  act;
    double   c[4];
    double   rms;        /* residual of the fit, LSB                         */
    /* the last minutes learned, for the anchor */
    double   rt[HM_RING];
    float    ry[HM_RING], rp[HM_RING], rx[HM_RING];
    uint8_t  rn, ri;
    /* virtual holdovers */
    hm_shadow_t sh[HM_NSHADOW];
    double   next_sh_t;
    uint32_t sh_started, sh_aborted;
    double   msM[HM_NHOR], msF[HM_NHOR];  /* mean square time error, (LSB*s)^2 */
    uint16_t n[HM_NHOR];
    /* a real holdover */
    bool     hold;
    hm_pred_t hp;
    double   hold_t0;
} hm_core_t;

/* Clear everything and set the configuration. `use` is the set of regressors
 * the operator allows (HM_R_*); the variance floors keep a term out of the
 * fit until its input has actually moved. */
void   hm_core_init(hm_core_t *m, double tau_s, double mem_s, uint8_t use,
                    double varp_min, double varx_min);

/* One 60 s block. y_mean is the mean code over it, y_now the code at its end
 * (what a frozen holdover would keep). p/x are the block's mean inputs, each
 * with a flag saying it was read. learn: the loop was locked for the whole
 * block and nothing else moved the code. */
void   hm_core_block(hm_core_t *m, double t, double y_mean, double y_now,
                     double p, bool p_ok, double x, bool x_ok, bool learn);

bool   hm_core_trained(const hm_core_t *m);    /* 24 h learned, solved      */
bool   hm_core_validated(const hm_core_t *m);  /* shadows beat the frozen code */

/* A real holdover. begin() freezes a prediction from the last learned minutes
 * (or from y_now when there are none recent); target() is the code to write
 * at time t; the lagged inputs keep following the sensors through
 * hm_core_block(..., learn = false). */
bool   hm_core_hold_begin(hm_core_t *m, double t, double y_now);
double hm_core_hold_target(const hm_core_t *m, double t);
void   hm_core_hold_end(hm_core_t *m);

/* The expected rms time error after `elapsed` seconds, in LSB*s, from the
 * shadows (model = true: steering from the model; false: the frozen code).
 * Negative when no shadow has reached any horizon yet. */
double hm_core_te_rms(const hm_core_t *m, double elapsed_s, bool model);

/* The prediction p evaluated at time t with the current lagged inputs. */
double hm_core_eval(const hm_core_t *m, const hm_pred_t *p, double t);

#ifdef __cplusplus
}
#endif

#endif /* GPSDO_HOLDMODEL_CORE_H */
