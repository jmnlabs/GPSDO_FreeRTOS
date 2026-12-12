/* svinboot_test.cpp - build 72: the survey-in check at boot.
 *
 * Before it starts a survey, the firmware asks the timing receiver whether it
 * is already in Time Mode: a receiver that keeps its power through an MCU
 * reset keeps its surveyed position too, and a new survey would throw it away
 * and run on a navigation-mode PPS until it ends. On Marek's receiver the
 * check never fired - four boots out of four started a survey, two of them
 * from zero (11-13.11). The pure part of the check is lifted out of
 * gpsdo_gps.cpp by extract.py, the NAV-STATUS decode and the decision, and
 * meets here what a receiver can say after a reset. The polls that ask it -
 * TIM-SVIN and NAV-STATUS, send_ubx() and ubx_cksum() under them, lifted
 * out the same way - then run against a receiver that answers only when it
 * is asked: late, behind NMEA and other UBX traffic, cut short, or not at all.
 * Build 74: NAV-STATUS comes with the receiver's next navigation solution, up
 * to a second after the poll - every capture to 25.11 said "no fix status"
 * after the 500 ms the poll used to wait; it waits 2 s now.
 * Build 75: TIM-SVIN comes with it too, and waits 1.5 s; every byte a poll
 * reads goes on to the GPS task's other readers - a TIM-TP's with them.
 * No position goes in or comes out: the frames carry made-up numbers. */
#include "common.h"
#include "svinboot.inc"

/* ---- what the polls touch: the GPS UART, TinyGPS++, the clock ---- */
static void delay(uint32_t ms) { g_ms += ms; }
static void vTaskDelay(uint32_t ms) { g_ms += ms; }
#define taskSCHEDULER_RUNNING 2
static int xTaskGetSchedulerState() { return 1; }   /* gpsdo_gps_init(): no scheduler yet */
static struct { int n = 0; void encode(uint8_t) { n++; } } gps;

/* A receiver on the GPS UART. Bytes it sends become readable at their time;
 * answer() makes it reply to a poll for cls/id, lat ms after the poll's last
 * byte, a number of times (or always). */
struct Receiver {
    struct Rx { uint32_t at; uint8_t b; };
    struct Ans { uint8_t cls, id; uint32_t lat; std::vector<uint8_t> f; int left; };
    std::vector<Rx> rx; size_t pos = 0;
    std::vector<uint8_t> tx;
    std::vector<Ans> ans;
    uint32_t t0 = 0;
    void reset() { rx.clear(); pos = 0; tx.clear(); ans.clear(); t0 = g_ms; }
    void at(uint32_t t, const std::vector<uint8_t> &v) { for (uint8_t b : v) rx.push_back({t0 + t, b}); }
    void answer(uint8_t cls, uint8_t id, uint32_t lat, const std::vector<uint8_t> &f, int times = -1)
    { ans.push_back({cls, id, lat, f, times}); }
    int available() { int n = 0; for (size_t i = pos; i < rx.size() && rx[i].at <= g_ms; i++) n++; return n; }
    int read() { return (pos < rx.size() && rx[pos].at <= g_ms) ? rx[pos++].b : -1; }
    void flush() {}
    void write(uint8_t b)
    {
        tx.push_back(b);
        const size_t n = tx.size();
        if (n < 8 || tx[n-8] != 0xB5 || tx[n-7] != 0x62 || tx[n-4] != 0 || tx[n-3] != 0) return;
        for (auto &a : ans)
            if (a.cls == tx[n-6] && a.id == tx[n-5] && a.left != 0) {
                if (a.left > 0) a.left--;
                for (uint8_t c : a.f) rx.push_back({g_ms + a.lat, c});
            }
    }
};
static Receiver Serial1;
/* gpsdo_gnss.cpp's mark for a restart of the receiver's own (build 72): what
 * the NAV-STATUS poll hands it. */
static int g_up_noted = 0; static uint32_t g_up_ms = 0;
static void gnss_note_uptime(uint32_t ms) { g_up_noted++; g_up_ms = ms; }
/* The GPS task's other two readers (build 75): every byte a poll reads goes
 * to them as well, counted here. */
