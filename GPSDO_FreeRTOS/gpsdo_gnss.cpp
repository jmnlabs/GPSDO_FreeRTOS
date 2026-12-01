/* ======================================================================
 * gpsdo_gnss.cpp — GNSS integrity, masks, delays, constellations and
 *                  signals (build 72; the signals build 75)
 *
 * Part of GPSDO v1.10.77rt
 *
 * See gpsdo_gnss.h. All of it runs in the GPS task, beside TinyGPS++ and the
 * TIM-TP sniffer: gnss_feed() sees every byte, gnss_tick() runs every pass
 * and does at most one thing at a time - one poll, or one step of one
 * settings job - so the task never blocks on the receiver.
 *
 * NOTHING IS SENT WHILE THE SURVEY-IN MONITOR RUNS. ubx_poll_svin() reads
 * the UART itself for up to half a second and would swallow our answers;
 * and nothing in the 0.15 s before a PPS edge, where the phase detector
 * reads (ltic_quiet_now()), the same courtesy the command line extends -
 * not a frame and not a line of text. The text is not waited for either:
 * this task must keep draining the receiver's UART, so a line that falls in
 * the window is said on the first pass after it.
 *
 * NOTHING AT ALL GOES TO A RECEIVER THAT HAS NOT TAKEN UBX (g_ubx_ok): a
 * clone under GPSDO_FAKE_UBLOX, whose auto-baud a stream of unanswered
 * frames can upset, or a receiver that did not answer the baud probe.
 * ====================================================================== */
#include "gpsdo_config.h"
#include "gpsdo_gnss.h"
#include "gpsdo_ubx_mon_core.h"
#include "gpsdo_state.h"
#include <Arduino.h>
#include <string.h>
#include <stdio.h>

uint8_t g_gi_act        = 0u;
bool    g_gnss_elev_set = false;
int8_t  g_gnss_elev     = 5;
uint8_t g_gnss_mincno   = 0u;
uint8_t g_gnss_sys      = 0u;
uint16_t g_gnss_sig     = 0u;
bool    g_tp_set        = false;
int16_t g_tp_cable_ns   = 0;
int32_t g_tp_user_ns    = 0;
volatile bool g_ubx_ok  = false;

const char *gnss_fault_name(uint8_t f)
{
    if (f & GI_ANT)   return "antenna";
    if (f & GI_JAM)   return "jamming";
    if (f & GI_SPOOF) return "spoofing";
    return "none";
}

const char *gnss_sys_text(uint8_t m, char *b)
{
    static const struct { uint8_t bit; const char *n; } S[] = {
        { UBXM_SYS_GPS, "GPS" }, { UBXM_SYS_GAL, "GAL" }, { UBXM_SYS_GLO, "GLO" },
        { UBXM_SYS_BDS, "BDS" }, { UBXM_SYS_QZSS, "QZSS" }, { UBXM_SYS_SBAS, "SBAS" } };
    b[0] = '\0';
    for (unsigned i = 0; i < sizeof(S) / sizeof(S[0]); i++) {
        if (!(m & S[i].bit)) continue;
        if (b[0]) strcat(b, "+");
        strcat(b, S[i].n);
    }
    if (!b[0]) strcat(b, "none");
    return b;
}

/* ---- the signals (GSIG, build 75) ----
 * An F9's per-signal keys, in the order they are printed: system by system as
 * gnss_sys_text() orders the systems, each one's L1 signal first. A signal
 * not named here - BeiDou B1C, NavIC L5 - is never sent: the receiver keeps
 * what it has. */
static const struct { uint16_t bit; uint32_t key; uint8_t sys; const char *name; } SIG_T[16] = {
    { UBXM_SIG_GPS_L1CA,  UBXM_K_GPS_L1CA,  UBXM_SYS_GPS,  "L1CA" },
    { UBXM_SIG_GPS_L2C,   UBXM_K_GPS_L2C,   UBXM_SYS_GPS,  "L2C"  },
    { UBXM_SIG_GPS_L5,    UBXM_K_GPS_L5,    UBXM_SYS_GPS,  "L5"   },
    { UBXM_SIG_GAL_E1,    UBXM_K_GAL_E1,    UBXM_SYS_GAL,  "E1"   },
    { UBXM_SIG_GAL_E5A,   UBXM_K_GAL_E5A,   UBXM_SYS_GAL,  "E5A"  },
    { UBXM_SIG_GAL_E5B,   UBXM_K_GAL_E5B,   UBXM_SYS_GAL,  "E5B"  },
    { UBXM_SIG_GLO_L1,    UBXM_K_GLO_L1,    UBXM_SYS_GLO,  "L1"   },
    { UBXM_SIG_GLO_L2,    UBXM_K_GLO_L2,    UBXM_SYS_GLO,  "L2"   },
    { UBXM_SIG_BDS_B1,    UBXM_K_BDS_B1,    UBXM_SYS_BDS,  "B1"   },
    { UBXM_SIG_BDS_B2,    UBXM_K_BDS_B2,    UBXM_SYS_BDS,  "B2"   },
    { UBXM_SIG_BDS_B2A,   UBXM_K_BDS_B2A,   UBXM_SYS_BDS,  "B2A"  },
    { UBXM_SIG_QZSS_L1CA, UBXM_K_QZSS_L1CA, UBXM_SYS_QZSS, "L1CA" },
    { UBXM_SIG_QZSS_L1S,  UBXM_K_QZSS_L1S,  UBXM_SYS_QZSS, "L1S"  },
    { UBXM_SIG_QZSS_L2C,  UBXM_K_QZSS_L2C,  UBXM_SYS_QZSS, "L2C"  },
    { UBXM_SIG_QZSS_L5,   UBXM_K_QZSS_L5,   UBXM_SYS_QZSS, "L5"   },
    { UBXM_SIG_SBAS_L1CA, UBXM_K_SBAS_L1CA, UBXM_SYS_SBAS, "L1CA" } };
#define SIG_N (sizeof(SIG_T) / sizeof(SIG_T[0]))
static_assert(GNSS_SIG_L1 == UBXM_SIG_L1, "gpsdo_gnss.h's GNSS_SIG_L1 is UBXM_SIG_L1");

static const char *sys_name(uint8_t bit)
{
    switch (bit) {
        case UBXM_SYS_GPS:  return "GPS";
        case UBXM_SYS_GAL:  return "GAL";
        case UBXM_SYS_GLO:  return "GLO";
        case UBXM_SYS_BDS:  return "BDS";
        case UBXM_SYS_QZSS: return "QZSS";
        case UBXM_SYS_SBAS: return "SBAS";
        default:            return "?";
    }
}

const char *gnss_sig_text(uint16_t m, char *b)
{
    uint8_t sys = 0;
    b[0] = '\0';
    for (unsigned i = 0; i < SIG_N; i++) {
        if (!(m & SIG_T[i].bit)) continue;
        if (SIG_T[i].sys != sys) {
            if (b[0]) strcat(b, ", ");
            strcat(b, sys_name(SIG_T[i].sys));
            strcat(b, " ");
            sys = SIG_T[i].sys;
        } else {
            strcat(b, "+");
        }
        strcat(b, SIG_T[i].name);
    }
    if (!b[0]) strcat(b, "none");
    return b;
}

static bool sig_ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        const char x = (*a >= 'a' && *a <= 'z') ? (char)(*a - 32) : *a;
        const char y = (*b >= 'a' && *b <= 'z') ? (char)(*b - 32) : *b;
        if (x != y) return false;
    }
    return *a == *b;
}

/* the system a name stands for (UBXM_SYS_*), 0 for none */
static uint8_t sig_sys(const char *w)
{
    static const uint8_t S[] = { UBXM_SYS_GPS, UBXM_SYS_GAL, UBXM_SYS_GLO, UBXM_SYS_BDS,
                                 UBXM_SYS_QZSS, UBXM_SYS_SBAS };
    for (unsigned i = 0; i < sizeof(S); i++)
        if (sig_ieq(w, sys_name(S[i]))) return S[i];
    return 0;
}

/* that system's signal of that name (UBXM_SIG_*), 0 for none */
static uint16_t sig_bit(uint8_t sys, const char *w)
{
    for (unsigned i = 0; i < SIG_N; i++)
        if (SIG_T[i].sys == sys && sig_ieq(w, SIG_T[i].name)) return SIG_T[i].bit;
    return 0;
}

