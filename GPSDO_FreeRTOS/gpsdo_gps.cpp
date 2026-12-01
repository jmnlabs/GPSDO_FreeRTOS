/**
 * gpsdo_gps.cpp — vGpsTask — GPS NMEA parsing and UBX configuration
 *
 * Part of GPSDO v1.10.77rt
 * Author:   J. M. Niewiński
 * GitHub:   https://github.com/jmnlabs/GPSDO_FreeRTOS
 * Based on: GPSDO v0.06c by André Balsa
 * AI:       Claude Opus 5 (Anthropic), GLM-5.3 Max (Z.ai), Qwen3.8-Max
 *
 *
 * Reads NMEA sentences from Serial1 (38400 Bd), feeds TinyGPS++, and
 * publishes fix data to gGps under xGpsMutex.
 *
 * At boot - and after a restart (GR), or a receiver that lost its settings -
 * finds the receiver at whichever standard rate it talks: 9600, 19200, 38400,
 * 57600 or 115200 baud. Then sends UBX configuration: stationary navigation
 * mode, 1 Hz update rate.
 * Handles ACK-ACK / ACK-NAK with bounded retries and minimal-mask
 * fallback for stripped NEO-6M firmware variants.
 */

#include "gpsdo_config.h"
#include "gpsdo_state.h"
#include "gpsdo_ubx_timtp.h"
#include "gpsdo_gnss.h"
#include <Arduino.h>
#include <TinyGPS++.h>
#include <string.h>

static TinyGPSPlus gps;

/* Serial port for echo / messages */
#if defined(GPSDO_BLUETOOTH_PARALLEL)
  #define CLI_SER g_tee
#elif defined(GPSDO_BLUETOOTH)
  #define CLI_SER Serial2
#else
  #define CLI_SER Serial
#endif

/* ---- the survey-in's limits (SVT / SVA, build 72) ----------------------
 * The build's own - kept here too, for a gpsdo_config.h that has lost them -
 * and the operator's over them, 0 meaning "not set" (gpsdo_state.h). */
#ifndef GPSDO_SVIN_MIN_SECS
#define GPSDO_SVIN_MIN_SECS   300u
#endif
#ifndef GPSDO_SVIN_ACC_LIMIT
#define GPSDO_SVIN_ACC_LIMIT  5000u
#endif
uint32_t gnss_svin_min_s(void)  { return g_svin_min_s  ? g_svin_min_s  : (uint32_t)GPSDO_SVIN_MIN_SECS; }
uint32_t gnss_svin_acc_mm(void) { return g_svin_acc_mm ? g_svin_acc_mm : (uint32_t)GPSDO_SVIN_ACC_LIMIT; }

/* The limits the survey under way was started with (0 = none started), and
 * its accuracy at the last poll: the monitor goes by the first, the report
 * shows both. */
static uint32_t s_svin_run_min_s = 0, s_svin_run_acc_mm = 0, s_svin_now_mm = 0;

/* The limits the receiver's Time Mode rests on, as far as this firmware
 * knows (build 74): those of the last survey it started, or - for one the
 * receiver was in at boot - the ones in force then. A GR after SVT or SVA
 * has moved away from them starts a survey even on a receiver that kept its
 * Time Mode through the reset, as a ZED-F9T does: what SVT and SVA say they
 * do ("GR restarts the receiver and starts one"). A restart of the
 * receiver's own does not - it keeps what it kept, and the new limits wait
 * for the next GR. */
static uint32_t s_svin_base_min_s = 0, s_svin_base_acc_mm = 0;

/* The receiver's name at the head of its lines (build 74): what MON-VER calls
 * it, less a variant number - "LEA-M8T", "ZED-F9T" - or its generation where
 * it names no model, as a u-blox 6 does ("u-blox 6"), and "GPS" while it has
 * not said what it is. Up to build 73 every one of them was "LEA-T:", a
 * ZED-F9T's too. Not "GNSS": that is the board's own, for the receiver
 * settings' outcomes, and the tuner takes those at any time. */
static char s_rx_tag[24] = "GPS";
static void rx_tag_set(bool known, const gnss_id_t *id)
{
    static const char *const GEN[11] = { "GPS", "GPS", "GPS", "GPS", "GPS",
        "u-blox 5", "u-blox 6", "u-blox 7", "u-blox M8", "u-blox F9", "u-blox M10" };
    size_t n = 0;
    if (known && id->mod[0]) {
        for (const char *q = id->mod; *q && n < sizeof(s_rx_tag) - 1u; q++)
            if (*q > ' ' && *q < 0x7F) s_rx_tag[n++] = *q;
        if (n > 2u && s_rx_tag[n - 2u] == '-' &&          /* "LEA-M8T-0": the variant goes */
            s_rx_tag[n - 1u] >= '0' && s_rx_tag[n - 1u] <= '9') n -= 2u;
    }
    if (n == 0u) {
        const char *g = known ? GEN[id->gen <= 10u ? id->gen : 0u] : "GPS";
        while (g[n] && n < sizeof(s_rx_tag) - 1u) { s_rx_tag[n] = g[n]; n++; }
    }
    s_rx_tag[n] = '\0';
}
static void rx_say(void) { OUT_SERIAL.print(s_rx_tag); OUT_SERIAL.print(": "); }
/* For the TFT's boot list (build 75; up to build 74 it said "LEA timing" for
 * every receiver): the name above, NULL while the receiver has not said what
 * it is; and whether the survey's check found it no timing receiver -
 * navigation mode, nothing about a survey sent to it. */
static bool s_rx_nav = false;
const char *gnss_rx_name(void) { return strcmp(s_rx_tag, "GPS") != 0 ? s_rx_tag : NULL; }
bool gnss_rx_navigation(void) { return s_rx_nav; }

/* A wait for the receiver's set-up, at boot and in the GPS task (build 72).
 * Before the scheduler, delay(); in a task, vTaskDelay(), which lets the
 * other tasks run - delay() spins, and the GPS task sits above the console,
 * the sensors and the displays. GR runs the set-up again from it. */
static void gps_wait(uint32_t ms)
{
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        const TickType_t t = pdMS_TO_TICKS(ms);
        vTaskDelay(t ? t : 1);
    } else {
        delay(ms);
    }
}

/* GR, the receiver restart (build 72) - see gps_restart_run() at the end. */
static volatile uint8_t s_gr_req  = 0;      /* GNSS_START_* asked for; 0 = none */
static volatile bool    s_gr_busy = false;  /* from the ask to the end of it    */
static uint8_t  s_gr_start = 0;             /* the last one's start             */
static uint16_t s_gr_count = 0;             /* since boot                       */
static uint32_t s_gr_end_ms = 0, s_gr_took_ms = 0;
static bool     s_gr_answer = false;        /* the receiver took UBX after it   */
static void gps_restart_run(uint8_t start, uint8_t why);

/* A receiver that has lost its settings, set up again (build 72) - see
 * gps_resetup_due() at the end. Why it was asked for: */
enum { RS_SURVEY = 1, RS_UPTIME = 2, RS_SILENT = 3 };
static volatile uint8_t s_rs_why = 0;       /* RS_* asked for; 0 = none         */
static uint16_t s_rs_count = 0;             /* done since boot                   */
static uint8_t  s_rs_last_why = 0;
static uint32_t s_rs_end_ms = 0, s_rs_took_ms = 0;
static uint32_t s_watch_last = 0;           /* the last NMEA sentence            */
static bool     s_watch_seen = false;       /* one seen since the watch was armed */
static void gps_resetup_ask(uint8_t why);
static bool gps_resetup_due(void);
static void gps_watch(bool fresh);
static void gps_tunnel_done(void);

/* ---- UBX configuration ------------------------------------------------ */
#ifdef GPSDO_UBX_CONFIG

static void flush_rx(uint32_t ms)
{
    /* Drain Serial1 RX for `ms` milliseconds, discard all bytes.
     * Called after baud rate transitions to clear framing garbage. */
    uint32_t end = millis() + ms;
    while (millis() < end) {
        while (Serial1.available()) Serial1.read();
        gps_wait(5);
    }
}

static void send_ubx(const uint8_t *msg, uint8_t len)
{
    for (int i = 0; i < len; i++) Serial1.write(msg[i]);
    Serial1.flush();
}

/*
 * ubx_cksum — compute u-blox checksum in-place on msg[2..len-3].
 * Writes CK_A to msg[len-2] and CK_B to msg[len-1].
 */
static void ubx_cksum(uint8_t *msg, uint8_t len)
{
    uint8_t cka = 0, ckb = 0;
    for (uint8_t i = 2; i < len - 2; i++) { cka += msg[i]; ckb += cka; }
    msg[len - 2] = cka;
    msg[len - 1] = ckb;
}

/*
 * get_ubx_ack — wait for UBX-ACK-ACK or UBX-ACK-NAK.
 *
 * Two independent byte-level state machines run in parallel so that
 * NMEA bytes flowing in parallel do not confuse the matcher.
 *
 * The inner loop drains Serial1 CONTINUOUSLY — it does NOT call delay()
 * unless the FIFO is empty. At 38400 baud ~3840 B/s arrive; a delay(1)
 * whenever no byte is immediately available lets 3-4 bytes pile up per
 * ms, and over a 2000 ms window that overflows the 256-byte ring buffer
 * roughly 30 times, silently dropping the 10-byte ACK.
 *
 * Returns: +1 = ACK-ACK, -1 = ACK-NAK, 0 = timeout
 */
static int8_t get_ubx_ack(const uint8_t *msg, uint32_t timeout_ms = 1500)
{
    bool sched_running = (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING);

    uint8_t ack_frame[10], nak_frame[10];
    ack_frame[0]=0xB5; ack_frame[1]=0x62;
    ack_frame[2]=0x05; ack_frame[3]=0x01;
    ack_frame[4]=0x02; ack_frame[5]=0x00;
    ack_frame[6]=msg[2]; ack_frame[7]=msg[3];
    ack_frame[8]=0; ack_frame[9]=0;
    for (int i=2;i<8;i++){ack_frame[8]+=ack_frame[i];ack_frame[9]+=ack_frame[8];}

    memcpy(nak_frame, ack_frame, 10);
    nak_frame[3] = 0x00;
    nak_frame[8]=0; nak_frame[9]=0;
    for (int i=2;i<8;i++){nak_frame[8]+=nak_frame[i];nak_frame[9]+=nak_frame[8];}

    uint8_t ack_id = 0, nak_id = 0;
    uint32_t t0 = millis();

    while ((millis() - t0) < timeout_ms) {
        if (Serial1.available()) {
            /* Drain available bytes without delay — prevents RX ring buffer
             * overflow at 38400 baud when NMEA runs in parallel. */
            uint8_t b = (uint8_t)Serial1.read();

            if (b == ack_frame[ack_id]) {
                if (++ack_id >= 10) return +1;
            } else {
                ack_id = (b == ack_frame[0]) ? 1u : 0u;
            }

            if (b == nak_frame[nak_id]) {
                if (++nak_id >= 10) {
                    OUT_SERIAL.println("UBX: NAK received");
                    return -1;
                }
            } else {
                nak_id = (b == nak_frame[0]) ? 1u : 0u;
            }
        } else {
            /* Yield only when truly nothing to read */
            if (sched_running) vTaskDelay(pdMS_TO_TICKS(1));
            else                delay(1);
        }
    }
    return 0;
}

/*
 * ubx_send_cfg_msg — send UBX-CFG-MSG to enable/disable one NMEA sentence.
 *
 * UBX-CFG-MSG (class=0x06 id=0x01 length=3):
 *   payload[0] = NMEA message class (0xF0 for standard NMEA)
 *   payload[1] = NMEA message ID
 *   payload[2] = output rate (0=disabled, 1=every fix)
 *
 * Waits up to 500 ms for ACK.
 * Returns true on ACK, false on timeout/NAK.
 *
 * Used to silence noisy NMEA sentences before sending CFG-NAV5 so the
 * 256-byte RX ring buffer does not overflow and drop the ACK response.
 */
static bool ubx_send_cfg_msg(uint8_t nmea_class, uint8_t nmea_id, uint8_t rate)
{
    uint8_t msg[11] = {
        0xB5, 0x62,       /* UBX header  */
        0x06, 0x01,       /* CFG-MSG     */
        0x03, 0x00,       /* length = 3  */
        nmea_class, nmea_id, rate,
        0x00, 0x00        /* CK_A, CK_B  */
    };
    ubx_cksum(msg, sizeof(msg));
    send_ubx(msg, sizeof(msg));
    return (get_ubx_ack(msg, 500) == +1);
}

/*
 * ubx_reduce_nmea — disable noisy NMEA sentences, keep only GGA + RMC.
 *
 * GY-NEO6MV2 / NEO-6M default output:
 *   GGA (F0 00) ← KEEP — provides fix, alt, sats, HDOP
 *   GLL (F0 01) ← DISABLE — position only, redundant
 *   GSA (F0 02) ← DISABLE — DOP + active sats, ~70 B/s
 *   GSV (F0 03) ← DISABLE — satellites in view, largest output: 3×70 B = 210 B/s
 *   RMC (F0 04) ← KEEP — provides date, time, speed
 *   VTG (F0 05) ← DISABLE — course/speed, redundant
 *
 * At 38400 baud with full NMEA: ~460–710 B/s.
 * After reduction (GGA+RMC only): ~150 B/s = 1 byte every 6.7 ms.
 * The 10-byte ACK response for CFG-NAV5 is now safe from buffer overflow.
 *
 * Returns count of successfully ACKed disable commands (0–4).
 * A return value < 4 means some commands were not ACKed, which is normal
 * for locked/stripped firmware; CFG-NAV5 is still attempted.
 */
static uint8_t ubx_reduce_nmea(void)
{
    uint8_t ok = 0;
    /* Small inter-command gap so module does not see back-to-back UBX
     * while still sending NMEA — 20 ms > one NMEA sentence at 38400. */
    struct { uint8_t cls; uint8_t id; } const disable_list[] = {
        {0xF0, 0x01},   /* GLL */
        {0xF0, 0x02},   /* GSA */
        {0xF0, 0x03},   /* GSV */
        {0xF0, 0x05},   /* VTG */
    };
    for (uint8_t i = 0; i < 4; i++) {
        if (ubx_send_cfg_msg(disable_list[i].cls, disable_list[i].id, 0)) {
            ok++;
        }
        gps_wait(20);
    }
    /* Drain residual NMEA that was queued before disabling */
    flush_rx(150);
    return ok;
}

/* ======================================================================
 * Survey-in / Time Mode for LEA-6T / LEA-M8T timing receivers
 * ====================================================================== */
#ifdef GPSDO_GPS_TIMING

