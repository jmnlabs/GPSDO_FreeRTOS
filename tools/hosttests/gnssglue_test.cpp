/* gnssglue_test.cpp - build 72's GNSS integrity and receiver settings as the
 * GPS task runs them: gpsdo_gnss.cpp, the file itself, every pass, against
 * three simulated receivers that answer the way the real ones do - with
 * their MON-VER, and through a restart (GR) that makes them forget.
 *
 *   M8T    legacy messages: answers the CFG polls, ACKs CFG-NAV5 / NAVX5 /
 *          TP5 / GNSS, NAKs CFG-VALSET and CFG-VALGET, has no MON-RF
 *   F9T    NAKs the legacy CFG-* writes and ignores their polls, answers
 *          CFG-VALGET, ACKs CFG-VALSET, sends MON-RF with two RF blocks
 *   6T     like the M8T, but no CFG-GNSS (GPS only), MON-HW in its 68-byte
 *          u-blox 6 layout and no spoofing detector
 *   MUTE   takes UBX but answers none of the integrity polls
 *
 * As the real ones do, they ACK a CFG poll a few ms after its answer, and the
 * M8T refuses a CFG-GNSS that asks for more than three major systems. The PPS
 * edge's window (ltic_quiet_now()) is on: nothing may go out in it.
 *
 * The receiver keeps its settings, so what the firmware did to it is read
 * back, not inferred. The first check is the one the whole design rests on:
 * with nothing set, nothing is written to any of them.
 *
 * Build 73: what MON-VER says of the generation counts while no answer has
 * said it - a receiver nothing is written to is named in the report, and a
 * u-blox 6 that refuses CFG-GNSS is sent no CFG-VALSET.
 *
 * Build 75: the signals (GSIG). The F9T has the per-signal keys of a
 * ZED-F9T-00B - L1, L2 and QZSS L1S - or with l5 those of an L1/L5 one, and
 * runs its default set; a CFG-VALGET with a key it does not have is refused
 * whole, and so is a CFG-VALSET that would leave a band on without its
 * system's L1 signal. A change of signals sets its uptime back, as the
 * GNSS subsystem's reset does. */
#include "Arduino.h"
#include "gpsdo_state.h"

uint32_t g_ms = 1000u;
Uart     Serial1;
Console  OUT_SERIAL;
int g_sched = taskSCHEDULER_RUNNING, g_suspends = 0;
volatile bool g_svin_pending = false;
/* The window before a PPS edge, as on the board: 150 ms before the second to
 * 2 ms after it. */
static bool s_quiet_on = true;
static bool in_window(uint32_t ms) { const uint32_t r = ms % 1000u; return r >= 850u || r < 2u; }
bool ltic_quiet_now(void) { return s_quiet_on && in_window(g_ms); }

#include "gpsdo_ubx_mon_core.cpp"
#include "gpsdo_gnss.cpp"

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { M8T, F9T, R6T, MUTE };
/* build 75: the per-signal keys and their bits, for the simulated F9T */
static const struct { uint32_t k; uint16_t b; } SIGK[16] = {
    { UBXM_K_GPS_L1CA, UBXM_SIG_GPS_L1CA }, { UBXM_K_GPS_L2C, UBXM_SIG_GPS_L2C }, { UBXM_K_GPS_L5, UBXM_SIG_GPS_L5 },
    { UBXM_K_SBAS_L1CA, UBXM_SIG_SBAS_L1CA }, { UBXM_K_GAL_E1, UBXM_SIG_GAL_E1 }, { UBXM_K_GAL_E5A, UBXM_SIG_GAL_E5A },
    { UBXM_K_GAL_E5B, UBXM_SIG_GAL_E5B }, { UBXM_K_BDS_B1, UBXM_SIG_BDS_B1 }, { UBXM_K_BDS_B2, UBXM_SIG_BDS_B2 },
    { UBXM_K_BDS_B2A, UBXM_SIG_BDS_B2A }, { UBXM_K_QZSS_L1CA, UBXM_SIG_QZSS_L1CA }, { UBXM_K_QZSS_L1S, UBXM_SIG_QZSS_L1S },
    { UBXM_K_QZSS_L2C, UBXM_SIG_QZSS_L2C }, { UBXM_K_QZSS_L5, UBXM_SIG_QZSS_L5 }, { UBXM_K_GLO_L1, UBXM_SIG_GLO_L1 },
    { UBXM_K_GLO_L2, UBXM_SIG_GLO_L2 } };
