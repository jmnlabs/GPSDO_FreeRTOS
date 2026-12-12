/* gpsrestart_test.cpp - build 72: the receiver's set-up and its restart (GR).
 *
 * gpsdo_gps.cpp less the tunnel and the GPS task's loop (gpssetup.inc, by
 * extract.py) runs here against a simulated u-blox M8T on the other end of
 * the UART: one that talks only at its own baud rate, sends its NMEA once a
 * second, ACKs CFG-MSG / CFG-NAV5 / CFG-TMODE2, answers TIM-SVIN, NAV-STATUS
 * and the CFG-PRT poll, follows PUBX,41 to 38400 - and on a UBX-CFG-RST goes
 * quiet and comes back as it keeps itself: at its stored 9600 baud, all its
 * NMEA on, no survey, nothing the firmware wrote. What it was set to is read
 * off it, not inferred.
 *
 *   boot      gpsdo_gps_init() before the scheduler: delay() only, and the
 *             receiver ends at 38400, quietened, stationary, surveying to the
 *             build's limits, with TIM-TP on
 *   GR        the restart, hot / warm / cold: the reset's navBbrMask, every
 *             one of those settings sent again after it, the survey started
 *             last - after gpsdo_gnss.cpp's settings and polls - with SVT /
 *             SVA as they are now, vTaskDelay() only (the GPS task sits above
 *             the console), busy from the ask to the end, the averages flushed
 *   limits    a survey goes by the limits it was started with, and the report
 *             says when SVT / SVA have changed since
 *   no UBX    a receiver that took no UBX is set up again, not reset
 *   SV 0      no survey after the restart
 *   CFG-TMODE a receiver that takes only the older Time Mode message (it
 *             NAKs TMODE2) gets the accuracy limit as the variance that
 *             message wants, in mm^2: SVA squared, capped at a u4
 *   lost      a receiver that restarts by itself and loses what the firmware
 *             set (build 72): told from its survey stopping, from its uptime
 *             (as gpsdo_gnss.cpp tells it), or from its NMEA going quiet when
 *             it comes back at another rate; set up again without a reset,
 *             not during a calibration, not twice within 10 min; the report
 *   identity  MON-VER read at boot and after every set-up: no survey to a
 *             receiver that is not a timing one, and each generation its own
 *             Time Mode message
 *   rates     found at each of 9600, 19200, 38400, 57600 and 115200 baud, by
 *             a whole sentence or UBX frame at its rate - not by the garbage
 *             it makes at another, from a receiver that comes up late or one
 *             that refuses the switch to 38400
 *   after     build 74: the check after a restart goes by what the receiver
 *             says after it - NAV-STATUS, which comes a second after the poll
 *             as a real receiver's does, and Time Mode in the NMEA only from
 *             sentences since - not by the GPS task's flags, still at Time
 *             Mode from before the reset (25.11: Marek's LEA-6T and LEA-M8T,
 *             and Dan's ZED-F9T, left navigating with no survey); one that
 *             keeps Time Mode through the reset keeps it, unless SVT / SVA
 *             have changed since its survey: then a GR starts one, an F9 taken
 *             out of Time Mode first - a restart of its own does not
 *   NAV-SVIN  build 75: an F9 answers it as Dan's ZED-F9T does, with its next
 *             navigation solution, in u-blox's layout: read where the fields
 *             are (build 74 read it 4 bytes early, and the first answer
 *             inside the window ended the survey), the survey followed to its
 *             end - SVT 86400 too, its seconds past 65535 not wrapped
 *   late      build 75: TIM-SVIN, too, comes with the next solution, and a
 *             TIM-TP with every second's NMEA: a GR's survey on a LEA-M8T
 *             followed whatever the point of the second its polls start at
 *             (build 74 gave up on it after 30 unanswered polls, or read no
 *             TIM-TP while it waited), every TIM-TP read meanwhile
 * No position goes in or out: the NMEA carries none, and TIM-SVIN's and
 * NAV-SVIN's mean is 0. */
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <deque>
#include <type_traits>

/* ---- the clock, and FreeRTOS as far as the set-up uses it ---- */
static uint32_t g_ms = 1000u;
static inline uint32_t millis() { return g_ms; }
typedef uint32_t TickType_t;
typedef void *SemaphoreHandle_t;
#define pdTRUE  1
#define pdMS_TO_TICKS(x) ((TickType_t)(x))
#define taskSCHEDULER_NOT_STARTED 1
#define taskSCHEDULER_RUNNING     2
static int g_sched = taskSCHEDULER_NOT_STARTED;
static int xTaskGetSchedulerState() { return g_sched; }
static int g_delays = 0, g_vtds = 0;               /* calls, for "never spin in the task" */
static void delay(uint32_t ms) { g_delays++; g_ms += ms; }
static void vTaskDelay(TickType_t t) { g_vtds++; g_ms += t; }
static void vTaskSuspendAll(void) {}
static int  xTaskResumeAll(void) { return 0; }
static int  xSemaphoreTake(SemaphoreHandle_t, uint32_t) { return pdTRUE; }
static int  xSemaphoreGive(SemaphoreHandle_t) { return pdTRUE; }
static SemaphoreHandle_t xFreqMutex;
static struct { bool flush_requested; } gFreq;
static struct { bool time_mode, pos_valid; } gGps;
static volatile bool g_calib_active = false;

/* ---- the firmware's globals the set-up reads and writes ---- */
#define GPSDO_UBX_CONFIG
#define GPSDO_GPS_TIMING
#define GPSDO_SVIN_MIN_SECS   300u
#define GPSDO_SVIN_ACC_LIMIT  5000u
#define GPS_YIELD_MS          5u
static bool     g_svin_enabled = true;
static uint32_t g_svin_min_s = 0, g_svin_acc_mm = 0;
static volatile bool g_svin_active = false, g_svin_background = false, g_svin_pending = false;
static volatile uint32_t g_svin_dur = 0;          /* build 75: 32 bits, SVT reaches 86400 s */
static volatile uint16_t g_svin_acc_m = 0;
static volatile uint32_t g_svin_now_mm = 0;   /* build 77 */
static volatile bool g_ubx_ok = false;
#include "gpsdo_gnss.h"                 /* GNSS_START_*, and the prototypes */

/* ---- the console: lines, with the time they were finished ---- */
struct Console {
    std::vector<std::pair<uint32_t, std::string>> lines;
    std::string cur;
    void print(const char *s) { cur += s; }
    template <class T, class = typename std::enable_if<std::is_arithmetic<T>::value>::type>
    void print(T v) { cur += std::to_string((long long)v); }
    void println(const char *s) { cur += s; lines.push_back({g_ms, cur}); cur.clear(); }
    template <class T, class = typename std::enable_if<std::is_arithmetic<T>::value>::type>
    void println(T v) { print(v); println(""); }
    int count(const char *n) const { int k = 0; for (auto &l : lines) if (l.second.find(n) != std::string::npos) k++; return k; }
    uint32_t first(const char *n) const { for (auto &l : lines) if (l.second.find(n) != std::string::npos) return l.first; return 0xFFFFFFFFu; }
    std::string last(const char *n) const { std::string r; for (auto &l : lines) if (l.second.find(n) != std::string::npos) r = l.second; return r; }
    void dump() const { for (auto &l : lines) printf("      %9.2f s  %s\n", l.first / 1000.0, l.second.c_str()); }
};
static Console OUT_SERIAL;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the receiver: a u-blox M8T on the other end of the UART ---- */
struct Receiver {
    /* what it keeps in its own storage, and what it runs now */
    uint32_t stored_baud = 9600u, baud = 9600u;
    bool nmea[6] = { true, true, true, true, true, true };   /* GGA GLL GSA GSV RMC VTG */
    uint8_t dyn = 0;                     /* CFG-NAV5 dynModel: 0 portable, 2 stationary */
    bool tmode = false; uint32_t sv_min = 0, sv_acc = 0, sv_t0 = 0;
    uint8_t timtp = 0;
    uint32_t quiet_until = 0;            /* restarting: says nothing, hears nothing */
    /* what happened to it */
    int resets = 0; uint16_t rst_bbr = 0xAAAAu; uint8_t rst_mode = 0xAA; uint32_t rst_at = 0;
    int tmode2 = 0; uint32_t tmode2_at = 0;
    /* one that takes only CFG-TMODE (0x1D), whose limit is a variance */
    bool old_tmode = false; int tmode1 = 0; uint32_t sv_var = 0;
    /* build 72: Time Mode frames of any kind received (taken or not), MON-VER
     * polls, and one with no survey at all (a NEO-M8N: no TIM-SVIN answer) */
    int tm_frames[3] = { 0, 0, 0 };      /* TMODE2, TMODE, VALSET */
    int monver_polls = 0, navsvin_polls = 0, timsvin_polls = 0;
    bool no_svin = false;
    /* what it says it is, when it answers MON-VER (identity() below); how
     * often it sends its NMEA; a UBX message it sends by itself every so
     * often (0: none); and one that ignores PUBX,41 */
    bool mv_answers = false; gnss_id_t mv;
    /* what a restart of its own keeps of a survey: its numbers, frozen - the
     * progress is kept, Time Mode (in RAM) is not; as on 19.11, dur 89 s,
     * active 0 from then on */
    bool kept = false, kept_valid = false; uint32_t kept_dur = 0, kept_acc = 0;
    uint32_t nmea_period = 1000u, ubx_period = 0u, next_ubx = 0u;
    bool no_pubx = false;
    /* build 74: NAV-STATUS as a real receiver answers it, with its next
     * navigation solution: here navst_lat after the poll, sent then in the
     * order of its stream. Every capture to 25.11 said "no fix status" after
     * the 500 ms the survey's check used to wait. */
    uint32_t navst_lat = 900u, navst_due = 0u; bool navst_pend = false;
    /* build 74: one that keeps Time Mode through a reset, as a ZED-F9T does;
     * and an F9's CFG-VALSET of CFG-TMODE-MODE, -SVIN_MIN_DUR and
     * -SVIN_ACC_LIMIT (0.1 mm). Whether a real F9 starts its survey again
     * when MODE 1 comes to one already in survey-in is not known: this one
     * takes the worse reading, and changes nothing. */
    bool keeps_tmode = false, f9 = false;
    uint8_t f9_mode = 0;
    int valset = 0, valset_off = 0, valset_same = 0; uint32_t valset_at = 0, valset_off_at = 0;
    /* build 75: after a change of CFG-TMODE-MODE its answers carry the last
     * survey's flags and numbers for a second - a reading of Dan's 26.11 GR
     * after SVT 600 that was not the right one (NAV-SVIN below was) - and,
     * with ignore_mode1, one that ACKs MODE 1 after MODE 0 and starts
     * nothing: navigating, the old flags kept. */
    bool f9_stale = true, ignore_mode1 = false;
    uint32_t mode_at = 0, old_dur = 0, old_acc = 0; bool old_valid = false;
    /* build 75: an F9 answers NAV-SVIN too, as Dan's ZED-F9T does: with its
     * next navigation solution, at the next second (navsvin_epoch) or
     * navsvin_lat after the poll; neither, and it says nothing, as an M8T. */
    bool navsvin_epoch = true; uint32_t navsvin_lat = 0u, navsvin_due = 0u; bool navsvin_pend = false;
    int navsvin_answers = 0;
    /* build 75: TIM-SVIN too comes with the next navigation solution, as
     * Marek's LEA-M8T and Dan's ZED-F9T answer it (timsvin_epoch; off, 30 ms
     * after the poll, as before); and a TIM-TP with every second's NMEA once
     * CFG-MSG has turned it on, counted as sent. */
    bool timsvin_epoch = true; int timsvin_pend = 0; uint32_t timsvin_due = 0u;
    int timtp_sent = 0;
    /* the wire */
    uint32_t host_baud = 0;
    std::deque<std::pair<uint32_t, uint8_t>> to_host;      /* (readable at, byte) */
    std::vector<uint8_t> in;                               /* a frame or a sentence being heard */
    uint32_t next_nmea = 0;