/* Start survey-in. The LEA-6T and LEA-M8T accept different Time Mode
 * commands:
 *   1. CFG-TMODE2 (0x06 0x3D), 28-byte payload  — LEA-M8T
 *   2. CFG-TMODE  (0x06 0x1D), 28-byte payload  — LEA-6T (u-blox 6)
 *   3. CFG-VALSET (0x06 0x8A), CFG-TMODE-* keys  — ZED-F9T (Gen9)
 *      Gen9 deprecates the legacy CFG-TMODE* frames (gone as of firmware
 *      TIM 2.24) in favour of the configuration-key interface, and
 *      reports survey-in via NAV-SVIN (TIM-SVIN too, on Dan's TIM 2.01),
 *      confirmed on real hardware. The accuracy key is in 0.1 mm units (×10).
 * With the receiver's generation known (gen, from MON-VER - build 72) only
 * its own goes out: 1 to an M8, 2 to a u-blox 6 (or 5), 3 to an F9 or later.
 * Not known (0): each in turn, stopping at the first ACK, as before.
 * Returns true on an ACK. Caller logs which (if any) succeeded. */
static bool ubx_start_survey_in(uint8_t gen, bool anew)
{
    const uint32_t dur = gnss_svin_min_s();       /* seconds: SVT, or the build's */
    const uint32_t acc = gnss_svin_acc_mm();      /* mm:      SVA, or the build's */
    /* What this survey runs to: the monitor goes by it, and the report says
     * so when SVT / SVA have been changed since (build 72). */
    s_svin_run_min_s = dur;
    s_svin_run_acc_mm = acc;
    s_svin_base_min_s = dur;                      /* build 74 */
    s_svin_base_acc_mm = acc;
    rx_say(); OUT_SERIAL.print("survey-in limits ");
    OUT_SERIAL.print(dur);  OUT_SERIAL.print(" s, ");
    OUT_SERIAL.print(acc);  OUT_SERIAL.println(" mm");

    /* ---- Variant 1: CFG-TMODE2 (0x3D), 28-byte payload (LEA-M8T) ----
     * timeMode u1@0, reserved1 u1@1, flags u2@2, ecef/lat i4@4..15,
     * fixedPosAcc u4@16, svinMinDur u4@20, svinAccLimit u4@24. */
    if (gen == 0u || gen == 8u) {
        uint8_t m[8 + 28];
        memset(m, 0, sizeof(m));
        m[0]=0xB5; m[1]=0x62; m[2]=0x06; m[3]=0x3D; m[4]=28; m[5]=0x00;
        m[6+0]=0x01;            /* timeMode = 1 (survey-in) */
        m[6+20]=dur&0xFF; m[6+21]=(dur>>8)&0xFF; m[6+22]=(dur>>16)&0xFF; m[6+23]=(dur>>24)&0xFF;
        m[6+24]=acc&0xFF; m[6+25]=(acc>>8)&0xFF; m[6+26]=(acc>>16)&0xFF; m[6+27]=(acc>>24)&0xFF;
        ubx_cksum(m, sizeof(m));
        send_ubx(m, sizeof(m));
        if (get_ubx_ack(m, 1500) == +1) {
            rx_say(); OUT_SERIAL.println("accepted CFG-TMODE2 (28B)");
            return true;
        }
        flush_rx(150);
    }

    /* ---- Variant 2: CFG-TMODE (0x1D), 28-byte payload (LEA-6T) ----
     * u-blox 6 original Time Mode: timeMode u4@0 (note: u4, not u1+flags),
     * fixedPosX i4@4, fixedPosY i4@8, fixedPosZ i4@12, fixedPosVar u4@16,
     * svinMinDur u4@20, svinVarLimit u4@24. timeMode=1 = survey-in.
     * Its limit is a VARIANCE in mm^2, as TIM-SVIN's meanV is, not TMODE2's
     * accuracy in mm: so the accuracy squared, at most what a u4 holds (build
     * 72; it went as the plain millimetres before, a far tighter limit). */
    if (gen == 0u || gen <= 6u) {
        const uint64_t v2 = (uint64_t)acc * acc;
        const uint32_t var = v2 > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v2;
        uint8_t m[8 + 28];
        memset(m, 0, sizeof(m));
        m[0]=0xB5; m[1]=0x62; m[2]=0x06; m[3]=0x1D; m[4]=28; m[5]=0x00;
        m[6+0]=0x01; m[6+1]=0x00; m[6+2]=0x00; m[6+3]=0x00;  /* timeMode u4 = 1 */
        m[6+20]=dur&0xFF; m[6+21]=(dur>>8)&0xFF; m[6+22]=(dur>>16)&0xFF; m[6+23]=(dur>>24)&0xFF;
        m[6+24]=var&0xFF; m[6+25]=(var>>8)&0xFF; m[6+26]=(var>>16)&0xFF; m[6+27]=(var>>24)&0xFF;
        ubx_cksum(m, sizeof(m));
        send_ubx(m, sizeof(m));
        if (get_ubx_ack(m, 1500) == +1) {
            rx_say(); OUT_SERIAL.println("accepted CFG-TMODE (0x1D, 28B)");
            return true;
        }
        flush_rx(150);
    }

    /* ---- Variant 3: CFG-VALSET (0x8A) with CFG-TMODE-* keys (ZED-F9T) ----
     * Gen9 configuration-key interface, confirmed on real hardware. One
     * VALSET frame sets three keys:
     *   CFG-TMODE-MODE         0x20030001  U1  = 1 (survey-in)
     *   CFG-TMODE-SVIN_MIN_DUR 0x40030010  U4  = dur [s]
     *   CFG-TMODE-SVIN_ACC_LIMIT 0x40030011 U4 = acc [0.1 mm]  (NOTE the unit!)
     * VALSET payload: version u1=0, layer u1=1 (RAM), reserved u2=0,
     *   then [keyID u4 little-endian][value little-endian] per item.
     * Accuracy: the limit is in mm; F9T wants 0.1 mm, so ×10. */
    if (gen == 0u || gen >= 9u) {
        /* A survey anew on an F9 in Time Mode (build 74: SVT / SVA changed
         * since its survey): CFG-TMODE-MODE 0 first. Whether a VALSET that
         * leaves MODE at 1 starts its survey again is not known here; from
         * 0 it starts one. RAM only, as below. */
        if (anew && gen >= 9u) {
            uint8_t z[8 + 4 + (4+1)];               /* = 17 */
            memset(z, 0, sizeof(z));
            z[0]=0xB5; z[1]=0x62; z[2]=0x06; z[3]=0x8A;
            z[4]=(uint8_t)(sizeof(z)-8); z[5]=0x00; /* payload length = 9 */
            z[6]=0x00; z[7]=0x01;                   /* version 0, layer 1 (RAM) */
            z[10]=0x01; z[11]=0x00; z[12]=0x03; z[13]=0x20;
            z[14]=0x00;                             /* CFG-TMODE-MODE = 0 (disabled) */
            ubx_cksum(z, sizeof(z));
            send_ubx(z, sizeof(z));
            const bool off_ok = get_ubx_ack(z, 1500) == +1;
            rx_say();
            OUT_SERIAL.println(off_ok
                ? "Time Mode off first (CFG-VALSET), for a survey anew"
                : "Time Mode off first - not ACKed; the survey goes all the same");
            flush_rx(1000);
        }
        const uint32_t acc01 = acc * 10u;          /* mm → 0.1 mm */
        uint8_t m[8 + 4 + (4+1) + (4+4) + (4+4)];   /* = 8+4+5+8+8 = 33 */
        memset(m, 0, sizeof(m));
        uint8_t p = 6;                              /* payload write cursor */
        m[0]=0xB5; m[1]=0x62; m[2]=0x06; m[3]=0x8A;
        m[4]=(uint8_t)(sizeof(m)-8); m[5]=0x00;     /* payload length = 25 */
        /* header: version=0, layer=1 (RAM), reserved=0,0 */
        m[p++]=0x00; m[p++]=0x01; m[p++]=0x00; m[p++]=0x00;
        /* key CFG-TMODE-MODE = 1 (U1) */
        m[p++]=0x01; m[p++]=0x00; m[p++]=0x03; m[p++]=0x20;
        m[p++]=0x01;
        /* key CFG-TMODE-SVIN_MIN_DUR = dur (U4) */
        m[p++]=0x10; m[p++]=0x00; m[p++]=0x03; m[p++]=0x40;
        m[p++]=dur&0xFF; m[p++]=(dur>>8)&0xFF; m[p++]=(dur>>16)&0xFF; m[p++]=(dur>>24)&0xFF;
        /* key CFG-TMODE-SVIN_ACC_LIMIT = acc01 (U4, 0.1 mm) */
        m[p++]=0x11; m[p++]=0x00; m[p++]=0x03; m[p++]=0x40;
        m[p++]=acc01&0xFF; m[p++]=(acc01>>8)&0xFF; m[p++]=(acc01>>16)&0xFF; m[p++]=(acc01>>24)&0xFF;
        ubx_cksum(m, sizeof(m));
        send_ubx(m, sizeof(m));
        if (get_ubx_ack(m, 1500) == +1) {
            rx_say(); OUT_SERIAL.println("accepted CFG-VALSET (F9T/Gen9)");
            return true;
        }
        flush_rx(150);
    }

    return false;   /* none ACKed — caller falls back to monitoring */
}


/* Every byte read while a poll waits for its answer goes on to the GPS task's
 * three readers as well (build 75), as in ubx_poll_monver(): NMEA to
 * TinyGPS++, TIM-TP to the qErr reader, the rest to gpsdo_gnss.cpp. Up to
 * build 74 only what was not UBX went on, and a TIM-TP or an integrity answer
 * that came inside a window was lost: on Dan's ZED-F9T (26.11) qErr said
 * "(wait)" in 583 of 587 status lines while a survey was monitored - its two
 * polls a second kept a window open nearly all the time - and in 2 of 5629
 * outside one. */
static void poll_feed(uint8_t b)
{
    gps.encode(b);
    ubx_timtp_feed(b);
    gnss_feed(b);
}

/* Poll TIM-SVIN (0x0D 0x04) and parse the survey-in status.
 * Fills *dur [s], *acc_mm, *valid, *active. Returns true if a TIM-SVIN
 * frame was decoded. Used by both LEA-6T and LEA-M8T (28-byte payload,
 * confirmed in u-center: B5 62 0D 04 1C 00 ...). */
static bool ubx_poll_svin(uint32_t *dur, uint32_t *acc_mm,
                          bool *valid, bool *active)
{
    const uint8_t cls = 0x0D, id = 0x04;   /* TIM-SVIN, 28-byte payload */
    uint8_t poll[8] = { 0xB5,0x62, cls, id, 0,0, 0,0 };
    ubx_cksum(poll, sizeof(poll));
    send_ubx(poll, sizeof(poll));

    /* Read the response with a yielding window. Yields with vTaskDelay()
     * between reads, so the display task keeps running. Every byte seen while
     * scanning goes on to the other readers (poll_feed(), build 75).
     * The answer comes with the receiver's next navigation solution, up to a
     * second after the poll, and the window was 500 ms (build 75): a poll
     * made in the first half of a second waited in vain, and the phase moves
     * a few ms a second. Marek's LEA-M8T, 26.11: 30 polls in a row unanswered
     * after a GR, and the monitor gave up on a survey under way; 25.11, 242 s
     * without an answer at boot. 1.5 s now; it ends at the answer. */
    uint8_t buf[44]; uint8_t n = 0;
    int state = 0;
    const uint8_t MAX_SLICES = 150;         /* 150 × 10 ms = 1.5 s cap */
    for (uint8_t slice = 0; slice < MAX_SLICES; slice++) {
        while (Serial1.available()) {
            uint8_t b = Serial1.read();
            poll_feed(b);
            if (state == 0) { if (b == 0xB5) state = 1; }
            else if (state == 1) { state = (b == 0x62) ? 2 : 0; }
            else if (state == 2) { state = (b == cls) ? 3 : 0; }
            else if (state == 3) { state = (b == id) ? 4 : 0; n = 0; }
            else { if (n < sizeof(buf)) buf[n++] = b;
                   if (n >= sizeof(buf)) goto done; }
        }
        if (n >= 28) break;                 /* full payload already in */
        /* Before vTaskStartScheduler() this must not be vTaskDelay(): calling it
         * with no scheduler hangs the system. gpsdo_gps_init() now polls once, to
         * see whether the receiver is already in Time Mode, so this path is
         * genuinely reached both before and after the scheduler starts. */
        if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
            vTaskDelay(pdMS_TO_TICKS(10));  /* yield — does NOT starve displays */
        else
            delay(10);
    }
done:
    if (n < 28) return false;
    /* TIM-SVIN payload (buf[0..1] = length, payload starts at buf[2]):
     *   dur(u4)@0, meanX/Y/Z(i4)@4..15, meanV(u4)@16, obs(u4)@20,
     *   valid(u1)@24, active(u1)@25.
     * meanV is the position VARIANCE in mm² — take the square root to get a
     * 1-sigma accuracy in mm. Early in the survey the receiver reports
     * 0xFFFFFFFF ("no estimate yet"); we clamp that to 65535 mm. */
    *dur    = buf[2+0] | (buf[2+1]<<8) | (buf[2+2]<<16) | ((uint32_t)buf[2+3]<<24);
    uint32_t meanV = buf[2+16]| (buf[2+17]<<8)| (buf[2+18]<<16)| ((uint32_t)buf[2+19]<<24);
    /* integer sqrt (Newton) — meanV up to ~4e9 fits in u32 */
    uint32_t r = meanV, x = (meanV >> 1) + 1;
    if (meanV > 1) { while (x < r) { r = x; x = (meanV / x + x) >> 1; } }
    else           { r = meanV; }
    if (r > 65535u) r = 65535u;
    *acc_mm = r;                    /* sqrt(variance) = 1-sigma accuracy [mm] */
    *valid  = buf[2+24] != 0;
    *active = buf[2+25] != 0;
    return true;
}


/* Poll NAV-SVIN (0x01 0x3B) and parse the survey-in status — the Gen9/F9T
 * channel (TIM-SVIN may not answer on an F9T; Dan's ZED-F9T, TIM 2.01,
 * answers both). Same out-params as ubx_poll_svin(). 40-byte payload, as
 * u-blox gives it (pyubx2 has the same):
 *   version(u1)@0, reserved@1..3, iTOW(u4)@4, dur(u4)@8 [s],
 *   meanX/Y/Z(i4)@12..23, meanXHP/YHP/ZHP@24..26, reserved@27,
 *   meanAcc(u4)@28 [0.1 mm], obs(u4)@32, valid(u1)@36, active(u1)@37.
 * Up to build 74 it was read 4 bytes early, as if the version and its three
 * reserved bytes were not there: iTOW for dur, the mean's 0.1 mm parts for
 * meanAcc, the low byte of obs - hardly ever 0 - for valid. So every NAV-SVIN
 * answer that came inside the window was a finished survey: the monitor said
 * "survey-in complete (valid flag)" and stopped, the receiver surveying on in
 * navigation mode - Dan's ZED-F9T on 26.11, a survey to SVT 86400 "ended"
 * minutes in - and at boot "already in Time Mode from an earlier survey"
 * with a dur of some 380 million seconds. Most answers came with the next
 * navigation solution, after the window, and TIM-SVIN's were read: his lines
 * looked right until one did not.
 * NOTE meanAcc is a DIRECT accuracy in 0.1 mm units (no sqrt, unlike the
 * TIM-SVIN variance) — convert to mm by /10. */