static int sigk(uint32_t key) { for (int j = 0; j < 16; j++) if (SIGK[j].k == key) return j; return -1; }
/* no band on without its system's L1 signal */
static bool sig_valid(uint16_t m)
{
    static const uint16_t P[5] = { UBXM_SIG_GPS_L1CA, UBXM_SIG_GAL_E1, UBXM_SIG_GLO_L1, UBXM_SIG_BDS_B1, UBXM_SIG_QZSS_L1CA };
    static const uint16_t X[5] = { UBXM_SIG_GPS_L2C | UBXM_SIG_GPS_L5, UBXM_SIG_GAL_E5A | UBXM_SIG_GAL_E5B, UBXM_SIG_GLO_L2,
                                   UBXM_SIG_BDS_B2 | UBXM_SIG_BDS_B2A, UBXM_SIG_QZSS_L1S | UBXM_SIG_QZSS_L2C | UBXM_SIG_QZSS_L5 };
    for (int i = 0; i < 5; i++) if ((m & X[i]) && !(m & P[i])) return false;
    return true;
}
struct Rx {
    int kind = M8T;
    int8_t elev = 5; uint8_t cno = 6; int16_t cable = 50; int32_t user = 0; uint8_t sys = 0x23;   /* GPS SBAS QZSS */
    uint8_t ant = UBXM_ANT_OK, jam = UBXM_JAM_OK, spoof = UBXM_SPOOF_NONE;
    bool nak_navx5 = false;               /* refuses a CFG-NAVX5 write       */
    uint32_t ans_ms = 60u;                   /* ms to an integrity poll's answer */
    int writes = 0;                       /* settings frames accepted        */
    int set_frames = 0;                   /* settings frames received at all */
    int polls = 0;
    int antrep = 0;                       /* antenna reports sent: MON-HW, or MON-RF on an F9T */
    int monver = 0;                       /* MON-VER polls answered          */
    bool monver_bad = false;              /* ...with a checksum that is wrong */
    uint32_t up0 = 0;                     /* when it started: msss = g_ms - up0 (build 72) */
    bool spg = false;                     /* an M8 with navigation firmware: a NEO-M8N */
    bool gnss_restarts = false;           /* a CFG-GNSS written sets its uptime back */
    /* build 75: an F9T's signals (UBXM_SIG_*) and the per-signal keys it has */
    bool l5 = false;                      /* an L1/L5 F9T, not an L1/L2 one  */
    uint16_t sig = 0, sig_keys = 0;
    uint16_t sig_own(void) const {        /* its default set, as u-blox ships it */
        return l5 ? (uint16_t)(UBXM_SIG_L1 | UBXM_SIG_GAL_E5A | UBXM_SIG_BDS_B2A | UBXM_SIG_QZSS_L5)
                  : (uint16_t)(UBXM_SIG_L1 | UBXM_SIG_L2);
    }
    uint16_t sig_have(void) const {
        return (uint16_t)(UBXM_SIG_L1 | UBXM_SIG_AUG | (l5 ? UBXM_SIG_L5 : UBXM_SIG_L2));
    }
    /* back to what it keeps in its own storage, as after a reset */
    void forget(void) {
        elev = (kind == F9T) ? 10 : 5; cno = 6; cable = 50; user = 0;
        sys = (kind == F9T) ? 0x6D : 0x23;
        if (kind == F9T) { sig = sig_own(); sig_keys = sig_have(); }
    }
    ubxm_parser_t p;
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> out;   /* (due ms, bytes) */
    size_t seen = 0;
    void send(uint8_t c, uint8_t i, const uint8_t *pl, uint16_t n, uint32_t after = 60u) {
        static uint8_t f[600]; uint16_t k = ubxm_frame(f, sizeof f, c, i, pl, n);
        if (monver_bad && c == 0x0A && i == 0x04 && k) f[k - 1] ^= 0x5A;
        out.push_back({g_ms + after, std::vector<uint8_t>(f, f + k)});
    }
    void ack(uint8_t c, uint8_t i, bool ok, uint32_t after = 60u) { uint8_t pl[2] = { c, i }; send(0x05, ok ? 0x01 : 0x00, pl, 2, after); }
    /* a CFG poll answered: the answer, then the poll's own ACK 30 ms later */
    void answer(uint8_t i, const uint8_t *q, uint16_t n) { send(6, i, q, n); ack(6, i, true, 90u); }
    static void p16(uint8_t *q, uint16_t v) { q[0] = (uint8_t)v; q[1] = (uint8_t)(v >> 8); }
    static void p32(uint8_t *q, uint32_t v) { for (int j = 0; j < 4; j++) q[j] = (uint8_t)(v >> (8 * j)); }
    void frame(void) {
        const uint8_t c = p.cls, i = p.id; const uint16_t n = p.len; const uint8_t *pl = p.pl;
        const bool legacy = (kind != F9T);
        if (kind == MUTE && (c == 0x0A || c == 0x01)) { polls++; return; }
        if (c == 0x0A && i == 0x04 && n == 0) {                       /* MON-VER poll */
            polls++; monver++;
            /* what each one says: software, hardware, extensions (30 each) */
            static const char *const M8[] = { "ROM CORE 3.01 (107888)", "00080000", "FWVER=TIM 1.10",
                "PROTVER=22.00", "MOD=LEA-M8T-0", "FIS=0xEF4015 (100111)", "GPS;GLO;GAL;BDS", "SBAS;IMES;QZSS", nullptr };
            static const char *const F9[] = { "EXT CORE 1.00 (f10c36)", "00190000", "ROM BASE 0x118B2060",
                "FWVER=TIM 2.20", "PROTVER=29.20", "MOD=ZED-F9T", "GPS;GLO;GAL;BDS", "SBAS;QZSS", "NAVIC", nullptr };
            static const char *const U6[] = { "7.03 (45970)", "00040007", "PROTVER 14.00", nullptr };
            static const char *const N8[] = { "ROM CORE 3.01 (107888)", "00080000", "FWVER=SPG 3.01",
                "PROTVER=18.00", "MOD=NEO-M8N-0", "GPS;GLO;GAL;BDS", "SBAS;IMES;QZSS", nullptr };
            const char *const *s = (kind == F9T) ? F9 : (kind == R6T) ? U6 : spg ? N8 : M8;
            uint8_t q[40 + 30 * 10] = {0}; uint16_t k = 0;
            for (int j = 0; s[j]; j++) {
                const uint16_t w = (j == 0) ? 30 : (j == 1) ? 10 : 30;
                strncpy((char *)q + k, s[j], w); k = (uint16_t)(k + w);
            }
            send(0x0A, 0x04, q, k, 80u); return;
        }
        if (c == 0x0A && i == 0x09 && n == 0) {                       /* MON-HW poll */
            polls++;
            if (kind != F9T) antrep++;
            uint8_t q[68] = {0}; const uint16_t len = (kind == R6T) ? 68 : 60;
            q[20] = ant; q[21] = 1; q[22] = (uint8_t)(jam << 2); q[(kind == R6T) ? 53 : 45] = 9;
            send(0x0A, 0x09, q, len, ans_ms); return;
        }
        if (c == 0x0A && i == 0x38 && n == 0) {                       /* MON-RF poll */
            polls++;
            if (kind != F9T) return;
            antrep++;
            uint8_t q[52] = {0}; q[1] = 2;
            for (int b = 0; b < 2; b++) { q[4 + 24 * b] = (uint8_t)b; q[5 + 24 * b] = jam; q[6 + 24 * b] = ant; q[7 + 24 * b] = 1; }
            send(0x0A, 0x38, q, 52, ans_ms); return;
        }
        if (c == 0x01 && i == 0x03 && n == 0) {                       /* NAV-STATUS poll */
            polls++;
            uint8_t q[16] = {0}; q[4] = 5; q[5] = 1; q[7] = (uint8_t)((kind == R6T ? 0 : spoof) << 3);
            p32(q + 12, g_ms - up0);                                  /* msss: its uptime */
            send(0x01, 0x03, q, 16, ans_ms); return;
        }
        if (c != 0x06) return;
        if (i == 0x24) {                                              /* CFG-NAV5 */
            if (n == 0) { polls++; if (legacy) { uint8_t q[36] = {0}; q[12] = (uint8_t)elev; answer(0x24, q, 36); } return; }
            set_frames++;
            if (!legacy) { ack(6, 0x24, false); return; }
            if (pl[0] & 0x02) elev = (int8_t)pl[12];
            writes++; ack(6, 0x24, true); return;
        }
        if (i == 0x23) {                                              /* CFG-NAVX5 */
            if (n == 0) { polls++; if (legacy) { uint8_t q[40] = {0}; q[0] = (kind == R6T) ? 0 : 2; q[12] = cno; answer(0x23, q, 40); } return; }
            set_frames++;
            if (!legacy || n != 40 || nak_navx5) { ack(6, 0x23, false); return; }
            if (pl[2] & 0x08) cno = pl[12];
            writes++; ack(6, 0x23, true); return;
        }
        if (i == 0x31) {                                              /* CFG-TP5 */
            if (n == 1) { polls++; if (legacy) { uint8_t q[32] = {0}; p16(q + 4, (uint16_t)cable); p32(q + 24, (uint32_t)user); q[28] = 0xF7; answer(0x31, q, 32); } return; }
            set_frames++;
            if (!legacy) { ack(6, 0x31, false); return; }
            cable = (int16_t)(pl[4] | (pl[5] << 8)); user = (int32_t)(pl[24] | (pl[25] << 8) | (pl[26] << 16) | ((uint32_t)pl[27] << 24));
            writes++; ack(6, 0x31, true); return;
        }
        if (i == 0x3E) {                                              /* CFG-GNSS */
            if (n == 0) {
                polls++;
                if (kind == M8T) {
                    /* an M8T's seven blocks: GPS SBAS Galileo BeiDou IMES QZSS GLONASS */
                    uint8_t q[60] = {0}; q[1] = 32; q[2] = 32; q[3] = 7;
                    for (int b = 0; b < 7; b++) { q[4 + 8 * b] = (uint8_t)b; q[8 + 8 * b] = (uint8_t)((sys >> b) & 1); q[10 + 8 * b] = 1; }
                    answer(0x3E, q, 60);
                } else if (kind == R6T) ack(6, 0x3E, false);
                return;
            }
            set_frames++;
            if (kind != M8T) { ack(6, 0x3E, false); return; }
            uint8_t m = 0; for (int b = 0; b < pl[3]; b++) if (pl[8 + 8 * b] & 1) m |= (uint8_t)(1u << pl[4 + 8 * b]);
            int major = 0; for (uint8_t b : { 0x01, 0x04, 0x08, 0x40 }) if (m & b) major++;
            if (major > 3) { ack(6, 0x3E, false); return; }          /* an M8T runs three at most */
            sys = m; writes++; ack(6, 0x3E, true);
            if (gnss_restarts) up0 = g_ms;
            return;
        }
        if (i == 0x8B) {                                              /* CFG-VALGET */
            polls++;
            if (kind != F9T) { ack(6, 0x8B, false); return; }
            for (uint16_t o = 4; o + 4 <= n; o += 4) {                /* a signal key it has not: refused */
                const int j = sigk((uint32_t)pl[o] | ((uint32_t)pl[o + 1] << 8) | ((uint32_t)pl[o + 2] << 16) | ((uint32_t)pl[o + 3] << 24));
                if (j >= 0 && !(sig_keys & SIGK[j].b)) { ack(6, 0x8B, false); return; }
            }
            uint8_t q[100]; uint16_t k = 4; q[0] = 1; q[1] = 0; q[2] = q[3] = 0;
            for (uint16_t o = 4; o + 4 <= n; o += 4) {
                const uint32_t key = (uint32_t)pl[o] | ((uint32_t)pl[o + 1] << 8) | ((uint32_t)pl[o + 2] << 16) | ((uint32_t)pl[o + 3] << 24);
                p32(q + k, key); k += 4;
                switch (key) {
                    case UBXM_K_MINELEV: q[k++] = (uint8_t)elev; break;
                    case UBXM_K_MINCNO:  q[k++] = cno; break;
                    case UBXM_K_CABLEDELAY: p16(q + k, (uint16_t)cable); k += 2; break;
                    case UBXM_K_USERDELAY:  p32(q + k, (uint32_t)user); k += 4; break;
                    case UBXM_K_GPS_ENA:  q[k++] = (sys >> 0) & 1; break;
                    case UBXM_K_SBAS_ENA: q[k++] = (sys >> 1) & 1; break;
                    case UBXM_K_GAL_ENA:  q[k++] = (sys >> 2) & 1; break;
                    case UBXM_K_BDS_ENA:  q[k++] = (sys >> 3) & 1; break;
                    case UBXM_K_QZSS_ENA: q[k++] = (sys >> 5) & 1; break;
                    case UBXM_K_GLO_ENA:  q[k++] = (sys >> 6) & 1; break;
                    default: {
                        const int j = sigk(key);
                        if (j >= 0) q[k++] = (sig & SIGK[j].b) ? 1 : 0; else k -= 4;
                        break; }
                }
            }
            answer(0x8B, q, k); return;
        }
        if (i == 0x8A) {                                              /* CFG-VALSET */
            set_frames++;
            if (kind != F9T) { ack(6, 0x8A, false); return; }
            uint16_t ns = sig;                                        /* the signals, taken whole or not at all */
            for (uint16_t o = 4; o + 5 <= n; ) {
                const uint32_t key = (uint32_t)pl[o] | ((uint32_t)pl[o + 1] << 8) | ((uint32_t)pl[o + 2] << 16) | ((uint32_t)pl[o + 3] << 24);
                o += 4;
                switch (key) {
                    case UBXM_K_MINELEV: elev = (int8_t)pl[o++]; break;
                    case UBXM_K_MINCNO:  cno = pl[o++]; break;
                    case UBXM_K_CABLEDELAY: cable = (int16_t)(pl[o] | (pl[o + 1] << 8)); o += 2; break;
                    case UBXM_K_USERDELAY:  user = (int32_t)(pl[o] | (pl[o + 1] << 8) | (pl[o + 2] << 16) | ((uint32_t)pl[o + 3] << 24)); o += 4; break;
                    case UBXM_K_GPS_ENA:  sys = (uint8_t)((sys & ~0x01) | (pl[o++] ? 0x01 : 0)); break;
                    case UBXM_K_SBAS_ENA: sys = (uint8_t)((sys & ~0x02) | (pl[o++] ? 0x02 : 0)); break;
                    case UBXM_K_GAL_ENA:  sys = (uint8_t)((sys & ~0x04) | (pl[o++] ? 0x04 : 0)); break;
                    case UBXM_K_BDS_ENA:  sys = (uint8_t)((sys & ~0x08) | (pl[o++] ? 0x08 : 0)); break;
                    case UBXM_K_QZSS_ENA: sys = (uint8_t)((sys & ~0x20) | (pl[o++] ? 0x20 : 0)); break;
                    case UBXM_K_GLO_ENA:  sys = (uint8_t)((sys & ~0x40) | (pl[o++] ? 0x40 : 0)); break;
                    default: {
                        const int j = sigk(key);
                        if (j < 0 || !(sig_keys & SIGK[j].b)) { ack(6, 0x8A, false); return; }
                        ns = (uint16_t)((ns & ~SIGK[j].b) | (pl[o++] ? SIGK[j].b : 0));
                        break; }
                }
            }
            if (!sig_valid(ns)) { ack(6, 0x8A, false); return; }      /* "invalid sig cfg" */
            if (ns != sig) { sig = ns; up0 = g_ms; }                  /* its GNSS subsystem resets */
            writes++; ack(6, 0x8A, true); return;
        }
    }
    /* one pass: read what the firmware sent, deliver what is due */
    void step(void) {
        while (seen < Serial1.tx.size()) if (ubxm_feed(&p, Serial1.tx[seen++])) frame();
        for (size_t j = 0; j < out.size(); ) {
            if ((int32_t)(g_ms - out[j].first) >= 0) {
                for (uint8_t b : out[j].second) gnss_feed(b);
                out.erase(out.begin() + (long)j);
            } else j++;
        }
    }
};
static Rx R;