bool gnss_sig_parse(const char *arg, uint16_t *out)
{
    uint16_t m = 0;
    uint8_t  sys = 0;          /* the system the words after it belong to    */
    bool     want = false;     /* a system named and none of its signals yet */
    bool     any = false;
    const char *p = arg;
    for (;;) {
        char w[12];
        unsigned k = 0;
        while (*p == ' ' || *p == ',' || *p == '+') p++;
        if (!*p) break;
        while (*p && *p != ' ' && *p != ',' && *p != '+') {
            if (k < sizeof(w) - 1u) w[k] = *p;
            k++; p++;
        }
        if (k >= sizeof(w)) return false;            /* longer than any name */
        w[k] = '\0';
        any = true;
        char *u = strchr(w, '_');
        if (u) {                                      /* GPS_L2C                */
            *u = '\0';
            const uint8_t s = sig_sys(w);
            const uint16_t b = s ? sig_bit(s, u + 1) : 0u;
            if (!b || want) return false;
            m |= b; sys = 0;
            continue;
        }
        const uint8_t s = sig_sys(w);
        if (s) {                                      /* GPS, and its signals   */
            if (want) return false;
            sys = s; want = true;
            continue;
        }
        if (sig_ieq(w, "L1L2") || sig_ieq(w, "L1L5")) {
            if (want) return false;
            m |= sig_ieq(w, "L1L2") ? UBXM_SIG_L2 : UBXM_SIG_L5; sys = 0;
            continue;
        }
        if (sys) {                                    /* GPS L2C: in its system */
            const uint16_t b = sig_bit(sys, w);
            if (!b) return false;
            m |= b; want = false;
            continue;
        }
        if (sig_ieq(w, "L1")) continue;               /* a band, on its own     */
        if (sig_ieq(w, "L2")) { m |= UBXM_SIG_L2; continue; }
        if (sig_ieq(w, "L5")) { m |= UBXM_SIG_L5; continue; }
        return false;
    }
    if (!any || want) return false;
    *out = m;
    return true;
}

#ifdef GPSDO_UBX_CONFIG

#define GN_POLL_MS     3333u     /* one of three polls: each message every 10 s */
#define GN_FAULT_HOLD  60000u    /* a fault counts until a minute after it was last seen */
#define GN_START_MS    8000u     /* after the task starts: the receiver is configured */
#define GN_WAIT_MS     1500u

static ubxm_parser_t s_p;

/* ---- what the receiver reported ---- */
static ubxm_rf_t s_rf;                  /* MON-RF while it answers, else MON-HW */
static uint32_t  s_rf_ms = 0, s_monrf_ms = 0, s_st_ms = 0;
static bool      s_rf_is_monrf = false;
static uint8_t   s_spoof = 0, s_fix = 0;
/* The three polls, MON-HW / NAV-STATUS / MON-RF: unanswered asks in a row,
 * and whether the last ask is still unanswered. */
enum { PQ_MONHW = 0, PQ_NAVST = 1, PQ_MONRF = 2 };
static uint8_t   s_miss[3]  = { 0, 0, 0 };
static bool      s_asked[3] = { false, false, false };

/* ---- the receiver's own settings: as read now, and as first read ---- */
static bool       s_have_elev = false, s_have_cno = false, s_have_tp5 = false, s_have_sys = false;
static int8_t     s_rx_elev = 0;
static uint8_t    s_rx_cno = 0, s_rx_sys = 0;
/* A Gen9's systems, key by key from CFG-VALGET: which keys it answered for
 * (a key it does not know would make CFG-VALSET refuse the whole frame), and
 * their values. */
static uint8_t    s_sig_known = 0, s_sig_val = 0;
/* Its signals (GSIG, build 75) the same way, a bit for each per-signal key
 * (UBXM_SIG_*): the keys it answered for, their values, and the values as
 * first read - "the receiver's own"; written this boot. */
static uint16_t   s_sg_known = 0, s_sg_val = 0, s_o_sg = 0, s_or_sg = 0;
static bool       s_w_sg = false;
static ubxm_tp5_t s_rx_tp5;
static bool       s_first_read = true;
static bool       s_o_elev = false, s_o_cno = false, s_o_tp5 = false, s_o_sys = false;
static int8_t     s_or_elev = 0;
static uint8_t    s_or_cno = 0, s_or_sys = 0;
static ubxm_tp5_t s_or_tp5;
/* written this boot, so "back to the receiver's own" has something to undo */
static bool       s_w_elev = false, s_w_cno = false, s_w_tp5 = false, s_w_sys = false;

/* ---- poll answers kept for read-modify-write ---- */
static uint8_t  s_tp5_pl[32];
static uint8_t  s_navx5_pl[44];
static uint16_t s_navx5_len = 0;
static uint8_t  s_gnss_pl[60];
static uint16_t s_gnss_len = 0;
static bool     s_tp5_fresh = false, s_navx5_fresh = false, s_gnss_fresh = false, s_valget_fresh = false;

/* ---- the job in hand ---- */
static volatile uint8_t s_jobs = GNSS_READ;    /* boot: read first; see gnss_tick() */
static bool     s_boot_queued = false;
static uint8_t  s_job = 0, s_step = 0;
enum { W_NONE, W_ACK, W_TP5, W_NAVX5, W_GNSS, W_SLEEP };
static uint8_t  s_wait = W_NONE;
static uint32_t s_dead = 0;
static uint8_t  s_wcls = 0, s_wid = 0;
static int8_t   s_ack = 0;                     /* +1 ACK, -1 NAK, 0 nothing yet */
static uint8_t  s_gen = 0;                     /* 0 unknown, 8 legacy, 9 Gen9   */
static uint8_t  s_f[120];                      /* the frame being sent           */
static char     s_line[128];

/* the job's values and its outcome; the masks job reports each of its two
 * settings on its own (+1 taken, -1 refused, 0 not tried yet) */
static bool     s_j_elev = false, s_j_cno = false;
static int8_t   s_v_elev = 0;
static uint8_t  s_v_cno = 0, s_v_sys = 0;
static uint16_t s_v_sg = 0, s_k_sg = 0;        /* the signals, and the keys sent */
static int16_t  s_v_cable = 0;
static int32_t  s_v_user = 0;
static const char *s_via = "";
static int8_t   s_r_elev = 0, s_r_cno = 0;
static const char *s_via_elev = "", *s_via_cno = "";

/* ---- integrity ---- */
static uint8_t  s_run[3]  = { 0, 0, 0 };
static uint32_t s_seen[3] = { 0, 0, 0 };
static volatile uint8_t s_active = 0;
static uint8_t  s_active_prev = 0;

/* The three integrity polls, MON-HW / NAV-STATUS / MON-RF (PQ_*). */
static const uint8_t GN_POLLS[3][2] = { { 0x0A, 0x09 }, { 0x01, 0x03 }, { 0x0A, 0x38 } };

/* ---- MON-VER (0A 04): what the receiver is (build 72) ----
 * 30 characters of software version, 10 of hardware version, then any number
 * of 30-character "extensions", among them MOD= (the model), FWVER= (the
 * firmware) and PROTVER= (the protocol; "PROTVER 14.00" on a u-blox 6). At
 * 250 bytes and more it is longer than the frame parser keeps (UBXM_MAXPL),
 * which follows it to its end and drops it; so it is read here, on its own,
 * as it goes past - those fields only - and taken once its checksum is right.
 * Asked for with the receiver's settings, at boot and after a GR. */
#define MV_SW   30u
#define MV_HW   10u
#define MV_EXT  30u
#define MV_VAL  20u
typedef struct { char sw[MV_SW + 1], hw[MV_HW + 1], mod[MV_VAL + 1], fw[MV_VAL + 1], prot[MV_VAL + 1]; } mv_t;
static mv_t     s_mv;                     /* the last good answer       */
static uint32_t s_mv_ms = 0;              /* when it came; 0 = none yet */
static struct {
    uint8_t  st, cka, ckb;
    uint16_t len, n;
    char     ext[MV_EXT];
    mv_t     v;
} s_mvp;

/* The command line asks from its task, the GPS task finishes jobs on its own:
 * a read-modify-write of the mask on each side, so neither may be cut in two
 * (the CLI writing back a bit the GPS task has just cleared runs a job twice). */
static void jobs_or(uint8_t m)
{
    vTaskSuspendAll();
    s_jobs |= m;
    (void)xTaskResumeAll();
}

void gnss_request_apply(uint8_t what) { jobs_or(what); }

uint8_t gnss_integrity_fault(void) { return (uint8_t)(s_active & g_gi_act); }