static int g_tp_fed = 0, g_gn_fed = 0;
static void ubx_timtp_feed(uint8_t) { g_tp_fed++; }
static void gnss_feed(uint8_t) { g_gn_fed++; }
#include "svinpoll.inc"

static std::vector<uint8_t> frame(uint8_t cls, uint8_t id, const std::vector<uint8_t> &pl)
{
    std::vector<uint8_t> f = {0xB5, 0x62, cls, id, (uint8_t)pl.size(), (uint8_t)(pl.size() >> 8)};
    f.insert(f.end(), pl.begin(), pl.end());
    uint8_t a = 0, b = 0;
    for (size_t i = 2; i < f.size(); i++) { a += f[i]; b += a; }
    f.push_back(a); f.push_back(b);
    return f;
}
static std::vector<uint8_t> nav_status(uint8_t fix, uint8_t flags)
{
    std::vector<uint8_t> p(16, 0);
    p[0] = 0x10; p[1] = 0x27; p[4] = fix; p[5] = flags;
    return frame(0x01, 0x03, p);
}
/* TIM-SVIN with a duration, a variance in mm2 and the two flags; the mean
 * position stays zero. */
static std::vector<uint8_t> tim_svin(uint32_t dur, uint32_t meanV, uint8_t valid, uint8_t active)
{
    std::vector<uint8_t> p(28, 0);
    for (int i = 0; i < 4; i++) { p[i] = (uint8_t)(dur >> (8 * i)); p[16 + i] = (uint8_t)(meanV >> (8 * i)); }
    p[24] = valid; p[25] = active;
    return frame(0x0D, 0x04, p);
}
static const std::vector<uint8_t> NMEA = {'$','G','P','T','X','T',',','0','1','*','7','7','\r','\n'};

/* gpsdo_gps_init()'s sequence: TIM-SVIN, TIM-SVIN again if that went
 * unanswered, NAV-SVIN (which an M8T does not answer: 500 ms of nothing),
 * then NAV-STATUS - and the decision. */
static uint32_t s_dur, s_acc; static bool s_valid, s_active, s_got, s_got_fix;
static uint8_t s_fix; static bool s_fix_ok;
static svin_boot_t boot_check()
{
    s_dur = s_acc = 0; s_valid = s_active = false; s_fix = 0; s_fix_ok = false;
    s_got = ubx_poll_svin(&s_dur, &s_acc, &s_valid, &s_active);
    if (!s_got) s_got = ubx_poll_svin(&s_dur, &s_acc, &s_valid, &s_active);
    if (!s_got) delay(500);
    s_got_fix = ubx_poll_navstatus(&s_fix, &s_fix_ok);
    return svin_boot_decide(s_got, s_valid, s_got_fix, s_fix, s_fix_ok, false, false);
}

static uint8_t pl[16];

/* A NAV-STATUS payload: iTOW, then gpsFix and its flags. */
static const uint8_t *navstatus(uint8_t fix, uint8_t flags)
{
    memset(pl, 0, sizeof pl);
    pl[0] = 0x10; pl[1] = 0x27;                 /* an iTOW, not looked at */
    pl[4] = fix; pl[5] = flags;
    return pl;
}