/* The GPS task's pass: drain, tick, yield ~13 ms. */
static void run(double secs)
{
    const long n = (long)(secs * 1000.0 / 13.0 + 0.5);
    for (long i = 0; i < n; i++) { g_ms += 13u; R.step(); gnss_tick(); }
}

static void fresh(int kind)
{
    R = Rx(); R.kind = kind; ubxm_reset(&R.p);
    if (kind == F9T) {                 /* an F9T's own: 10 deg; GPS GAL BDS QZSS GLO; L1 and L2 */
        R.elev = 10; R.sys = 0x6D; R.sig = R.sig_own(); R.sig_keys = R.sig_have();
    }
    Serial1.tx.clear(); Serial1.when.clear(); OUT_SERIAL.lines.clear(); g_ms = 1000u;
    g_ubx_ok = true; s_quiet_on = true;
}

static void settings_none(int kind, const char *name)
{
    printf("%s: nothing set - nothing written, integrity polled\n", name);
    fresh(kind);
    run(120.0);
    CHECK(R.set_frames == 0, "no settings frame sent (%d)", R.set_frames);
    CHECK(R.polls >= 30, "polled (%d in 2 min)", R.polls);
    CHECK(OUT_SERIAL.count("GNSS:") == 0, "and nothing to say (%d lines)", (int)OUT_SERIAL.lines.size());
}