static bool ubx_poll_svin_nav(uint32_t *dur, uint32_t *acc_mm,
                              bool *valid, bool *active)
{
    const uint8_t cls = 0x01, id = 0x3B;   /* NAV-SVIN, 40-byte payload */
    uint8_t poll[8] = { 0xB5,0x62, cls, id, 0,0, 0,0 };
    ubx_cksum(poll, sizeof(poll));
    send_ubx(poll, sizeof(poll));

    /* The window, and the bytes read in it, as ubx_poll_svin()'s (build 75). */
    uint8_t buf[52]; uint8_t n = 0;
    int state = 0;
    const uint8_t MAX_SLICES = 150;         /* 150 × 10 ms = 1.5 s cap */
    for (uint8_t slice = 0; slice < MAX_SLICES; slice++) {
        while (Serial1.available()) {
            uint8_t b = Serial1.read();
            poll_feed(b);
            if (state == 0) { if (b == 0xB5) state = 1; }
            else if (state == 1) { state = (b == 0x62) ? 2 : 0; }
            else if (state == 2) { state = (b == cls) ? 3 : 0; }
            else if (state == 3) { state = (b == id) ? 4 : 0; n = 0; }
            else { if (n < sizeof(buf)) buf[n++] = b;
                   if (n >= sizeof(buf)) goto done2; }
        }
        if (n >= 42) break;                 /* length + payload in (build 75) */
        /* Same guard as ubx_poll_svin(): vTaskDelay() before
         * vTaskStartScheduler() writes through pxCurrentTCB, which is still
         * NULL, so the board takes a hard fault and the default handler spins
         * with interrupts off — no output, no watchdog, nothing but the reset
         * button.
         *
         * This path is reached because NAV-SVIN is polled, the generation not
         * known, when TIM-SVIN did not answer inside its window: a LEA-6T
         * still starting up — the cold power-on case, as against a reset
         * where the receiver keeps running — falls through to here. */
        if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
            vTaskDelay(pdMS_TO_TICKS(10));
        else
            delay(10);
    }
done2:
    /* payload starts at buf[2] (buf[0..1] = length, which must say 40) */
    if (n < 42 || (buf[0] | (buf[1] << 8)) != 40) return false;
    *dur = buf[2+8] | (buf[2+9]<<8) | (buf[2+10]<<16) | ((uint32_t)buf[2+11]<<24);
    uint32_t meanAcc01 = buf[2+28]| (buf[2+29]<<8)| (buf[2+30]<<16)| ((uint32_t)buf[2+31]<<24);
    uint32_t mm = meanAcc01 / 10u;          /* 0.1 mm → mm */
    if (mm > 65535u) mm = 65535u;
    *acc_mm = mm;
    *valid  = buf[2+36] != 0;
    *active = buf[2+37] != 0;
    return true;
}


/* -- navstatus_decode() and svin_boot_decide(): pure, lifted out for svinboot_test -- */
/* NAV-STATUS (0x01 0x03), 16-byte payload: iTOW(u4)@0, gpsFix(u1)@4 - 0 none,
 * 1 dead reckoning, 2 2D, 3 3D, 4 GPS + dead reckoning, 5 TIME ONLY -
 * flags(x1)@5, bit 0 gpsFixOk. A time-only fix is what a timing receiver
 * reports while it holds its position fixed: Time Mode, however it got there. */
static bool navstatus_decode(const uint8_t *pl, uint16_t n, uint8_t *fix, bool *fix_ok)
{
    if (n < 6u) return false;
    *fix    = pl[4];
    *fix_ok = (pl[5] & 0x01u) != 0u;
    return true;
}

/* What to do with the survey at boot, from what the receiver said.
 *
 * A finished survey is enough on its own: `valid` set means the receiver has
 * its position, whatever `active` says - some firmware leaves it up after the
 * survey has finished, which is why the monitor in vGpsTask has always gone
 * by `valid` alone; this check wanted `active` down as well, until build 72.
 * A time-only fix is enough on its own too: that IS Time Mode, whether a
 * survey or a position set in u-center put the receiver there, and a survey
 * started on top of it throws the position away.
 *
 * After the receiver has restarted (`after`: a GR, or a restart of its own -
 * build 72) the survey's flags are no guide. It keeps a survey's progress
 * across a restart, but not the Time Mode this firmware set in its RAM: a
 * survey finished before can read valid while it navigates. Only a time-only
 * fix says it kept Time Mode (set in its own storage, as from u-center) - from
 * NAV-STATUS, or the NMEA's HDOP of 99.99 (time_nmea: from sentences since
 * the restart, build 74); anything else gets a new survey. */
typedef enum { SVIN_BOOT_START = 0, SVIN_BOOT_SURVEYED, SVIN_BOOT_TIMEFIX } svin_boot_t;

static svin_boot_t svin_boot_decide(bool got_svin, bool valid, bool got_fix,
                                    uint8_t fix, bool fix_ok, bool after, bool time_nmea)
{
    const bool timefix = got_fix && fix_ok && fix == 5u;
    if (after) return (timefix || time_nmea) ? SVIN_BOOT_TIMEFIX : SVIN_BOOT_START;
    if (got_svin && valid) return SVIN_BOOT_SURVEYED;
    if (timefix) return SVIN_BOOT_TIMEFIX;
    return SVIN_BOOT_START;
}
/* -- end of the survey check's pure part -- */

/* Poll NAV-STATUS for the fix type (see navstatus_decode()). Every u-blox
 * generation this firmware drives answers it. The scanner and the guard for
 * the time before the scheduler are those of ubx_poll_svin().
 *
 * The answer comes with the receiver's next navigation solution, up to a
 * second after the poll. The window was 500 ms, and it always closed first
 * (build 74): every capture to 25.11 - LEA-6T, LEA-M8T, NEO-6 and ZED-F9T,
 * at boot and after a GR - says "no fix status", as the survey's poll just
 * before it is answered with one solution and this one waits for the next.
 * 2 s now; it ends at the answer. */
static bool ubx_poll_navstatus(uint8_t *fix, bool *fix_ok)
{
    const uint8_t cls = 0x01, id = 0x03;   /* NAV-STATUS, 16-byte payload */
    uint8_t poll[8] = { 0xB5,0x62, cls, id, 0,0, 0,0 };
    ubx_cksum(poll, sizeof(poll));
    send_ubx(poll, sizeof(poll));

    uint8_t buf[2 + 16]; uint8_t n = 0;    /* the length, then the payload */
    int state = 0;
    for (uint8_t slice = 0; slice < 200; slice++) {  /* 200 x 10 ms = 2 s cap */
        while (Serial1.available()) {
            uint8_t b = Serial1.read();
            poll_feed(b);                    /* build 75 */
            if (state == 0) { if (b == 0xB5) state = 1; }
            else if (state == 1) { state = (b == 0x62) ? 2 : 0; }
            else if (state == 2) { state = (b == cls) ? 3 : 0; }
            else if (state == 3) { state = (b == id) ? 4 : 0; n = 0; }
            else { if (n < sizeof(buf)) buf[n++] = b;
                   if (n >= sizeof(buf)) goto done3; }
        }
        if (n >= sizeof(buf)) break;
        if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING)
            vTaskDelay(pdMS_TO_TICKS(10));
        else
            delay(10);
    }
done3:
    if (n < 2u + 6u) return false;
    /* The receiver's uptime too, from a whole answer (build 72): the mark a
     * restart of its own is told against (gpsdo_gnss.cpp). */
    if (n >= 2u + 16u)
        gnss_note_uptime((uint32_t)buf[14] | ((uint32_t)buf[15] << 8) |
                         ((uint32_t)buf[16] << 16) | ((uint32_t)buf[17] << 24));
    return navstatus_decode(buf + 2, (uint16_t)(n - 2u), fix, fix_ok);
}

/* MON-VER (0A 04), asked by the survey's check when the receiver's identity is
 * not known yet (build 72): what it is decides whether a survey is sent at all,
 * and which Time Mode message. Every byte goes to gnss_feed(), which reads
 * MON-VER, and to the other two readers, as in the GPS task. gps_wait() serves
 * before the scheduler and in the task alike. */
static bool ubx_poll_monver(gnss_id_t *id)
{
    uint8_t poll[8] = { 0xB5,0x62, 0x0A, 0x04, 0,0, 0,0 };
    ubx_cksum(poll, sizeof(poll));
    send_ubx(poll, sizeof(poll));
    for (uint8_t slice = 0; slice < 80; slice++) {      /* 80 x 10 ms = 800 ms cap */
        while (Serial1.available()) {
            const uint8_t c = (uint8_t)Serial1.read();
            gps.encode(c);
            ubx_timtp_feed(c);
            gnss_feed(c);
        }
        if (gnss_identity(id)) return true;
        gps_wait(10);
    }
    return false;
}


/* Non-blocking survey-in monitor — called periodically from vGpsTask AFTER
 * the scheduler is running. Polls TIM-SVIN once and updates the display
 * state. Clears g_svin_pending / g_svin_active when survey-in completes or
 * a safety deadline passes. Called from vGpsTask (scheduler running); the
 * underlying poll yields with vTaskDelay during its short read window, so
 * it does not starve the display task. */
/* The monitor's own state - at file scope since build 72, so that a restart
 * (GR) can start it afresh: svin_monitor_reset(). */
static uint32_t svin_deadline = 0;
static uint8_t  no_reply = 0;
static uint32_t svin_dur_last = 0;       /* receiver's own elapsed survey time */
static bool     ever_replied = false;
/* Build 72: whether the survey was seen running, and still at the last
 * answer; how many answers in a row have said it stopped without a position;
 * and the receiver's generation (MON-VER), 0 when not known. */
static bool     svin_seen_active = false, svin_last_active = false;
static uint8_t  svin_dropped = 0;
static uint8_t  s_rx_gen = 0;
/* Build 75: a survey started on a receiver that had finished one - valid=1
 * at the check before the start. Its first answers can still carry that
 * survey's flags and numbers (a receiver keeps them through a restart of its
 * own - 19.11): in simulation the old valid=1 in the answer just after the
 * start ended the monitor at once ("survey-in complete (valid flag)") while
 * the receiver began the new survey in navigation mode. That was the first
 * reading of Dan's ZED-F9T on 26.11, out of Time Mode for a survey to SVT 600
 * and followed by nothing 3 min later; the one the code bears out is the
 * NAV-SVIN reading (ubx_poll_svin_nav()). So neither counts until the new
 * survey has been seen running (active, not valid), or the NMEA since the
 * start says Time Mode after all; SVIN_WAIT_N answers without either, and
 * the monitor says so and stops. */
#define SVIN_WAIT_N 60u
static bool     s_svin_wait = false;
static uint8_t  s_svin_wait_n = 0;
static uint32_t s_svin_wait_ms = 0;      /* when the survey was started */
static bool nmea_time_mode_since(uint32_t t0);
static void svin_monitor_reset(void)
{
    svin_deadline = 0; no_reply = 0; svin_dur_last = 0; ever_replied = false;
    svin_seen_active = false; svin_last_active = false; svin_dropped = 0;
    s_svin_wait = false; s_svin_wait_n = 0;
}

/* The survey's status, from the message the receiver's generation answers
 * (build 72): TIM-SVIN from a u-blox 6 or an M8; NAV-SVIN from an F9 or later,
 * with TIM-SVIN after it for one that does not answer that; and, the
 * generation not known, TIM-SVIN then NAV-SVIN, as before. `twice`: TIM-SVIN
 * asked again when its answer came later than its window, as the check at
 * boot does. */
static bool svin_poll(uint8_t gen, bool twice, uint32_t *dur, uint32_t *acc_mm,
                      bool *valid, bool *active)
{
    if (gen >= 9u) {
        if (ubx_poll_svin_nav(dur, acc_mm, valid, active)) return true;
        return ubx_poll_svin(dur, acc_mm, valid, active);
    }
    if (ubx_poll_svin(dur, acc_mm, valid, active)) return true;
    if (twice && g_ubx_ok && ubx_poll_svin(dur, acc_mm, valid, active)) return true;
    return gen == 0u && ubx_poll_svin_nav(dur, acc_mm, valid, active);
}