/* Every caller runs outside the window before a PPS edge (gnss_tick() checks
 * it first), so there is nothing to wait for here - and this task must not
 * wait: it is the one draining the receiver's UART. */
static void say(const char *s)
{
    OUT_SERIAL.println(s);
}

static void tx(uint16_t n)
{
    if (!n) return;
    Serial1.write(s_f, n);
    Serial1.flush();
}

static void cond(int i, bool on, uint32_t now)
{
    if (on) {
        if (s_run[i] < 255u) s_run[i]++;
        if (s_run[i] >= 2u) s_seen[i] = now ? now : 1u;   /* the second report in a row */
    } else {
        s_run[i] = 0;
    }
}

static void rf_report(const ubxm_rf_t *r, bool monrf, uint32_t now)
{
    /* A ZED-F9T sends both; MON-RF, with every RF block, is the one to judge
     * by while it answers, so MON-HW is not counted twice. A MON-RF over 30 s
     * old is forgotten, so that the wrap of millis() cannot bring it back. */
    if (s_monrf_ms && (uint32_t)(now - s_monrf_ms) >= 30000u) s_monrf_ms = 0;
    if (!monrf && s_monrf_ms) return;
    s_rf = *r; s_rf_ms = now; s_rf_is_monrf = monrf;
    cond(0, r->ant == UBXM_ANT_SHORT || r->ant == UBXM_ANT_OPEN, now);
    cond(1, r->jam == UBXM_JAM_CRIT, now);
}

/* ---- a receiver that restarts by itself (build 72) ----
 * NAV-STATUS's msss is the receiver's own uptime, asked every 10 s with the
 * integrity polls (and by the survey's check, gpsdo_gps.cpp). Between two
 * answers it grows with this board's clock; a restart sets it back, and the
 * receiver then runs on what it keeps in its own storage, without anything
 * this firmware set in its RAM - Time Mode, TIM-TP, the NMEA it quietened.
 * Five seconds either way are the answers' own play. Both differences are
 * taken modulo 2^32, so that the wrap of neither clock reads as a restart. */
#define GN_UPTIME_SLACK_MS 5000u
static uint32_t s_up_msss = 0, s_up_at = 0;
static bool     s_up_have = false, s_up_restart = false;

static void uptime_seen(uint32_t msss, uint32_t now)
{
    if (s_up_have) {
        const uint32_t d_up = msss - s_up_msss, d_t = now - s_up_at;
        if ((uint32_t)(d_up - d_t + GN_UPTIME_SLACK_MS) > 2u * GN_UPTIME_SLACK_MS)
            s_up_restart = true;
    }
    s_up_msss = msss; s_up_at = now; s_up_have = true;
}

void gnss_note_uptime(uint32_t msss) { uptime_seen(msss, millis()); }
void gnss_uptime_forget(void) { s_up_have = false; s_up_restart = false; }
bool gnss_receiver_restarted(void)
{
    const bool r = s_up_restart;
    s_up_restart = false;
    return r;
}

static void got_frame(void)
{
    const uint32_t now = millis();
    const uint8_t c = s_p.cls, i = s_p.id;
    const uint16_t n = s_p.len;
    ubxm_rf_t r;
    uint8_t ac, ai; bool ack;
    if (c == 0x05u && ubxm_dec_ack(c, i, s_p.pl, n, &ac, &ai, &ack)) {
        if (ac == s_wcls && ai == s_wid && s_ack == 0) s_ack = ack ? 1 : -1;
        return;
    }
    if (c == 0x0Au && i == 0x09u && ubxm_dec_monhw(s_p.pl, n, &r)) {
        s_miss[PQ_MONHW] = 0; s_asked[PQ_MONHW] = false;
        rf_report(&r, false, now);
        return;
    }
    if (c == 0x0Au && i == 0x38u && ubxm_dec_monrf(s_p.pl, n, &r)) {
        s_monrf_ms = now ? now : 1u;
        s_miss[PQ_MONRF] = 0; s_asked[PQ_MONRF] = false;
        rf_report(&r, true, now);
        return;
    }
    if (c == 0x01u && i == 0x03u) {
        uint8_t sp, fx; bool ok; uint32_t ms;
        if (ubxm_dec_navstatus(s_p.pl, n, &sp, &fx, &ok)) {
            s_miss[PQ_NAVST] = 0; s_asked[PQ_NAVST] = false;
            s_spoof = sp; s_fix = fx; s_st_ms = now;
            cond(2, sp >= UBXM_SPOOF_YES, now);
        }
        if (ubxm_dec_msss(s_p.pl, n, &ms)) uptime_seen(ms, now);
        return;
    }
    if (c != 0x06u) return;
    if (i == 0x24u) {                                     /* CFG-NAV5 */
        int8_t e;
        if (ubxm_dec_nav5_elev(s_p.pl, n, &e)) {
            s_rx_elev = e; s_have_elev = true;
            if (s_first_read && !s_o_elev) { s_or_elev = e; s_o_elev = true; }
        }
    } else if (i == 0x23u) {                              /* CFG-NAVX5 */
        uint8_t m;
        if (ubxm_dec_navx5_mincno(s_p.pl, n, &m)) {
            memcpy(s_navx5_pl, s_p.pl, n); s_navx5_len = n; s_navx5_fresh = true;
            s_rx_cno = m; s_have_cno = true;
            if (s_first_read && !s_o_cno) { s_or_cno = m; s_o_cno = true; }
        }
    } else if (i == 0x31u) {                              /* CFG-TP5 */
        ubxm_tp5_t t;
        if (s_p.pl[0] == 0u && ubxm_dec_tp5(s_p.pl, n, &t)) {
            memcpy(s_tp5_pl, s_p.pl, 32); s_tp5_fresh = true;
            s_rx_tp5 = t; s_have_tp5 = true;
            if (s_first_read && !s_o_tp5) { s_or_tp5 = t; s_o_tp5 = true; }
        }
    } else if (i == 0x3Eu) {                              /* CFG-GNSS */
        uint8_t m;
        if (n <= sizeof(s_gnss_pl) && ubxm_dec_gnss(s_p.pl, n, &m)) {
            memcpy(s_gnss_pl, s_p.pl, n); s_gnss_len = n; s_gnss_fresh = true;
            s_rx_sys = m; s_have_sys = true;
            if (s_first_read && !s_o_sys) { s_or_sys = m; s_o_sys = true; }
        }
    } else if (i == 0x8Bu) {                              /* CFG-VALGET: a Gen9 */
        int32_t v;
        s_gen = 9; s_valget_fresh = true;
        if (ubxm_dec_valget(s_p.pl, n, UBXM_K_MINELEV, &v)) {
            s_rx_elev = (int8_t)v; s_have_elev = true;
            if (s_first_read && !s_o_elev) { s_or_elev = (int8_t)v; s_o_elev = true; }
        }
        if (ubxm_dec_valget(s_p.pl, n, UBXM_K_MINCNO, &v)) {
            s_rx_cno = (uint8_t)v; s_have_cno = true;
            if (s_first_read && !s_o_cno) { s_or_cno = (uint8_t)v; s_o_cno = true; }
        }
        bool tc = ubxm_dec_valget(s_p.pl, n, UBXM_K_CABLEDELAY, &v);
        if (tc) s_rx_tp5.cable_ns = (int16_t)v;
        bool tu = ubxm_dec_valget(s_p.pl, n, UBXM_K_USERDELAY, &v);
        if (tu) s_rx_tp5.user_ns = v;
        if (tc && tu) {
            s_rx_tp5.rfgroup_ns = 0; s_have_tp5 = true;
            if (s_first_read && !s_o_tp5) { s_or_tp5 = s_rx_tp5; s_o_tp5 = true; }
        }
        /* The systems come key by key and in two answers (SBAS asked on its
         * own: a receiver that does not know a key refuses the whole request),
         * so they are gathered, and the first read's view is the latest one
         * seen while it lasts. */
        static const struct { uint32_t k; uint8_t bit; } K[] = {
            { UBXM_K_GPS_ENA, UBXM_SYS_GPS }, { UBXM_K_SBAS_ENA, UBXM_SYS_SBAS },
            { UBXM_K_GAL_ENA, UBXM_SYS_GAL }, { UBXM_K_BDS_ENA, UBXM_SYS_BDS },
            { UBXM_K_QZSS_ENA, UBXM_SYS_QZSS }, { UBXM_K_GLO_ENA, UBXM_SYS_GLO } };
        bool any = false;
        for (unsigned j = 0; j < sizeof(K) / sizeof(K[0]); j++) {
            if (!ubxm_dec_valget(s_p.pl, n, K[j].k, &v)) continue;
            any = true;
            s_sig_known |= K[j].bit;
            if (v) s_sig_val |= K[j].bit; else s_sig_val &= (uint8_t)~K[j].bit;
        }
        if (any && (s_sig_known & UBXM_SYS_GPS)) {
            s_rx_sys = (uint8_t)(s_sig_val & s_sig_known); s_have_sys = true;
            if (s_first_read) { s_or_sys = s_rx_sys; s_o_sys = true; }
        }
        /* The signals (build 75), gathered the same way from the answers to
         * their own requests. */
        for (unsigned j = 0; j < SIG_N; j++) {
            if (!ubxm_dec_valget(s_p.pl, n, SIG_T[j].key, &v)) continue;
            const uint16_t b = SIG_T[j].bit;
            s_sg_known |= b;
            if (v) s_sg_val |= b; else s_sg_val &= (uint16_t)~b;
            if (s_first_read && !(s_o_sg & b)) {
                s_o_sg |= b;
                if (v) s_or_sg |= b; else s_or_sg &= (uint16_t)~b;
            }
        }
    }
}