static void settings_all(int kind, const char *name, bool sys_ok, const char *via_mask)
{
    printf("%s: GE 12, GC 25, CD 30 -7, GNSS GPS+GAL+QZSS at boot\n", name);
    fresh(kind);
    g_gnss_elev_set = true; g_gnss_elev = 12; g_gnss_mincno = 25;
    g_tp_set = true; g_tp_cable_ns = 30; g_tp_user_ns = -7;
    g_gnss_sys = UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_QZSS;
    run(40.0);
    CHECK(R.elev == 12 && R.cno == 25, "masks on the receiver (%d deg, %u dBHz)", R.elev, R.cno);
    CHECK(R.cable == 30 && R.user == -7, "delays on the receiver (%d, %d)", R.cable, (int)R.user);
    char l[96]; snprintf(l, sizeof l, "C/N0 floor 25 dBHz - set (%s)", via_mask);
    CHECK(OUT_SERIAL.count(l) == 1, "said: %s", l);
    snprintf(l, sizeof l, "elevation mask 12 deg - set (%s)", kind == F9T ? "CFG-VALSET" : "CFG-NAV5");
    CHECK(OUT_SERIAL.count(l) == 1, "said: %s", l);
    if (sys_ok) {
        CHECK(R.sys == (UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_QZSS), "systems on the receiver (0x%02X)", R.sys);
        CHECK(OUT_SERIAL.count("GNSS: systems GPS+GAL+QZSS - set") == 1, "said");
    } else {
        CHECK(R.sys == 0x23, "systems untouched on a receiver without CFG-GNSS (0x%02X)", R.sys);
        CHECK(OUT_SERIAL.count("GNSS: systems GPS+GAL+QZSS - the receiver did not take it") == 1, "and said so");
    }
    /* back to the receiver's own: what it had at boot is written back */
    g_gnss_elev_set = false; g_gnss_mincno = 0; g_tp_set = false;
    gnss_request_apply(GNSS_APPLY_MASKS | GNSS_APPLY_DELAYS);
    run(20.0);
    const int8_t e0 = (kind == F9T) ? 10 : 5;
    CHECK(R.elev == e0 && R.cno == 6 && R.cable == 50 && R.user == 0, "OFF restores the receiver's own (%d %u %d %d)",
          R.elev, R.cno, R.cable, (int)R.user);
    g_gnss_sys = 0;
}

static void integrity(int kind, const char *name)
{
    printf("%s: antenna open, a critical jammer, a spoofer\n", name);
    fresh(kind);
    g_gi_act = GI_ANT | GI_SPOOF;              /* jamming: reported only */
    run(30.0);
    CHECK(gnss_integrity_fault() == 0, "nothing yet");
    /* By the receiver's reports, not by seconds: one comes every 10 s, and
     * where the first falls depends on how long the reads before it took. */
    R.ant = UBXM_ANT_OPEN;
    const int a0 = R.antrep;
    while (R.antrep == a0) run(0.5);
    run(1.5);                                 /* its answer is in */
    CHECK(gnss_integrity_fault() == 0, "one report is not a fault");
    while (R.antrep == a0 + 1) run(0.5);
    run(1.5);
    CHECK(gnss_integrity_fault() == GI_ANT, "two in a row are (%u)", gnss_integrity_fault());
    CHECK(OUT_SERIAL.count("GNSS integrity: antenna fault (open or short) - starts a holdover (GI)") == 1, "said once");
    R.ant = UBXM_ANT_OK;
    run(45.0);
    CHECK(gnss_integrity_fault() == GI_ANT, "held for a minute after the last one");
    run(30.0);
    CHECK(gnss_integrity_fault() == 0, "then gone");
    CHECK(OUT_SERIAL.count("antenna fault (open or short) - gone for a minute") == 1, "and said");
    R.jam = UBXM_JAM_CRIT;
    run(30.0);
    CHECK(gnss_integrity_fault() == 0 && (s_active & GI_JAM), "a jammer not chosen with GI: on, but no holdover");
    CHECK(OUT_SERIAL.count("jamming: critical - reported only") == 1, "said so");
    R.jam = UBXM_JAM_OK;
    if (kind != R6T) {
        R.spoof = UBXM_SPOOF_YES;
        run(30.0);
        CHECK(gnss_integrity_fault() & GI_SPOOF, "a spoofer is a fault");
    }
    g_gi_act = 0;
}

static void svin(void)
{
    printf("M8T: nothing at all goes to the receiver while the survey-in monitor runs\n");
    fresh(M8T);
    g_svin_pending = true;
    run(60.0);
    CHECK(Serial1.tx.empty(), "silent during survey-in (%zu bytes)", Serial1.tx.size());
    g_svin_pending = false;
    run(30.0);
    CHECK(!Serial1.tx.empty(), "and starts after it");
}

static void monrf_backoff(void)
{
    printf("M8T: MON-RF asked three times, then once in fifteen minutes\n");
    fresh(M8T);
    run(30.0 * 60.0);
    int rf = 0;
    { ubxm_parser_t q; ubxm_reset(&q); for (uint8_t b : Serial1.tx) if (ubxm_feed(&q, b) && q.cls == 0x0A && q.id == 0x38) rf++; }
    CHECK(rf == 4, "MON-RF polls in 30 min: %d (3, then one at 15 min)", rf);
}

/* The review of build 72's findings, each as the receiver would show it. */
static void quiet_window(void)
{
    printf("M8T: nothing sent and nothing said in the window before a PPS edge\n");
    /* The receiver answers after 60 ms to 1 s, so that some of the fault's
     * reports - and so its start and its end a minute later - fall in the
     * window: the line must wait for the first pass after it. */
    fresh(M8T);
    g_gnss_elev_set = true; g_gnss_elev = 12; g_gnss_mincno = 25; g_gi_act = GI_ANT;
    run(30.0);
    for (uint32_t ans_ms = 60u; ans_ms < 1060u; ans_ms += 100u) {
        R.ans_ms = ans_ms;
        R.ant = UBXM_ANT_OPEN; run(40.0);
        R.ant = UBXM_ANT_OK;   run(90.0);
    }
    int tx_in = 0, said_in = 0;
    for (uint32_t w : Serial1.when) if (in_window(w)) tx_in++;
    for (auto &l : OUT_SERIAL.lines) if (in_window(l.first)) said_in++;
    const int faults = OUT_SERIAL.count("antenna fault");
    CHECK(!Serial1.when.empty() && tx_in == 0, "no frame in the window (%d of %zu)", tx_in, Serial1.when.size());
    CHECK(faults == 20 && said_in == 0, "and no line in it (%d of %zu; %d fault lines of 20)", said_in,
          OUT_SERIAL.lines.size(), faults);
    g_gnss_elev_set = false; g_gnss_mincno = 0; g_gi_act = 0;
}

static void wrap_fault(void)
{
    printf("M8T: a fault long gone does not come back when millis() wraps\n");
    fresh(M8T);
    g_gi_act = GI_ANT;
    run(20.0);
    R.ant = UBXM_ANT_OPEN; run(30.0);
    R.ant = UBXM_ANT_OK;   run(90.0);
    CHECK(gnss_integrity_fault() == 0, "gone");
    const int said = OUT_SERIAL.count("antenna fault (open or short) - starts a holdover");
    g_ms += 0xFFFFFFFFu - 200000u;            /* 49.7 days on, 200 s before the wrap */
    uint8_t worst = 0;
    for (int k = 0; k < 400 * 77; k++) { g_ms += 13u; R.step(); gnss_tick(); worst |= gnss_integrity_fault(); }
    CHECK(worst == 0, "no fault across the wrap (%u)", worst);
    CHECK(OUT_SERIAL.count("antenna fault (open or short) - starts a holdover") == said, "and nothing said");
    g_gi_act = 0;
}

static void no_ubx(void)
{
    printf("a receiver that has taken no UBX (a clone, no answer to the probe): nothing sent at all\n");
    fresh(M8T);
    g_ubx_ok = false;
    g_gnss_elev_set = true; g_gnss_elev = 12; g_tp_set = true; g_tp_cable_ns = 30;
    gnss_request_apply(GNSS_APPLY_MASKS | GNSS_APPLY_DELAYS);
    run(300.0);
    CHECK(Serial1.tx.empty(), "not one byte in 5 minutes (%zu)", Serial1.tx.size());
    struct L { static void put(const char *l) { OUT_SERIAL.println(l); } };
    gnss_report(L::put);
    CHECK(OUT_SERIAL.count("has taken no UBX command since boot") == 1, "and the report says why");
    g_gnss_elev_set = false; g_tp_set = false;
}

