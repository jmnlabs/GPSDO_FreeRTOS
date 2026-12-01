/* ======================================================================
 * gpsdo_gnss.h — GNSS integrity, masks, delays, constellations and signals
 *                (build 72; the signals build 75)
 *
 * Part of GPSDO v1.10.77rt
 *
 * What the commercial timing receivers' hosts read and set and this firmware
 * did not:
 *
 *   INTEGRITY  the receiver's own antenna supervisor (open / short), its
 *              jamming monitor and - where it has one - its spoofing
 *              detector, polled every 10 s (MON-HW, MON-RF on a ZED-F9T,
 *              NAV-STATUS). Reported always; with GI they can also START A
 *              HOLDOVER, exactly as a lost fix does, and the holdover ends
 *              the same way: a clean, unbroken 10 s of reference, here
 *              after the fault has been gone for a minute.
 *   MASKS      the elevation mask (GE) and the per-satellite C/N0 floor
 *              (GC): low and weak satellites are where multipath lives.
 *   DELAYS     the antenna cable delay and a user delay (CD), which move
 *              the receiver's pulse and so the disciplined one: they matter
 *              to anyone using the PPS as time, not to the frequency.
 *   SYSTEMS    which constellations the receiver uses (GNSS).
 *   SIGNALS    which of each system's signals an F9 tracks - its L1 signal
 *              always, and its L2- or L5-band one (GSIG, build 75).
 *   IDENTITY   what the receiver is: MON-VER's model, firmware and protocol,
 *              and from them its generation and whether it is a timing one.
 *   RESTART    GR: the receiver reset and set up again (gpsdo_gps.cpp), with
 *              the survey-in's limits SVT / SVA; and a restart of its own
 *              told from its uptime, so that it is set up again too.
 *
 * Everything is set on a receiver only when the operator asked for it: with
 * nothing set, the receiver keeps exactly the configuration it had before
 * this build. Legacy receivers (LEA-6T, M8T) get the CFG-NAV5 / CFG-NAVX5 /
 * CFG-TP5 / CFG-GNSS messages, read-modified-written; a ZED-F9T, which
 * refuses those, gets the same through CFG-VALSET. Settings go to the
 * receiver's RAM only; the firmware re-applies them at every boot.
 * ====================================================================== */
#ifndef GPSDO_GNSS_H
#define GPSDO_GNSS_H

#include <stdint.h>
#include <stdbool.h>

/* Faults, as a mask: which ones start a holdover (g_gi_act), which are on. */
enum { GI_ANT = 0x01, GI_JAM = 0x02, GI_SPOOF = 0x04, GI_ALL = 0x07 };

extern uint8_t g_gi_act;        /* GI ...: faults that start a holdover; 0 = report only */
extern bool    g_gnss_elev_set; /* GE: an elevation mask of the operator's              */
extern int8_t  g_gnss_elev;     /*     degrees, 0..60                                  */
extern uint8_t g_gnss_mincno;   /* GC: per-satellite C/N0 floor, dBHz; 0 = receiver's   */
extern uint8_t g_gnss_sys;      /* GNSS: systems (UBXM_SYS_*); 0 = receiver's own       */
extern uint16_t g_gnss_sig;     /* GSIG: signals (UBXM_SIG_*), each system's L1 among
                                 *       them (UBXM_SIG_L1); 0 = receiver's own          */
extern bool    g_tp_set;        /* CD: the two delays below are the operator's          */
extern int16_t g_tp_cable_ns;
extern int32_t g_tp_user_ns;

/* Set by gpsdo_gps_init() once the receiver has ACKed a UBX command. One that
 * never has - a clone under GPSDO_FAKE_UBLOX, or a receiver that did not
 * answer the baud probe - is sent nothing from here: neither the polls nor
 * the settings, exactly as before this build. */
extern volatile bool g_ubx_ok;

/* The systems g_gnss_sys may name: GPS, SBAS, Galileo, BeiDou, QZSS, GLONASS,
 * as bits over u-blox's gnssId (UBXM_SYS_* in gpsdo_ubx_mon_core.h). */
#define GNSS_SYS_VALID  0x6Fu
/* Each system's L1 signal, in every g_gnss_sig but 0 (UBXM_SIG_L1). */
#define GNSS_SIG_L1     0x4491u

enum { GNSS_APPLY_MASKS = 0x01, GNSS_APPLY_DELAYS = 0x02, GNSS_APPLY_SYS = 0x04,
       GNSS_READ = 0x08, GNSS_APPLY_SIG = 0x10 };

/* The GPS task: every byte of the receiver's stream, and every pass. */
void gnss_feed(uint8_t b);
void gnss_tick(void);