static void mv_ck(uint8_t b) { s_mvp.cka += b; s_mvp.ckb += s_mvp.cka; }

/* An extension "KEY=value" - or "KEY value", as a u-blox 6 writes it: the
 * value, in printable characters, when the key is the one asked for. */
static bool mv_take(const char *ext, const char *key, char *out)
{
    const size_t k = strlen(key);
    if (strncmp(ext, key, k) != 0 || (ext[k] != '=' && ext[k] != ' ')) return false;
    size_t j = 0;
    for (size_t i = k + 1; i < MV_EXT && ext[i] && j < MV_VAL; i++) out[j++] = ext[i];
    out[j] = '\0';
    return true;
}

static void mv_feed(uint8_t b)
{
    switch (s_mvp.st) {
    case 0: if (b == 0xB5u) s_mvp.st = 1; return;
    case 1: s_mvp.st = (b == 0x62u) ? 2 : (b == 0xB5u) ? 1 : 0; return;
    case 2:
        if (b != 0x0Au) { s_mvp.st = (b == 0xB5u) ? 1 : 0; return; }
        s_mvp.cka = 0; s_mvp.ckb = 0; mv_ck(b); s_mvp.st = 3; return;
    case 3:
        if (b != 0x04u) { s_mvp.st = (b == 0xB5u) ? 1 : 0; return; }
        mv_ck(b); s_mvp.st = 4; return;
    case 4: mv_ck(b); s_mvp.len = b; s_mvp.st = 5; return;
    case 5:
        mv_ck(b); s_mvp.len = (uint16_t)(s_mvp.len | ((uint16_t)b << 8));
        /* 40 bytes and whole extensions, twenty at most: nothing else is one */
        if (s_mvp.len < MV_SW + MV_HW || s_mvp.len > MV_SW + MV_HW + 20u * MV_EXT ||
            (s_mvp.len - MV_SW - MV_HW) % MV_EXT) { s_mvp.st = 0; return; }
        memset(&s_mvp.v, 0, sizeof(s_mvp.v));
        s_mvp.n = 0; s_mvp.st = 6; return;
    case 6: {
        mv_ck(b);
        const uint16_t n = s_mvp.n++;
        /* the fields are padded with NULs; anything unprintable is a '?' */
        const char c = (b >= 0x20u && b < 0x7Fu) ? (char)b : (b ? '?' : '\0');
        if (n < MV_SW)              s_mvp.v.sw[n] = c;
        else if (n < MV_SW + MV_HW) s_mvp.v.hw[n - MV_SW] = c;
        else {
            const uint16_t k = (uint16_t)((n - MV_SW - MV_HW) % MV_EXT);
            s_mvp.ext[k] = c;
            if (k == MV_EXT - 1u && !mv_take(s_mvp.ext, "MOD", s_mvp.v.mod) &&
                !mv_take(s_mvp.ext, "FWVER", s_mvp.v.fw))
                (void)mv_take(s_mvp.ext, "PROTVER", s_mvp.v.prot);
        }
        if (s_mvp.n >= s_mvp.len) s_mvp.st = 7;
        return; }
    case 7: s_mvp.st = (b == s_mvp.cka) ? 8 : 0; return;
    case 8:
        if (b == s_mvp.ckb) {
            /* Before the scheduler too (build 72): the survey's check asks
             * MON-VER at boot. No task to keep out then - and a FreeRTOS
             * critical section entered before the scheduler leaves the
             * interrupts masked until it starts, the UART's with them. */
            const bool sched = xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED;
            /* The generation, while no answer has given it (build 73).
             * Before, only an ACK to a legacy write or a CFG-VALGET answer
             * did, so a receiver nothing was written to stayed "not known
             * yet" for good, under the MON-VER lines that name it. A u-blox
             * 5 to M8 takes the legacy messages, an F9 or M10 CFG-VALSET;
             * a 6 or 7 with a hardware version not in the table says only
             * PROTVER 14, which both write, and stays 0. An answer keeps
             * the last word: the jobs and CFG-VALGET set s_gen outright. */
            const uint8_t g = ubxm_monver_gen(s_mvp.v.hw, s_mvp.v.prot);
            if (sched) vTaskSuspendAll();
            s_mv = s_mvp.v;
            s_mv_ms = millis() ? millis() : 1u;
            if (!s_gen && g) s_gen = (g >= 9u) ? 9u : 8u;
            if (sched) (void)xTaskResumeAll();
        }
        s_mvp.st = 0; return;
    default: s_mvp.st = 0; return;
    }
}

void gnss_feed(uint8_t b)
{
    if (ubxm_feed(&s_p, b)) got_frame();
    mv_feed(b);
}

/* ---- what the receiver is (build 72) ----
 * MON-VER, for the survey-in (gpsdo_gps.cpp): whether the receiver is a
 * timing one, and which generation's Time Mode message it takes. Read in
 * the GPS task, which writes s_mv, and at boot before the scheduler. */
bool gnss_identity(gnss_id_t *o)
{
    if (!s_mv_ms) return false;
    o->gen  = ubxm_monver_gen(s_mv.hw, s_mv.prot);
    o->kind = ubxm_monver_kind(o->gen, s_mv.fw);
    memcpy(o->mod, s_mv.mod, sizeof(o->mod));
    memcpy(o->fw, s_mv.fw, sizeof(o->fw));
    memcpy(o->sw, s_mv.sw, sizeof(o->sw));
    return true;
}

/* ---- one step at a time --------------------------------------------- */
static void expect(uint8_t w, uint8_t cls, uint8_t id, uint32_t ms)
{
    s_wait = w; s_wcls = cls; s_wid = id; s_ack = 0;
    s_dead = millis() + ms;
}
/* 0 still waiting, 1 done (ACK, or the answer polled for), -1 NAK, -2 timeout */
static int waited(void)
{
    if (s_ack < 0) return -1;
    switch (s_wait) {
        case W_ACK:   if (s_ack > 0)      return 1; break;
        case W_TP5:   if (s_tp5_fresh)    return 1; break;
        case W_NAVX5: if (s_navx5_fresh)  return 1; break;
        case W_GNSS:  if (s_gnss_fresh)   return 1; break;
        default: break;
    }
    if ((int32_t)(millis() - s_dead) >= 0) return (s_wait == W_SLEEP) ? 1 : -2;
    return 0;
}

static void job_done(void)
{
    vTaskSuspendAll();
    s_jobs &= (uint8_t)~s_job;
    (void)xTaskResumeAll();
    s_job = 0; s_step = 0; s_wait = W_NONE;
}

static void sleep_ms(uint32_t ms) { expect(W_SLEEP, 0, 0, ms); }

/* A CFG poll is CFG-class input, so the receiver ACKs it too, a few ms after
 * its answer. Sent straight after the answer, a write would take that ACK for
 * its own: wait for it first (or 0.4 s, for a receiver that does not send one). */
static void drain_poll_ack(uint8_t cls, uint8_t id) { expect(W_ACK, cls, id, 400u); }