static void m8t_too_many(void)
{
    printf("M8T: four major systems are refused, and that is what is said (its poll's ACK is not the write's)\n");
    fresh(M8T);
    run(15.0);
    g_gnss_sys = UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_GLO | UBXM_SYS_BDS;
    gnss_request_apply(GNSS_APPLY_SYS);
    run(15.0);
    CHECK(R.sys == 0x23, "the receiver keeps its systems (0x%02X)", R.sys);
    CHECK(OUT_SERIAL.count("GNSS: systems GPS+GAL+GLO+BDS - the receiver did not take it") == 1, "and it is said");
    CHECK(OUT_SERIAL.count("may restart its tracking") == 0, "...with no word of a restart");
    g_gnss_sys = 0;
}

static void sys_again(int kind, const char *name)
{
    printf("%s: systems the receiver already runs are not sent again\n", name);
    fresh(kind);
    g_gnss_sys = UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_QZSS;
    run(40.0);
    CHECK(R.sys == g_gnss_sys && OUT_SERIAL.count("GNSS: systems GPS+GAL+QZSS - set") == 1, "set once (0x%02X)", R.sys);
    const int w = R.set_frames;
    gnss_request_apply(GNSS_APPLY_SYS);       /* as the next boot would, the receiver still powered */
    run(15.0);
    CHECK(R.set_frames == w, "nothing sent the second time (%d frames)", R.set_frames - w);
    CHECK(OUT_SERIAL.count("GNSS: systems GPS+GAL+QZSS - already what the receiver runs") == 1, "and said so");
    g_gnss_sys = 0;
}
static void sys_again_m8t(void) { sys_again(M8T, "M8T"); }
static void sys_again_f9t(void) { sys_again(F9T, "F9T"); }

static void masks_half(void)
{
    printf("M8T refusing CFG-NAVX5: the elevation mask is set, the C/N0 floor is not, each said on its own\n");
    fresh(M8T);
    R.nak_navx5 = true;
    g_gnss_elev_set = true; g_gnss_elev = 12; g_gnss_mincno = 25;
    run(30.0);
    CHECK(R.elev == 12 && R.cno == 6, "elevation set, C/N0 untouched (%d, %u)", R.elev, R.cno);
    CHECK(OUT_SERIAL.count("GNSS: elevation mask 12 deg - set (CFG-NAV5)") == 1, "elevation: set");
    CHECK(OUT_SERIAL.count("GNSS: C/N0 floor 25 dBHz - the receiver did not take it") == 1, "C/N0: refused");
    g_gnss_elev_set = false; g_gnss_mincno = 0;
    gnss_request_apply(GNSS_APPLY_MASKS);
    run(10.0);
    CHECK(R.elev == 5, "GE OFF still restores the elevation it did set (%d)", R.elev);
}

static void mute_backoff(void)
{
    printf("a receiver that answers none of the integrity polls: each asked three times, then once in 15 min\n");
    fresh(MUTE);
    run(30.0 * 60.0);
    int n[3] = { 0, 0, 0 };
    { ubxm_parser_t q; ubxm_reset(&q);
      for (uint8_t b : Serial1.tx) if (ubxm_feed(&q, b)) {
          if (q.cls == 0x0A && q.id == 0x09) n[0]++;
          else if (q.cls == 0x01 && q.id == 0x03) n[1]++;
          else if (q.cls == 0x0A && q.id == 0x38) n[2]++; } }
    CHECK(n[0] == 4 && n[1] == 4 && n[2] == 4, "MON-HW %d, NAV-STATUS %d, MON-RF %d in 30 min (4 each)", n[0], n[1], n[2]);
}

/* ---- build 72: what the receiver is (MON-VER), and the restart (GR) ---- */
static int count_frames(size_t from, uint8_t cls, uint8_t id)
{
    int n = 0; ubxm_parser_t q; ubxm_reset(&q);
    for (size_t j = from; j < Serial1.tx.size(); j++)
        if (ubxm_feed(&q, Serial1.tx[j]) && q.cls == cls && q.id == id) n++;
    return n;
}
static void report_to_console(void)
{
    struct L { static void put(const char *l) { OUT_SERIAL.println(l); } };
    gnss_report(L::put);
}

#define GEN_NONE   "GNSS integrity: receiver generation not known yet"
#define GEN_LEGACY "GNSS integrity: receiver u-blox 6/7/8 (CFG-NAV5/TP5)"
#define GEN_9      "GNSS integrity: receiver Gen9 (CFG-VALSET)"
static void monver(int kind, const char *name, const char *ident, const char *sw, const char *gen)
{
    printf("%s: MON-VER asked with the receiver's settings, and in the report\n", name);
    fresh(kind);
    report_to_console();
    CHECK(OUT_SERIAL.count(GEN_NONE) == 1, "the generation not known before anything has answered");
    OUT_SERIAL.lines.clear();
    run(15.0);
    CHECK(R.monver == 1, "asked once at boot (%d)", R.monver);
    report_to_console();
    CHECK(OUT_SERIAL.count(ident) == 1, "said: %s", ident);
    CHECK(OUT_SERIAL.count(sw) == 1, "said: %s", sw);
    CHECK(OUT_SERIAL.count("no MON-VER answer") == 0, "and not that it is missing");
    /* build 73: nothing is written to it, and MON-VER names the generation */
    CHECK(R.set_frames == 0 && OUT_SERIAL.count(gen) == 1, "nothing written, and said: %s (%d)", gen, R.set_frames);
}
static void mv_m8t(void) { monver(M8T, "M8T", "  receiver LEA-M8T-0, firmware TIM 1.10, protocol 22.00",
                                  "  software ROM CORE 3.01 (107888), hardware 00080000 (MON-VER)", GEN_LEGACY); }
static void mv_f9t(void) { monver(F9T, "F9T", "  receiver ZED-F9T, firmware TIM 2.20, protocol 29.20",
                                  "  software EXT CORE 1.00 (f10c36), hardware 00190000 (MON-VER)", GEN_9); }
static void mv_6t(void)  { monver(R6T, "6T", "  receiver (model not stated), protocol 14.00",
                                  "  software 7.03 (45970), hardware 00040007 (MON-VER)", GEN_LEGACY); }

static void mv_bad(void)
{
    printf("M8T: a MON-VER with a wrong checksum is not taken - and the frames after it still are\n");
    fresh(M8T);
    R.monver_bad = true;
    g_gnss_elev_set = true; g_gnss_elev = 12;
    run(30.0);
    report_to_console();
    CHECK(OUT_SERIAL.count("  receiver identity: no MON-VER answer yet") == 1, "no identity from it");
    CHECK(OUT_SERIAL.count("LEA-M8T") == 0, "and nothing of it shown");
    CHECK(R.elev == 12 && OUT_SERIAL.count("GNSS: elevation mask 12 deg - set (CFG-NAV5)") == 1,
          "the setting after it went through (%d)", R.elev);
    CHECK(OUT_SERIAL.count(GEN_LEGACY) == 1, "and the generation from its ACK, with no MON-VER");
    g_gnss_elev_set = false;
}