int main()
{
    uint8_t fix = 0xEE; bool ok = false;

    /* the decode */
    CHECK(navstatus_decode(navstatus(5, 0x0D), 16, &fix, &ok) && fix == 5 && ok,
          "a time-only fix with gpsFixOk (and other flags set beside it)");
    CHECK(navstatus_decode(navstatus(3, 0x01), 16, &fix, &ok) && fix == 3 && ok, "a 3D fix");
    CHECK(navstatus_decode(navstatus(5, 0x0C), 16, &fix, &ok) && fix == 5 && !ok,
          "a time-only fix without gpsFixOk reads as not OK");
    CHECK(navstatus_decode(navstatus(0, 0x00), 16, &fix, &ok) && fix == 0 && !ok, "no fix");
    fix = 0xEE; ok = true;
    CHECK(!navstatus_decode(navstatus(5, 0x01), 5, &fix, &ok) && fix == 0xEE && ok,
          "a payload cut before the flags is no answer, and leaves the outputs alone");
    CHECK(navstatus_decode(navstatus(5, 0x01), 6, &fix, &ok) && fix == 5 && ok,
          "six bytes are enough");

    /* the decision: (TIM-SVIN answered, valid, NAV-STATUS answered, fix, OK) */
    CHECK(svin_boot_decide(true, true, true, 5, true, false, false) == SVIN_BOOT_SURVEYED,
          "a survey finished before the reset: not repeated");
    CHECK(svin_boot_decide(true, true, false, 0, false, false, false) == SVIN_BOOT_SURVEYED,
          "valid alone is enough, with no fix status at all");
    CHECK(svin_boot_decide(true, true, true, 3, true, false, false) == SVIN_BOOT_SURVEYED,
          "valid with active still up (the fix not yet time-only): not repeated either");
    CHECK(svin_boot_decide(false, false, true, 5, true, false, false) == SVIN_BOOT_TIMEFIX,
          "no survey status, but a time-only fix: Time Mode");
    CHECK(svin_boot_decide(true, false, true, 5, true, false, false) == SVIN_BOOT_TIMEFIX,
          "survey flags down and a time-only fix - a position set in u-center: kept");
    CHECK(svin_boot_decide(true, false, true, 3, true, false, false) == SVIN_BOOT_START,
          "a survey still running, a 3D fix: start (the receiver carries on with it)");
    CHECK(svin_boot_decide(true, false, true, 5, false, false, false) == SVIN_BOOT_START,
          "a time-only fix that is not OK is not trusted");
    CHECK(svin_boot_decide(false, true, true, 3, true, false, false) == SVIN_BOOT_START,
          "a valid flag from no answer at all means nothing");
    CHECK(svin_boot_decide(false, false, false, 5, true, false, false) == SVIN_BOOT_START,
          "nor does a fix from no answer");
    CHECK(svin_boot_decide(false, false, false, 0, false, false, false) == SVIN_BOOT_START,
          "a receiver that answers nothing gets a survey, as before");
    /* after a restart (a GR, or one of the receiver's own - build 72): only a
     * time-only fix keeps Time Mode; a valid survey record does not */
    CHECK(svin_boot_decide(true, true, false, 0, false, true, false) == SVIN_BOOT_START,
          "after a restart: a finished survey on record, no fix status - a new survey");
    CHECK(svin_boot_decide(true, true, true, 3, true, true, false) == SVIN_BOOT_START,
          "after a restart: valid on record but a 3D fix - it navigates: a new survey");
    CHECK(svin_boot_decide(true, true, true, 5, true, true, false) == SVIN_BOOT_TIMEFIX,
          "after a restart: a time-only fix - Time Mode kept (stored in the receiver)");
    CHECK(svin_boot_decide(false, false, false, 0, false, true, true) == SVIN_BOOT_TIMEFIX,
          "after a restart: no answers, but the NMEA since it says Time Mode (HDOP 99.99) - kept");
    CHECK(svin_boot_decide(true, false, true, 5, false, true, false) == SVIN_BOOT_START,
          "after a restart: a time-only fix that is not OK is not trusted either");
    CHECK(svin_boot_decide(true, false, true, 2, true, false, false) == SVIN_BOOT_START &&
          svin_boot_decide(true, false, true, 4, true, false, false) == SVIN_BOOT_START &&
          svin_boot_decide(true, false, true, 6, true, false, false) == SVIN_BOOT_START,
          "only fix type 5 is Time Mode");

    /* the polls */
    uint32_t dur, acc; bool valid, active;
    Serial1.reset();
    Serial1.at(30, NMEA); Serial1.at(60, frame(0x05, 0x01, {0x06, 0x00}));     /* an ACK on the way */
    Serial1.answer(0x01, 0x03, 120, nav_status(5, 0x0D)); Serial1.at(140, NMEA);
    fix = 0xEE; ok = false;
    CHECK(ubx_poll_navstatus(&fix, &ok) && fix == 5 && ok, "NAV-STATUS: a time-only fix behind NMEA and an ACK");
    const uint8_t poll[8] = {0xB5, 0x62, 0x01, 0x03, 0x00, 0x00, 0x04, 0x0D};
    CHECK(Serial1.tx.size() == 8 && !memcmp(Serial1.tx.data(), poll, 8),
          "the NAV-STATUS poll is B5 62 01 03 00 00 04 0D");
    CHECK(g_ms - Serial1.t0 <= 150, "and it returns once the answer is in (%u ms)", (unsigned)(g_ms - Serial1.t0));
    Serial1.reset(); Serial1.answer(0x01, 0x03, 80, nav_status(3, 0x01));
    CHECK(ubx_poll_navstatus(&fix, &ok) && fix == 3 && ok, "NAV-STATUS: a 3D fix");
    /* build 72: the receiver's uptime from a whole answer goes to gpsdo_gnss.cpp */
    {
        std::vector<uint8_t> p(16, 0);
        p[4] = 3; p[5] = 0x01; p[12] = 0x15; p[13] = 0xCD; p[14] = 0x5B; p[15] = 0x07;
        Serial1.reset(); Serial1.answer(0x01, 0x03, 80, frame(0x01, 0x03, p));
        g_up_noted = 0; g_up_ms = 0;
        CHECK(ubx_poll_navstatus(&fix, &ok) && g_up_noted == 1 && g_up_ms == 123456789u,
              "NAV-STATUS: its uptime handed on (%d, %u)", g_up_noted, (unsigned)g_up_ms);
        auto f = frame(0x01, 0x03, p); f.resize(6 + 10);
        Serial1.reset(); Serial1.answer(0x01, 0x03, 50, f);
        g_up_noted = 0;
        CHECK(ubx_poll_navstatus(&fix, &ok) && g_up_noted == 0, "...and nothing from a frame cut before it");
    }
    /* build 74: with the next solution, as a real receiver answers */
    Serial1.reset(); Serial1.at(20, NMEA); Serial1.answer(0x01, 0x03, 950, nav_status(5, 0x01));
    fix = 0; ok = false;
    CHECK(ubx_poll_navstatus(&fix, &ok) && fix == 5 && ok && g_ms - Serial1.t0 >= 950 && g_ms - Serial1.t0 <= 970,
          "NAV-STATUS: an answer 950 ms after the poll, with the next solution, is read (%u ms)",
          (unsigned)(g_ms - Serial1.t0));
    Serial1.reset(); Serial1.at(20, NMEA); Serial1.answer(0x01, 0x03, 1800, nav_status(5, 0x01));
    CHECK(ubx_poll_navstatus(&fix, &ok) && fix == 5, "...and one 1.8 s after it, behind its NMEA at 9600 baud");
    Serial1.reset(); Serial1.at(20, NMEA); Serial1.answer(0x01, 0x03, 2100, nav_status(5, 0x01));
    CHECK(!ubx_poll_navstatus(&fix, &ok) && g_ms - Serial1.t0 >= 2000 && g_ms - Serial1.t0 <= 2010,
          "NAV-STATUS: an answer after 2 s is no answer (%u ms)", (unsigned)(g_ms - Serial1.t0));
    Serial1.reset();
    { auto f = nav_status(5, 0x01); f.resize(6 + 4); Serial1.answer(0x01, 0x03, 50, f); }
    CHECK(!ubx_poll_navstatus(&fix, &ok), "NAV-STATUS: a frame cut before the flags is no answer");
    Serial1.reset();
    { auto f = nav_status(5, 0x01); f.resize(6 + 6); Serial1.answer(0x01, 0x03, 50, f); }
    fix = 0; ok = false;
    CHECK(ubx_poll_navstatus(&fix, &ok) && fix == 5 && ok, "NAV-STATUS: a frame cut after the flags still reads");
    Serial1.reset(); Serial1.answer(0x0D, 0x04, 150, tim_svin(2700, 4000000u, 1, 0));
    CHECK(ubx_poll_svin(&dur, &acc, &valid, &active) && dur == 2700 && acc == 2000 && valid && !active,
          "TIM-SVIN: a finished survey (2700 s, variance 4e6 mm2 = 2000 mm)");
    /* build 75: TIM-SVIN with the receiver's next navigation solution, up to
     * a second after the poll - past the 500 ms window it had - and every
     * byte read meanwhile on to the other readers, a TIM-TP's too */
    Serial1.reset();
    Serial1.at(300, frame(0x0D, 0x01, std::vector<uint8_t>(16, 0)));
    Serial1.answer(0x0D, 0x04, 980, tim_svin(120, 1000000u, 0, 1));
    {
        const int tp0 = g_tp_fed, gn0 = g_gn_fed, n0 = gps.n;
        CHECK(ubx_poll_svin(&dur, &acc, &valid, &active) && dur == 120 && acc == 1000 && !valid && active,
              "TIM-SVIN 980 ms after the poll, with the next solution: read");
        const int got = (int)Serial1.pos;
        CHECK(got > 0 && g_tp_fed - tp0 == got && g_gn_fed - gn0 == got && gps.n - n0 == got,
              "...every byte read meanwhile, a TIM-TP's with them, on to the other readers (%d)", got);
    }
    Serial1.reset(); Serial1.answer(0x0D, 0x04, 1600, tim_svin(120, 1000000u, 0, 1));
    CHECK(!ubx_poll_svin(&dur, &acc, &valid, &active) && g_ms - Serial1.t0 >= 1500 && g_ms - Serial1.t0 <= 1520,
          "TIM-SVIN later than 1.5 s: no answer, after 1.5 s (%u ms)", (unsigned)(g_ms - Serial1.t0));

    /* the whole check, as gpsdo_gps_init() runs it */
    Serial1.reset();
    Serial1.answer(0x0D, 0x04, 700, tim_svin(2700, 4000000u, 1, 1), 1);       /* too late once */
    Serial1.answer(0x0D, 0x04, 150, tim_svin(2700, 4000000u, 1, 1));
    Serial1.answer(0x01, 0x03, 90, nav_status(5, 0x0D));
    CHECK(boot_check() == SVIN_BOOT_SURVEYED && s_valid && s_active && s_dur == 2700,
          "boot: TIM-SVIN 700 ms after the poll - past the 500 ms window, inside the 1.5 s (build 75) - valid, active still up: not restarted");
    printf("    that check took %u ms\n", (unsigned)(g_ms - Serial1.t0));
    Serial1.reset(); Serial1.answer(0x01, 0x03, 90, nav_status(5, 0x0D));
    CHECK(boot_check() == SVIN_BOOT_TIMEFIX && !s_got && s_got_fix,
          "boot: no survey status, a time-only fix: Time Mode kept");
    /* build 74: as the receivers on 25.11 answered - TIM-SVIN with one
     * solution, NAV-STATUS with the next, 950 ms after its poll */
    Serial1.reset();
    Serial1.answer(0x0D, 0x04, 150, tim_svin(0, 0u, 0, 0));
    Serial1.answer(0x01, 0x03, 950, nav_status(5, 0x0D));
    CHECK(boot_check() == SVIN_BOOT_TIMEFIX && s_got && !s_valid && s_got_fix && s_fix == 5,
          "boot: survey flags down, the time-only fix a second later - a position set in u-center: kept");
    Serial1.reset();
    Serial1.answer(0x0D, 0x04, 150, tim_svin(3, 0xFFFFFFFFu, 0, 1));
    Serial1.answer(0x01, 0x03, 90, nav_status(3, 0x01));
    CHECK(boot_check() == SVIN_BOOT_START && s_got && s_acc == 65535,
          "boot: a survey of its own just begun, a 3D fix: a survey is started");
    Serial1.reset();
    CHECK(boot_check() == SVIN_BOOT_START && !s_got && !s_got_fix, "boot: a receiver that answers nothing: a survey, as before");

    printf("svinboot: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