static void ubx_poll_svin_step(void)
{
    /* This survey's limits: the ones it was started with (build 72), or -
     * when nothing was started here - the ones in force. */
    const uint32_t lim_s  = s_svin_run_min_s  ? s_svin_run_min_s  : gnss_svin_min_s();
    const uint32_t lim_mm = s_svin_run_acc_mm ? s_svin_run_acc_mm : gnss_svin_acc_mm();
    /* Safety backstop tied to the configured minimum: 3 × SVIN_MIN, but never
     * less than 600 s, so a slow-converging survey (weak signal / small
     * antenna) is given a fair chance before we give up and run with whatever
     * fix the module has. */
    uint32_t svin_cap = lim_s * 3u;
    if (svin_cap < 600u) svin_cap = 600u;
    if (svin_deadline == 0) svin_deadline = millis() + svin_cap * 1000u;

    uint32_t dur=0, acc=0; bool valid=false, active=false;
    /* TIM-SVIN (LEA-6T/M8T) or NAV-SVIN (ZED-F9T/Gen9), by the receiver's
     * generation (svin_poll()). Whichever replies drives the same completion
     * logic below. */
    bool got = svin_poll(s_rx_gen, false, &dur, &acc, &valid, &active);
    if (got) {
        no_reply = 0;
        ever_replied = true;
        g_svin_dur   = dur;                       /* 32 bits (build 75) */
        g_svin_acc_m = (uint16_t)(acc / 1000u);   /* mm → m for display */
        g_svin_now_mm = acc;
        s_svin_now_mm = acc;                      /* and for the report */
        svin_dur_last = dur;
        rx_say(); OUT_SERIAL.print("svin dur="); OUT_SERIAL.print(dur);
        OUT_SERIAL.print("s acc=");             OUT_SERIAL.print(acc);
        OUT_SERIAL.print("mm valid=");          OUT_SERIAL.print(valid);
        OUT_SERIAL.print(" active=");           OUT_SERIAL.println(active);

        /* Survey-in is done when EITHER:
         *   (a) the receiver flags the mean position valid (valid=1) — it has
         *       settled, regardless of whether 'active' has flipped yet (some
         *       firmware leaves active=1 briefly after valid goes high), OR
         *   (b) the user's own criteria are met: accuracy below the limit AND
         *       at least the minimum duration elapsed. This covers receivers
         *       that are slow to raise 'valid' even after converging. */
        bool user_ok = (acc <= lim_mm) && (dur >= lim_s);
        /* Build 75: the last survey's flags still up (s_svin_wait above). */
        if (s_svin_wait) {
            if ((active && !valid) || nmea_time_mode_since(s_svin_wait_ms)) {
                s_svin_wait = false;
            } else if (++s_svin_wait_n >= SVIN_WAIT_N) {
                rx_say(); OUT_SERIAL.println("no new survey-in under way - only the last one's flags; navigation mode (GR to try again)");
                s_svin_wait = false;
                g_svin_active = false; g_svin_pending = false;
                return;
            }
        }
        if ((valid || user_ok) && !s_svin_wait) {
            rx_say(); OUT_SERIAL.print("survey-in complete (");
            OUT_SERIAL.print(valid ? "valid flag" : "acc+time criteria");
            OUT_SERIAL.println(") — time-only fix active");
            g_svin_active = false; g_svin_pending = false;
            return;
        }
        /* A survey the receiver has stopped without a position (build 72):
         * seen running, then three answers in a row with neither flag up. A
         * receiver does that when it restarts - the survey's start was in its
         * RAM, its progress is in its own storage - so the numbers stay and
         * the survey does not. Seen on 19.11 (a receiver that takes TMODE2),
         * 88 s after power-on: 5 s without pulses, active=0 at 89 s, and no
         * TIM-TP from then on; the night ran in navigation mode, without the
         * sawtooth correction. Whatever else it lost goes with it: it is set
         * up again. */
        svin_last_active = active;
        if (active) {
            svin_seen_active = true;
            svin_dropped = 0;
        } else if (svin_seen_active && ++svin_dropped >= 3u) {
            rx_say(); OUT_SERIAL.print("the receiver has stopped its survey-in without a position (at ");
            OUT_SERIAL.print(dur);
            OUT_SERIAL.println(" s)");
            g_svin_active = false; g_svin_pending = false;
            gps_resetup_ask(RS_SURVEY);
            return;
        }
    } else if (!ever_replied) {
        /* Neither TIM-SVIN nor NAV-SVIN replied AND we have never had one. The
         * module is likely not running a survey (plain nav mode, or the SVIN
         * message output is off) — stop monitoring after ~30 consecutive
         * misses rather than waiting the full safety window. Once a survey HAS
         * replied we never give up here (occasional misses are tolerated; the
         * survey is in progress). */
        if (++no_reply >= 30) {
            rx_say(); OUT_SERIAL.println("no TIM-SVIN/NAV-SVIN response — not in survey mode, stopping monitor");
            g_svin_active = false; g_svin_pending = false;
            return;
        }
    }
    /* Two clocks, and the receiver's is the one that matters. A timing module
     * keeps surveying across a host reset — it has its own power and its own
     * state — and reports its own elapsed time in dur. Measuring patience from
     * OUR boot therefore restarts the clock on every reflash: a survey that has
     * already run for an hour would still hold the foreground for another
     * svin_cap seconds, over and over. Seen on the bench, dur=4450 s against a
     * host uptime of 7 minutes, with the timeout message never printed. So give
     * up when EITHER clock passes the cap. */
    bool host_expired = (millis() > svin_deadline);
    bool svin_expired = (svin_dur_last > svin_cap);
    if (host_expired || svin_expired) {
        rx_say(); OUT_SERIAL.print("survey-in safety timeout (");
        OUT_SERIAL.print(svin_expired ? "receiver has surveyed " : "waited ");
        OUT_SERIAL.print(svin_expired ? svin_dur_last : (millis() / 1000u));
        OUT_SERIAL.println("s) — continuing anyway");
        /* We stop polling, but the receiver does NOT stop surveying. Flag it so
         * the display can keep a quiet indicator up until Time Mode arrives —
         * only mark it if the survey was actually replying, otherwise there is
         * nothing running to wait for; and (build 72) running still at its
         * last answer: a survey the receiver has stopped is not one to wait
         * for either. */
        if (ever_replied && svin_last_active) g_svin_background = true;
        g_svin_active = false; g_svin_pending = false;
    }
}
#endif /* GPSDO_GPS_TIMING */

/*
 * ubx_config — send UBX-CFG-NAV5 (stationary navigation engine).
 *
 * Called AFTER ubx_reduce_nmea() has quietened the bus.
 * With only GGA+RMC running (~150 B/s) the 256-byte ring buffer can hold
 * ~1.7 s worth of data — far more than the ACK round-trip (~100 ms).
 *
 * Strategy:
 *   Attempt 1: standard CFG-NAV5 (full mask 0xFFFF), 1500 ms timeout.
 *   On NAK:    retry with dynModel-only mask (0x0001) — handles stripped fw.
 *   On timeout: try once more with minimal mask, 1500 ms.
 *   After that:  give up gracefully (non-fatal — GPSDO works without this).
 *
 * The GY-NEO6MV2 APM/FC firmware variant silently drops CFG-NAV5 even
 * when UBX communication is verified working (CFG-MSG ACKs fine). This
 * is a known firmware restriction. The GPSDO operates correctly without
 * stationary mode; OCXO discipline and 1PPS are unaffected.
 */
static bool ubx_config(void)
{
    /* UBX-CFG-NAV5 stationary mode — 44-byte frame, CK_A=0x12 CK_B=0x54
     *
     * The module performs checksum verification FIRST; a checksum mismatch
     * causes silent discard with NO ACK and NO NAK.
     *
     * CFG-NAV5 v0 payload fields per u-blox protocol spec 7.01 p.106:
     *   [0-1]   mask              0xFFFF  (apply all fields)
     *   [2]     dynModel          2       (stationary)
     *   [3]     fixMode           3       (auto 2D/3D)
     *   [4-7]   fixedAlt          0
     *   [8-11]  fixedAltVar       10000   (1.0 m²)
     *   [12]    minElev           5 deg
     *   [13]    drLimit           0       (reserved, must be 0)
     *   [14-15] pDop              250     (25.0)
     *   [16-17] tDop              250     (25.0)
     *   [18-19] pAcc              100 m
     *   [20-21] tAcc              300 m
     *   [22]    staticHoldThresh  0
     *   [23]    dgpsTimeOut       0
     *   [24]    cnoThreshNumSVs   0
     *   [25]    cnoThresh         0
     *   [26-27] reserved2         0
     *   [28-29] staticHoldMaxDist 0
     *   [30]    utcStandard       0
     *   [31]    reserved3         0
     *   [32-35] reserved4         0
     * Total payload: 36 bytes  Header+length: 6  Checksum: 2  Frame: 44 bytes
     *
     * Checksum computed by ubx_cksum() over bytes [2..41] (class through
     * last payload byte), verified by independent calculation.
     */
    static const uint8_t setNav[44] = {
        0xB5, 0x62,                         /* UBX sync chars               */
        0x06, 0x24,                         /* class CFG, id NAV5           */
        0x24, 0x00,                         /* payload length = 36          */
        0xFF, 0xFF,                         /* mask: apply all fields        */
        0x02,                               /* dynModel = 2 (stationary)     */
        0x03,                               /* fixMode  = 3 (auto 2D/3D)    */
        0x00, 0x00, 0x00, 0x00,             /* fixedAlt = 0                 */
        0x10, 0x27, 0x00, 0x00,             /* fixedAltVar = 10000          */
        0x05,                               /* minElev = 5 deg              */
        0x00,                               /* drLimit = 0 (reserved)       */
        0xFA, 0x00,                         /* pDop = 250 (25.0)            */
        0xFA, 0x00,                         /* tDop = 250 (25.0)            */
        0x64, 0x00,                         /* pAcc = 100 m                 */
        0x2C, 0x01,                         /* tAcc = 300 m                 */
        0x00,                               /* staticHoldThresh = 0 cm/s    */
        0x00,                               /* dgpsTimeOut = 0 s            */
        0x00, 0x00,                         /* cnoThreshNumSVs=0, cnoThresh=0 */
        0x00, 0x00,                         /* reserved2                    */
        0x00, 0x00,                         /* staticHoldMaxDist = 0 m      */
        0x00,                               /* utcStandard = 0              */
        0x00,                               /* reserved3                    */
        0x00, 0x00, 0x00, 0x00,             /* reserved4                    */
        0x12, 0x54                          /* CK_A, CK_B (verified)        */
    };

    OUT_SERIAL.println("UBX: sending CFG-NAV5 (stationary mode)...");
    send_ubx(setNav, sizeof(setNav));
    int8_t r = get_ubx_ack(setNav, 1500);

    if (r == +1) { OUT_SERIAL.println("UBX: CFG-NAV5 ACK"); return true; }

    if (r == -1 || r == 0) {
        const char *why = (r == -1) ? "NAK" : "timeout";
        OUT_SERIAL.print("UBX: CFG-NAV5 "); OUT_SERIAL.print(why);
        OUT_SERIAL.println(" — retrying with dynModel-only mask");

        /* Minimal mask: apply dynModel field only */
        uint8_t setNavMin[sizeof(setNav)];
        memcpy(setNavMin, setNav, sizeof(setNav));
        setNavMin[6] = 0x01; setNavMin[7] = 0x00;
        ubx_cksum(setNavMin, sizeof(setNavMin));
        flush_rx(50);
        send_ubx(setNavMin, sizeof(setNavMin));
        int8_t r2 = get_ubx_ack(setNavMin, 1500);
        if (r2 == +1) { OUT_SERIAL.println("UBX: CFG-NAV5 (min mask) ACK"); return true; }
        OUT_SERIAL.print("UBX: minimal mask also "); OUT_SERIAL.println(r2==-1?"NAK":"no response");
    }

    OUT_SERIAL.println("UBX: CFG-NAV5 skipped — firmware may have locked nav config");
    OUT_SERIAL.println("UBX: GPSDO operates normally without stationary mode");
    return false;
}
#endif /* UBX_CONFIG */

/* ---- Tunnel mode ----
 * run_tunnel_mode — transparent serial bridge between USB (Serial) and
 * Serial1, open from T until T 0 (build 75; up to build 74 it closed by
 * itself after TUNNEL_TIMEOUT_SECS, 300 s, which nothing uses now).
 *
 * Notifies DisplayTask once per second so OLED and TM1637 keep updating
 * with the last valid gGps snapshot during the bridge session. Without
 * this notification both displays freeze for as long as the tunnel is
 * open.
 */
volatile uint32_t g_tunnel_baud = 0;   /* T <baud>: GPS UART rate for the bridge (0 = keep) */

/* One pass of the GPS tunnel (build 75): build 68's copy loop, and "T 0"
 * typed into the tunnel, which closes it - the only way to on a board whose
 * command line is on USB. After a second with nothing from the host a 'T' is
 * held back from the receiver, and so are the bytes after it while they
 * still spell "T 0" and a line end (spaces anywhere, "T0" too); anything
 * else lets them all through as they came, and so does a pause of 3 s in
 * the middle of them - time enough for a person to type it. u-center's
 * frames start with 0xB5 or '$', never with a 'T': its stream is never held.
 * True when "T 0" has come; what follows it is the command line's. */
#define TUNNEL_ESC_QUIET_MS 1000u
#define TUNNEL_ESC_HOLD_MS  3000u
typedef struct {
    uint32_t host_ms;                  /* the host's last byte             */
    uint8_t  held[8];                  /* held back: maybe "T 0" coming    */
    uint8_t  n_held;
    uint8_t  st;                       /* 1 after the 'T', 2 after the '0' */
} tunnel_t;

static int tunnel_release(tunnel_t *t)
{
    const int n = t->n_held;
    for (int i = 0; i < n; i++) Serial1.write(t->held[i]);
    t->n_held = 0; t->st = 0;
    return n;
}

static bool tunnel_pass(tunnel_t *t)
{
    /* More than one byte each way per 1 ms pass (build 68). One byte is
     * 1000 bytes/s: enough for a receiver at 9600 baud (960 bytes/s), not
     * for one at 38400 - a ZED-F9T's default - whose NMEA burst at the
     * top of each second arrives 3.8 times faster, so any burst past
     * ~350 bytes overflowed the 256-byte RX buffer and u-center saw
     * broken frames. From Zsolt Zsiros's fork. GPS to host: everything
     * the receiver has sent, which the USB queue takes far faster than
     * the UART delivers it. Host to GPS: only as much as the UART's TX
     * buffer has room for. Past that HardwareSerial::write() waits for
     * the UART, and a host sending a large file (a configuration, a
     * firmware update) would keep this task - above the CLI, the sensors
     * and the displays - spinning in it with the other direction
     * unserved; held to the room, USB's own flow control holds the host
     * off instead. */
    while (Serial1.available()) Serial.write((uint8_t)Serial1.read());
    const uint32_t now = millis();
    int room = Serial1.availableForWrite();
    while (room > 0 && Serial.available()) {
        const uint8_t b = (uint8_t)Serial.read();
        const bool quiet = (uint32_t)(now - t->host_ms) >= TUNNEL_ESC_QUIET_MS;
        t->host_ms = now;
        if (t->n_held) {
            const bool fits = t->n_held < sizeof(t->held);
            if (fits && b == ' ') { t->held[t->n_held++] = b; continue; }
            if (fits && b == '0' && t->st == 1) { t->held[t->n_held++] = b; t->st = 2; continue; }
            if ((b == '\r' || b == '\n') && t->st == 2) { t->n_held = 0; t->st = 0; return true; }
            room -= tunnel_release(t);         /* not "T 0": as they came */
        } else if (quiet && (b == 'T' || b == 't')) {
            t->held[0] = b; t->n_held = 1; t->st = 1;
            continue;
        }
        Serial1.write(b);
        room--;
    }
    if (t->n_held && (uint32_t)(now - t->host_ms) >= TUNNEL_ESC_HOLD_MS) tunnel_release(t);
    return false;
}