/* ---- build 73: the generation from MON-VER until an answer gives it ---- */
static void gen_none(void)
{
    printf("a receiver that answers no MON-VER and is sent nothing: its generation stays unknown\n");
    fresh(MUTE);
    run(15.0);
    report_to_console();
    CHECK(R.set_frames == 0 && OUT_SERIAL.count(GEN_NONE) == 1, "not known (%d)", R.set_frames);
    CHECK(OUT_SERIAL.count("  receiver identity: no MON-VER answer yet") == 1, "and no identity");
}
static void gen_6t_sys(void)
{
    printf("6T: only the systems set - CFG-GNSS refused, and no CFG-VALSET sent to a u-blox 6\n");
    fresh(R6T);
    g_gnss_sys = UBXM_SYS_GPS | UBXM_SYS_GAL;
    run(30.0);
    CHECK(count_frames(0, 0x06, 0x8A) == 0, "no CFG-VALSET (%d)", count_frames(0, 0x06, 0x8A));
    CHECK(OUT_SERIAL.count("GNSS: systems GPS+GAL - the receiver did not take it") == 1, "and said so");
    CHECK(R.sys == 0x23, "its systems untouched (0x%02X)", R.sys);
    g_gnss_sys = 0;
}

static void restart(int kind, const char *name, uint8_t sys)
{
    printf("%s: GR - the receiver forgets: read again, the settings written again, MON-VER again\n", name);
    fresh(kind);
    g_gnss_elev_set = true; g_gnss_elev = 12; g_gnss_mincno = 25;
    g_tp_set = true; g_tp_cable_ns = 30; g_tp_user_ns = -7;
    g_gnss_sys = sys;
    run(40.0);
    CHECK(R.elev == 12 && R.cno == 25 && R.cable == 30 && R.user == -7 && R.sys == sys,
          "set at boot (%d %u %d %d 0x%02X)", R.elev, R.cno, R.cable, (int)R.user, R.sys);
    CHECK(!gnss_busy(), "and idle after it");
    const size_t tx0 = Serial1.tx.size();

    gnss_restart_begin();                     /* the GPS task, before CFG-RST */
    R.forget();                               /* ...which takes it back to its own */
    CHECK(gnss_busy(), "a restart queues the read and the settings");
    report_to_console();
    CHECK(OUT_SERIAL.count("  receiver identity: no MON-VER answer yet") == 1,
          "what it said before is forgotten (identity)");
    CHECK(OUT_SERIAL.count("antenna / jamming: no MON-HW or MON-RF answer yet") == 1,
          "...and its antenna state");
    run(20.0);
    CHECK(!gnss_busy(), "the read and the settings are through in 20 s");
    CHECK(R.elev == 12 && R.cno == 25 && R.cable == 30 && R.user == -7 && R.sys == sys,
          "written again (%d %u %d %d 0x%02X)", R.elev, R.cno, R.cable, (int)R.user, R.sys);
    CHECK(OUT_SERIAL.count("elevation mask 12 deg - set") == 2 && OUT_SERIAL.count("C/N0 floor 25 dBHz - set") == 2,
          "and said again");
    CHECK(count_frames(tx0, 0x0A, 0x04) == 1 && R.monver == 2, "MON-VER asked again (%d)", R.monver);

    const size_t tx1 = Serial1.tx.size();
    gnss_poll_all();
    CHECK(count_frames(tx1, 0x0A, 0x09) == 1 && count_frames(tx1, 0x01, 0x03) == 1 &&
          count_frames(tx1, 0x0A, 0x38) == 1, "the three integrity polls at once");
    run(1.0);
    OUT_SERIAL.lines.clear();
    report_to_console();
    CHECK(OUT_SERIAL.count(kind == F9T ? "  from MON-RF, 0 s ago" : "  from MON-HW, 0 s ago") == 1 ||
          OUT_SERIAL.count(kind == F9T ? "  from MON-RF, 1 s ago" : "  from MON-HW, 1 s ago") == 1,
          "...answered, and in the report at once");

    /* OFF after a restart: back to what the receiver had at the FIRST boot */
    g_gnss_elev_set = false; g_gnss_mincno = 0; g_tp_set = false;
    gnss_request_apply(GNSS_APPLY_MASKS | GNSS_APPLY_DELAYS);
    run(20.0);
    const int8_t e0 = (kind == F9T) ? 10 : 5;
    CHECK(R.elev == e0 && R.cno == 6 && R.cable == 50 && R.user == 0,
          "OFF after it restores the receiver's own (%d %u %d %d)", R.elev, R.cno, R.cable, (int)R.user);
    g_gnss_sys = 0;
}
static void gr_m8t(void) { restart(M8T, "M8T", UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_QZSS); }
static void gr_f9t(void) { restart(F9T, "F9T", UBXM_SYS_GPS | UBXM_SYS_GAL | UBXM_SYS_QZSS); }

static void gr_no_ubx(void)
{
    printf("GR on a receiver that has taken no UBX: no polls\n");
    fresh(M8T);
    g_ubx_ok = false;
    gnss_restart_begin();
    gnss_poll_all();
    run(30.0);
    CHECK(Serial1.tx.empty(), "not one byte (%zu)", Serial1.tx.size());
}

/* ---- build 72: what the receiver is, for the survey-in, and a restart of
 * its own, told from its uptime ---- */
static void identity(int kind, bool spg, const char *name, uint8_t gen, uint8_t kd, const char *mod,
                     const char *fw)
{
    printf("%s: its generation and whether it is a timing receiver, from MON-VER\n", name);
    fresh(kind); R.spg = spg;
    gnss_id_t id; memset(&id, 0x5A, sizeof id);
    CHECK(!gnss_identity(&id), "nothing before MON-VER has answered");
    run(15.0);
    CHECK(gnss_identity(&id), "known once it has");
    CHECK(id.gen == gen && id.kind == kd, "generation %u, kind %u (%u, %u)", gen, kd, id.gen, id.kind);
    CHECK(!strcmp(id.mod, mod) && !strcmp(id.fw, fw), "model '%s', firmware '%s' ('%s', '%s')", mod, fw, id.mod, id.fw);
}
static void id_m8t(void) { identity(M8T, false, "M8T", 8, GNSS_KIND_TIMING, "LEA-M8T-0", "TIM 1.10"); }
static void id_f9t(void) { identity(F9T, false, "F9T", 9, GNSS_KIND_TIMING, "ZED-F9T", "TIM 2.20"); }
static void id_6t(void)  { identity(R6T, false, "6T", 6, GNSS_KIND_UNKNOWN, "", ""); }
static void id_m8n(void) { identity(M8T, true, "M8N", 8, GNSS_KIND_OTHER, "NEO-M8N-0", "SPG 3.01"); }

static void id_before_scheduler(void)
{
    printf("M8T: MON-VER read before the scheduler, the tasks not held off then\n");
    fresh(M8T);
    g_sched = taskSCHEDULER_NOT_STARTED; g_suspends = 0;
    uint8_t f[8]; const uint16_t k = ubxm_build_poll(f, sizeof f, 0x0A, 0x04);
    Serial1.write(f, k);
    for (int i = 0; i < 20; i++) { g_ms += 10u; R.step(); }
    gnss_id_t id;
    CHECK(gnss_identity(&id) && id.gen == 8 && id.kind == GNSS_KIND_TIMING, "read (%u %u)", id.gen, id.kind);
    CHECK(g_suspends == 0, "vTaskSuspendAll() not called before the scheduler (%d)", g_suspends);
    g_sched = taskSCHEDULER_RUNNING;
    gnss_restart_begin();
    const int s0 = g_suspends;
    Serial1.write(f, k);
    for (int i = 0; i < 20; i++) { g_ms += 10u; R.step(); }
    CHECK(gnss_identity(&id) && g_suspends > s0, "...and held off once it runs (%d)", g_suspends - s0);
}