    bool quiet(uint32_t t) const { return (int32_t)(t - quiet_until) < 0; }
    /* Bytes it sends from time t, at its own rate. Heard at another rate they
     * are framing garbage, which no NMEA checksum survives. */
    void emit(uint32_t t, const std::vector<uint8_t> &b) {
        const double ms_per = 10000.0 / (double)baud;
        for (size_t i = 0; i < b.size(); i++) {
            uint8_t c = (host_baud == baud) ? b[i] : (uint8_t)(0x80u | (b[i] >> 1));
            to_host.push_back({t + (uint32_t)((double)i * ms_per) + 1u, c});
        }
    }
    void pump() {
        if (!next_nmea) next_nmea = g_ms - (g_ms % 1000u) + 1000u;
        if (ubx_period && !next_ubx) next_ubx = g_ms + ubx_period;
        while (ubx_period && (int32_t)(g_ms - next_ubx) >= 0) {      /* a TIM-TP of its own, all 0 */
            const uint32_t t = next_ubx;
            next_ubx += ubx_period;
            if (!quiet(t)) emit(t, frame(0x0D, 0x01, std::vector<uint8_t>(16, 0)));
        }
        while ((int32_t)(g_ms - next_nmea) >= 0) {
            const uint32_t t = next_nmea;
            next_nmea += nmea_period;
            if (quiet(t)) continue;
            static const char *const S[6] = {
                "GPGGA,120000.00,,,,,0,00,99.99,,,,,,", "GPGLL,,,,,120000.00,V,N",
                "GPGSA,A,1,,,,,,,,,,,,,99.99,99.99,99.99", "GPGSV,1,1,00",
                "GPRMC,120000.00,V,,,,,,,191126,,,N", "GPVTG,,,,,,,,,N" };
            /* in Time Mode its GGA has a fix, and HDOP 99.99 (build 74); the
             * position stays empty here */
            static const char *const GGA_TM = "GPGGA,120000.00,,,,,1,08,99.99,,,,,,";
            std::vector<uint8_t> out;
            for (int k = 0; k < 6; k++) {
                if (!nmea[k]) continue;
                const char *const sk = (k == 0 && sv_valid()) ? GGA_TM : S[k];
                uint8_t x = 0; for (const char *p = sk; *p; p++) x ^= (uint8_t)*p;
                char line[96]; snprintf(line, sizeof line, "$%s*%02X\r\n", sk, x);
                out.insert(out.end(), line, line + strlen(line));
            }
            if (timtp) {                                         /* build 75 */
                const std::vector<uint8_t> f = frame(0x0D, 0x01, std::vector<uint8_t>(16, 0));
                out.insert(out.end(), f.begin(), f.end());
                timtp_sent++;
            }
            emit(t, out);
        }
        if (navst_pend && (int32_t)(g_ms - navst_due) >= 0) {   /* build 74 */
            navst_pend = false;
            if (!quiet(navst_due)) {
                std::vector<uint8_t> p(16, 0); p[4] = sv_valid() ? 5 : 3; p[5] = 0x01;
                emit(navst_due, frame(0x01, 0x03, p));
            }
        }
        if (timsvin_pend && (int32_t)(g_ms - timsvin_due) >= 0) {   /* build 75 */
            for (; timsvin_pend > 0; timsvin_pend--)
                if (!quiet(timsvin_due)) emit(timsvin_due, frame(0x0D, 0x04, timsvin_payload()));
        }
        if (navsvin_pend && (int32_t)(g_ms - navsvin_due) >= 0) {   /* build 75 */
            navsvin_pend = false;
            if (!quiet(navsvin_due)) { emit(navsvin_due, frame(0x01, 0x3B, navsvin_payload())); navsvin_answers++; }
        }
    }
    /* The survey as its status answers give it (TIM-SVIN, and NAV-SVIN -
     * build 75): the one under way, the one a restart of its own left frozen
     * (kept), or for a second after MODE 1 the last one's (st). */
    void svin_now(uint32_t &d, uint32_t &a, bool &valid, bool &active, bool &mean) const {
        const bool k = !tmode && kept;
        const bool st = f9 && f9_stale && mode_at && (int32_t)(g_ms - mode_at) < 1000;   /* build 75 */
        d = st ? old_dur : k ? kept_dur : sv_dur();
        a = st ? old_acc : k ? kept_acc : sv_acc_now();
        mean = st || tmode || k;
        valid = st ? old_valid : k ? kept_valid : sv_valid();
        active = !st && tmode && !sv_valid();
    }
    /* TIM-SVIN's 28 bytes: dur@0, the mean@4..15 (0 here), its variance
     * meanV@16 [mm^2], obs@20, valid@24, active@25. */
    std::vector<uint8_t> timsvin_payload() const {
        std::vector<uint8_t> p(28, 0);
        uint32_t d, a; bool v, act, mean; svin_now(d, a, v, act, mean);
        const uint32_t var = mean ? a * a : 0u;
        for (int i = 0; i < 4; i++) { p[i] = (uint8_t)(d >> (8 * i)); p[16 + i] = (uint8_t)(var >> (8 * i)); }
        p[24] = v ? 1 : 0; p[25] = act ? 1 : 0;
        return p;
    }
    /* NAV-SVIN's 40 bytes where u-blox puts them (build 75): version, 3
     * reserved, iTOW, dur@8, the mean@12..23 (0 here), its 0.1 mm parts
     * @24..26, meanAcc@28 [0.1 mm], obs@32, valid@36, active@37. The parts
     * and obs are not 0, so that a reading 4 bytes early - build 74's - shows:
     * it took iTOW for dur, the parts for the accuracy, obs for the flags. */
    std::vector<uint8_t> navsvin_payload() const {
        uint32_t d, a; bool v, act, mean; svin_now(d, a, v, act, mean);
        std::vector<uint8_t> p(40, 0);
        auto put = [&p](size_t at, uint32_t x) { for (int i = 0; i < 4; i++) p[at + i] = (uint8_t)(x >> (8 * i)); };
        put(4, 382800000u + g_ms - g_ms % 1000u);       /* iTOW: a Thursday, 10:20 */
        put(8, d);
        p[24] = 0x17; p[25] = 0xE9; p[26] = 0x05;
        put(28, mean ? a * 10u : 0u);
        put(32, d + 7u);                                /* an observation a second */
        p[36] = v ? 1 : 0; p[37] = act ? 1 : 0;
        return p;
    }
    static std::vector<uint8_t> frame(uint8_t cls, uint8_t id, const std::vector<uint8_t> &pl) {
        std::vector<uint8_t> f = { 0xB5, 0x62, cls, id, (uint8_t)pl.size(), (uint8_t)(pl.size() >> 8) };
        f.insert(f.end(), pl.begin(), pl.end());
        uint8_t a = 0, b = 0; for (size_t i = 2; i < f.size(); i++) { a += f[i]; b += a; }
        f.push_back(a); f.push_back(b);
        return f;
    }
    void ack(uint8_t cls, uint8_t id, bool ok) { emit(g_ms + 20u, frame(0x05, ok ? 0x01 : 0x00, { cls, id })); }
    static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
    uint32_t sv_dur() const { return tmode ? (g_ms - sv_t0) / 1000u : 0u; }
    uint32_t sv_acc_now() const { const uint32_t d = sv_dur(); return 8000u * 100u / (d + 100u); }   /* mm */
    bool sv_valid() const {
        const uint64_t a = sv_acc_now();
        return tmode && sv_dur() >= sv_min && (old_tmode ? a * a <= sv_var : a <= sv_acc);
    }
    void ubx(uint8_t cls, uint8_t id, const std::vector<uint8_t> &pl) {
        const size_t n = pl.size();
        if (cls == 0x06 && id == 0x00 && n == 1) {             /* CFG-PRT poll */
            emit(g_ms + 20u, frame(0x06, 0x00, std::vector<uint8_t>(20, 0))); ack(0x06, 0x00, true); return;
        }
        if (cls == 0x06 && id == 0x01 && n == 3) {             /* CFG-MSG */
            if (pl[0] == 0xF0 && pl[1] <= 5) nmea[pl[1]] = pl[2] != 0;
            if (pl[0] == 0x0D && pl[1] == 0x01) timtp = pl[2];
            ack(0x06, 0x01, true); return;
        }
        if (cls == 0x06 && id == 0x24 && n == 36) { dyn = pl[2]; ack(0x06, 0x24, true); return; }
        if (cls == 0x06 && id == 0x3D) tm_frames[0]++;
        if (cls == 0x06 && id == 0x1D) tm_frames[1]++;
        if (cls == 0x06 && id == 0x8A) tm_frames[2]++;
        if (cls == 0x0A && id == 0x04 && n == 0) {             /* MON-VER */
            monver_polls++;
            if (mv_answers) {
                std::vector<uint8_t> p(40 + 3 * 30, 0);
                snprintf((char *)&p[0], 30, "ROM CORE 3.01 (107888)");
                snprintf((char *)&p[30], 10, "%s", mv.gen >= 9 ? "00190000" : mv.gen == 6 ? "00040007" : "00080000");
                snprintf((char *)&p[40], 30, "FWVER=%s", mv.fw);
                snprintf((char *)&p[70], 30, "PROTVER=22.00");
                snprintf((char *)&p[100], 30, "MOD=%s", mv.mod);
                emit(g_ms + 40u, frame(0x0A, 0x04, p));
            }
            return;
        }
        if (no_svin && cls == 0x06 && (id == 0x3D || id == 0x1D || id == 0x8A)) { ack(0x06, id, false); return; }
        if (cls == 0x06 && id == 0x3D && n == 28 && old_tmode) { ack(0x06, 0x3D, false); return; }
        if (cls == 0x06 && id == 0x1D && n == 28 && old_tmode) {   /* CFG-TMODE */
            tmode = u32(&pl[0]) == 1; sv_min = u32(&pl[20]); sv_var = u32(&pl[24]); sv_t0 = g_ms;
            tmode1++; ack(0x06, 0x1D, true); return;
        }
        if (cls == 0x06 && id == 0x3D && n == 28) {            /* CFG-TMODE2 */
            tmode = pl[0] == 1; sv_min = u32(&pl[20]); sv_acc = u32(&pl[24]); sv_t0 = g_ms;
            kept = false;
            tmode2++; tmode2_at = g_ms; ack(0x06, 0x3D, true); return;
        }
        if (f9 && cls == 0x06 && id == 0x8A && n >= 4) {     /* CFG-VALSET, an F9's (build 74) */
            int mode = -1; uint32_t d = sv_min, a01 = sv_acc * 10u;
            for (size_t i = 4; i + 4 <= n; ) {
                const uint32_t key = u32(&pl[i]); i += 4;
                const uint32_t szc = (key >> 28) & 7u;
                const size_t sz = szc == 2u ? 1u : szc == 4u ? 4u : 0u;
                if (!sz || i + sz > n) break;
                const uint32_t v = sz == 1u ? pl[i] : u32(&pl[i]); i += sz;
                if (key == 0x20030001u) mode = (int)v;
                else if (key == 0x40030010u) d = v;
                else if (key == 0x40030011u) a01 = v;
            }
            if (mode == 1 && f9_mode == 1 && tmode) { valset_same++; ack(0x06, 0x8A, true); return; }
            /* build 75: MODE 0 leaves the last survey's result in its answers;
             * MODE 1 starts a new one, the old result answered for a second
             * more - or, ignore_mode1, starts nothing and keeps answering it */
            if (mode == 0 && tmode) { kept = true; kept_valid = sv_valid(); kept_dur = sv_dur(); kept_acc = sv_acc_now(); }
            if (mode == 1 && ignore_mode1 && f9_mode == 0) { valset++; valset_at = g_ms; ack(0x06, 0x8A, true); return; }
            if (mode == 1 && f9_stale && !tmode && kept) {
                mode_at = g_ms; old_valid = kept_valid; old_dur = kept_dur; old_acc = kept_acc;
            }
            sv_min = d; sv_acc = a01 / 10u;
            if (mode == 0) { valset_off++; valset_off_at = g_ms; tmode = false; f9_mode = 0; }
            if (mode == 1) { valset++; valset_at = g_ms; tmode = true; sv_t0 = g_ms; kept = false; f9_mode = 1; }
            ack(0x06, 0x8A, true); return;
        }
        if (cls == 0x06 && (id == 0x1D || id == 0x8A)) { ack(0x06, id, false); return; }
        if (cls == 0x06 && id == 0x04 && n == 4) {             /* CFG-RST: not acknowledged */
            resets++; rst_bbr = (uint16_t)(pl[0] | (pl[1] << 8)); rst_mode = pl[2]; rst_at = g_ms;
            quiet_until = g_ms + 600u;
            baud = stored_baud;                                /* as it keeps itself */
            for (bool &e : nmea) e = true;
            dyn = 0; timtp = 0; navst_pend = false; navsvin_pend = false; timsvin_pend = 0;
            if (!keeps_tmode) { tmode = false; sv_min = sv_acc = sv_var = 0; f9_mode = 0; }
            to_host.clear();
            return;
        }
        if (cls == 0x0D && id == 0x04 && n == 0) timsvin_polls++;
        if (cls == 0x0D && id == 0x04 && n == 0 && no_svin) return;
        if (cls == 0x0D && id == 0x04 && n == 0) {             /* TIM-SVIN: the mean stays 0 */
            if (timsvin_epoch) {                               /* with the next solution (build 75) */
                if (!timsvin_pend) timsvin_due = g_ms - g_ms % 1000u + 1000u + 40u;
                timsvin_pend++;
                return;
            }
            emit(g_ms + 30u, frame(0x0D, 0x04, timsvin_payload())); return;
        }
        if (cls == 0x01 && id == 0x03 && n == 0) {             /* NAV-STATUS: with its next solution */
            navst_pend = true; navst_due = g_ms + navst_lat; return;
        }
        if (cls == 0x01 && id == 0x3B && n == 0) {             /* NAV-SVIN: an F9's, with its next solution */
            navsvin_polls++;
            if (f9 && (navsvin_epoch || navsvin_lat) && !navsvin_pend) {
                navsvin_pend = true;
                navsvin_due = navsvin_lat ? g_ms + navsvin_lat : g_ms - g_ms % 1000u + 1000u + 40u;
            }
            return;
        }
        /* anything else: an M8T says nothing */
    }
    /* A restart of its own (build 72), as after a CFG-RST but unasked: quiet
     * for a moment, then back as it keeps itself - its stored baud, all its
     * NMEA, no survey, no TIM-TP. */
    void restart_self() {
        if (tmode && !keeps_tmode) { kept = true; kept_dur = sv_dur(); kept_acc = sv_acc_now(); kept_valid = sv_valid(); }
        quiet_until = g_ms + 600u;
        baud = stored_baud;
        for (bool &e : nmea) e = true;
        dyn = 0; timtp = 0; navst_pend = false; navsvin_pend = false; timsvin_pend = 0;
        if (!keeps_tmode) { tmode = false; sv_min = sv_acc = sv_var = 0; f9_mode = 0; }
        to_host.clear();
    }
    void hear(uint8_t c) {
        if (in.empty() && c != 0xB5 && c != '$') return;
        in.push_back(c);
        if (in[0] == 0xB5) {
            if (in.size() >= 6) {
                const size_t len = in[4] | (in[5] << 8);
                if (in.size() == 8 + len) {
                    std::vector<uint8_t> pl(in.begin() + 6, in.begin() + 6 + (long)len);
                    const uint8_t cls = in[2], id = in[3];
                    in.clear();
                    ubx(cls, id, pl);
                }
            }
        } else if (c == '\n') {
            std::string s(in.begin(), in.end()); in.clear();
            if (!no_pubx && s.rfind("$PUBX,41,1,0003,0003,38400,0*24", 0) == 0) baud = 38400u;
        } else if (in.size() > 100) in.clear();
    }
    /* the STM32's side */
    void begin(uint32_t b) { host_baud = b; to_host.clear(); in.clear(); }
    void end() {}
    int available() { pump(); int k = 0; for (auto &p : to_host) { if ((int32_t)(g_ms - p.first) >= 0) k++; else break; } return k; }
    int read() {
        pump();
        if (to_host.empty() || (int32_t)(g_ms - to_host.front().first) < 0) return -1;
        const uint8_t c = to_host.front().second; to_host.pop_front(); return c;
    }
    size_t write(uint8_t c) { pump(); if (host_baud == baud && !quiet(g_ms)) hear(c); return 1; }
    size_t write(const uint8_t *b, size_t n) { for (size_t i = 0; i < n; i++) write(b[i]); return n; }
    void print(const char *s) { while (*s) write((uint8_t)*s++); }
    void flush() {}
};
static Receiver Serial1;
/* TinyGPS++, as far as the set-up reads it (build 74): the position's and the
 * HDOP's validity and age, from the GGA sentences the firmware feeds it - as
 * TinyGPS++ commits them, the position only from one with a fix, the HDOP
 * from every one. The simulated GGA carries no position at all. */