static void job_read(void)
{
    /* Three CFG-VALGETs, not one: a Gen9 refuses a request with a key it does
     * not know, and the systems' keys are the likeliest to differ (SBAS on
     * its own). Legacy receivers refuse all three, as they did the one.
     * The signals' keys (build 75) only on a Gen9, a band at a time: an L1/L2
     * F9 has no L5 key and an L1/L5 one no L2 key, and SBAS and QZSS L1S on
     * their own again. */
    static const uint16_t SIG_ASK[5] = { (uint16_t)(UBXM_SIG_L1 & ~UBXM_SIG_SBAS_L1CA),
        UBXM_SIG_SBAS_L1CA, UBXM_SIG_L2, UBXM_SIG_L5, UBXM_SIG_QZSS_L1S };
    uint32_t keys[6];
    if (s_step > 0 && waited() == 0) return;
    switch (s_step) {
        case 0: tx(ubxm_build_poll(s_f, sizeof(s_f), 0x06, 0x24)); sleep_ms(300); break;
        case 1: tx(ubxm_build_poll(s_f, sizeof(s_f), 0x06, 0x23)); sleep_ms(300); break;
        case 2: tx(ubxm_build_tp5_poll(s_f, sizeof(s_f)));         sleep_ms(300); break;
        case 3: tx(ubxm_build_poll(s_f, sizeof(s_f), 0x06, 0x3E)); sleep_ms(300); break;
        case 4:
            keys[0] = UBXM_K_MINELEV; keys[1] = UBXM_K_MINCNO;
            keys[2] = UBXM_K_CABLEDELAY; keys[3] = UBXM_K_USERDELAY;
            tx(ubxm_build_valget(s_f, sizeof(s_f), keys, 4)); sleep_ms(400); break;
        case 5:
            keys[0] = UBXM_K_GPS_ENA; keys[1] = UBXM_K_GAL_ENA; keys[2] = UBXM_K_BDS_ENA;
            keys[3] = UBXM_K_QZSS_ENA; keys[4] = UBXM_K_GLO_ENA;
            tx(ubxm_build_valget(s_f, sizeof(s_f), keys, 5)); sleep_ms(400); break;
        case 6:
            keys[0] = UBXM_K_SBAS_ENA;
            tx(ubxm_build_valget(s_f, sizeof(s_f), keys, 1)); sleep_ms(400); break;
        case 7:                                   /* MON-VER: what it is (build 72) */
            tx(ubxm_build_poll(s_f, sizeof(s_f), 0x0A, 0x04)); sleep_ms(400); break;
        case 8: case 9: case 10: case 11: case 12: {
            if (s_gen != 9u) { s_step = 13; return; }
            uint8_t k = 0;
            for (unsigned j = 0; j < SIG_N; j++)
                if (SIG_ASK[s_step - 8u] & SIG_T[j].bit) keys[k++] = SIG_T[j].key;
            tx(ubxm_build_valget(s_f, sizeof(s_f), keys, k)); sleep_ms(400); break; }
        default:
            s_first_read = false;                 /* what was seen now is "the receiver's own" */
            job_done();
            return;
    }
    s_step++;
}

/* One line for each of the two settings, each with its own outcome: on a
 * legacy receiver they are two messages, and one can be taken while the other
 * is refused. */
static void masks_result(void)
{
    if (s_j_elev) {
        const bool ok = s_r_elev > 0;
        snprintf(s_line, sizeof(s_line), "GNSS: elevation mask %d deg - %s%s%s", (int)s_v_elev,
                 ok ? "set (" : "the receiver did not take it", ok ? s_via_elev : "", ok ? ")" : "");
        say(s_line);
        if (ok) { s_w_elev = true; s_rx_elev = s_v_elev; s_have_elev = true; }
    }
    if (s_j_cno) {
        const bool ok = s_r_cno > 0;
        snprintf(s_line, sizeof(s_line), "GNSS: C/N0 floor %u dBHz - %s%s%s", (unsigned)s_v_cno,
                 ok ? "set (" : "the receiver did not take it", ok ? s_via_cno : "", ok ? ")" : "");
        say(s_line);
        if (ok) { s_w_cno = true; s_rx_cno = s_v_cno; s_have_cno = true; }
    }
}

static void job_masks(void)
{
    int r = 0;
    if (s_step == 1 || s_step == 4 || s_step == 5 || s_step == 6 || s_step == 21) {
        if ((r = waited()) == 0) return;
    }
    switch (s_step) {
    case 0:
        s_j_elev = g_gnss_elev_set || (s_w_elev && s_o_elev);
        s_v_elev = g_gnss_elev_set ? g_gnss_elev : s_or_elev;
        s_j_cno  = (g_gnss_mincno != 0u) || (s_w_cno && s_o_cno);
        s_v_cno  = g_gnss_mincno ? g_gnss_mincno : s_or_cno;
        s_r_elev = 0; s_r_cno = 0;
        if (!s_j_elev && !s_j_cno) { job_done(); return; }
        if (s_gen == 9u) { s_step = 20; return; }
        if (!s_j_elev) { s_step = 3; return; }
        tx(ubxm_build_nav5_elev(s_f, sizeof(s_f), s_v_elev));
        expect(W_ACK, 0x06, 0x24, GN_WAIT_MS);
        s_step = 1;
        return;
    case 1:
        if (r == 1) {
            s_gen = 8; s_r_elev = 1; s_via_elev = "CFG-NAV5";
        } else if (s_gen == 8u) {
            s_r_elev = -1;                            /* a legacy receiver that refused it */
        } else {
            s_step = 20;                              /* not a legacy receiver: Gen9 */
            return;
        }
        s_step = 3;
        return;
    case 3:
        if (!s_j_cno) { masks_result(); job_done(); return; }
        s_navx5_fresh = false;
        tx(ubxm_build_poll(s_f, sizeof(s_f), 0x06, 0x23));
        expect(W_NAVX5, 0x06, 0x23, GN_WAIT_MS);
        s_step = 4;
        return;
    case 4:
        if (r != 1) {
            if (s_gen == 8u) { s_r_cno = -1; masks_result(); job_done(); }
            else s_step = 20;
            return;
        }
        drain_poll_ack(0x06, 0x23);
        s_step = 6;
        return;
    case 6:
        tx(ubxm_build_navx5_mincno(s_f, sizeof(s_f), s_navx5_pl, s_navx5_len, s_v_cno));
        expect(W_ACK, 0x06, 0x23, GN_WAIT_MS);
        s_step = 5;
        return;
    case 5:
        if (r == 1) { s_gen = 8; s_r_cno = 1; s_via_cno = "CFG-NAVX5"; }
        else s_r_cno = -1;
        masks_result();
        job_done();
        return;
    case 20: {
        /* what the legacy messages have not already done */
        ubxm_kv_t kv[2]; uint8_t k = 0;
        if (s_j_elev && s_r_elev == 0) { kv[k].key = UBXM_K_MINELEV; kv[k].val = s_v_elev; k++; }
        if (s_j_cno  && s_r_cno  == 0) { kv[k].key = UBXM_K_MINCNO;  kv[k].val = s_v_cno;  k++; }
        if (k == 0u) { masks_result(); job_done(); return; }
        tx(ubxm_build_valset(s_f, sizeof(s_f), kv, k));
        expect(W_ACK, 0x06, 0x8A, GN_WAIT_MS);
        s_step = 21;
        return; }
    case 21: {
        const int8_t v = (r == 1) ? 1 : -1;
        if (r == 1) s_gen = 9;
        if (s_j_elev && s_r_elev == 0) { s_r_elev = v; s_via_elev = "CFG-VALSET"; }
        if (s_j_cno  && s_r_cno  == 0) { s_r_cno  = v; s_via_cno  = "CFG-VALSET"; }
        masks_result();
        job_done();
        return; }
    default:
        job_done();
        return;
    }
}

static void delays_result(bool ok)
{
    snprintf(s_line, sizeof(s_line), "GNSS: antenna cable delay %d ns, user delay %ld ns - %s%s%s",
             (int)s_v_cable, (long)s_v_user, ok ? "set (" : "the receiver did not take it",
             ok ? s_via : "", ok ? ")" : "");
    say(s_line);
    if (ok) { s_w_tp5 = true; s_rx_tp5.cable_ns = s_v_cable; s_rx_tp5.user_ns = s_v_user; s_have_tp5 = true; }
}