static void run_tunnel_mode(void)
{
    /* The bridge ALWAYS runs on the USB CDC (Serial): with Bluetooth enabled
     * the CLI and telemetry live on Serial2, so USB becomes a clean,
     * dedicated service port for u-center; without Bluetooth the 1 Hz report
     * is muted for the session (see vDisplayTask) so nothing pollutes the
     * NMEA/UBX stream, and the command line reads nothing (vCliTask); with
     * both, the tee has lent USB to the tunnel (TeeSerial::lend_a()). USB
     * CDC has no real baud rate — only the GPS-side UART matters. If the CLI
     * passed "T <baud>", reopen Serial1 at that rate and KEEP it afterwards
     * (u-center may have re-configured the receiver; the firmware must
     * follow to keep parsing NMEA). */
    if (g_tunnel_baud != 0) {
        Serial1.flush();
        Serial1.begin(g_tunnel_baud);
    }
    CLI_SER.println("Entering tunnel mode...");
#ifdef GPSDO_BLUETOOTH
    Serial.println("GPS tunnel active on this USB port.");
    Serial.println("T 0, typed here after a second's pause, closes it.");
#endif
    /* Open until the command line's T 0 clears EVT_TUNNEL_MODE, or "T 0"
     * comes in through the tunnel itself. */
    tunnel_t tn;
    memset(&tn, 0, sizeof(tn));
    tn.host_ms = millis();
    uint32_t last_notify = tn.host_ms;

    while (xEventGroupGetBits(xSysEvents) & EVT_TUNNEL_MODE) {
        if (tunnel_pass(&tn)) break;

        /* Notify DisplayTask ~1 Hz so displays stay alive */
        uint32_t now = millis();
        if ((now - last_notify) >= 1000UL) {
            last_notify = now;
            if (xDisplayTask != NULL)
                xTaskNotifyGive(xDisplayTask);
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }
    tunnel_release(&tn);                   /* a 'T' held when T 0 came another way */
    xEventGroupClearBits(xSysEvents, EVT_TUNNEL_MODE);
#if defined(GPSDO_BLUETOOTH_PARALLEL)
    g_tee.lend_a(false);                   /* USB is the command line's again */
#endif
    CLI_SER.println("Tunnel mode exited.");
}

/* ---- GPS task --------------------------------------------------------- */
/*
 * Read strategy:
 *   - Drain Serial1 RX buffer in bursts of GPS_READ_BURST_MS milliseconds
 *   - Yield for GPS_YIELD_MS between bursts so other tasks run
 *   - TinyGPS++ marks fields as "updated" once per complete sentence
 *   - Publish gGps and notify DisplayTask as soon as time sentence arrives
 *     (time arrives every second; location every second in 1Hz mode)
 *
 * NMEA verbose echo:
 *   - Each echoed byte is collected into a small stack buffer
 *   - Flushed via direct write() call per burst
 *   - Avoids per-byte Serial.write() + mutex acquire overhead
 */
#define GPS_READ_BURST_MS    8u      /* ms to drain RX per burst               */
#define GPS_YIELD_MS         5u      /* ms to yield between bursts              */
#define NMEA_TIMEOUT_MS   3000u      /* mark time invalid after 3s no sentence  */
#define POS_LOST_TIMEOUT_MS 10000u   /* mark pos invalid after 10s without fix  */

/* GGA's satellites-used field stops at 12 on a u-blox - NMEA's 00-12 - and
 * the NAV-PVT it sends beside it does not (build 76). Its count is taken
 * only when GGA says 12 and it is under 3 s old, so fewer satellites - none,
 * with the antenna gone - still show at once. */
static uint8_t sats_shown(uint8_t gga)
{
    const uint8_t n = g_pvt_numsv;
    if (gga >= 12u && n > gga && (uint32_t)(millis() - g_pvt_ms) < 3000u) return n;
    return gga;
}

/*
 * Two independent staleness timeouts:
 *
 * NMEA_TIMEOUT_MS (3 s):
 *   If NO NMEA sentence at all is received for 3 s, the GPS module has
 *   stopped communicating entirely (power loss, UART failure, etc.).
 *   Clear both valid and pos_valid.
 *
 * POS_LOST_TIMEOUT_MS (10 s):
 *   The GPS module may keep sending NMEA sentences (time, status) even
 *   without an antenna because of its internal RTC / almanac.  In this
 *   case NMEA arrives normally so NMEA_TIMEOUT_MS never fires, but
 *   gps.location.isValid() returns false and the satellite count drops
 *   to 0.  We track the last time a genuine position fix was received
 *   and clear pos_valid (plus zero out position/sats) after 10 s of no
 *   valid location sentence.  This ensures OLED and TM1637 show the
 *   "no fix" state within 10 s of antenna disconnection.
 *
 * gGps.valid (time valid) follows NMEA presence.
 * gGps.pos_valid follows position fix availability.
 * Both are only SET here; they are never set by the display task.
 */
void vGpsTask(void *pvParameters)
{
    (void)pvParameters;

    uint32_t last_sentence_ms  = millis();   /* last NMEA byte received        */
    uint32_t last_pos_valid_ms = millis();   /* last genuine position fix      */
    bool     had_fix           = false;
    bool     had_pos           = false;

#ifdef GPSDO_VERBOSE_NMEA
    /* Small buffer to batch NMEA echo bytes — avoids per-byte mutex acquire */
    static uint8_t echo_buf[128];
    int echo_len = 0;
#endif

    for (;;)
    {
        /* ---- Tunnel mode ---- */
        if (xEventGroupGetBits(xSysEvents) & EVT_TUNNEL_MODE) {
            run_tunnel_mode();
            /* The receiver's lines went to u-center, not to the parser: both
             * timers start again here (build 75). The position one did not,
             * and a tunnel open longer than POS_LOST_TIMEOUT_MS ended in "GPS
             * fix lost" and an automatic holdover the moment it closed - seen
             * on the bench after T 0. A fix really lost meanwhile is still
             * found, 10 s on, as at any other time. */
            last_sentence_ms = millis();
            last_pos_valid_ms = millis();
            gps_tunnel_done();
            continue;
        }

        /* ---- GR: the receiver restart (build 72) ---- */
        if (s_gr_req) {
            const uint8_t start = s_gr_req;
            s_gr_req = 0;
            gps_restart_run(start, 0u);
            continue;
        }

        /* ---- a receiver that lost its settings, set up again (build 72) ---- */
        if (gps_resetup_due()) continue;

        /* ---- Drain Serial1 RX for GPS_READ_BURST_MS ---- */
        const uint32_t burst_t0 = millis();
        while ((uint32_t)(millis() - burst_t0) < GPS_READ_BURST_MS) {
            int avail = Serial1.available();
            if (avail <= 0) break;

            /* Read up to 32 bytes per inner loop to stay in burst window */
            int to_read = avail < 32 ? avail : 32;
            for (int i = 0; i < to_read; i++) {
                uint8_t c = Serial1.read();
                gps.encode(c);
                ubx_timtp_feed(c);   /* parallel UBX sniffer for TIM-TP qErr */
                gnss_feed(c);        /* and for integrity / settings (build 72) */

#ifdef GPSDO_VERBOSE_NMEA
                /* Only echo in human-readable mode (not tab-delimited) */
                if (!(xEventGroupGetBits(xSysEvents) & EVT_REPORT_TAB)) {
                    if (echo_len < (int)sizeof(echo_buf))
                        echo_buf[echo_len++] = c;
                }
#endif
            }
        }

        /* ---- Flush NMEA echo buffer (under serial mutex) ---- */
#ifdef GPSDO_VERBOSE_NMEA
        if (echo_len > 0) {
            if (xSemaphoreTake(xSerialMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                CLI_SER.write(echo_buf, echo_len);
                xSemaphoreGive(xSerialMutex);
            }
            echo_len = 0;
        }
#endif

        /* ---- Check for fresh TinyGPS++ data ---- */
        bool time_fresh     = gps.time.isUpdated();
        bool location_fresh = gps.location.isUpdated();
        bool date_fresh     = gps.date.isUpdated();
        gps_watch(time_fresh || location_fresh);    /* lost its settings? (build 72) */

        if (time_fresh || location_fresh) {
            last_sentence_ms = millis();
            had_fix = true;

            if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                if (time_fresh) {
                    gGps.hours = gps.time.hour();
                    gGps.mins  = gps.time.minute();
                    gGps.secs  = gps.time.second();
                    gGps.valid = true;
                }
                if (location_fresh && gps.location.isValid()) {
                    gGps.lat       = (float)gps.location.lat();
                    gGps.lon       = (float)gps.location.lng();
                    gGps.alt       = (float)gps.altitude.meters();
                    gGps.sats      = sats_shown((uint8_t)gps.satellites.value());
                    gGps.hdop      = gps.hdop.value();
                    gGps.pos_valid = true;
                    /* Time Mode detection: a timing receiver in time-only mode
                     * keeps a valid (frozen) position but stops optimising it,
                     * so HDOP is reported as ~99.99 (value >= 5000 = 50.00).
                     * A normal navigation fix with that HDOP would be unusable,
                     * so treat "valid position + absurd HDOP" as Time Mode and
                     * show HDOP:TIME instead of a meaningless number.        */
                    gGps.time_mode = (gGps.hdop >= 5000);
                    /* Time Mode is the survey's real completion signal — if one
                     * was still running past our monitor window, it's done now
                     * and the display indicator can go. */
                    if (gGps.time_mode) g_svin_background = false;
                    last_pos_valid_ms = millis();   /* genuine fix — reset position timer */
                    had_pos = true;
                } else if (location_fresh) {
                    /* GGA/RMC received but no valid fix: update sats/HDOP so the
                     * display shows the actual current satellite count (may be 0)
                     * rather than a stale cached value from before antenna loss. */
                    gGps.sats = sats_shown((uint8_t)gps.satellites.value());
                    gGps.hdop = gps.hdop.value();
                }
                if (date_fresh) {
                    gGps.day   = gps.date.day();
                    gGps.month = gps.date.month();
                    gGps.year  = (uint16_t)gps.date.year();
                }
                xSemaphoreGive(xGpsMutex);
            }

            /*
             * Notify DisplayTask at most once per second.
             * Without this guard, multiple NMEA sentences decoded in one
             * 8ms burst (GGA, RMC, GSA all arrive in rapid succession)
             * would each trigger a display update, causing 3-5 redraws
             * per second and flooding the BT serial port.
             *
             * Gate: notify only when the GPS second counter has advanced.
             * time_fresh is set by TinyGPS++ for every sentence that carries
             * time — so limit to one notify per unique second value.
             */
            if (time_fresh && xDisplayTask != NULL) {
                static uint8_t last_notified_sec = 0xFF;
                uint8_t cur_sec = gps.time.second();
                if (cur_sec != last_notified_sec) {
                    last_notified_sec = cur_sec;
                    xTaskNotifyGive(xDisplayTask);
                }
            }
        }

        /* ---- Timeout 1: NMEA stream gone (3 s) --------------------------------
         * No bytes at all — module powered off, UART broken, etc.
         * Clear everything: time, position, satellite count.
         * -------------------------------------------------------------------*/
        if (had_fix && (millis() - last_sentence_ms) > NMEA_TIMEOUT_MS) {
            if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                gGps.valid     = false;
                gGps.pos_valid = false;
                gGps.sats      = 0;
                xSemaphoreGive(xGpsMutex);
            }
            if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                gFreq.flush_requested = true;
                xSemaphoreGive(xFreqMutex);
            }
            had_fix = false;
            had_pos = false;
        }

        /* ---- Timeout 2: position fix lost (10 s) ---------------------------
         * NMEA is still arriving (time sentences from internal RTC) but no
         * valid location fix — antenna disconnected or signal blocked.
         * Clear pos_valid and zero position data so displays reflect reality.
         * gGps.valid (time) is left intact: the time itself is still valid
         * from the module's internal clock; only the position is stale.
         * -------------------------------------------------------------------*/
        if (had_pos && (millis() - last_pos_valid_ms) > POS_LOST_TIMEOUT_MS) {
            if (xSemaphoreTake(xGpsMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                gGps.pos_valid = false;
                gGps.time_mode = false;
                gGps.lat       = 0.0f;
                gGps.lon       = 0.0f;
                gGps.alt       = 0.0f;
                gGps.sats      = 0;
                gGps.hdop      = 9999;   /* 99.99 — indicates no fix */
                xSemaphoreGive(xGpsMutex);
            }
            if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                gFreq.flush_requested = true;
                xSemaphoreGive(xFreqMutex);
            }
            had_pos = false;
        }

#ifdef GPSDO_GPS_TIMING
        /* Survey-in progress monitor (scheduler is running now, so this is
         * the safe place to poll — never in gpsdo_gps_init()). Throttle to
         * ~1 Hz so it does not interfere with NMEA draining.
         * And half a second free after each step (build 75): the answer comes
         * with the receiver's next navigation solution, so a poll sent just
         * after one waits a whole second for it, and the next a second after
         * that would keep this task in a poll's window nearly all the time.
         * Half a second after an answer, the next waits half a second. The
         * time since the last step's start, not a deadline, so that neither a
         * wrap of millis() nor weeks between two surveys can hold it back. */
        if (g_svin_pending) {
            static uint32_t svin_poll_at = 0, svin_poll_gap = 0;
            if ((uint32_t)(millis() - svin_poll_at) >= svin_poll_gap) {
                svin_poll_at = millis();
                ubx_poll_svin_step();
                const uint32_t took = millis() - svin_poll_at;
                svin_poll_gap = (took + 500u > 1000u) ? took + 500u : 1000u;
            }
        }
#endif

        /* Age out stale qErr if TIM-TP stops arriving (receiver reset etc.) */
        ubx_timtp_tick(millis());

        /* GNSS integrity polls and receiver settings, one step a pass
         * (build 72, gpsdo_gnss.cpp). */
        gnss_tick();

        /* Yield between bursts — allows higher-priority tasks to run */
        vTaskDelay(pdMS_TO_TICKS(GPS_YIELD_MS));
    }
}

/* Candidate baud rates, most likely first.
 *
 * 19200 must be included: it is one of the rates u-blox modules ship
 * configured to, and a board on it would otherwise fall through the
 * whole sweep.
 *
 * ORDER IS NOT LOAD-BEARING, only because of the checksum test in
 * rx_talks() below (see its comment for why a lone '$' is not
 * enough): a weaker single-byte test would make order matter, since a
 * module at 38400 heard at 57600 produces a false '$' from framing
 * garbage almost every time. Do not weaken the test back to a byte
 * match and keep the order.
 *
 * 38400 first because that is what the boards in the field are set to;
 * 9600 second because it is the u-blox factory default. */
static const uint32_t BAUD_CANDIDATES[] = { 38400, 9600, 19200, 57600, 115200 };
static const uint8_t  N_BAUD_CANDIDATES = sizeof(BAUD_CANDIDATES)/sizeof(BAUD_CANDIDATES[0]);

/* UBX-CFG-PRT poll (port 1 = UART1) — asks module to reply with its
 * current port config. Any valid UBX or NMEA response means the baud
 * rate is correct. */
static const uint8_t UBX_POLL_PRT[] = {
    0xB5, 0x62, 0x06, 0x00, 0x01, 0x00, 0x01, 0x08, 0x22
};
/*   B5 62  — header
 *   06 00  — class CFG, id PRT
 *   01 00  — length = 1
 *   01     — port ID = 1 (UART1)
 *   08 22  — checksum (CK_A=0x08, CK_B=0x22)            */