struct GpsTerm {
    bool valid = false; uint32_t at = 0; int32_t v = 0;
    bool isValid() const { return valid; }
    uint32_t age() const { return valid ? g_ms - at : 0xFFFFFFFFu; }
    int32_t value() const { return v; }
};
static struct {
    int n = 0, lines = 0; std::string s; GpsTerm location, hdop;
    void encode(uint8_t c) {
        n++;
        if (c == '$') { s = "$"; return; }
        if (s.empty()) return;
        if (c != '\n') { if (s.size() < 120) s += (char)c; return; }
        lines++;                                   /* a sentence whole (build 75) */
        if (s.rfind("$GPGGA,", 0) == 0) {
            std::vector<std::string> f;
            for (size_t a = 0, b; (b = s.find_first_of(",*", a)) != std::string::npos; a = b + 1) f.push_back(s.substr(a, b - a));
            if (f.size() > 8) {
                if (!f[6].empty() && f[6] != "0") { location.valid = true; location.at = g_ms; }
                if (!f[8].empty()) { hdop.valid = true; hdop.at = g_ms; hdop.v = (int32_t)lround(atof(f[8].c_str()) * 100.0); }
            }
        }
        s.clear();
    }
} gps;
/* The qErr reader, as far as this test goes (build 75): the TIM-TP frames it
 * was given whole - B5 62 0D 01 10 00, 16 bytes, 2 of checksum - counted. */
static int g_timtp_read = 0;
static void ubx_timtp_feed(uint8_t c)
{
    static const uint8_t H[6] = { 0xB5, 0x62, 0x0D, 0x01, 0x10, 0x00 };
    static uint8_t st = 0; static uint8_t k = 0;
    if (st < 6) { st = (c == H[st]) ? (uint8_t)(st + 1) : (uint8_t)(c == 0xB5 ? 1 : 0); k = 0; return; }
    if (++k >= 18) { g_timtp_read++; st = 0; }
}

/* ---- gpsdo_gnss.cpp's side of a restart, as the GPS task sees it ---- */
static int g_gn_begin = 0, g_gn_ticks = 0, g_gn_polls = 0, g_gn_left = 0;
static uint32_t g_gn_begin_at = 0, g_gn_poll_at = 0;
static bool g_gn_busy_seen = false;
static bool g_gn_ubx_at_begin = true;
/* build 72: what MON-VER said, the uptime's verdict, and the marks handed over */
static bool g_id_known = false;
static gnss_id_t g_id;
static int g_id_reads = 0;
bool gnss_identity(gnss_id_t *o) { if (!g_id_known) return false; *o = g_id; return true; }
void gnss_restart_begin(void)
{
    g_gn_begin++; g_gn_begin_at = g_ms; g_gn_left = 40; g_gn_ubx_at_begin = g_ubx_ok;
    g_id_known = false;                        /* read again, as gpsdo_gnss.cpp does */
}
bool gnss_busy(void) { return g_gn_left > 0; }
void gnss_tick(void) { g_gn_ticks++; if (g_gn_left) g_gn_left--; if (gnss_restart_busy()) g_gn_busy_seen = true; }
void gnss_poll_all(void) { g_gn_polls++; g_gn_poll_at = g_ms; }
/* What gpsdo_gnss.cpp's reader does, as far as this test goes: a whole
 * MON-VER frame off the wire - at whatever rate the port is at, so that one
 * heard at another rate is garbage and is not read - makes the receiver's
 * identity known: the one it answers with. */