static void job_delays(void)
{
    int r = 0;
    if (s_step != 0 && s_step != 20 && (r = waited()) == 0) return;
    switch (s_step) {
    case 0:
        if (!g_tp_set && !(s_w_tp5 && s_o_tp5)) { job_done(); return; }
        s_v_cable = g_tp_set ? g_tp_cable_ns : s_or_tp5.cable_ns;
        s_v_user  = g_tp_set ? g_tp_user_ns  : s_or_tp5.user_ns;
        if (s_gen == 9u) { s_step = 20; return; }
        s_tp5_fresh = false;
        tx(ubxm_build_tp5_poll(s_f, sizeof(s_f)));
        expect(W_TP5, 0x06, 0x31, GN_WAIT_MS);
        s_step = 1;
        return;
    case 1:
        if (r != 1) { s_step = 20; return; }
        drain_poll_ack(0x06, 0x31);
        s_step = 3;
        return;
    case 3:
        tx(ubxm_build_tp5(s_f, sizeof(s_f), s_tp5_pl, 32, s_v_cable, s_v_user));
        expect(W_ACK, 0x06, 0x31, GN_WAIT_MS);
        s_step = 2;
        return;
    case 2:
        if (r != 1) { s_step = 20; return; }
        s_gen = 8; s_via = "CFG-TP5";
        delays_result(true);
        job_done();
        return;
    case 20: {
        ubxm_kv_t kv[2] = { { UBXM_K_CABLEDELAY, s_v_cable }, { UBXM_K_USERDELAY, s_v_user } };
        tx(ubxm_build_valset(s_f, sizeof(s_f), kv, 2));
        expect(W_ACK, 0x06, 0x8A, GN_WAIT_MS);
        s_step = 21;
        return; }
    case 21:
        if (r == 1) s_gen = 9;
        s_via = "CFG-VALSET";
        delays_result(r == 1);
        job_done();
        return;
    default:
        job_done();
        return;
    }
}

/* The receiver already runs exactly these systems: nothing is sent. Sending
 * them again could restart its tracking for nothing - at every boot, for a
 * receiver that kept its power through the board's restart. */
static bool sys_same(uint8_t mask)
{
    if (!s_have_sys || ((s_rx_sys ^ s_v_sys) & mask)) return false;
    char b[40];
    snprintf(s_line, sizeof(s_line), "GNSS: systems %s - already what the receiver runs",
             gnss_sys_text(s_v_sys, b));
    say(s_line);
    return true;
}

static void sys_result(bool ok)
{
    char b[40];
    snprintf(s_line, sizeof(s_line), "GNSS: systems %s - %s%s%s", gnss_sys_text(s_v_sys, b),
             ok ? "set (" : "the receiver did not take it", ok ? s_via : "", ok ? ")" : "");
    say(s_line);
    if (ok) {
        s_w_sys = true; s_rx_sys = s_v_sys; s_have_sys = true;
        say("GNSS: the receiver may restart its tracking for this; a survey-in may start again");
        gnss_uptime_forget();              /* that restart is not one to set it up again for */
    }
}

static void job_sys(void)
{
    int r = 0;
    if (s_step != 0 && s_step != 20 && (r = waited()) == 0) return;
    switch (s_step) {
    case 0:
        if (!g_gnss_sys && !(s_w_sys && s_o_sys)) { job_done(); return; }
        s_v_sys = (uint8_t)((g_gnss_sys ? g_gnss_sys : s_or_sys) | UBXM_SYS_GPS);
        if (s_gen == 9u) { s_step = 20; return; }
        s_gnss_fresh = false;
        tx(ubxm_build_poll(s_f, sizeof(s_f), 0x06, 0x3E));
        expect(W_GNSS, 0x06, 0x3E, GN_WAIT_MS);
        s_step = 1;
        return;
    case 1:
        if (r != 1) {
            /* A u-blox 6 has no CFG-GNSS (GPS only); a Gen9 does not answer it. */
            if (s_gen == 8u) { s_via = ""; sys_result(false); job_done(); }
            else s_step = 20;
            return;
        }
        drain_poll_ack(0x06, 0x3E);
        s_step = 3;
        return;
    case 3: {
        /* Only a system the receiver has a block for can be switched on, and
         * the line below says what was written, not what was asked for. */
        uint8_t present = 0;
        for (uint16_t o = 4; o + 8u <= s_gnss_len; o += 8)
            if (s_gnss_pl[o] < 8u) present |= (uint8_t)(1u << s_gnss_pl[o]);
        s_v_sys &= present;
        if (sys_same(GNSS_SYS_VALID)) { s_gen = 8; job_done(); return; }
        tx(ubxm_build_gnss(s_f, sizeof(s_f), s_gnss_pl, s_gnss_len, s_v_sys));
        expect(W_ACK, 0x06, 0x3E, GN_WAIT_MS);
        s_step = 2;
        return; }
    case 2:
        if (r == 1) s_gen = 8;
        s_via = "CFG-GNSS";
        sys_result(r == 1);
        job_done();
        return;
    case 20: {
        /* Only the keys the receiver answered for at boot: one it does not
         * know would have the whole frame refused. Not read (no answer at
         * all), the five systems every Gen9 has. A system without its key
         * cannot be switched on, and the line below says what was set. */
        static const struct { uint32_t k; uint8_t bit; } K[] = {
            { UBXM_K_GPS_ENA, UBXM_SYS_GPS }, { UBXM_K_GAL_ENA, UBXM_SYS_GAL },
            { UBXM_K_BDS_ENA, UBXM_SYS_BDS }, { UBXM_K_QZSS_ENA, UBXM_SYS_QZSS },
            { UBXM_K_GLO_ENA, UBXM_SYS_GLO }, { UBXM_K_SBAS_ENA, UBXM_SYS_SBAS } };
        const uint8_t keys = s_sig_known ? s_sig_known
                           : (uint8_t)(UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_BDS | UBXM_SYS_QZSS | UBXM_SYS_GLO);
        s_v_sys = (uint8_t)((s_v_sys & keys) | UBXM_SYS_GPS);
        if (s_sig_known && sys_same(keys)) { job_done(); return; }
        ubxm_kv_t kv[6]; uint8_t k = 0;
        for (unsigned j = 0; j < sizeof(K) / sizeof(K[0]); j++) {
            if (!(keys & K[j].bit)) continue;
            kv[k].key = K[j].k; kv[k].val = (s_v_sys & K[j].bit) ? 1 : 0; k++;
        }
        tx(ubxm_build_valset(s_f, sizeof(s_f), kv, k));
        expect(W_ACK, 0x06, 0x8A, GN_WAIT_MS);
        s_step = 21;
        return; }
    case 21:
        if (r == 1) s_gen = 9;
        s_via = "CFG-VALSET";
        sys_result(r == 1);
        job_done();
        return;
    default:
        job_done();
        return;
    }
}

/* ---- the signals (GSIG, build 75) ---- */

/* head, then text, on lines of at most 79 characters: a text too long for
 * one is broken after one of its commas, and the lines after the first start
 * under its first character. The signals of six systems do not fit one. Each
 * line is made in l (128 bytes): the GPS task's own buffer, kept off its
 * stack, or the command line's. */
static char s_sgt[GNSS_SIG_TEXT], s_pl[128];     /* the GPS task's */
static void put_list(void (*put)(const char *), const char *head, const char *text, char *l)
{
    const size_t h = strlen(head);
    const size_t room = (h < 60u) ? 79u - h : 20u;
    const char *p = text;
    bool first = true;
    do {
        size_t n = strlen(p);
        if (n > room) {
            size_t cut = 0;
            for (size_t i = 0; i < room; i++)
                if (p[i] == ',' && p[i + 1] == ' ') cut = i + 1;     /* the comma stays */
            if (cut) n = cut;
        }
        snprintf(l, 128, "%-*s%.*s", (int)h, first ? head : "", (int)n, p);
        put(l);
        first = false;
        p += n;
        while (*p == ' ') p++;
    } while (*p);
}

static void sig_result(bool ok)
{
    snprintf(s_line, sizeof(s_line), "%s - %s", gnss_sig_text((uint16_t)(s_v_sg & s_k_sg), s_sgt),
             ok ? "set (CFG-VALSET)" : "the receiver did not take it");
    put_list(say, "GNSS: signals ", s_line, s_pl);
    if (ok) {
        s_w_sg = true;
        s_sg_val = (uint16_t)((s_sg_val & ~s_k_sg) | (s_v_sg & s_k_sg));
        say("GNSS: the receiver restarts its tracking for this; a survey-in may start again");
        gnss_uptime_forget();              /* that restart is not one to set it up again for */
    }
}