/* One NMEA sentence must fit inside the listening window, and the stream is
 * 1 Hz, so the window has to span a whole period plus the longest sentence.
 * Computed and then simulated: at 350 ms a complete sentence lands inside the
 * window 35-60% of the time depending on rate and how chatty the module is —
 * meaning the sweep missed the TRUE rate about half the time and fell through
 * to the active probe. At 1100 ms it is 100% for every rate from 9600 to
 * 115200 and for both a GGA+RMC-only module and one with all six sentences on.
 *
 * Cost at boot: a wrong candidate burns the full window, so a module at the
 * last candidate costs about 4.4 s before it is found. The OCXO needs 300 s to
 * warm up, so this is not a number worth optimising against correctness. */
#define NMEA_SWEEP_WINDOW_MS  1100u

static int nmea_hexdig(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* Is the port carrying REAL data from the receiver - a complete NMEA sentence
 * whose checksum agrees, or (build 72) a whole UBX frame whose checksum does?
 *
 * "A '$' arrived" is a different and much weaker question, and the difference
 * is the whole point. Bytes read at the wrong baud are not random: at an
 * integer ratio every transmitted bit becomes several received bits, so the
 * garbage is dominated by runs (0x80, 0xE0, 0xFE) and a '$' — 0b00100100,
 * which needs alternation — essentially cannot appear. At 1.5:1 it can, and
 * does: 38400 heard at 57600 yields one every time. The checksum closes that
 * door, because garbage agreeing with its own XOR is a 1-in-256 accident that
 * also has to arrive wrapped in $...* with two hex digits.
 *
 * Simulated over all 25 transmit/listen pairs of the five candidate rates,
 * feeding real sentence text through an 8N1 transmitter and a bit-sampling
 * receiver: 25/25 correct, 0 false positives. See tools/uartsim/.
 *
 * The same holds for a UBX answer (build 72). The active probe and the check
 * after the switch to 38400 below took ANY byte for the receiver's answer,
 * and garbage is bytes: a receiver talking at another rate - its NMEA, or
 * the UBX it sends by itself - passed for an answer at the first rate tried,
 * and one that had refused the switch passed for switched whenever its
 * sentences fell in the window; the firmware then listened at 38400 to a
 * receiver still at its own rate. A frame counts only whole: the sync B5 62,
 * a length it can hold, the payload, and both checksum bytes right. Any frame
 * does - an ACK-NAK from a receiver without CFG-PRT says just as much - so
 * the length is capped only to keep a false one from swallowing the window.
 * tools/uartsim/ runs the probe's answer through the same 25 pairs. */
/* NMEA caps a sentence at 82 bytes, $ and CRLF included */
typedef struct { char body[84]; uint8_t n; bool in; } nmea_chk_t;
typedef struct { uint8_t st, cka, ckb; uint16_t len, got; } ubx_chk_t;
#define UBX_CHK_MAX_LEN 100u
enum { RX_NONE = 0, RX_NMEA = 1, RX_UBX = 2 };

static bool nmea_chk_feed(nmea_chk_t *s, char c)
{
    if (c == '$') { s->in = true; s->n = 0; return false; }
    if (!s->in) return false;
    if (c == '\r' || c == '\n') {
        bool ok = false;
        /* body + '*' + two hex digits */
        if (s->n >= 4 && s->body[s->n - 3] == '*') {
            uint8_t sum = 0;
            for (uint8_t k = 0; k < (uint8_t)(s->n - 3); k++)
                sum ^= (uint8_t)s->body[k];
            const int hi = nmea_hexdig(s->body[s->n - 2]);
            const int lo = nmea_hexdig(s->body[s->n - 1]);
            ok = hi >= 0 && lo >= 0 && sum == (uint8_t)((hi << 4) | lo);
        }
        s->in = false; s->n = 0;
        return ok;
    }
    if (s->n < (uint8_t)sizeof(s->body)) {
        s->body[s->n++] = c;
    } else {
        s->in = false; s->n = 0;        /* over-long: not a sentence */
    }
    return false;
}

static bool ubx_chk_feed(ubx_chk_t *s, uint8_t c)
{
    switch (s->st) {
    case 0:
        if (c == 0xB5u) s->st = 1;
        return false;
    case 1:
        s->st = (c == 0x62u) ? 2 : (c == 0xB5u ? 1 : 0);
        s->cka = 0; s->ckb = 0;
        return false;
    case 2: case 3: case 4:                     /* class, id, length's low byte */
        s->cka += c; s->ckb += s->cka;
        if (s->st == 4) s->len = c;
        s->st++;
        return false;
    case 5:                                     /* length's high byte */
        s->cka += c; s->ckb += s->cka;
        s->len |= (uint16_t)((uint16_t)c << 8);
        s->got = 0;
        s->st = (s->len > UBX_CHK_MAX_LEN) ? 0 : (s->len ? 6 : 7);
        return false;
    case 6:                                     /* the payload */
        s->cka += c; s->ckb += s->cka;
        if (++s->got >= s->len) s->st = 7;
        return false;
    case 7:                                     /* CK_A */
        s->st = (c == s->cka) ? 8 : (c == 0xB5u ? 1 : 0);
        return false;
    default:                                    /* CK_B */
        if (c == s->ckb) { s->st = 0; return true; }
        s->st = (c == 0xB5u) ? 1 : 0;
        return false;
    }
}

/* The first whole sentence or frame within the window: RX_NMEA or RX_UBX;
 * RX_NONE when the window passes without one. */
static uint8_t rx_talks(uint32_t window_ms)
{
    nmea_chk_t nm; nm.n = 0; nm.in = false;
    ubx_chk_t  ub; memset(&ub, 0, sizeof(ub));
    const uint32_t t0 = millis();
    while ((millis() - t0) < window_ms) {
        while (Serial1.available()) {
            const int ci = Serial1.read();
            if (ci < 0) break;
            if (nmea_chk_feed(&nm, (char)ci)) return RX_NMEA;
            if (ubx_chk_feed(&ub, (uint8_t)ci)) return RX_UBX;
        }
        gps_wait(1);
    }
    return RX_NONE;
}

static uint32_t detect_nmea_baud(void)
{
    /* Passive sweep FIRST: listen at every candidate baud before any poll is
     * sent. Chinese clones auto-baud their RX onto whatever binary poll
     * arrives and ACK it, while their NMEA TX keeps running at its own rate —
     * the ACK then names the wrong baud and the display sits on "acquiring"
     * forever. Listening disturbs nothing: no bytes leave the STM32. A whole
     * UBX frame heard counts as well as a sentence (build 72): a receiver
     * that sends only UBX by itself is found by listening too. */
    for (uint8_t i = 0; i < N_BAUD_CANDIDATES; i++) {
        uint32_t baud = BAUD_CANDIDATES[i];
        Serial1.end();
        Serial1.begin(baud);
        gps_wait(50);
        while (Serial1.available()) Serial1.read();

        const uint8_t heard = rx_talks(NMEA_SWEEP_WINDOW_MS);
        if (heard != RX_NONE) {
            OUT_SERIAL.print(heard == RX_UBX ? "GPS: UBX traffic at " : "GPS: NMEA traffic at ");
            OUT_SERIAL.println(baud);
            while (Serial1.available()) Serial1.read();
            return baud;
        }
    }
    return 0;   /* no NMEA anywhere — caller may poll actively */
}

static uint32_t detect_gps_baud(void)
{
    uint32_t nmea = detect_nmea_baud();
    if (nmea != 0) return nmea;

    for (uint8_t i = 0; i < N_BAUD_CANDIDATES; i++) {
        uint32_t baud = BAUD_CANDIDATES[i];
        Serial1.end();
        Serial1.begin(baud);
        gps_wait(50);
        /* Flush any junk */
        while (Serial1.available()) Serial1.read();

        /* Send poll */
        for (uint8_t b = 0; b < sizeof(UBX_POLL_PRT); b++)
            Serial1.write(UBX_POLL_PRT[b]);
        Serial1.flush();

        /* Up to 350 ms for its answer: a whole UBX frame at this rate, or a
         * sentence - not any byte (build 72; see rx_talks()). */
        if (rx_talks(350u) != RX_NONE) {
            OUT_SERIAL.print("GPS detected at "); OUT_SERIAL.println(baud);
            /* Flush partial response before returning */
            gps_wait(10);
            while (Serial1.available()) Serial1.read();
            return baud;
        }
        OUT_SERIAL.print("No GPS response at "); OUT_SERIAL.println(baud);
    }
    /* Nothing responded — default to 9600 */
    OUT_SERIAL.println("GPS baud detect failed, defaulting to 9600");
    return 9600;
}

#ifdef GPSDO_GPS_TIMING
/* What the receiver is, in one line (build 72). MON-VER holds no position. */
static void gps_say_identity(bool known, const gnss_id_t *id)
{
    static const char *const GEN[11] = { "generation not known", "?", "?", "?", "?",
        "u-blox 5", "u-blox 6", "u-blox 7", "u-blox M8", "u-blox F9", "u-blox M10/F10" };
    if (!known) {
        OUT_SERIAL.println("GPS: no MON-VER answer - the receiver's generation is not known");
        return;
    }
    OUT_SERIAL.print("GPS: receiver ");
    if (id->mod[0]) {
        OUT_SERIAL.print(id->mod);
    } else {
        OUT_SERIAL.print("(model not stated), software ");
        OUT_SERIAL.print(id->sw[0] ? id->sw : "?");
    }
    if (id->fw[0]) { OUT_SERIAL.print(", firmware "); OUT_SERIAL.print(id->fw); }
    OUT_SERIAL.print(" - ");
    OUT_SERIAL.print(GEN[id->gen <= 10u ? id->gen : 0u]);
    OUT_SERIAL.println(id->kind == GNSS_KIND_TIMING ? ", a timing receiver"
                     : id->kind == GNSS_KIND_OTHER  ? ", not a timing receiver"
                                                    : ", a survey-in is tried and its answer decides");
}

/* Time Mode by the NMEA, as the GPS task tells it - a position, and an HDOP
 * of 50 or more (99.99 in Time Mode) - but from sentences of the last 3 s
 * only (build 74). The GPS task's own flags (gGps) are not refreshed while
 * it runs a restart, and the Time Mode they held from before the reset - up
 * to 10 s, POS_LOST_TIMEOUT_MS - took receivers navigating after a GR for
 * ones in Time Mode: Marek's LEA-6T and LEA-M8T on 25.11, Dan's ZED-F9T at
 * his first GR. The HDOP alone says nothing: with no fix it is 99.99 too. */
static bool nmea_time_mode_now(void)
{
    return gps.location.isValid() && gps.location.age() < 3000u &&
           gps.hdop.isValid() && gps.hdop.age() < 3000u && gps.hdop.value() >= 5000;
}
/* The same from sentences since t0 only (build 75, for the survey's monitor):
 * the ones of the last 3 s can be from before a change of mode. */
static bool nmea_time_mode_since(uint32_t t0)
{
    const uint32_t since = millis() - t0;
    return gps.location.isValid() && gps.location.age() < since &&
           gps.hdop.isValid() && gps.hdop.age() < since && gps.hdop.value() >= 5000;
}

/* The survey-in at boot - and, since build 72, at the end of a restart (GR)
 * and of a set-up after the receiver lost its settings (`after` for both;
 * `gr` for a GR alone, build 74): this is gpsdo_gps_init()'s survey block,
 * moved out of it as it stood. */
static void gps_survey_start(bool after, bool gr)
{
    /* LEA-6T/M8T: replace plain stationary mode with survey-in → Time Mode.
     * Survey-in can be disabled at runtime (CLI "SV 0", stored in EEPROM) —
     * handy for bench testing, where you may want plain nav mode.
     * IMPORTANT: only SEND the survey-in start here. The progress-polling
     * loop must NOT run before the scheduler — it uses vTaskDelay(), which
     * hangs the system if called before vTaskStartScheduler(). Monitoring
     * happens in vGpsTask once the scheduler is running. */
    if (!g_svin_enabled) {
        rx_say(); OUT_SERIAL.println("survey-in DISABLED (SV 0) — staying in nav mode");
    } else {
        /* What the receiver is, first (build 72): a survey goes only to a
         * timing receiver, and only its generation's own Time Mode message.
         * MON-VER says both on an M8 and later (FWVER "TIM ...", or an F9's
         * "HPG ...", which is tried); a u-blox 6 names no firmware, and there
         * its answer to TIM-SVIN decides (gpsdo_ubx_mon_core.cpp's
         * ubxm_monver_kind()). With no MON-VER answer at all, as before: every
         * message in turn. */
        gnss_id_t id;
        memset(&id, 0, sizeof(id));
        bool known = gnss_identity(&id);
        if (!known && g_ubx_ok) known = ubx_poll_monver(&id);
        s_rx_gen = known ? id.gen : 0u;
        gps_say_identity(known, &id);
        rx_tag_set(known, &id);                  /* build 74 */
        s_rx_nav = false;                        /* build 75: the check below says */
        /* A Time Mode the receiver is in at boot is taken for one got to the
         * limits in force (build 74: s_svin_base_*). */
        if (!after) { s_svin_base_min_s = gnss_svin_min_s(); s_svin_base_acc_mm = gnss_svin_acc_mm(); }

        /* Ask first, command second. After a warm reboot (RB) the receiver
         * keeps its own power and its own state, so a survey completed
         * before the reset is still valid — the position it established
         * has not moved. Starting a fresh one there discards a result that
         * took minutes to reach and drops the module out of Time Mode
         * while it repeats work already done.
         *
         * IT NEVER FIRED (build 72, 13.11). On Marek's receiver every boot
         * started a new survey - four out of four in his captures - and
         * twice one finished hours before began again from 3 s: 6 to 44
         * minutes of a navigation-mode PPS, the detector's phase noise
         * 7.5 ns rms against 2.2 ns in Time Mode. What the receiver had said
         * was never printed, so the logs cannot tell which of the reasons
         * below it was; the check now covers all three, and prints the answer:
         *   - it wanted valid=1 AND active=0, while the monitor in vGpsTask
         *     has always taken valid=1 alone, because some firmware leaves
         *     active up after the survey has finished;
         *   - an answer later than the 500 ms window was lost: TIM-SVIN is
         *     now asked a second time;
         *   - and NAV-STATUS is asked as well: a time-only fix IS Time Mode,
         *     whatever the survey flags say (svin_boot_decide()).
         * The second question and NAV-STATUS go only to a receiver that has
         * taken UBX, so a boot without one is no slower than before. This
         * runs before the scheduler, so the polls call vTaskDelay() only once
         * the scheduler is running. */
        bool already_timing = false;
        bool got = false;
        bool anew = false;                  /* a survey on one in Time Mode (build 74) */
        bool was_valid = false;             /* it had finished one (build 75)          */
        {
            uint32_t d0 = 0, a0 = 0;
            bool v0 = false, act0 = false;
            got = svin_poll(s_rx_gen, true, &d0, &a0, &v0, &act0);
            was_valid = got && v0;
            uint8_t fix = 0; bool fix_ok = false;
            bool got_fix = g_ubx_ok && ubx_poll_navstatus(&fix, &fix_ok);
            /* After a restart (build 74): one without its fix back yet is asked
             * again, up to 4 times more - a time-only fix needs one too. */
            for (uint8_t k = 0; after && got_fix && !(fix_ok && fix >= 2u) && k < 4u; k++)
                got_fix = ubx_poll_navstatus(&fix, &fix_ok);

            /* What the receiver said, before what is done about it - the
             * line the captures of 13.11 lacked. Never its position. */
            static const char *const FIX_NAME[6] = {
                "none", "dead reckoning", "2D", "3D", "GPS+DR", "time-only" };
            rx_say(); OUT_SERIAL.print(after ? "receiver now: " : "receiver at boot: ");
            if (got) {
                OUT_SERIAL.print("survey valid="); OUT_SERIAL.print((int)v0);
                OUT_SERIAL.print(" active=");      OUT_SERIAL.print((int)act0);
                OUT_SERIAL.print(" dur=");         OUT_SERIAL.print(d0);
                OUT_SERIAL.print("s acc=");        OUT_SERIAL.print(a0);
                OUT_SERIAL.print("mm");
            } else {
                OUT_SERIAL.print("no survey status");
            }
            if (got_fix) {
                OUT_SERIAL.print(", fix ");
                OUT_SERIAL.print(fix < 6u ? FIX_NAME[fix] : "?");
                OUT_SERIAL.println(fix_ok ? "" : " (not OK)");
            } else {
                OUT_SERIAL.println(", no fix status");
            }

            /* Not a timing receiver (build 72): its firmware says so, and it
             * neither reports a survey nor runs a time-only fix. Nothing about
             * a survey is sent to it, and nothing is monitored. */
            if (known && id.kind == GNSS_KIND_OTHER && !got &&
                !(got_fix && fix_ok && fix == 5u)) {
                rx_say(); OUT_SERIAL.println("not a timing receiver - no survey-in is sent to it; navigation mode");
                s_rx_nav = true;
                g_svin_active = false;
                g_svin_pending = false;
                return;
            }

            svin_boot_t how = svin_boot_decide(got, v0, got_fix, fix, fix_ok, after,
                                               after && nmea_time_mode_now());
            /* A GR after SVT / SVA have changed since its survey (build 74): a
             * survey to them, Time Mode or not. */
            if (how != SVIN_BOOT_START && after && gr &&
                (gnss_svin_min_s() != s_svin_base_min_s || gnss_svin_acc_mm() != s_svin_base_acc_mm)) {
                rx_say(); OUT_SERIAL.println("in Time Mode, but SVT / SVA have changed - a new survey-in to them");
                how = SVIN_BOOT_START;
                anew = true;
            }
            if (how != SVIN_BOOT_START) {
                already_timing = true;
                if (how == SVIN_BOOT_SURVEYED) {
                    rx_say(); OUT_SERIAL.print("already in Time Mode from an earlier survey (");
                    OUT_SERIAL.print(d0);
                    OUT_SERIAL.print("s, ");
                    OUT_SERIAL.print(a0 / 1000u);
                    OUT_SERIAL.println("m) - not restarting it");
                } else {
                    rx_say(); OUT_SERIAL.println("already in Time Mode (time-only fix) - not restarting it");
                }
                g_svin_active  = false;
                g_svin_pending = false;
                g_svin_dur     = d0;              /* 32 bits (build 75) */
                g_svin_acc_m   = (uint16_t)(a0 / 1000u);
                g_svin_now_mm  = a0;
            }
        }

        if (!already_timing) {
            rx_say(); OUT_SERIAL.println("starting survey-in (Time Mode)");
            if (ubx_start_survey_in(s_rx_gen, anew)) {
            rx_say(); OUT_SERIAL.println("survey-in command accepted");
            } else if (s_rx_gen != 0u && s_rx_gen <= 7u && !got) {
            /* A u-blox 6 (or 5) that refuses CFG-TMODE and has answered no
             * TIM-SVIN is not a LEA-6T (build 72): nothing runs to monitor. */
            rx_say(); OUT_SERIAL.println("refused, and no survey status from it - not a timing receiver; navigation mode");
            s_rx_nav = true;
            g_svin_active = false;
            g_svin_pending = false;
            return;
            } else {
            /* No variant ACKed. The module is usually ALREADY in Time Mode
             * (its survey config was stored in flash, e.g. via u-center), so
             * a fresh command is rejected — but it is still timing. Monitor
             * anyway: TIM-SVIN polling reports the stored survey's progress;
             * if the module is merely in nav mode the poll finds nothing and
             * the monitor stops itself. */
            rx_say(); OUT_SERIAL.println("no start command ACKed — module may already be timing");
            rx_say(); OUT_SERIAL.println("monitoring via TIM-SVIN");
            }
            /* Ask vGpsTask to poll TIM-SVIN once the scheduler runs. */
            g_svin_active = true;
            g_svin_pending = true;
            g_svin_dur = 0; g_svin_acc_m = 0; g_svin_now_mm = 0;
            /* Build 75: over a finished survey, its flags do not end this one. */
            s_svin_wait = was_valid; s_svin_wait_n = 0; s_svin_wait_ms = millis();
        }   /* if (!already_timing) */
    }
}
#endif

/*
 * gpsdo_gps_init — robust GPS hardware initialisation for budget modules
 *
 * Strategy that works reliably on GY-NEO6MV2 / NEO-6M (AliExpress) as
 * well as genuine u-blox evaluation modules:
 *
 * 1. detect_gps_baud() probes all candidate baud rates and returns the
 *    one the module is currently using.
 *
 * 2. ubx_config() is sent AT THE DETECTED BAUD RATE. Budget modules
 *    commonly power up at 9600 regardless of how they were last left,
 *    and a UBX command sent at the wrong baud gets no ACK — sending at
 *    the detected baud avoids that. GPSDO operation does not require
 *    38400 baud; NMEA at 1 Hz is well within the 9600 capacity.
 *
 * 3. Optional upgrade to 38400 (GPSDO_PREFER_38400):
 *    Enabled by default. After a successful ubx_config() at the detected
 *    baud, we try to switch to 38400 to reduce ACK latency for any
 *    future UBX polls. This is purely optional and non-fatal.
 *
 * 4. If detect_gps_baud() returns 0 (no response), we default to 9600
 *    and proceed. NMEA may still arrive even if UBX-CFG-PRT poll failed.
 */

/* Enable an opportunistic upgrade to 38400 after successful UBX config.
 * Comment this out to stay at the detected baud rate always. */
#define GPSDO_PREFER_38400


/* The set-up itself (build 72: gpsdo_gps_init()'s body). False when the
 * receiver was left at the baud probe: no answer to it, or a clone under
 * GPSDO_FAKE_UBLOX. */
static bool gps_setup(bool restart)
{
    OUT_SERIAL.println("GPS init: probing baud rate...");

#ifdef GPSDO_UBX_CONFIG
    /* ---- Step 1: detect current baud rate ---- */
    uint32_t working_baud = detect_gps_baud();
    if (working_baud == 0) {
        /* No response at any baud — assume 9600 and continue.
         * Some modules need extra settle time after power-on;
         * NMEA may still arrive and GPSDO will work without UBX config. */
        OUT_SERIAL.println("GPS: no response to baud probe, defaulting to 9600");
        working_baud = 9600;
        Serial1.end();
        Serial1.begin(9600);
        flush_rx(200);
        OUT_SERIAL.println("GPS init done (no UBX config applied)");
        return false;
    }

    /* Ensure Serial1 is open at the confirmed working baud */
    Serial1.end();
    Serial1.begin(working_baud);
    flush_rx(150);   /* drain NMEA that arrived during port reopen */

#ifdef GPSDO_FAKE_UBLOX
    /* Chinese u-blox clones (navigation-grade M8N copies and friends)
     * answer the baud probe but ignore CFG-MSG/CFG-NAV5, lack TMODE2
     * survey-in and TIM-TP, and the stream of unanswered binary config
     * frames can upset their auto-baud engine — the module then stops
     * producing NMEA and the display sits on "acquiring" until a T-tunnel
     * re-probe rescues it. Here: probe the baud, send NOTHING else, and
     * let NMEA do the talking. Discipline is unaffected — PPS capture and
     * the counter/detector never needed UBX. Lost with the config: NMEA
     * silencing, stationary mode, survey-in / Time Mode (position stays
     * 3D-nav; the extra phase wander is exactly what the loose default
     * algo-12 limits were sized for) and qErr. */
    OUT_SERIAL.println("GPS: clone/compatible module — baud probe only, no UBX config");
    OUT_SERIAL.println("GPS init done");
    return false;
#endif

    /* ---- Step 2: silence noisy NMEA sentences ----
     *
     * At 38400 baud, full NMEA output fills the 256-byte STM32 RX ring
     * buffer in ~67 ms, while the 10-byte CFG-NAV5 ACK arrives ~100 ms
     * after the command — so without reduction the ACK is reliably
     * overwritten before get_ubx_ack() reads it. See ubx_reduce_nmea()
     * for the sentences disabled and the resulting margin.
     *
     * CFG-MSG commands for each disabled sentence receive their own ACK,
     * which also verifies that UBX write commands work on this firmware.
     */
    OUT_SERIAL.print("GPS: disabling noisy NMEA at "); OUT_SERIAL.print(working_baud); OUT_SERIAL.println(" baud");
    uint8_t nmea_ok = ubx_reduce_nmea();
    OUT_SERIAL.print("GPS: "); OUT_SERIAL.print(nmea_ok); OUT_SERIAL.println("/4 NMEA sentences disabled");

    /* ---- Step 3: send UBX-CFG-NAV5 at working baud ---- */
    OUT_SERIAL.print("GPS: sending UBX config at "); OUT_SERIAL.print(working_baud); OUT_SERIAL.println(" baud");
    bool cfg_ok = ubx_config();
    /* The receiver takes UBX, so gpsdo_gnss.cpp may poll it and set what the
     * operator asks for (build 72). Never set on the paths above that return
     * early - no answer to the probe, a clone under GPSDO_FAKE_UBLOX - which
     * therefore still get nothing but the probe. */
    if (nmea_ok > 0u || cfg_ok) g_ubx_ok = true;

#ifdef GPSDO_GPS_TIMING
    /* The survey-in: at boot here, before the upgrade to 38400, as it always
     * was. A restart (GR) starts it after the operator's settings instead. */
    if (!restart) gps_survey_start(false, false);
#endif

    /* ---- Step 3: optional upgrade to 38400 ---- */
#ifdef GPSDO_PREFER_38400
    if (working_baud != 38400) {
        OUT_SERIAL.println("GPS: attempting upgrade to 38400 baud...");

        /* Suppress VTG to reduce traffic during switch */
        Serial1.print("$PUBX,40,VTG,0,0,0,0,0,0*5E\r\n");
        Serial1.flush();
        gps_wait(50);
        flush_rx(50);

        /* PUBX,41: request switch to 38400
         * Checksum *24 verified correct for this exact string via XOR:
         * PUBX,41,1,0003,0003,38400,0 → XOR = 0x24 */
        Serial1.print("$PUBX,41,1,0003,0003,38400,0*24\r\n");
        Serial1.flush();
        gps_wait(200); /* > longest NMEA sentence at 9600 baud (~82 ms) */

        /* Reopen and probe to verify the switch succeeded */
        Serial1.end();
        Serial1.begin(38400);
        flush_rx(100);

        /* Verify: a UBX-CFG-PRT poll, and its answer at 38400 - a whole frame,
         * or a sentence from a receiver that switched but answers no UBX; not
         * any byte (build 72): the old rate's stream heard at 38400 is bytes
         * too, and passed for an answer. Over at the first one; a receiver
         * that refused the switch costs the whole window, 1.1 s. */
        for (uint8_t b = 0; b < sizeof(UBX_POLL_PRT); b++)
            Serial1.write(UBX_POLL_PRT[b]);
        Serial1.flush();

        const bool switched = rx_talks(NMEA_SWEEP_WINDOW_MS) != RX_NONE;
        flush_rx(50);

        if (switched) {
            OUT_SERIAL.println("GPS: now at 38400 baud");
            /* If ubx_config failed at the original baud, retry at 38400 */
            if (!cfg_ok) {
                OUT_SERIAL.println("GPS: retrying UBX config at 38400");
                if (ubx_config()) g_ubx_ok = true;
            }
        } else {
            /* Switch did not take — fall back to working_baud */
            OUT_SERIAL.println("GPS: baud switch failed, reverting");
            Serial1.end();
            Serial1.begin(working_baud);
            flush_rx(100);
        }
    }
#endif /* GPSDO_PREFER_38400 */

#else /* GPSDO_UBX_CONFIG not defined */
    uint32_t working_baud = detect_gps_baud();
    if (working_baud == 0) working_baud = 9600;
    Serial1.end();
    Serial1.begin(working_baud);
    flush_rx(100);
    OUT_SERIAL.print("GPS: running at "); OUT_SERIAL.print(working_baud); OUT_SERIAL.println(" baud (no UBX config)");
#endif /* GPSDO_UBX_CONFIG */

    /* Enable UBX-TIM-TP (0x0D 0x01) so we receive per-pulse qErr for the
     * sawtooth correction. Harmless if unused; the sniffer only acts on it
     * when SAW is on. Works on 6T/M8T/F9T (same message id). */
    if (ubx_send_cfg_msg(0x0D, 0x01, 1)) {
        g_ubx_ok = true;
        OUT_SERIAL.println("GPS: UBX-TIM-TP enabled (sawtooth qErr)");
    } else
        OUT_SERIAL.println("GPS: TIM-TP enable not ACKed (receiver may lack it)");

    /* UBX-NAV-PVT (0x01 0x07) as well, for its numSV (build 76): GGA's
     * satellites-used field stops at 12 on a u-blox, NAV-PVT's does not. A
     * u-blox 6 has no NAV-PVT and refuses it: GGA's number stays. */
    if (ubx_send_cfg_msg(0x01, 0x07, 1))
        OUT_SERIAL.println("GPS: UBX-NAV-PVT enabled (satellites used past GGA's 12)");

    OUT_SERIAL.println("GPS init done");
    return true;
}

void gpsdo_gps_init(void)
{
    (void)gps_setup(false);
}

/* ======================================================================
 * GR: the receiver restart (build 72)
 * ======================================================================
 *
 * Asked for on the command line (GR [HOT|WARM|COLD]), done here in the GPS
 * task, the one that owns the receiver's UART:
 *
 *   1. a second of the usual reading first, so that the control task - which
 *      takes gnss_restart_busy() for a lost reference - is in holdover before
 *      the pulses stop;
 *   2. UBX-CFG-RST, a controlled software reset, with the start asked for:
 *      hot (navBbrMask 0000: everything kept), warm (0001: the ephemerides
 *      go) or cold (FFFF: all of it). The receiver does not acknowledge it.
 *      It comes back with the configuration it keeps in its own storage -
 *      its baud rate with it - and with nothing this firmware wrote to its
 *      RAM;
 *   3. the set-up as at boot (gps_setup()): the baud probe, the NMEA, the
 *      stationary mode, 38400, TIM-TP;
 *   4. then GE GC CD GNSS (gpsdo_gnss.cpp), read and written as at boot, and
 *      the three integrity polls, so that the report is fresh at once;
 *   5. and the survey-in last, with SVT / SVA as they are now: after the
 *      systems, whose change can restart the receiver's tracking. At boot it
 *      is the other way round, as it always was - the survey is started
 *      before the scheduler, the settings once it has finished.
 *
 * A receiver that has taken no UBX command since boot - a clone, or one that
 * did not answer - is not sent the reset, only set up again: which also finds
 * a receiver that was not there at boot. The frequency averages are flushed
 * at the end: the pulses stopped and came back while this ran. Never the
 * position - in the console, or anywhere else.
 *
 * start 0 is the same without the reset (build 72): a receiver that has lost
 * its settings by itself (gps_resetup_due() below) - it has done the reset -
 * is set up again, its survey decided as after a GR. */
static void gps_drain_for(uint32_t ms)
{
    const uint32_t t0 = millis();
    do {
        while (Serial1.available()) {
            const uint8_t c = (uint8_t)Serial1.read();
            gps.encode(c);
            ubx_timtp_feed(c);
            gnss_feed(c);
        }
        gps_wait(GPS_YIELD_MS);
    } while ((uint32_t)(millis() - t0) < ms);
}

static void gps_restart_run(uint8_t start, uint8_t why)
{
    static const char *const NAME[4] = { "?", "hot", "warm", "cold" };
    static const uint16_t BBR[4] = { 0x0000u, 0x0000u, 0x0001u, 0xFFFFu };
    const bool again = (start == 0u);          /* set up again, no reset (build 72) */
    if (start > GNSS_START_COLD) start = GNSS_START_HOT;
    const uint32_t t0 = millis();
    const bool had_ubx = g_ubx_ok;
    if (again) {
        OUT_SERIAL.println("GNSS: setting the receiver up again as at boot - the loop holds over meanwhile");
    } else {
        OUT_SERIAL.print("GNSS restart: ");
        OUT_SERIAL.print(NAME[start]);
        OUT_SERIAL.println(" start - holdover first");
    }
    gps_drain_for(1000u);                                     /* 1 */
    gnss_restart_begin();
#ifdef GPSDO_UBX_CONFIG
    if (again) {
        /* nothing to reset: the receiver has done that itself */
    } else if (had_ubx) {                                     /* 2 */
        uint8_t m[8 + 4] = { 0xB5, 0x62, 0x06, 0x04, 0x04, 0x00,
                             (uint8_t)(BBR[start] & 0xFFu), (uint8_t)(BBR[start] >> 8),
                             0x01,          /* resetMode: controlled software reset */
                             0x00, 0x00, 0x00 };
        ubx_cksum(m, sizeof(m));
        send_ubx(m, sizeof(m));
        OUT_SERIAL.println("GNSS restart: UBX-CFG-RST sent (controlled software reset)");
    } else {
        OUT_SERIAL.println("GNSS restart: the receiver has taken no UBX command - set up again, not reset");
    }
#endif
    g_ubx_ok = false;                       /* until it takes a command again */
    g_svin_active = false; g_svin_pending = false; g_svin_background = false;
    g_svin_dur = 0; g_svin_acc_m = 0; g_svin_now_mm = 0;
    s_svin_run_min_s = 0; s_svin_run_acc_mm = 0; s_svin_now_mm = 0;
#ifdef GPSDO_GPS_TIMING
    svin_monitor_reset();
#endif
    if (!again) gps_wait(1500u);            /* it starts again */
    const bool setup = gps_setup(true);                       /* 3 */
    if (setup && g_ubx_ok) {                                  /* 4 */
        const uint32_t t1 = millis();
        while (gnss_busy() && (uint32_t)(millis() - t1) < 20000u) {
            gps_drain_for(GPS_YIELD_MS);
            gnss_tick();
        }
        gnss_poll_all();
        gps_drain_for(1200u);
    }
#ifdef GPSDO_GPS_TIMING
    if (setup) gps_survey_start(true, !again);                /* 5 */
#endif
    if (xSemaphoreTake(xFreqMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        gFreq.flush_requested = true;
        xSemaphoreGive(xFreqMutex);
    }
    const uint32_t end = millis() ? millis() : 1u;
    if (again) {
        s_rs_last_why = why;
        s_rs_end_ms   = end;
        s_rs_took_ms  = end - t0;
        if (s_rs_count < 0xFFFFu) s_rs_count++;
    } else {
        s_gr_start   = start;
        s_gr_answer  = g_ubx_ok;
        s_gr_end_ms  = end;
        s_gr_took_ms = end - t0;
        if (s_gr_count < 0xFFFFu) s_gr_count++;
    }
    /* A set-up asked for meanwhile is this one; the NMEA is watched afresh. */
    s_rs_why = 0;
    s_watch_last = millis();
    s_watch_seen = true;
    s_gr_busy = false;
    OUT_SERIAL.print(again ? "GNSS: set up again in " : "GNSS restart: done in ");
    OUT_SERIAL.print(((end - t0) + 500u) / 1000u);
    OUT_SERIAL.println(g_ubx_ok ? " s" : " s - but the receiver has taken no UBX command since");
}

bool gnss_restart_request(uint8_t start)
{
    if (start < GNSS_START_HOT || start > GNSS_START_COLD) return false;
    bool ok = false;
    vTaskSuspendAll();
    if (!s_gr_busy) { s_gr_busy = true; s_gr_req = start; ok = true; }
    (void)xTaskResumeAll();
    return ok;
}

bool gnss_restart_busy(void) { return s_gr_busy; }

/* ======================================================================
 * A receiver that has lost its settings (build 72)
 * ======================================================================
 *
 * Everything this firmware sets in the receiver - the NMEA it quietens, the
 * stationary mode, 38400 baud, TIM-TP, Time Mode, GE GC CD GNSS - lives in
 * the receiver's RAM. A receiver that restarts by itself (a dip in its
 * supply, its own watchdog, a command from elsewhere) comes back on what it
 * keeps in its own storage, and nothing told the firmware so. Seen on the
 * bench on 19.11: the receiver restarted 88 s after power-on, dropped the
 * survey-in it had begun and sent no TIM-TP from then on; the night ran in
 * navigation mode without the sawtooth correction, at five times the phase
 * noise of Time Mode. Three signs now ask for the set-up again:
 *   RS_SURVEY  the survey it was running stopped without a position (the
 *              survey's monitor);
 *   RS_UPTIME  its uptime, NAV-STATUS's msss (polled every 10 s with the
 *              integrity polls), came back short of the clock
 *              (gpsdo_gnss.cpp);
 *   RS_SILENT  no NMEA sentence for 10 s: it came back at the baud rate it
 *              keeps, not the one this firmware set - or it is gone, and the
 *              baud probe says so.
 * The set-up is GR's without the reset (gps_restart_run(0)): as at boot, GE
 * GC CD GNSS, and - on a timing receiver not in Time Mode - a new survey-in,
 * the loop holding over meanwhile. Not during a calibration, which needs the
 * pulses: it waits for the end. Not within 10 min of the last one, so that a
 * receiver that keeps restarting is not kept in set-ups. Never the position. */
#define RS_SILENT_MS  10000u
#define RS_GAP_MS     600000u
static bool s_rs_waited = false;            /* the wait said once */

static void gps_resetup_ask(uint8_t why)
{
    static const char *const WHY[4] = { "?", "it stopped its survey-in without a position",
                                        "it has restarted (its uptime went back)",
                                        "no NMEA from it for 10 s" };
    if (s_rs_why) return;                   /* asked already: one set-up does it */
    s_rs_why = why;
    s_rs_waited = false;
    OUT_SERIAL.print("GNSS: the receiver has lost its settings - ");
    OUT_SERIAL.println(WHY[why <= RS_SILENT ? why : 0u]);
}

/* For the GPS task, every pass: true when it has run the set-up. */
static bool gps_resetup_due(void)
{
    if (!s_rs_why) return false;
    const uint32_t now = millis();
    const bool calib = g_calib_active;
    const bool soon  = s_rs_count != 0u && (uint32_t)(now - s_rs_end_ms) < RS_GAP_MS;
    if (calib || soon) {
        if (!s_rs_waited) {
            s_rs_waited = true;
            if (calib) {
                OUT_SERIAL.println("GNSS: it is set up again once the calibration is over");
            } else {
                OUT_SERIAL.print("GNSS: it is set up again 10 min after the last time, in ");
                OUT_SERIAL.print((RS_GAP_MS - (now - s_rs_end_ms) + 59999u) / 60000u);
                OUT_SERIAL.println(" min");
            }
        }
        return false;
    }
    bool mine = false;
    vTaskSuspendAll();
    if (!s_gr_busy) { s_gr_busy = true; mine = true; }
    (void)xTaskResumeAll();
    if (!mine) return false;                /* a GR asked for meanwhile does all of this */
    gps_restart_run(0u, s_rs_why);
    return true;
}

/* The GPS task, every pass, once the stream has been read: `fresh` when a
 * sentence was decoded in it. */
static void gps_watch(bool fresh)
{
    const uint32_t now = millis();
    if (fresh) { s_watch_last = now; s_watch_seen = true; }
    if (gnss_receiver_restarted()) gps_resetup_ask(RS_UPTIME);
    if (s_watch_seen && (uint32_t)(now - s_watch_last) > RS_SILENT_MS) {
        s_watch_seen = false;               /* once; a set-up arms it again */
        gps_resetup_ask(RS_SILENT);
    }
}

/* What was done to the receiver in the GPS tunnel was meant: its uptime and
 * its survey are taken afresh from here, not held against what they were. */
static void gps_tunnel_done(void)
{
    gnss_uptime_forget();
    s_watch_last = millis();
#ifdef GPSDO_GPS_TIMING
    svin_seen_active = false;
    svin_dropped = 0;
#endif
}

/* ---- the survey-in and the last restart, as SV / SVT / SVA / GI print them */
#ifdef GPSDO_GPS_TIMING
static void put_mm(char *b, size_t n, uint32_t mm)
{
    snprintf(b, n, "%lu.%03lu m", (unsigned long)(mm / 1000u), (unsigned long)(mm % 1000u));
}
#endif

void gnss_survey_report(void (*putln)(const char *))
{
    char l[112];
#ifdef GPSDO_GPS_TIMING
    char m1[16], m2[16];
    const uint32_t lim_s = gnss_svin_min_s(), lim_mm = gnss_svin_acc_mm();
    putln(g_svin_enabled ? "GNSS survey-in (SV): on" : "GNSS survey-in (SV): off - navigation mode");
    put_mm(m1, sizeof(m1), lim_mm);
    snprintf(l, sizeof(l), "  limits: SVT %lu s%s, SVA %s%s", (unsigned long)lim_s,
             g_svin_min_s ? "" : " (build default)", m1, g_svin_acc_mm ? "" : " (build default)");
    putln(l);
    if (s_gr_busy) {
        putln("  now: the receiver is restarting (GR)");
    } else if (g_svin_active) {
        /* no accuracy before the receiver's first NAV-SVIN - not "0.000 m",
         * which reads as a perfect one (build 76) */
        if (s_svin_now_mm) {
            put_mm(m1, sizeof(m1), s_svin_now_mm);
            snprintf(l, sizeof(l), "  now: surveying, %u s, %s", (unsigned)g_svin_dur, m1);
        } else
            snprintf(l, sizeof(l), "  now: surveying, %u s, no accuracy from the receiver yet",
                     (unsigned)g_svin_dur);
        putln(l);
    } else if (g_svin_background) {
        putln("  now: the receiver is still surveying - the monitor stopped at its time limit");
    } else if (gGps.time_mode) {
        putln("  now: Time Mode (time-only fix)");
    } else {
        putln("  now: no survey under way - navigation mode");
    }
    if ((g_svin_active || g_svin_background) && s_svin_run_min_s &&
        (s_svin_run_min_s != lim_s || s_svin_run_acc_mm != lim_mm)) {
        put_mm(m2, sizeof(m2), s_svin_run_acc_mm);
        snprintf(l, sizeof(l), "  this survey runs to %lu s, %s - the new limits at the next (GR, or a reboot)",
                 (unsigned long)s_svin_run_min_s, m2);
        putln(l);
    }
#else
    putln("GNSS survey-in: not in this build (GPSDO_GPS_TIMING is off)");
#endif
    if (s_gr_busy) {
        putln("GNSS restart (GR): under way");
    } else if (!s_gr_count) {
        putln("GNSS restart (GR): none since boot");
    } else {
        static const char *const NAME[4] = { "?", "hot", "warm", "cold" };
        const uint32_t ago = (millis() - s_gr_end_ms) / 1000u;
        snprintf(l, sizeof(l), "GNSS restart (GR): last %lu %s ago, %s start, took %lu s%s; %u since boot",
                 (unsigned long)(ago < 120u ? ago : ago / 60u), ago < 120u ? "s" : "min",
                 NAME[s_gr_start <= GNSS_START_COLD ? s_gr_start : 0], (unsigned long)((s_gr_took_ms + 500u) / 1000u),
                 s_gr_answer ? "" : ", no UBX answer after it", (unsigned)s_gr_count);
        putln(l);
    }
    /* A receiver that lost its settings, set up again (build 72). */
    if (s_rs_count) {
        static const char *const WHY[4] = { "?", "its survey-in had stopped", "it had restarted",
                                            "no NMEA for 10 s" };
        const uint32_t ago = (millis() - s_rs_end_ms) / 1000u;
        snprintf(l, sizeof(l), "  set up again (lost settings): last %lu %s ago, %s, took %lu s; %u since boot",
                 (unsigned long)(ago < 120u ? ago : ago / 60u), ago < 120u ? "s" : "min",
                 WHY[s_rs_last_why <= RS_SILENT ? s_rs_last_why : 0], (unsigned long)((s_rs_took_ms + 500u) / 1000u),
                 (unsigned)s_rs_count);
        putln(l);
    }
    if (s_rs_why) putln("  set up again (lost settings): asked for - waiting for a calibration, or 10 min since the last");
}