static struct { uint8_t st, cls, id, a, b; uint16_t len, got; } g_fp;
void gnss_feed(uint8_t c)
{
    auto &f = g_fp;
    switch (f.st) {
    case 0: f.st = c == 0xB5 ? 1 : 0; break;
    case 1: f.st = c == 0x62 ? 2 : (c == 0xB5 ? 1 : 0); f.a = f.b = 0; break;
    case 2: case 3: case 4: case 5:
        f.a += c; f.b += f.a;
        if (f.st == 2) f.cls = c;
        if (f.st == 3) f.id = c;
        if (f.st == 4) f.len = c;
        if (f.st == 5) { f.len |= (uint16_t)(c << 8); f.got = 0; f.st = f.len ? 6 : 7; break; }
        f.st++; break;
    case 6: f.a += c; f.b += f.a; if (++f.got >= f.len) f.st = 7; break;
    case 7: f.st = c == f.a ? 8 : 0; break;
    default:
        if (c == f.b && f.cls == 0x0A && f.id == 0x04 && Serial1.mv_answers) {
            g_id_known = true; g_id = Serial1.mv; g_id_reads++;
        }
        f.st = 0; break;
    }
}
static bool g_rx_restarted = false;
bool gnss_receiver_restarted(void) { const bool r = g_rx_restarted; g_rx_restarted = false; return r; }
static int g_up_notes = 0, g_up_forgets = 0;
void gnss_note_uptime(uint32_t) { g_up_notes++; }
void gnss_uptime_forget(void) { g_up_forgets++; }
/* What the receiver says it is when asked: its generation and kind as
 * gpsdo_gnss.cpp would read them from that answer (ubxmon_test tests that
 * reading). */
/* What the firmware puts at the head of a receiver's lines (build 74), for
 * the identities these scenarios give it: its model less the variant, the
 * generation where it names none, GPS where it says nothing. Spelled out,
 * not computed, so that a wrong name in the firmware is not mirrored here. */
static std::string tag(void)
{
    if (!Serial1.mv_answers) return "GPS";
    const std::string m = Serial1.mv.mod;
    if (m == "LEA-M8T-0") return "LEA-M8T";
    if (m == "NEO-M8N-0") return "NEO-M8N";
    if (m == "ZED-F9T" || m == "ZED-F9P") return m;
    return Serial1.mv.gen == 6 ? "u-blox 6" : "?";
}
static std::string T(const char *rest) { return tag() + ": " + rest; }
static void identity(uint8_t gen, uint8_t kind, const char *mod, const char *fw)
{
    gnss_id_t &m = Serial1.mv;
    memset(&m, 0, sizeof m);
    m.gen = gen; m.kind = kind;
    snprintf(m.mod, sizeof m.mod, "%s", mod); snprintf(m.fw, sizeof m.fw, "%s", fw);
    Serial1.mv_answers = true;
}

#include "gpssetup.inc"

static std::vector<std::string> g_rep;
static void rep(const char *l) { g_rep.push_back(l); }
static bool rep_has(const char *n) { for (auto &l : g_rep) if (l.find(n) != std::string::npos) return true; return false; }

/* The receiver as the firmware leaves it after a set-up. */
static void configured(const char *when, uint32_t min_s, uint32_t acc_mm)
{
    const Receiver &R = Serial1;
    CHECK(R.baud == 38400u && Serial1.host_baud == 38400u, "%s: both ends at 38400 (%u, %u)", when, R.baud, Serial1.host_baud);
    CHECK(!R.nmea[1] && !R.nmea[2] && !R.nmea[3] && !R.nmea[5] && R.nmea[0] && R.nmea[4],
          "%s: only GGA and RMC left on", when);
    CHECK(R.dyn == 2, "%s: stationary (dynModel %u)", when, R.dyn);
    CHECK(R.timtp == 1, "%s: TIM-TP on", when);
    CHECK(R.tmode && R.sv_min == min_s && R.sv_acc == acc_mm, "%s: surveying to %u s, %u mm (%d: %u s, %u mm)",
          when, min_s, acc_mm, R.tmode, R.sv_min, R.sv_acc);
    CHECK(g_ubx_ok && g_svin_pending && g_svin_active, "%s: UBX taken, the monitor asked for", when);
}

static void boot(uint32_t min_s = 300u, uint32_t acc_mm = 5000u)
{
    g_sched = taskSCHEDULER_NOT_STARTED; g_delays = g_vtds = 0;
    gpsdo_gps_init();
    CHECK(g_vtds == 0 && g_delays > 0, "boot: delay() only before the scheduler (%d vTaskDelay)", g_vtds);
    configured("boot", min_s, acc_mm);
    char lim[64]; snprintf(lim, sizeof lim, "%s: survey-in limits %u s, %u mm", tag().c_str(), min_s, acc_mm);
    CHECK(OUT_SERIAL.count(lim) == 1, "boot: the limits said (%s)", lim);
    CHECK(Serial1.resets == 0 && !gnss_restart_busy(), "boot: no reset, nothing busy");
}

/* What vGpsTask does with an ask. */
static void gps_task_pass(void)
{
    if (s_gr_req) { const uint8_t st = s_gr_req; s_gr_req = 0; gps_restart_run(st, 0u); }
}

/* vGpsTask's loop, as far as a receiver that lost its settings goes (build
 * 72): GR, the set-up again when it may run, the stream read - a sentence
 * whole at the host's baud is a fresh one - the watch, and the survey's
 * monitor once a second. */
static void task_run(double secs)
{
    const uint32_t end = g_ms + (uint32_t)(secs * 1000.0);
    uint32_t svin_at = g_ms, svin_gap = 0;
    while ((int32_t)(g_ms - end) < 0) {
        if (s_gr_req) { const uint8_t st = s_gr_req; s_gr_req = 0; gps_restart_run(st, 0u); continue; }
        if (gps_resetup_due()) continue;
        while (Serial1.available()) {                  /* to the three readers (build 75) */
            const uint8_t c = (uint8_t)Serial1.read();
            gps.encode(c); ubx_timtp_feed(c); gnss_feed(c);
        }
        /* fresh: a sentence whole since the last pass, read here or in a
         * poll's window - TinyGPS++'s isUpdated(), as the GPS task has it */
        static int lines_seen = 0;
        const bool fresh = gps.lines != lines_seen;
        lines_seen = gps.lines;
        gps_watch(fresh);
        if (g_svin_pending && (uint32_t)(g_ms - svin_at) >= svin_gap) {
            svin_at = g_ms;                            /* as the GPS task paces it (build 75) */
            ubx_poll_svin_step();
            const uint32_t took = g_ms - svin_at;
            svin_gap = (took + 500u > 1000u) ? took + 500u : 1000u;
#ifdef PACE_74                                         /* -DPACE_74: as builds 72-74 did */
            svin_gap = 1000u;
#endif
        }
        g_ms += 10u;
    }
}

static void scenario_gr(uint8_t start, uint16_t bbr, const char *name)
{
    printf("GR %s: reset, set up again, the survey last with SVT / SVA as they are now\n", name);
    boot();
    g_sched = taskSCHEDULER_RUNNING; g_delays = g_vtds = 0;
    g_ms += 60000u;
    g_svin_min_s = 600u; g_svin_acc_mm = 1500u;           /* SVT 600, SVA 1.5 */
    gFreq.flush_requested = false;
    const uint32_t t_ask = g_ms;
    CHECK(gnss_restart_request(start), "the ask is taken");
    CHECK(gnss_restart_busy(), "busy from the ask on");
    CHECK(!gnss_restart_request(start), "a second ask while one is due is refused");
    gps_task_pass();
    const Receiver &R = Serial1;
    CHECK(R.resets == 1 && R.rst_bbr == bbr && R.rst_mode == 0x01,
          "one CFG-RST, navBbrMask %04X, controlled software reset (%d, %04X, %u)", bbr, R.resets, R.rst_bbr, R.rst_mode);
    CHECK(R.rst_at - t_ask >= 1000u, "...a second after the ask, for the holdover (%.2f s)", (R.rst_at - t_ask) / 1000.0);
    CHECK(g_gn_begin == 1 && g_gn_begin_at <= R.rst_at && g_gn_ubx_at_begin,
          "gpsdo_gnss.cpp told before the reset");
    configured("after GR", 600u, 1500u);
    CHECK(g_gn_ticks > 0 && !gnss_busy() && g_gn_busy_seen,
          "GE GC CD GNSS run through by gnss_tick() while still busy (%d ticks)", g_gn_ticks);
    CHECK(g_gn_polls == 1 && g_gn_poll_at > R.rst_at, "the three integrity polls once, after the set-up");
    CHECK(R.tmode2 == 2 && R.tmode2_at > g_gn_poll_at, "the survey started last (after the settings and polls)");
    CHECK(!gnss_restart_busy(), "not busy once done");
    CHECK(gFreq.flush_requested, "the frequency averages flushed");
    CHECK(g_delays == 0 && g_vtds > 0, "in the task: vTaskDelay() only, never delay() (%d)", g_delays);
    const double took = (g_ms - t_ask) / 1000.0;
    CHECK(took < 30.0, "done in %.1f s", took);
    CHECK(OUT_SERIAL.count("GNSS restart: done in ") == 1 && OUT_SERIAL.count("UBX-CFG-RST sent") == 1, "said");
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("  limits: SVT 600 s, SVA 1.500 m") && rep_has("  now: surveying, "), "report: the limits and the survey");
    char want[64]; snprintf(want, sizeof want, "%s start, took ", name);
    CHECK(rep_has("GNSS restart (GR): last ") && rep_has(want) && rep_has("; 1 since boot"), "report: the restart (%s)", want);
}
static void gr_hot(void)  { scenario_gr(GNSS_START_HOT,  0x0000u, "hot"); }
static void gr_warm(void) { scenario_gr(GNSS_START_WARM, 0x0001u, "warm"); }
static void gr_cold(void) { scenario_gr(GNSS_START_COLD, 0xFFFFu, "cold"); }

