/* ======================================================================
 * gpsdo_holdmodel.h — holdover steered by a learned model (build 72)
 *
 * Part of GPSDO v1.09.72rt
 *
 * The firmware side of gpsdo_holdmodel_core.h: it feeds the model one 60 s
 * block at a time from the control task while algorithms 10-13 hold lock,
 * and in a holdover - automatic or MH - it writes the code the model
 * predicts, instead of leaving the DAC where the loop last put it. The loop
 * is told of every move as it is made (algo_holdover_rebase()), so when the
 * holdover ends it takes over from there rather than snapping back to its
 * pre-holdover state.
 *
 * It steers only when it has earned it. HM 1 (the default) waits until the
 * model's own virtual holdovers - run every 3 h in lock, against the code the
 * loop actually wrote - have beaten a frozen DAC; HM 2 steers as soon as
 * 24 h are learned; HM 0 leaves every holdover frozen, as before this build.
 * Everything here is in RAM: a reboot starts the learning again.
 * ====================================================================== */
#ifndef GPSDO_HOLDMODEL_H
#define GPSDO_HOLDMODEL_H

#include <stdint.h>
#include <stdbool.h>

enum { HM_MODE_OFF = 0, HM_MODE_AUTO = 1, HM_MODE_ON = 2 };
/* The model's second input. Pressure is the first and always the BMP280's. */
enum { HM_X_BMP = 0, HM_X_AHT = 1, HM_X_INA = 2, HM_X_LM75 = 3, HM_X_NONE = 4 };

extern uint8_t  g_hm_mode;     /* HM 0|1|2                 default 1 (auto) */
extern uint8_t  g_hm_xsrc;     /* HM X BMP|AHT|INA|LM75|OFF        BMP      */
extern bool     g_hm_use_p;    /* HM P 0|1                          1       */
extern bool     g_hm_use_age;  /* HM A 0|1                          1       */
extern uint16_t g_hm_tau_min;  /* HM TAU <min>, 10..720            120      */
extern uint16_t g_hm_mem_h;    /* HM MEM <h>, 12..240               48      */

/* The control task, every pass (5 Hz). */
void hm_tick(void);

/* Start learning again: the code the model learned no longer means what it
 * did (a span move, another DAC path) or its settings changed. Any task;
 * acted on at the control task's next pass. */
void hm_request_reset(const char *why);

/* The HM report, one line at a time (the CLI's putln). */
void hm_report(void (*putln)(const char *));

/* A short state word for the HM report: OFF / LEARN / CHECK / READY / STEER. */
const char *hm_state_word(void);

const char *hm_xsrc_name(uint8_t src);

#endif /* GPSDO_HOLDMODEL_H */