static void up_restart(int kind, const char *name)
{
    printf("%s: a restart of its own, told from its uptime - once\n", name);
    fresh(kind);
    run(95.0);
    CHECK(!gnss_receiver_restarted(), "none told while it runs (95 s, %d polls)", R.polls);
    R.up0 = g_ms; R.forget();                 /* it restarts */
    run(15.0);
    CHECK(gnss_receiver_restarted(), "told within 15 s");
    CHECK(!gnss_receiver_restarted(), "...once");
    run(60.0);
    CHECK(!gnss_receiver_restarted(), "and not again while it runs after it");
}
static void up_m8t(void) { up_restart(M8T, "M8T"); }
static void up_f9t(void) { up_restart(F9T, "F9T"); }

static void up_not(void)
{
    printf("M8T: what is not a restart of its own - GR, the wrap, the tunnel, a change of systems\n");
    fresh(M8T);
    run(40.0);
    gnss_restart_begin(); R.up0 = g_ms; R.forget();          /* GR: the firmware's own reset */
    run(40.0);
    CHECK(!gnss_receiver_restarted(), "GR is not");
    R.up0 = g_ms - (0xFFFFFFFFu - 20000u);                    /* its uptime 20 s from the wrap */
    gnss_uptime_forget();
    run(70.0);
    CHECK(!gnss_receiver_restarted(), "its uptime wrapping is not (49.7 days)");
    gnss_uptime_forget(); R.up0 = g_ms;                       /* the tunnel: whatever was done there */
    run(25.0);
    CHECK(!gnss_receiver_restarted(), "a restart in the tunnel is not");
    R.gnss_restarts = true; g_gnss_sys = UBXM_SYS_GPS | UBXM_SYS_GAL;
    gnss_request_apply(GNSS_APPLY_SYS);
    run(40.0);
    CHECK(R.sys == (UBXM_SYS_GPS | UBXM_SYS_GAL) && !gnss_receiver_restarted(),
          "nor the restart a change of systems brings (0x%02X)", R.sys);
    R.up0 = g_ms;                                             /* but one after that is */
    run(15.0);
    CHECK(gnss_receiver_restarted(), "one after that is");
    g_gnss_sys = 0;
}

static void up_boot_mark(void)
{
    printf("M8T: a restart between the survey's check at boot and the first poll\n");
    fresh(M8T);
    g_svin_pending = true;                    /* the survey's monitor: no polls */
    gnss_note_uptime(400000u);                /* what NAV-STATUS said at boot: 400 s up */
    run(30.0);
    CHECK(!gnss_receiver_restarted(), "nothing while the monitor runs");
    g_svin_pending = false;                   /* it restarted meanwhile: up since 1 s */
    run(15.0);
    CHECK(gnss_receiver_restarted(), "told at the first poll after it");
}

/* ---- build 75: the signals (GSIG) ---- */
/* The console's lines with the wrapped ones joined, as one message each: a
 * line that ends in a comma and one after it that starts with spaces. */
static std::vector<std::string> joined(void)
{
    std::vector<std::string> v;
    for (auto &l : OUT_SERIAL.lines) {
        const std::string &t = l.second;
        if (!v.empty() && !v.back().empty() && v.back().back() == ',' && t.rfind("      ", 0) == 0)
            v.back() += " " + t.substr(t.find_first_not_of(' '));
        else
            v.push_back(t);
    }
    return v;
}
static int said(const char *n)
{
    int k = 0;
    for (auto &l : joined()) if (l.find(n) != std::string::npos) k++;
    return k;
}
static size_t widest(void)
{
    size_t w = 0;
    for (auto &l : OUT_SERIAL.lines) w = std::max(w, l.second.size());
    return w;
}
#define F9_OWN "GPS L1CA+L2C, GAL E1+E5B, GLO L1+L2, BDS B1+B2, QZSS L1CA+L2C"
#define F9_L1  "GPS L1CA, GAL E1, GLO L1, BDS B1, QZSS L1CA"

static void sig_words(void)
{
    printf("GSIG's words and the report's lists, both ways\n");
    struct { const char *in; bool ok; uint16_t m; } T[] = {
        { "L1", true, 0 }, { "l1l2", true, UBXM_SIG_L2 }, { "L2", true, UBXM_SIG_L2 },
        { "L1L5", true, UBXM_SIG_L5 }, { "L5", true, UBXM_SIG_L5 },
        { "GPS_L2C,GAL_E5B", true, UBXM_SIG_GPS_L2C | UBXM_SIG_GAL_E5B },
        { "gps l2c, gal e5b", true, UBXM_SIG_GPS_L2C | UBXM_SIG_GAL_E5B },
        { "QZSS L1S", true, UBXM_SIG_QZSS_L1S },
        { "L1L2 QZSS L1S+L2C", true, UBXM_SIG_L2 | UBXM_SIG_QZSS_L1S },
        { "GLO L1 L2 BDS B2A", true, UBXM_SIG_GLO_L1 | UBXM_SIG_GLO_L2 | UBXM_SIG_BDS_B2A },
        { F9_OWN, true, UBXM_SIG_L1 | UBXM_SIG_L2 },
        { "GPS", false, 0 }, { "GPS GAL E5B", false, 0 }, { "GPS L2", false, 0 }, { "GAL_L2C", false, 0 },
        { "L3", false, 0 }, { "GPS_L2C_X", false, 0 }, { "", false, 0 }, { " , ", false, 0 },
        { "QZSS_L1CAXXXXXXX", false, 0 }, { "GPS L2C L1L5", true, UBXM_SIG_GPS_L2C | UBXM_SIG_L5 },
        { "GPS L1L5", false, 0 } };
    for (auto &t : T) {
        uint16_t m = 0xBEEF;
        const bool ok = gnss_sig_parse(t.in, &m);
        CHECK(ok == t.ok && (!ok ? m == 0xBEEF : m == t.m), "\"%s\": %s 0x%04X", t.in, ok ? "taken" : "refused", m);
    }
    char b[GNSS_SIG_TEXT];
    CHECK(!strcmp(gnss_sig_text(0, b), "none"), "no signal: none");
    CHECK(!strcmp(gnss_sig_text(UBXM_SIG_L1 | UBXM_SIG_L2, b), F9_OWN), "%s", b);
    gnss_sig_text(0xFFFF, b);
    CHECK(!strcmp(b, "GPS L1CA+L2C+L5, GAL E1+E5A+E5B, GLO L1+L2, BDS B1+B2+B2A, QZSS L1CA+L1S+L2C+L5, SBAS L1CA")
          && strlen(b) < sizeof b, "all of them (%zu): %s", strlen(b), b);
    bool round = true;
    for (uint32_t m = 0; m <= 0xFFFF; m += 97) {
        uint16_t back = 0;
        gnss_sig_text((uint16_t)(m | UBXM_SIG_L1), b);
        round = round && gnss_sig_parse(b, &back) && back == (uint16_t)(m | UBXM_SIG_L1);
    }
    CHECK(round, "a list the report prints is read back as the same signals");
}

static void sig_read(bool l5, const char *name, const char *own, const char *off)
{
    printf("%s: its signals read at boot, nothing written, both in the report\n", name);
    fresh(F9T);
    if (l5) { R.l5 = true; R.forget(); }
    run(20.0);
    CHECK(R.set_frames == 0 && OUT_SERIAL.count("GNSS:") == 0, "nothing written or said (%d)", R.set_frames);
    report_to_console();
    char l[160]; snprintf(l, sizeof l, "    the receiver now: %s", own);
    CHECK(said("  signals (GSIG): receiver's own") == 1, "the setting: the receiver's own");
    CHECK(said(l) == 1, "said: %s", l);
    snprintf(l, sizeof l, "    also on the receiver, off: %s", off);
    CHECK(said(l) == 1, "said: %s", l);
    CHECK(widest() <= 79u, "no line over 79 characters (%zu)", widest());
}
static void sig_read_f9t(void) { sig_read(false, "F9T", F9_OWN, "QZSS L1S, SBAS L1CA"); }
static void sig_read_l5(void)  { sig_read(true, "F9T L1/L5", "GPS L1CA, GAL E1+E5A, GLO L1, BDS B1+B2A, QZSS L1CA+L5",
                                          "GPS L5, QZSS L1S"); }