static void limits(void)
{
    printf("a survey goes by the limits it was started with\n");
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    g_svin_min_s = 600u; g_svin_acc_mm = 1500u;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    const uint32_t t0 = Serial1.tmode2_at;
    g_svin_min_s = 60u; g_svin_acc_mm = 0u;              /* changed while it runs */
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("  limits: SVT 60 s, SVA 5.000 m (build default)"), "report: the new limits");
    CHECK(rep_has("  this survey runs to 600 s, 1.500 m - the new limits at the next"), "...and the survey's own");
    uint32_t done = 0;
    for (int s = 0; s < 1200 && g_svin_pending; s++) { g_ms += 1000u; ubx_poll_svin_step(); if (!g_svin_pending) done = g_ms; }
    CHECK(done && (done - t0) / 1000u >= 600u && (done - t0) / 1000u <= 620u,
          "complete at 600 s, not 60 (%u s)", (unsigned)((done - t0) / 1000u));
    CHECK(OUT_SERIAL.count("survey-in complete") == 1, "said once");
}

static void no_ubx(void)
{
    printf("GR on a receiver that has taken no UBX: set up again, not reset\n");
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    g_ubx_ok = false;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(Serial1.resets == 0, "no CFG-RST (%d)", Serial1.resets);
    CHECK(OUT_SERIAL.count("set up again, not reset") == 1, "said");
    CHECK(g_ubx_ok && Serial1.tmode2 == 2, "...and set up again all the same");
}

static void sv_off(void)
{
    printf("GR with SV 0: no survey after it\n");
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    g_svin_enabled = false;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(Serial1.resets == 1 && !Serial1.tmode && Serial1.tmode2 == 1, "reset, and no TMODE2 after it");
    CHECK(OUT_SERIAL.count("survey-in DISABLED") == 1 && !g_svin_pending, "said, nothing to monitor");
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("GNSS survey-in (SV): off - navigation mode"), "report: off");
}

static void tmode_var(void)
{
    printf("a receiver that takes only the older CFG-TMODE: the limit as a variance, mm^2\n");
    Serial1.old_tmode = true;
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    const Receiver &R = Serial1;
    CHECK(R.tmode1 == 1 && R.tmode2 == 0 && R.sv_min == 300u && R.sv_var == 25000000u,
          "boot: 300 s and (5000 mm)^2 = 25e6 mm^2 (%d: %u s, %u mm^2)", R.tmode1, R.sv_min, R.sv_var);
    CHECK(OUT_SERIAL.count("accepted CFG-TMODE (0x1D") == 1, "said");
    g_sched = taskSCHEDULER_RUNNING;
    g_svin_acc_mm = 100000u;                              /* SVA 100: 1e10 mm^2, past a u4 */
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(R.tmode1 == 2 && R.sv_var == 0xFFFFFFFFu, "SVA 100 after a GR: the most a u4 holds (%u)", R.sv_var);
    g_svin_acc_mm = 10u;                                  /* SVA 0.01 */
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(R.tmode1 == 3 && R.sv_var == 100u, "SVA 0.01: 100 mm^2 (%u)", R.sv_var);
    uint32_t done = 0; const uint32_t t0 = g_ms;
    for (int s = 0; s < 2000 && g_svin_pending; s++) { g_ms += 1000u; ubx_poll_svin_step(); if (!g_svin_pending) done = g_ms; }
    CHECK(done && (done - t0) / 1000u >= 300u, "the monitor reads it as 10 mm, and waits for it (%u s)",
          (unsigned)((done - t0) / 1000u));
}

/* ---- build 72: a receiver that lost its settings, set up again ---- */
static void lost_check(const char *when, const char *why_line, const char *why_report)
{
    CHECK(OUT_SERIAL.count(why_line) == 1, "%s: said why (%s)", when, why_line);
    CHECK(OUT_SERIAL.count("GNSS: setting the receiver up again as at boot") == 1, "%s: the set-up said", when);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1, "%s: and its end", when);
    CHECK(Serial1.resets == 0, "%s: no CFG-RST - it has restarted already (%d)", when, Serial1.resets);
    CHECK(g_gn_begin == 1, "%s: gpsdo_gnss.cpp told, as for GR (%d)", when, g_gn_begin);
    configured(when, 300u, 5000u);
    CHECK(!gnss_restart_busy() && gFreq.flush_requested, "%s: not busy after it, the averages flushed", when);
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("  set up again (lost settings): last ") && rep_has(why_report) && rep_has("; 1 since boot"),
          "%s: in the report (%s)", when, why_report);
    CHECK(rep_has("GNSS restart (GR): none since boot"), "%s: and GR's line unchanged", when);
}

static void lost_survey(void)
{
    printf("19.11: the receiver restarts 88 s into its survey, at the baud it keeps (38400)\n");
    Serial1.stored_baud = 38400u;
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    boot();
    CHECK(Serial1.monver_polls == 1 && g_id_reads == 1, "MON-VER asked at boot, its answer read (%d, %d)",
          Serial1.monver_polls, g_id_reads);
    CHECK(OUT_SERIAL.count("GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver") == 1,
          "what it is, said at boot");
    g_sched = taskSCHEDULER_RUNNING;
    task_run(87.0);
    CHECK(g_svin_pending && Serial1.tmode, "surveying at 87 s");
    gFreq.flush_requested = false;
    Serial1.restart_self();
    const uint32_t t_r = g_ms;
    task_run(30.0);
    lost_check("after it", "GNSS: the receiver has lost its settings - it stopped its survey-in without a position",
               "its survey-in had stopped");
    CHECK(OUT_SERIAL.count(T("the receiver has stopped its survey-in without a position (at 87 s)").c_str()) == 1,
          "the monitor said, with the survey's frozen time");
    const uint32_t t_s = OUT_SERIAL.first("GNSS: setting the receiver up again");
    CHECK(t_s - t_r < 6000u, "found within 6 s of the restart (%.1f s)", (t_s - t_r) / 1000.0);
    CHECK(Serial1.tmode2 == 2 && Serial1.tm_frames[1] == 0 && Serial1.tm_frames[2] == 0,
          "the survey started again with its generation's own message only (%d %d %d)",
          Serial1.tm_frames[0], Serial1.tm_frames[1], Serial1.tm_frames[2]);
    CHECK(Serial1.monver_polls == 2 && g_id_reads == 2, "what it is, read again with the set-up (%d, %d)",
          Serial1.monver_polls, g_id_reads);
    task_run(700.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1 && OUT_SERIAL.count("lost its settings") == 1,
          "once: nothing asked again in the 12 min after it");
}