/* Ask the GPS task to (re)apply settings or to read the receiver's own;
 * any task. A setting set back to "the receiver's own" is restored from
 * what the receiver said at boot, before anything was written. */
void gnss_request_apply(uint8_t what);

/* The faults that are on right now AND chosen with GI: the control task's
 * auto-holdover treats a nonzero answer as a lost reference. A fault is on
 * from the second report that shows it until a minute after the last one. */
uint8_t gnss_integrity_fault(void);
const char *gnss_fault_name(uint8_t f);

/* "GPS+GAL+QZSS" for a UBXM_SYS_* mask, into buf (>= 40 bytes). */
const char *gnss_sys_text(uint8_t m, char *buf);

/* The signals (GSIG, build 75): "GPS L1CA+L2C, GAL E1+E5B, ..." for a
 * UBXM_SIG_* mask, system by system as gnss_sys_text() orders them, into buf
 * (>= GNSS_SIG_TEXT bytes); "none" for no signal at all. */
#define GNSS_SIG_TEXT 112
const char *gnss_sig_text(uint16_t m, char *buf);
/* GSIG's argument into a UBXM_SIG_* mask, without the L1 signals it always
 * keeps: L1 (nothing more), L2 or L1L2, L5 or L1L5 (that band's signals),
 * and signals by name - GPS_L2C, or a system followed by its own, as the
 * report prints them: "GPS L2C, GAL E5B". Words apart by spaces, commas or
 * '+', any case. False, with *m untouched, on a word it does not know. */
bool gnss_sig_parse(const char *arg, uint16_t *m);

void gnss_report(void (*putln)(const char *));

/* ---- the survey-in's limits and the receiver restart (build 72) ----
 * In gpsdo_gps.cpp, beside the set-up they belong to. */
uint32_t gnss_svin_min_s(void);    /* SVT, or the build's GPSDO_SVIN_MIN_SECS  */
uint32_t gnss_svin_acc_mm(void);   /* SVA, or the build's GPSDO_SVIN_ACC_LIMIT */
/* The survey-in and the last restart, for SV / SVT / SVA and GI. Never the
 * position. */
void gnss_survey_report(void (*putln)(const char *));

enum { GNSS_START_HOT = 1, GNSS_START_WARM = 2, GNSS_START_COLD = 3 };
/* GR: restart the receiver - UBX-CFG-RST, a controlled software reset, with
 * the start asked for - and set it up again: as at boot, then GE GC CD GNSS,
 * then a new survey-in with SVT / SVA. The GPS task does it; any task asks.
 * False when one is under way already. */
bool gnss_restart_request(uint8_t start);
/* From the ask until the receiver has been set up again. The auto-holdover
 * takes it for a lost reference, so the loop holds over the restart. */
bool gnss_restart_busy(void);

/* gpsdo_gnss.cpp's part in a restart, for the GPS task. */
void gnss_restart_begin(void);  /* before the reset: drop the job, forget the answers */
bool gnss_busy(void);           /* a job queued or under way                         */
void gnss_poll_all(void);       /* the three integrity polls at once                 */

/* ---- what the receiver is, and whether it has restarted (build 72) ----
 * From MON-VER, asked with the receiver's settings and, at boot, before the
 * survey-in (gpsdo_gps.cpp): gen 5 to 10 (8 an M8, 9 an F9, 10 an M10), 0
 * when it does not say; kind GNSS_KIND_* - the values of gpsdo_ubx_mon_core.h's
 * UBXM_KIND_*. False until MON-VER has answered. For the GPS task, and the
 * boot before the scheduler. */
enum { GNSS_KIND_UNKNOWN = 0, GNSS_KIND_TIMING = 1, GNSS_KIND_OTHER = 2 };
typedef struct { uint8_t gen, kind; char mod[21], fw[21], sw[31]; } gnss_id_t;
bool gnss_identity(gnss_id_t *out);
/* The receiver has restarted since the NAV-STATUS before: its uptime (msss)
 * came back short of the clock. True once for each restart seen; the GPS task
 * then sets it up again. */
bool gnss_receiver_restarted(void);
void gnss_note_uptime(uint32_t msss);   /* a NAV-STATUS the GPS task asked for itself */
void gnss_uptime_forget(void);          /* after the GPS tunnel, and a change of systems */

/* For the TFT's boot list (build 75, gpsdo_gps.cpp): the name the receiver's
 * lines start with - "ZED-F9T", "LEA-M8T", "u-blox 6" - or NULL while it has
 * not said what it is; and whether the survey's check at boot found it no
 * timing receiver (navigation mode). */
const char *gnss_rx_name(void);
bool gnss_rx_navigation(void);

#endif /* GPSDO_GNSS_H */