static void sig_set(void)
{
    printf("F9T: GSIG L1, the same again, L1S and L2C, OFF\n");
    fresh(F9T);
    g_gnss_sig = UBXM_SIG_L1;
    run(40.0);
    CHECK(R.sig == UBXM_SIG_L1, "L1 alone on the receiver (0x%04X)", R.sig);
    CHECK(said("GNSS: signals " F9_L1 " - set (CFG-VALSET)") == 1, "said what was set");
    CHECK(said("GNSS: the receiver restarts its tracking for this") == 1, "and that it restarts");
    run(30.0);
    CHECK(!gnss_receiver_restarted(), "...a restart that is not one of its own");
    report_to_console();
    CHECK(said("  signals (GSIG): " F9_L1) == 1 && said("    the receiver now: " F9_L1) == 1, "in the report");
    CHECK(said("    also on the receiver, off: GPS L2C, GAL E5B, GLO L2, BDS B2, QZSS L1S+L2C") == 1,
          "...with what it has and runs not");
    CHECK(widest() <= 79u, "no line over 79 characters (%zu)", widest());
    const int w = R.set_frames;
    gnss_request_apply(GNSS_APPLY_SIG);       /* as the next boot would, the receiver still powered */
    run(15.0);
    CHECK(R.set_frames == w, "nothing sent the second time (%d frames)", R.set_frames - w);
    CHECK(said("GNSS: signals " F9_L1 " - already what the receiver runs") == 1, "and said so");
    g_gnss_sig = UBXM_SIG_L1 | UBXM_SIG_QZSS_L1S | UBXM_SIG_GPS_L2C;
    gnss_request_apply(GNSS_APPLY_SIG);
    run(15.0);
    CHECK(R.sig == (UBXM_SIG_L1 | UBXM_SIG_QZSS_L1S | UBXM_SIG_GPS_L2C), "L1S and GPS L2C on (0x%04X)", R.sig);
    CHECK(said("GNSS: signals GPS L1CA+L2C, GAL E1, GLO L1, BDS B1, QZSS L1CA+L1S - set") == 1, "said");
    g_gnss_sig = 0;
    gnss_request_apply(GNSS_APPLY_SIG);
    run(15.0);
    CHECK(R.sig == (UBXM_SIG_L1 | UBXM_SIG_L2), "OFF: its own again (0x%04X)", R.sig);
    CHECK(said("GNSS: signals " F9_OWN " - set (CFG-VALSET)") == 1, "said");
    CHECK(count_frames(0, 0x06, 0x8A) == 3, "three CFG-VALSETs in all (%d)", count_frames(0, 0x06, 0x8A));
}

static void sig_l5(void)
{
    printf("F9T L1/L5: GSIG L1L2 leaves L1 (it has no L2), GSIG L1L5 the L5 band\n");
    fresh(F9T); R.l5 = true; R.forget();
    g_gnss_sig = UBXM_SIG_L1 | UBXM_SIG_L2;
    run(40.0);
    CHECK(R.sig == UBXM_SIG_L1, "L1 alone: what L1L2 is on it (0x%04X)", R.sig);
    CHECK(said("GNSS: signals " F9_L1 " - set (CFG-VALSET)") == 1, "said what was set, not what was asked");
    g_gnss_sig = UBXM_SIG_L1 | UBXM_SIG_L5;
    gnss_request_apply(GNSS_APPLY_SIG);
    run(15.0);
    CHECK(R.sig == (UBXM_SIG_L1 | UBXM_SIG_L5), "L1 and L5, GPS L5 with them (0x%04X)", R.sig);
    CHECK(said("GNSS: signals GPS L1CA+L5, GAL E1+E5A, GLO L1, BDS B1+B2A, QZSS L1CA+L5 - set") == 1, "said");
    g_gnss_sig = 0;
}

static void sig_legacy(void)
{
    printf("M8T: GSIG set - no signal key asked or sent, and said so\n");
    fresh(M8T);
    g_gnss_sig = UBXM_SIG_L1 | UBXM_SIG_L2;
    run(40.0);
    CHECK(count_frames(0, 0x06, 0x8A) == 0, "no CFG-VALSET (%d)", count_frames(0, 0x06, 0x8A));
    CHECK(count_frames(0, 0x06, 0x8B) == 3, "only build 72's three CFG-VALGETs (%d)", count_frames(0, 0x06, 0x8B));
    CHECK(said("GNSS: signals (GSIG) - only a Gen9 receiver has them: nothing sent") == 1, "said so");
    report_to_console();
    CHECK(said("  signals (GSIG): " F9_OWN) == 1, "the setting in the report");
    CHECK(said("the receiver now: GPS L1CA") == 0, "and no signals of the receiver's");
    g_gnss_sig = 0;
}

static void sig_gr(void)
{
    printf("F9T: GR with GSIG L1 - its own again after the reset, L1 written again\n");
    fresh(F9T);
    g_gnss_sig = UBXM_SIG_L1;
    run(40.0);
    CHECK(R.sig == UBXM_SIG_L1, "set at boot (0x%04X)", R.sig);
    gnss_restart_begin();
    R.forget();
    CHECK(R.sig == (UBXM_SIG_L1 | UBXM_SIG_L2), "the reset brings its own back");
    run(25.0);
    CHECK(R.sig == UBXM_SIG_L1 && said("GNSS: signals " F9_L1 " - set (CFG-VALSET)") == 2, "written again (0x%04X)", R.sig);
    g_gnss_sig = 0;
    gnss_request_apply(GNSS_APPLY_SIG);
    run(15.0);
    CHECK(R.sig == (UBXM_SIG_L1 | UBXM_SIG_L2), "OFF after it: the receiver's own from the first boot (0x%04X)", R.sig);
}

#include <sys/wait.h>
#include <unistd.h>
static void s1(void) { settings_none(M8T, "M8T"); }
static void s2(void) { settings_none(F9T, "F9T"); }
static void s3(void) { settings_none(R6T, "6T"); }
static void s4(void) { settings_all(M8T, "M8T", true, "CFG-NAVX5"); }
static void s5(void) { settings_all(F9T, "F9T", true, "CFG-VALSET"); }
static void s6(void) { settings_all(R6T, "6T", false, "CFG-NAVX5"); }
static void s7(void) { integrity(M8T, "M8T"); }
static void s8(void) { integrity(F9T, "F9T"); }
static void s9(void) { integrity(R6T, "6T"); }
int main()
{
    void (*sc[])(void) = { s1, s2, s3, s4, s5, s6, s7, s8, s9, svin, monrf_backoff,
                           quiet_window, wrap_fault, no_ubx, m8t_too_many, masks_half, mute_backoff,
                           sys_again_m8t, sys_again_f9t, mv_m8t, mv_f9t, mv_6t, mv_bad, gen_none, gen_6t_sys,
                           gr_m8t, gr_f9t,
                           gr_no_ubx, id_m8t, id_f9t, id_6t, id_m8n, id_before_scheduler, up_m8t, up_f9t,
                           up_not, up_boot_mark, sig_words, sig_read_f9t, sig_read_l5, sig_set, sig_l5,
                           sig_legacy, sig_gr };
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
    printf("gnssglue: %d/%d\n", pass, total);
    return pass == total ? 0 : 1;
}