/* Only the keys the receiver answered for at the read: one it does not know
 * would have the whole frame refused, and a signal it has no key for it
 * cannot track. Each system's L1 signal goes on with the others, so a band
 * is never asked for without the one it is tracked beside. Any change to
 * these keys resets the receiver's GNSS subsystem (u-blox), so nothing is
 * sent when nothing differs; a u-blox 6, 7 or 8 has none of them. */
static void job_sig(void)
{
    int r = 0;
    if (s_step != 0 && (r = waited()) == 0) return;
    switch (s_step) {
    case 0: {
        if (!g_gnss_sig && !(s_w_sg && s_o_sg)) { job_done(); return; }
        if (s_gen != 9u || !s_sg_known) {
            if (g_gnss_sig)
                say(s_gen == 9u ? "GNSS: signals (GSIG) - no answer for any of their keys: nothing sent"
                                : "GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent");
            job_done();
            return;
        }
        s_v_sg = g_gnss_sig ? (uint16_t)(g_gnss_sig | UBXM_SIG_L1) : s_or_sg;
        /* SBAS L1C/A and QZSS L1S only when named (build 76): left as the
         * receiver has them otherwise - not switched on, nor off. */
        s_k_sg = g_gnss_sig ? (uint16_t)(s_sg_known & ~(UBXM_SIG_AUG & ~g_gnss_sig))
                            : (uint16_t)(s_sg_known & s_o_sg);
        if (!((s_sg_val ^ s_v_sg) & s_k_sg)) {
            snprintf(s_line, sizeof(s_line), "%s - already what the receiver runs",
                     gnss_sig_text((uint16_t)(s_v_sg & s_k_sg), s_sgt));
            put_list(say, "GNSS: signals ", s_line, s_pl);
            job_done();
            return;
        }
        ubxm_kv_t kv[SIG_N]; uint8_t k = 0;
        for (unsigned j = 0; j < SIG_N; j++) {
            if (!(s_k_sg & SIG_T[j].bit)) continue;
            kv[k].key = SIG_T[j].key; kv[k].val = (s_v_sg & SIG_T[j].bit) ? 1 : 0; k++;
        }
        tx(ubxm_build_valset(s_f, sizeof(s_f), kv, k));
        expect(W_ACK, 0x06, 0x8A, GN_WAIT_MS);
        s_step = 1;
        return; }
    case 1:
        sig_result(r == 1);
        job_done();
        return;
    default:
        job_done();
        return;
    }
}

/* ---- the integrity verdict, and its transitions ----
 * The verdict every pass; the line that announces a change only outside the
 * window before a PPS edge, so it is said on the first pass after it. A fault
 * a minute old is forgotten, not merely expired: kept, the wrap of millis()
 * would bring it back 49.7 days later. */
static void faults_update(uint32_t now, bool can_say)
{
    uint8_t a = 0;
    for (int i = 0; i < 3; i++) {
        if (!s_seen[i]) continue;
        if ((uint32_t)(now - s_seen[i]) < GN_FAULT_HOLD) a |= (uint8_t)(1u << i);
        else s_seen[i] = 0;
    }
    s_active = a;
    if (!can_say) return;
    const uint8_t up = (uint8_t)(a & ~s_active_prev), down = (uint8_t)(~a & s_active_prev);
    s_active_prev = a;
    static const char *const WHAT[3] = { "antenna fault (open or short)", "jamming: critical",
                                         "spoofing indicated by the receiver" };
    for (int i = 0; i < 3; i++) {
        const uint8_t bit = (uint8_t)(1u << i);
        if (up & bit) {
            snprintf(s_line, sizeof(s_line), "GNSS integrity: %s - %s", WHAT[i],
                     (g_gi_act & bit) ? "starts a holdover (GI)" : "reported only (GI to act on it)");
            say(s_line);
        } else if (down & bit) {
            snprintf(s_line, sizeof(s_line), "GNSS integrity: %s - gone for a minute", WHAT[i]);
            say(s_line);
        }
    }
}

void gnss_tick(void)
{
    const uint32_t now = millis();
    bool quiet = false;
#ifdef GPSDO_LTIC
    quiet = ltic_quiet_now();
#endif
    faults_update(now, !quiet);
    if (!g_ubx_ok) return;                   /* a receiver that takes no UBX: nothing */
    if (now < GN_START_MS) return;
#ifdef GPSDO_GPS_TIMING
    if (g_svin_pending) return;              /* ubx_poll_svin() owns the UART reads */
#endif
    if (quiet) return;
    if (!s_boot_queued) {
        /* The receiver's own settings first, then whatever the operator set. */
        s_boot_queued = true;
        uint8_t j = 0;
        if (g_gnss_elev_set || g_gnss_mincno) j |= GNSS_APPLY_MASKS;
        if (g_tp_set)                         j |= GNSS_APPLY_DELAYS;
        if (g_gnss_sys)                       j |= GNSS_APPLY_SYS;
        if (g_gnss_sig)                       j |= GNSS_APPLY_SIG;
        jobs_or(j);
    }

    if (s_job == 0 && s_jobs) {
        const uint8_t jb = s_jobs;
        s_job = (jb & GNSS_READ) ? GNSS_READ : (jb & GNSS_APPLY_MASKS) ? GNSS_APPLY_MASKS
              : (jb & GNSS_APPLY_DELAYS) ? GNSS_APPLY_DELAYS
              : (jb & GNSS_APPLY_SYS) ? GNSS_APPLY_SYS : GNSS_APPLY_SIG;
        s_step = 0;
    }
    if (s_job) {
        switch (s_job) {
            case GNSS_READ:         job_read();   break;
            case GNSS_APPLY_MASKS:  job_masks();  break;
            case GNSS_APPLY_DELAYS: job_delays(); break;
            case GNSS_APPLY_SYS:    job_sys();    break;
            default:                job_sig();    break;
        }
        return;                               /* no polls while a job talks to it */
    }

    /* ---- the integrity polls: MON-HW, NAV-STATUS, MON-RF, round robin ----
     * Each is asked once in 10 s. One the receiver has left unanswered three
     * times in a row is asked once in fifteen minutes instead: only a ZED-F9T
     * answers MON-RF, and a receiver that answers neither of the others is
     * not one to keep sending frames to. */
    static uint32_t next_poll = 0;
    static uint32_t k = 0;                    /* one count per poll: ~400 years to wrap */
    if ((int32_t)(now - next_poll) < 0) return;
    next_poll = now + GN_POLL_MS;
    const uint8_t  slot = (uint8_t)(k % 3u);
    const uint32_t cycle = k / 3u;            /* one per 10 s: 90 of them in 15 minutes */
    k++;
    if (s_asked[slot] && s_miss[slot] < 255u) s_miss[slot]++;
    if (s_miss[slot] >= 3u && (cycle % 90u) != 0u) return;
    tx(ubxm_build_poll(s_f, sizeof(s_f), GN_POLLS[slot][0], GN_POLLS[slot][1]));
    s_asked[slot] = true;
}

/* ---- GR: the receiver reset and set up again (build 72) ----
 * gpsdo_gps.cpp runs the restart in the GPS task, and calls these from it.
 *
 * A reset takes the receiver back to the configuration it keeps in its own
 * storage, the one it had at power-on: what it is running cannot be known
 * until it is read again, and nothing the firmware wrote to it is there any
 * more. So the job in hand is dropped, every answer it gave is forgotten,
 * and the read and the operator's settings are queued as at boot. What it
 * said at the first boot stays "the receiver's own": a reset loads the same. */
void gnss_restart_begin(void)
{
    vTaskSuspendAll();
    s_jobs = GNSS_READ;
    (void)xTaskResumeAll();
    s_boot_queued = false;                 /* then GE GC CD GNSS GSIG, by gnss_tick() */
    s_job = 0; s_step = 0; s_wait = W_NONE; s_ack = 0;
    ubxm_reset(&s_p);
    s_mvp.st = 0;
    vTaskSuspendAll();
    s_mv_ms = 0;
    s_rf_ms = 0; s_monrf_ms = 0; s_st_ms = 0;
    s_have_elev = false; s_have_cno = false; s_have_tp5 = false; s_have_sys = false;
    (void)xTaskResumeAll();
    s_sig_known = 0; s_sig_val = 0;
    s_sg_known = 0; s_sg_val = 0;
    s_tp5_fresh = false; s_navx5_fresh = false; s_gnss_fresh = false; s_valget_fresh = false;
    s_w_elev = false; s_w_cno = false; s_w_tp5 = false; s_w_sys = false; s_w_sg = false;
    for (int i = 0; i < 3; i++) { s_miss[i] = 0; s_asked[i] = false; }
    gnss_uptime_forget();                  /* the reset is this firmware's own */
}