static void gr_meanwhile(void)
{
    printf("lost during a calibration, then a GR: the GR does it all, nothing after the calibration\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    Serial1.stored_baud = 38400u;
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(30.0);
    g_calib_active = true;
    g_rx_restarted = true; Serial1.restart_self();
    task_run(20.0);
    CHECK(OUT_SERIAL.count("GNSS: it is set up again once the calibration is over") == 1, "the set-up waits");
    CHECK(gnss_restart_request(GNSS_START_HOT), "a GR is taken meanwhile");
    task_run(30.0);
    CHECK(OUT_SERIAL.count("GNSS restart: done in ") == 1, "the GR done");
    g_calib_active = false;
    task_run(60.0);
    CHECK(OUT_SERIAL.count("GNSS: setting the receiver up again") == 0, "no set-up after it: the GR was that");
    configured("after the GR", 300u, 5000u);
}

static void gone_and_back(void)
{
    printf("a receiver gone after boot and back 8 min later: looked for again 10 min after, found\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    Serial1.stored_baud = 38400u;
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(20.0);
    Serial1.restart_self();
    Serial1.quiet_until = g_ms + 480000u;      /* gone for 8 min */
    task_run(60.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1 && OUT_SERIAL.count("GPS baud detect failed") == 1,
          "set up once, and not found");
    CHECK(OUT_SERIAL.count("GNSS: it is set up again 10 min after the last time, in ") == 1,
          "still silent after it: asked again, for 10 min later");
    task_run(720.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 2, "set up again 10 min later (%d)",
          OUT_SERIAL.count("GNSS: set up again in "));
    configured("found", 300u, 5000u);
}

static void lost_baud(void)
{
    printf("a receiver that comes back at the 9600 it keeps: no NMEA, then the set-up again\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(20.0);
    Serial1.restart_self();
    task_run(40.0);
    lost_check("9600", "GNSS: the receiver has lost its settings - no NMEA from it for 10 s", "no NMEA for 10 s");
    const uint32_t t_l = OUT_SERIAL.first("no NMEA from it for 10 s");
    CHECK(OUT_SERIAL.first("GNSS: setting the receiver up again") >= t_l, "after 10 s of silence");
}

static void lost_uptime(void)
{
    printf("a restart told by its uptime, after the survey had finished: a new survey, not 'already in Time Mode'\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    Serial1.stored_baud = 38400u;
    g_svin_min_s = 60u;
    boot(60u);
    g_sched = taskSCHEDULER_RUNNING;
    task_run(200.0);
    CHECK(!g_svin_pending && OUT_SERIAL.count("survey-in complete") == 1, "the survey finished");
    gGps.time_mode = gGps.pos_valid = true;    /* build 74: the GPS task's, as it leaves them - Time Mode */
    Serial1.restart_self();
    g_rx_restarted = true;                     /* what gpsdo_gnss.cpp tells from NAV-STATUS */
    gFreq.flush_requested = false;
    task_run(30.0);
    CHECK(OUT_SERIAL.count("GNSS: the receiver has lost its settings - it has restarted (its uptime went back)") == 1,
          "said why");
    CHECK(Serial1.tmode && Serial1.tmode2 == 2 && g_svin_pending, "a new survey (%d)", Serial1.tmode2);
    CHECK(OUT_SERIAL.count(T("receiver now: survey valid=1 active=0").c_str()) == 1 &&
          OUT_SERIAL.count("already in Time Mode") == 0,
          "its old survey's valid=1 not taken for Time Mode: decided as after a restart");
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("it had restarted") && rep_has("; 1 since boot"), "in the report");
}

static void lost_twice(void)
{
    printf("lost again within 10 min: the set-up waits for the 10 min\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    Serial1.stored_baud = 38400u;
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(30.0);
    g_rx_restarted = true; Serial1.restart_self();
    task_run(20.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1, "the first set-up");
    const uint32_t t1 = OUT_SERIAL.first("GNSS: set up again in ");
    task_run(60.0);
    g_rx_restarted = true; Serial1.restart_self();
    task_run(60.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1, "not a second one a minute later");
    CHECK(OUT_SERIAL.count("GNSS: it is set up again 10 min after the last time, in ") == 1, "the wait said, once");
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("asked for - waiting"), "the report says it waits");
    task_run(480.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 2, "the second, 10 min after the first");
    uint32_t t2 = 0; int k = 0;
    for (auto &l : OUT_SERIAL.lines) if (l.second.find("GNSS: setting the receiver up again") != std::string::npos && ++k == 2) t2 = l.first;
    CHECK(t2 - t1 >= 600000u - 30000u, "...not before (%.0f s)", (t2 - t1) / 1000.0);
    configured("after the second", 300u, 5000u);
}

static void lost_calib(void)
{
    printf("lost during a calibration: set up again once it is over\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    Serial1.stored_baud = 38400u;
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(30.0);
    g_calib_active = true;
    g_rx_restarted = true; Serial1.restart_self();
    task_run(60.0);
    CHECK(OUT_SERIAL.count("GNSS: setting the receiver up again") == 0, "not while it calibrates");
    CHECK(OUT_SERIAL.count("GNSS: it is set up again once the calibration is over") == 1, "the wait said");
    g_calib_active = false;
    task_run(30.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1, "then at once");
    configured("after the calibration", 300u, 5000u);
}

static void not_timing(void)
{
    printf("a receiver that is not a timing one (NEO-M8N): no survey sent, at boot or after a set-up again\n");
    identity(8, GNSS_KIND_OTHER, "NEO-M8N-0", "SPG 3.01");
    Serial1.no_svin = true; Serial1.stored_baud = 38400u;
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    const Receiver &R = Serial1;
    CHECK(R.tm_frames[0] + R.tm_frames[1] + R.tm_frames[2] == 0, "no Time Mode frame of any kind (%d %d %d)",
          R.tm_frames[0], R.tm_frames[1], R.tm_frames[2]);
    CHECK(!g_svin_pending && !g_svin_active, "nothing to monitor");
    CHECK(OUT_SERIAL.count(T("not a timing receiver - no survey-in is sent to it").c_str()) == 1, "said");
    CHECK(R.timtp == 1 && R.dyn == 2 && g_ubx_ok, "set up otherwise as ever");
    g_sched = taskSCHEDULER_RUNNING;
    g_rx_restarted = true; Serial1.restart_self();
    task_run(30.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1 && R.tm_frames[0] + R.tm_frames[1] + R.tm_frames[2] == 0,
          "set up again, and still no survey");
    CHECK(OUT_SERIAL.count(T("not a timing receiver").c_str()) == 2, "said again");
}

static void by_generation(void)
{
    printf("the Time Mode message by generation: a u-blox 6 gets CFG-TMODE alone, an F9 CFG-VALSET alone\n");
    Serial1.old_tmode = true;                  /* takes CFG-TMODE, NAKs TMODE2 */
    identity(6, GNSS_KIND_UNKNOWN, "", "");
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(Serial1.tm_frames[0] == 0 && Serial1.tm_frames[1] == 1 && Serial1.tm_frames[2] == 0 && Serial1.tmode1 == 1,
          "u-blox 6: CFG-TMODE only, taken (%d %d %d)", Serial1.tm_frames[0], Serial1.tm_frames[1], Serial1.tm_frames[2]);
    CHECK(g_svin_pending, "and monitored");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.20");
    g_sched = taskSCHEDULER_RUNNING;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(Serial1.tm_frames[0] == 0 && Serial1.tm_frames[1] == 1 && Serial1.tm_frames[2] == 1,
          "an F9 after a GR: CFG-VALSET only (%d %d %d)", Serial1.tm_frames[0], Serial1.tm_frames[1], Serial1.tm_frames[2]);
    CHECK(Serial1.navsvin_polls >= 1, "...and asked NAV-SVIN, its own survey status (%d)", Serial1.navsvin_polls);
}

static void f9p(void)
{
    printf("a ZED-F9P (HPG firmware): no timing receiver, but it surveys in - tried, CFG-VALSET alone\n");
    identity(9, GNSS_KIND_UNKNOWN, "ZED-F9P", "HPG 1.32");
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(OUT_SERIAL.count("GPS: receiver ZED-F9P, firmware HPG 1.32 - u-blox F9, a survey-in is tried and its answer decides") == 1,
          "what it is, said");
    CHECK(Serial1.tm_frames[0] == 0 && Serial1.tm_frames[1] == 0 && Serial1.tm_frames[2] == 1,
          "CFG-VALSET only (%d %d %d)", Serial1.tm_frames[0], Serial1.tm_frames[1], Serial1.tm_frames[2]);
    CHECK(OUT_SERIAL.count("not a timing receiver") == 0, "not refused a survey for its firmware");
}

static void u6_not_6t(void)
{
    printf("a u-blox 6 that answers no TIM-SVIN and refuses CFG-TMODE: not a 6T, nothing monitored\n");
    identity(6, GNSS_KIND_UNKNOWN, "", "");
    Serial1.no_svin = true;
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(Serial1.tm_frames[0] == 0 && Serial1.tm_frames[1] == 1 && Serial1.tm_frames[2] == 0,
          "one CFG-TMODE, nothing else (%d %d %d)", Serial1.tm_frames[0], Serial1.tm_frames[1], Serial1.tm_frames[2]);
    CHECK(!g_svin_pending && OUT_SERIAL.count("refused, and no survey status from it - not a timing receiver") == 1,
          "not monitored, said");
}

static void unknown_identity(void)
{
    printf("no MON-VER answer: asked once at boot, then every message in turn, as before\n");
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(Serial1.monver_polls == 1, "MON-VER asked (%d)", Serial1.monver_polls);
    CHECK(OUT_SERIAL.count("GPS: no MON-VER answer - the receiver's generation is not known") == 1, "said");
    CHECK(Serial1.tmode2 == 1, "the survey started as before (TMODE2 first)");
    CHECK(OUT_SERIAL.count("GPS: receiver at boot: ") == 1 && OUT_SERIAL.count("LEA-T:") == 0 &&
          OUT_SERIAL.count("GNSS: receiver") == 0, "build 74: its lines start GPS:, not LEA-T: or GNSS:");
}

static void tunnel(void)
{
    printf("after the GPS tunnel: the uptime and the survey taken afresh\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(30.0);
    const int f0 = g_up_forgets;
    gps_tunnel_done();
    CHECK(g_up_forgets == f0 + 1 && !svin_seen_active, "forgotten (%d)", g_up_forgets - f0);
    Serial1.tmode = false;                     /* the survey stopped in the tunnel, by u-center */
    task_run(10.0);
    CHECK(OUT_SERIAL.count("stopped its survey-in") == 0, "a survey stopped in the tunnel is not 'lost'");
}

/* ---- build 72: the receiver found at every standard rate, 9600 to 115200 ---- */
static void found_at(uint32_t b)
{
    printf("a receiver at %u baud: found at it, MON-VER read at it, then 38400\n", b);
    Serial1.stored_baud = Serial1.baud = b;
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    boot();
    char l[48]; snprintf(l, sizeof l, "GPS: NMEA traffic at %u", b);
    CHECK(OUT_SERIAL.count(l) == 1 && OUT_SERIAL.count(" traffic at ") == 1, "%u: found by listening, at its rate", b);
    CHECK(OUT_SERIAL.count("No GPS response") == 0 && OUT_SERIAL.count("GPS detected at") == 0, "%u: no poll needed", b);
    CHECK(Serial1.monver_polls == 1 && g_id_reads == 1, "%u: MON-VER asked, and read at %u (%d, %d)", b, b,
          Serial1.monver_polls, g_id_reads);
    CHECK(OUT_SERIAL.count("GPS: receiver LEA-M8T-0, firmware TIM 1.10 - u-blox M8, a timing receiver") == 1,
          "%u: what it is, said", b);
    CHECK(Serial1.tm_frames[0] == 1 && Serial1.tm_frames[1] + Serial1.tm_frames[2] == 0,
          "%u: its generation's Time Mode message only", b);
    CHECK(Serial1.navsvin_polls == 0, "%u: an M8 asked TIM-SVIN only (%d NAV-SVIN)", b, Serial1.navsvin_polls);
    CHECK(OUT_SERIAL.count("GPS: now at 38400 baud") == (b == 38400u ? 0 : 1), "%u: switched to 38400 if not at it", b);
}
static void at_9600(void)   { found_at(9600u); }
static void at_19200(void)  { found_at(19200u); }
static void at_38400(void)  { found_at(38400u); }
static void at_57600(void)  { found_at(57600u); }
static void at_115200(void) { found_at(115200u); }

static void ubx_only(void)
{
    printf("a receiver at 57600 that sends only UBX, five times a second: found by listening, a UBX frame\n");
    Serial1.stored_baud = Serial1.baud = 57600u;
    for (bool &e : Serial1.nmea) e = false;
    Serial1.ubx_period = 200u;
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(OUT_SERIAL.count("GPS: UBX traffic at 57600") == 1 && OUT_SERIAL.count(" traffic at ") == 1,
          "found at 57600, by its own UBX");
    CHECK(Serial1.host_baud == 38400u && Serial1.baud == 38400u && Serial1.dyn == 2 && Serial1.timtp == 1 && Serial1.tmode,
          "set up, at 38400");
}

static void late(void)
{
    printf("a receiver at 9600 that comes up 3 s after the board, NMEA five times a second: not taken at 38400\n");
    Serial1.quiet_until = g_ms + 3000u;          /* past the sweep's turn at 9600 */
    Serial1.nmea_period = 200u;
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(OUT_SERIAL.count(" traffic at ") == 0, "not heard in the sweep");
    CHECK(OUT_SERIAL.count("No GPS response at 38400") == 1 && OUT_SERIAL.count("GPS detected at 9600") == 1 &&
          OUT_SERIAL.count("GPS detected at") == 1, "its garbage at 38400 not taken for an answer; found at 9600");
    CHECK(Serial1.host_baud == 38400u && Serial1.baud == 38400u && Serial1.tmode, "set up, at 38400");
}

static void switch_refused(void)
{
    printf("a receiver at 9600 that ignores PUBX,41, NMEA five times a second: the switch found refused\n");
    Serial1.no_pubx = true;
    Serial1.nmea_period = 200u;
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    CHECK(OUT_SERIAL.count("GPS: baud switch failed, reverting") == 1 && OUT_SERIAL.count("GPS: now at 38400") == 0,
          "its 9600 heard at 38400 not taken for an answer");
    CHECK(Serial1.host_baud == 9600u && Serial1.baud == 9600u, "both ends at 9600 (%u, %u)", Serial1.host_baud, Serial1.baud);
    CHECK(Serial1.tmode && Serial1.dyn == 2 && Serial1.timtp == 1, "set up at 9600");
    g_sched = taskSCHEDULER_RUNNING;
    task_run(60.0);
    CHECK(OUT_SERIAL.count("lost its settings") == 0, "its NMEA heard: nothing lost");
}

static void back_at(uint32_t b)
{
    printf("a receiver at 38400 that comes back at %u after a restart of its own: found there, set up again\n", b);
    Serial1.stored_baud = Serial1.baud = 38400u;
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    boot();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(20.0);
    Serial1.stored_baud = b;                   /* what it keeps now */
    Serial1.restart_self();
    task_run(40.0);
    lost_check("back", "GNSS: the receiver has lost its settings - no NMEA from it for 10 s", "no NMEA for 10 s");
    char l[48]; snprintf(l, sizeof l, "GPS: NMEA traffic at %u", b);
    CHECK(OUT_SERIAL.count(l) == 1, "found at %u", b);
    CHECK(Serial1.monver_polls == 2 && g_id_reads == 2, "what it is, read again (%d, %d)", Serial1.monver_polls, g_id_reads);
}
static void back_9600(void)   { back_at(9600u); }
static void back_19200(void)  { back_at(19200u); }
static void back_57600(void)  { back_at(57600u); }
static void back_115200(void) { back_at(115200u); }

static void report_idle(void)
{
    printf("the report before any GR\n");
    boot();
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("GNSS survey-in (SV): on") && rep_has("  limits: SVT 300 s (build default), SVA 5.000 m (build default)"),
          "the build's limits, said as such");
    CHECK(rep_has("GNSS restart (GR): none since boot"), "no restart yet");
    for (auto &l : g_rep) CHECK(l.find("Lat") == std::string::npos && l.find("Lon") == std::string::npos, "no position in: %s", l.c_str());
}

/* ---- build 74: the check after a restart, by what the receiver says after it ---- */
static void surveyed(void)
{
    g_svin_min_s = 60u;
    g_sched = taskSCHEDULER_NOT_STARTED;
    gpsdo_gps_init();
    g_sched = taskSCHEDULER_RUNNING;
    task_run(200.0);
    CHECK(!g_svin_pending && Serial1.sv_valid(), "the survey at boot finished (%d, %d)", g_svin_pending, Serial1.sv_valid());
    CHECK(OUT_SERIAL.last(T("receiver at boot: ").c_str()).find(", fix 3D") != std::string::npos,
          "boot: NAV-STATUS answered, a second after the poll (%s)", OUT_SERIAL.last(T("receiver at boot: ").c_str()).c_str());
}

static void gr_stale(uint8_t gen)
{
    printf("25.11, u-blox %u: a GR, the GPS task's flags still at Time Mode from before it, the receiver navigating after: a survey\n", gen);
    if (gen == 6) { Serial1.old_tmode = true; identity(6, GNSS_KIND_UNKNOWN, "", ""); }
    else identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    surveyed();
    gGps.time_mode = gGps.pos_valid = true;    /* not refreshed while the GPS task runs the restart */
    const int tm0 = Serial1.tm_frames[0] + Serial1.tm_frames[1];
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    const std::string now = OUT_SERIAL.last(T("receiver now: ").c_str());
    CHECK(OUT_SERIAL.count(gen == 6 ? "u-blox 6: receiver now: " : "LEA-M8T: receiver now: ") == 1 &&
          OUT_SERIAL.count("LEA-T:") == 0, "build 74: its lines start with its name, not LEA-T:");
    CHECK(now.find(", fix 3D") != std::string::npos, "after it: NAV-STATUS answered - it navigates (%s)", now.c_str());
    CHECK(OUT_SERIAL.count("already in Time Mode") == 0, "not taken for Time Mode");
    CHECK(Serial1.tm_frames[0] + Serial1.tm_frames[1] == tm0 + 1 && Serial1.tmode && g_svin_pending,
          "a survey started after it, and monitored (%d frames)", Serial1.tm_frames[0] + Serial1.tm_frames[1] - tm0);
    CHECK(OUT_SERIAL.count("SVT / SVA have changed") == 0, "the limits unchanged, not said to have changed");
}
static void gr_stale_6(void) { gr_stale(6); }
static void gr_stale_8(void) { gr_stale(8); }

static void gr_nofix_yet(void)
{
    printf("a receiver with its fix not back yet at the check: asked again, then a survey\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    surveyed();
    gGps.time_mode = gGps.pos_valid = true;
    Serial1.navst_lat = 2500u;                 /* never in the window: no answer at all */
    const uint32_t t0 = g_ms;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(OUT_SERIAL.last(T("receiver now: ").c_str()).find(", no fix status") != std::string::npos,
          "no NAV-STATUS answer in 2 s: no fix status");
    CHECK(OUT_SERIAL.count("already in Time Mode") == 0 && Serial1.tmode2 == 2,
          "no answer, the NMEA no Time Mode since the reset (HDOP 99.99 without a fix): a survey");
    CHECK((g_ms - t0) / 1000u < 30u, "done in %u s", (unsigned)((g_ms - t0) / 1000u));
}

static void gr_f9t(void)
{
    printf("Dan's ZED-F9T, which keeps Time Mode through a GR: kept - unless SVT / SVA have changed since its survey\n");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.20");
    Serial1.f9 = true; Serial1.keeps_tmode = true;
    surveyed();
    Receiver &R = Serial1;
    CHECK(R.valset == 1 && R.valset_off == 0, "boot: the survey by CFG-VALSET (%d)", R.valset);
    CHECK(OUT_SERIAL.count("ZED-F9T: accepted CFG-VALSET (F9T/Gen9)") == 1 && OUT_SERIAL.count("LEA-T:") == 0,
          "build 74: a ZED-F9T's lines start ZED-F9T:, not LEA-T:");
    const uint32_t t0 = R.sv_t0;
    gGps.time_mode = gGps.pos_valid = true;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(OUT_SERIAL.last(T("receiver now: ").c_str()).find(", fix time-only") != std::string::npos,
          "GR 1: NAV-STATUS answered - a time-only fix (%s)", OUT_SERIAL.last(T("receiver now: ").c_str()).c_str());
    CHECK(OUT_SERIAL.count(T("already in Time Mode (time-only fix) - not restarting it").c_str()) == 1 &&
          R.valset == 1 && R.sv_t0 == t0 && R.tmode, "GR 1, the limits as they were: Time Mode kept, no survey");
    task_run(30.0);
    g_svin_min_s = 600u; task_run(5.0); g_svin_min_s = 60u;  /* SVT 600, then back to 60 */
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(OUT_SERIAL.count(T("already in Time Mode (time-only fix) - not restarting it").c_str()) == 2 &&
          R.valset == 1 && R.valset_off == 0, "GR 2, SVT changed and changed back: kept");
    task_run(30.0);
    g_svin_min_s = 600u;                       /* SVT 600 - Dan's SVT 86400 */
    task_run(5.0);
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(OUT_SERIAL.count(T("in Time Mode, but SVT / SVA have changed - a new survey-in to them").c_str()) == 1,
          "GR 3, SVT changed: said why");
    CHECK(R.valset_off == 1 && R.valset == 2 && R.valset_off_at > R.rst_at && R.valset_at > R.valset_off_at,
          "...out of Time Mode first (CFG-TMODE-MODE 0), then the survey (%d, %d)", R.valset_off, R.valset);
    CHECK(R.tmode && R.sv_min == 600u && R.sv_t0 > R.rst_at && !R.sv_valid() && g_svin_pending,
          "a new survey, to 600 s, monitored (%u s)", R.sv_min);
    CHECK(OUT_SERIAL.count(T("Time Mode off first").c_str()) == 1, "the step said");
    task_run(30.0);
    CHECK(g_svin_pending && OUT_SERIAL.count(T("survey-in complete").c_str()) == 1,
          "build 75: 30 s on, still following it - the old survey's flags in its first answer did not end it");
    const int vs = R.valset_same;
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(OUT_SERIAL.count("SVT / SVA have changed") == 1 && R.valset_off == 1,
          "GR 4, the limits those of the survey under way: nothing said, no MODE 0");
    CHECK(R.valset_same == vs + 1 && g_svin_pending, "...its survey (navigating) sent on as before, monitored");
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("  limits: SVT 600 s"), "report: the limits");
}

static void gr_f9t_done(void)
{
    printf("an F9 whose first answers after a survey anew carry the last one's flags: the new survey followed to its end\n");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.01");
    Serial1.f9 = true; Serial1.keeps_tmode = true;
    surveyed();
    Receiver &R = Serial1;
    gGps.time_mode = gGps.pos_valid = true;
    task_run(30.0);
    g_svin_min_s = 600u; task_run(5.0);
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(R.valset_off == 1 && R.valset == 2 && R.sv_min == 600u, "out of Time Mode, the survey to 600 s sent");
    const uint32_t t0 = R.sv_t0;
    task_run(300.0);
    CHECK(g_svin_pending && OUT_SERIAL.count(T("survey-in complete").c_str()) == 1 && !R.sv_valid(),
          "at 300 s: surveying, followed (%u s)", R.sv_dur());
    task_run(330.0);
    CHECK(!g_svin_pending && OUT_SERIAL.count(T("survey-in complete").c_str()) == 2 && R.sv_valid() &&
          R.sv_t0 == t0, "past 600 s: done, as the receiver says (%u s)", R.sv_dur());
    CHECK(OUT_SERIAL.count("no new survey-in under way") == 0, "...and not given up on");
}

static void f9_ignores(void)
{
    printf("an F9 that ACKs the survey after MODE 0 and starts none: said so after a minute, not taken for Time Mode\n");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.01");
    Serial1.f9 = true; Serial1.keeps_tmode = true;
    surveyed();
    Receiver &R = Serial1;
    gGps.time_mode = gGps.pos_valid = true;
    task_run(30.0);
    R.ignore_mode1 = true;
    g_svin_min_s = 600u; task_run(5.0);
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(R.valset_off == 1 && R.valset == 2 && !R.tmode, "MODE 0, then the survey ACKed - and nothing started");
    task_run(30.0);
    CHECK(g_svin_pending && OUT_SERIAL.count(T("survey-in complete").c_str()) == 1,
          "30 s on: still waiting for it, its old flags not taken for the end");
    task_run(60.0);
    CHECK(!g_svin_pending && OUT_SERIAL.count(T("no new survey-in under way - only the last one's flags; navigation mode (GR to try again)").c_str()) == 1,
          "after a minute: said so, and stopped");
    CHECK(OUT_SERIAL.count(T("survey-in complete").c_str()) == 1, "...never called complete");
    gGps.time_mode = false;
    g_rep.clear(); gnss_survey_report(rep);
    CHECK(rep_has("  now: no survey under way - navigation mode"), "report: navigation mode");
}

/* The largest dur any "svin dur=" or "receiver ... survey" line has said
 * (build 75): iTOW read for it shows as some 380 million seconds. */
static uint32_t max_dur_said(void)
{
    uint32_t m = 0;
    for (auto &l : OUT_SERIAL.lines) {
        const size_t at = l.second.find(" dur=");
        if (at != std::string::npos) { const uint32_t d = (uint32_t)strtoul(l.second.c_str() + at + 5, nullptr, 10); if (d > m) m = d; }
    }
    return m;
}

static void f9_navsvin(void)
{
    printf("26.11, Dan's ZED-F9T, NAV-SVIN answered inside the window every time: read where u-blox puts it, the survey followed to its end\n");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.01");
    Serial1.f9 = true; Serial1.keeps_tmode = true;
    Receiver &R = Serial1;
    R.navsvin_lat = 150u;                      /* every answer inside the 500 ms */
    surveyed();
    CHECK(R.valset == 1 && OUT_SERIAL.count("already in Time Mode") == 0,
          "boot: a survey by CFG-VALSET, not 'already in Time Mode' (%d)", R.valset);
    CHECK(OUT_SERIAL.last(T("receiver at boot: ").c_str()).find("survey valid=0 active=0 dur=0s") != std::string::npos,
          "boot: the check read NAV-SVIN's own numbers (%s)", OUT_SERIAL.last(T("receiver at boot: ").c_str()).c_str());
    CHECK(R.navsvin_answers >= 50 && R.timsvin_polls <= 2,
          "the monitor went by NAV-SVIN (%d answers, %d TIM-SVIN polls)", R.navsvin_answers, R.timsvin_polls);
    gGps.time_mode = gGps.pos_valid = true;
    task_run(30.0);
    g_svin_min_s = 600u; g_svin_acc_mm = 1000u; task_run(5.0);
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(R.tmode && R.sv_min == 600u && g_svin_pending, "GR, SVT changed: a survey to 600 s, monitored");
    task_run(300.0);
    CHECK(g_svin_pending && OUT_SERIAL.count(T("survey-in complete").c_str()) == 1,
          "at 300 s: surveying, followed (%u s) - not ended by a flag read in the wrong place", R.sv_dur());
    const std::string l = OUT_SERIAL.last(T("svin dur=").c_str());
    const size_t at = l.find("dur=");
    const uint32_t ld = at == std::string::npos ? 0u : (uint32_t)strtoul(l.c_str() + at + 4, nullptr, 10);
    char want[64]; snprintf(want, sizeof want, "acc=%umm", (unsigned)(8000u * 100u / (ld + 100u)));
    CHECK(g_svin_dur + 2u >= R.sv_dur() && g_svin_dur <= R.sv_dur() && l.find(want) != std::string::npos,
          "...its seconds and accuracy as the receiver has them (%u s, %s)", (unsigned)g_svin_dur, l.c_str());
    task_run(430.0);                           /* 1 m at 700 s, in this receiver */
    CHECK(!g_svin_pending && OUT_SERIAL.count(T("survey-in complete (valid flag)").c_str()) == 2 && R.sv_valid(),
          "past 600 s and under 1 m: done, as the receiver says (%u s)", R.sv_dur());
    CHECK(max_dur_said() < 1000u, "no line said a dur it does not have (at most %u s)", max_dur_said());
}

static void f9_day(void)
{
    printf("Dan's SVT 86400 on a ZED-F9T, NAV-SVIN with its next solution: the survey's seconds past 65535, followed to 86400\n");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.01");
    Serial1.f9 = true; Serial1.keeps_tmode = true;
    Receiver &R = Serial1;
    surveyed();
    gGps.time_mode = gGps.pos_valid = true;
    task_run(30.0);
    g_svin_min_s = 86400u; g_svin_acc_mm = 1000u; task_run(5.0);
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(R.tmode && R.sv_min == 86400u && R.sv_acc == 1000u && g_svin_pending, "GR: a survey to 86400 s and 1 m, monitored");
    task_run(600.0);
    CHECK(g_svin_pending && OUT_SERIAL.count(T("survey-in complete").c_str()) == 1 && R.navsvin_answers > 0,
          "10 min on, under 1 m, NAV-SVIN read (%d answers): still followed (%u s, %u mm)",
          R.navsvin_answers, R.sv_dur(), R.sv_acc_now());
    {
        const int tp0 = g_timtp_read, sent0 = R.timtp_sent;
        task_run(60.0);
        const int tp = g_timtp_read - tp0, sent = R.timtp_sent - sent0;
        CHECK(sent >= 58 && tp >= sent - 1, "a minute of the survey: every TIM-TP read, qErr kept (%d of %d)", tp, sent);
    }
    R.sv_t0 -= 65000000u;                      /* 65000 s on, in a moment */
    task_run(60.0);
    CHECK(g_svin_pending && g_svin_dur > 65535u && g_svin_dur + 2u >= R.sv_dur(),
          "past 65535 s: the seconds as they are, not wrapped (%u s)", (unsigned)g_svin_dur);
    g_rep.clear(); gnss_survey_report(rep);
    char want[48]; snprintf(want, sizeof want, "  now: surveying, %u s, ", (unsigned)g_svin_dur);
    CHECK(rep_has(want), "report: %s", want);
    R.sv_t0 -= 20800000u;                      /* and to 86400 s */
    task_run(30.0);
    CHECK(!g_svin_pending && OUT_SERIAL.count(T("survey-in complete (valid flag)").c_str()) == 2 && R.sv_valid() &&
          R.sv_dur() >= 86400u, "at 86400 s: done (%u s)", R.sv_dur());
    CHECK(max_dur_said() < 90000u, "no line said a dur it does not have (at most %u s)", max_dur_said());
}

static void m8t_next_solution(void)
{
    printf("26.11, Marek's LEA-M8T: TIM-SVIN answered with the next navigation solution - a GR's survey followed at every phase of the polls, every TIM-TP read meanwhile\n");
    identity(8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10");
    surveyed();
    Receiver &R = Serial1;
    int followed = 0, tp_kept = 0;
    for (int k = 0; k < 10; k++) {
        task_run(5.0);
        const int svin0 = OUT_SERIAL.count(T("svin dur=").c_str());
        gnss_restart_request(GNSS_START_HOT); gps_task_pass();
        /* The restart ends just after a second's NMEA - it waits for the
         * receiver's - so the polls after it start at one point of the
         * second; here a k tenths later each time. */
        g_ms += 100u * (uint32_t)k;
        const int tp0 = g_timtp_read, sent0 = R.timtp_sent;
        task_run(40.0);
        const int got = OUT_SERIAL.count(T("svin dur=").c_str()) - svin0;
        const int tp = g_timtp_read - tp0, sent = R.timtp_sent - sent0;
        if (g_svin_pending && got >= 35) followed++;
        else printf("    phase %d: %d answers in 40 s, monitor %s\n", k, got, g_svin_pending ? "on" : "off");
        if (sent >= 38 && tp >= sent - 1) tp_kept++;
        else printf("    phase %d: %d of %d TIM-TP read\n", k, tp, sent);
    }
    CHECK(followed == 10 && OUT_SERIAL.count("no TIM-SVIN/NAV-SVIN response") == 0,
          "10 GRs, each at another point of the second: every survey followed (%d of 10)", followed);
    CHECK(tp_kept == 10, "...and every TIM-TP that came meanwhile read - qErr kept (%d of 10)", tp_kept);
}

static void lost_f9t(void)
{
    printf("a ZED-F9T that restarts by itself and keeps Time Mode: kept, even with SVT / SVA changed - they wait for a GR\n");
    identity(9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.20");
    Serial1.f9 = true; Serial1.keeps_tmode = true; Serial1.stored_baud = 38400u;
    surveyed();
    Receiver &R = Serial1;
    g_svin_min_s = 600u;
    task_run(5.0);
    gGps.time_mode = gGps.pos_valid = true;
    R.restart_self(); g_rx_restarted = true;
    task_run(30.0);
    CHECK(OUT_SERIAL.count("GNSS: set up again in ") == 1, "set up again");
    CHECK(OUT_SERIAL.count(T("already in Time Mode (time-only fix) - not restarting it").c_str()) == 1 &&
          OUT_SERIAL.count("SVT / SVA have changed") == 0 && R.valset == 1 && R.valset_off == 0,
          "Time Mode kept, no survey to the new limits");
    gnss_restart_request(GNSS_START_HOT); gps_task_pass();
    CHECK(OUT_SERIAL.count("SVT / SVA have changed") == 1 && R.valset_off == 1 && R.valset == 2 && R.sv_min == 600u,
          "the GR after it: the survey to them");
}

#include <sys/wait.h>
#include <unistd.h>
int main()
{
    void (*sc[])(void) = { gr_hot, gr_warm, gr_cold, limits, no_ubx, sv_off, tmode_var, report_idle,
                           lost_survey, lost_baud, lost_uptime, lost_twice, lost_calib, not_timing,
                           by_generation, u6_not_6t, unknown_identity, tunnel,
                           at_9600, at_19200, at_38400, at_57600, at_115200, ubx_only, late, switch_refused,
                           back_9600, back_19200, back_57600, back_115200, gr_meanwhile, gone_and_back, f9p,
                           gr_stale_6, gr_stale_8, gr_nofix_yet, gr_f9t, gr_f9t_done, f9_ignores, lost_f9t,
                           f9_navsvin, f9_day, m8t_next_solution };
    int pass = 0, total = 0;
    for (auto fn : sc) {
        int fd[2];
        if (pipe(fd) != 0) return 2;
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            fn();
            if (g_fail) OUT_SERIAL.dump();
            fflush(stdout);
            int r[2] = { g_pass, g_fail };
            if (write(fd[1], r, sizeof r) != (ssize_t)sizeof r) _exit(2);
            _exit(0);
        }
        int r[2] = { 0, 1 };
        if (read(fd[0], r, sizeof r) != (ssize_t)sizeof r) { r[0] = 0; r[1] = 1; }
        waitpid(pid, nullptr, 0);
        close(fd[0]); close(fd[1]);
        pass += r[0]; total += r[0] + r[1];
    }
    printf("gpsrestart: %d/%d\n", pass, total);
    return pass == total ? 0 : 1;
}