bool gnss_busy(void) { return s_job != 0u || s_jobs != 0u; }

/* The three integrity polls back to back: after a restart the report should
 * not wait half a minute for its first antenna and jamming state. */
void gnss_poll_all(void)
{
    if (!g_ubx_ok) return;
    for (int i = 0; i < 3; i++) {
        tx(ubxm_build_poll(s_f, sizeof(s_f), GN_POLLS[i][0], GN_POLLS[i][1]));
        s_asked[i] = true;
    }
}

/* ---- the GI report ---- */
static const char *ant_text(uint8_t a)
{
    switch (a) {
        case UBXM_ANT_INIT:     return "starting";
        case UBXM_ANT_DONTKNOW: return "not supervised";
        case UBXM_ANT_OK:       return "OK";
        case UBXM_ANT_SHORT:    return "SHORT";
        case UBXM_ANT_OPEN:     return "OPEN";
        default:                return "?";
    }
}
static const char *jam_text(uint8_t j)
{
    switch (j) {
        case UBXM_JAM_OK:   return "ok";
        case UBXM_JAM_WARN: return "WARNING";
        case UBXM_JAM_CRIT: return "CRITICAL";
        default:            return "no monitor";
    }
}

void gnss_report(void (*putln)(const char *))
{
    static ubxm_rf_t rf;
    static ubxm_tp5_t tp;
    static mv_t mv;
    vTaskSuspendAll();
    rf = s_rf; tp = s_rx_tp5; mv = s_mv;
    const uint32_t mv_ms = s_mv_ms;
    const uint32_t now = millis(), rf_ms = s_rf_ms, st_ms = s_st_ms;
    const bool monrf = s_rf_is_monrf, he = s_have_elev, hc = s_have_cno, ht = s_have_tp5, hs = s_have_sys;
    const int8_t el = s_rx_elev; const uint8_t cn = s_rx_cno, sy = s_rx_sys, spf = s_spoof, act = s_active, gen = s_gen;
    const uint16_t sgk = s_sg_known, sgv = s_sg_val;
    xTaskResumeAll();

    char l[128], b[40], c[40];
    if (!g_ubx_ok) {
        putln("GNSS integrity: the receiver has taken no UBX command since boot (a clone,");
        putln("  or no answer to the baud probe) - nothing is polled or set on it");
    } else {
        putln(gen == 9u ? "GNSS integrity: receiver Gen9 (CFG-VALSET)" :
              gen == 8u ? "GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)" :
                          "GNSS integrity: receiver generation not known yet");
        /* What it is, from MON-VER (build 72). */
        if (!mv_ms) {
            putln("  receiver identity: no MON-VER answer yet");
        } else {
            if (mv.mod[0] || mv.fw[0] || mv.prot[0]) {
                snprintf(l, sizeof(l), "  receiver %s%s%s%s%s", mv.mod[0] ? mv.mod : "(model not stated)",
                         mv.fw[0] ? ", firmware " : "", mv.fw, mv.prot[0] ? ", protocol " : "", mv.prot);
                putln(l);
            }
            snprintf(l, sizeof(l), "  software %s, hardware %s (MON-VER)",
                     mv.sw[0] ? mv.sw : "?", mv.hw[0] ? mv.hw : "?");
            putln(l);
        }
    }
    if (rf_ms) {
        snprintf(l, sizeof(l), "  antenna %s%s, jamming %s (indicator %u/255), noise %u, AGC %u/8191",
                 ant_text(rf.ant), rf.power == 1u ? " (powered)" : "", jam_text(rf.jam),
                 (unsigned)rf.jamind, (unsigned)rf.noise, (unsigned)rf.agc);
        putln(l);
        snprintf(l, sizeof(l), "  from %s, %lu s ago%s", monrf ? "MON-RF" : "MON-HW",
                 (unsigned long)((now - rf_ms) / 1000u),
                 (monrf && rf.blocks >= 2u) ? "; 2 RF blocks: dual band" : "");
        putln(l);
    } else {
        putln("  antenna / jamming: no MON-HW or MON-RF answer yet");
    }
    if (st_ms) {
        snprintf(l, sizeof(l), "  spoofing: %s", spf == UBXM_SPOOF_NONE ? "none indicated" :
                 spf >= UBXM_SPOOF_YES ? "INDICATED" : "no detector on this receiver / firmware");
        putln(l);
    }
    snprintf(l, sizeof(l), "  faults now: %s%s%s%s", act ? "" : "none", (act & GI_ANT) ? "antenna " : "",
             (act & GI_JAM) ? "jamming " : "", (act & GI_SPOOF) ? "spoofing" : "");
    putln(l);
    snprintf(l, sizeof(l), "  start a holdover on (GI): %s%s%s%s", g_gi_act ? "" : "nothing - report only",
             (g_gi_act & GI_ANT) ? "ANT " : "", (g_gi_act & GI_JAM) ? "JAM " : "", (g_gi_act & GI_SPOOF) ? "SPOOF" : "");
    putln(l);
    if (g_gnss_elev_set) snprintf(b, sizeof(b), "%d deg", (int)g_gnss_elev); else snprintf(b, sizeof(b), "receiver's own");
    if (g_gnss_mincno)   snprintf(c, sizeof(c), "%u dBHz", (unsigned)g_gnss_mincno); else snprintf(c, sizeof(c), "receiver's own");
    snprintf(l, sizeof(l), "  masks (GE/GC): elevation %s, C/N0 floor %s", b, c);
    putln(l);
    if (he || hc) {
        char e2[16] = "?", c2[16] = "?";
        if (he) snprintf(e2, sizeof(e2), "%d deg", (int)el);
        if (hc) snprintf(c2, sizeof(c2), "%u dBHz", (unsigned)cn);
        snprintf(l, sizeof(l), "    the receiver now: elevation %s, C/N0 floor %s", e2, c2);
        putln(l);
    }
    if (g_tp_set) snprintf(l, sizeof(l), "  delays (CD): cable %d ns, user %ld ns", (int)g_tp_cable_ns, (long)g_tp_user_ns);
    else          snprintf(l, sizeof(l), "  delays (CD): receiver's own");
    putln(l);
    if (ht) {
        snprintf(l, sizeof(l), "    the receiver now: cable %d ns, user %ld ns", (int)tp.cable_ns, (long)tp.user_ns);
        putln(l);
    }
    snprintf(l, sizeof(l), "  systems (GNSS): %s", g_gnss_sys ? gnss_sys_text(g_gnss_sys, b) : "receiver's own");
    putln(l);
    if (hs) { snprintf(l, sizeof(l), "    the receiver now: %s", gnss_sys_text(sy, c)); putln(l); }
    /* The signals (GSIG, build 75): the operator's, with every L1 signal in
     * it; and of the keys a Gen9 answered for, those on and those off - the
     * signals it has, which the tuner offers. */
    char t[GNSS_SIG_TEXT];
    put_list(putln, "  signals (GSIG): ",
             g_gnss_sig ? gnss_sig_text((uint16_t)(g_gnss_sig | UBXM_SIG_L1), t) : "receiver's own", l);
    if (sgk) {
        put_list(putln, "    the receiver now: ", gnss_sig_text((uint16_t)(sgv & sgk), t), l);
        if (sgk & ~sgv)
            put_list(putln, "    also on the receiver, off: ", gnss_sig_text((uint16_t)(sgk & ~sgv), t), l);
    }
}

#else  /* !GPSDO_UBX_CONFIG: no UBX on the wire, nothing to read or set */

void gnss_feed(uint8_t) {}
void gnss_tick(void) {}
void gnss_request_apply(uint8_t) {}
uint8_t gnss_integrity_fault(void) { return 0u; }
void gnss_report(void (*putln)(const char *))
{
    putln("GNSS integrity: needs UBX on the receiver link (GPSDO_UBX_CONFIG)");
}
void gnss_restart_begin(void) {}
bool gnss_busy(void) { return false; }
void gnss_poll_all(void) {}
bool gnss_identity(gnss_id_t *) { return false; }
bool gnss_receiver_restarted(void) { return false; }
void gnss_note_uptime(uint32_t) {}
void gnss_uptime_forget(void) {}

#endif /* GPSDO_UBX_CONFIG */
