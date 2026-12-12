/* tunnel_test.cpp - build 68's GPS tunnel (T), one 1 ms pass at a time; and
 * build 75's "T 0" typed into it, which closes it.
 *
 * tunnel_pass() is the pass of run_tunnel_mode() in gpsdo_gps.cpp, as pulled
 * out by extract.py; the task runs it once a millisecond. Around it:
 *   Serial1  the GPS UART with build_opt.h's buffers - 256 bytes of RX ring
 *            (255 usable; a byte that finds it full is lost) filled at the
 *            receiver's baud rate, 512 of TX (511 usable) drained at it. A
 *            write into a full TX buffer is counted: HardwareSerial::write()
 *            would wait there for the UART, with the task stuck in it.
 *   Serial   the USB CDC with u-center behind it: reads everything at once,
 *            and sends from a file into the 192-byte CDC receive queue as
 *            fast as the queue empties (USB's own flow control).
 * The receiver sends its NMEA as a burst at the top of each second. */
#include "common.h"
#include <deque>

struct Uart {
    std::deque<uint8_t> rx, tx;
    size_t rx_cap = 255, tx_cap = 511;
    long lost = 0, blocked = 0;
    size_t rx_peak = 0;
    std::vector<uint8_t> to_gps;                 /* what reached the receiver */
    int  available() { return (int)rx.size(); }
    int  read() { if (rx.empty()) return -1; uint8_t b = rx.front(); rx.pop_front(); return b; }
    int  availableForWrite() { return (int)(tx_cap - (tx.size() < tx_cap ? tx.size() : tx_cap)); }
    size_t write(uint8_t b) { if (tx.size() >= tx_cap) blocked++; tx.push_back(b); return 1; }
};
struct Cdc {
    std::deque<uint8_t> rx;
    size_t rx_cap = 192;
    std::vector<uint8_t> to_host;                /* what reached u-center */
    std::vector<uint8_t> file; size_t file_off = 0;
    int  available() { return (int)rx.size(); }
    int  read() { if (rx.empty()) return -1; uint8_t b = rx.front(); rx.pop_front(); return b; }
    size_t write(uint8_t b) { to_host.push_back(b); return 1; }
};
static Uart Serial1;
static Cdc  Serial;

#include "tunnel.inc"
static tunnel_t TN;

static uint8_t nmea_byte(size_t i) { return (uint8_t)(i * 7u + 3u); }
static uint8_t file_byte(size_t i) { return (uint8_t)(i * 13u + 5u); }

/* `secs` seconds at `baud`: the receiver sends `burst` bytes at the top of
 * each second, u-center a file of `file_n` bytes from the start. Then a quiet
 * half second for the last bytes to get through. */
static void session(const char *name, uint32_t baud, size_t burst, size_t file_n, int secs)
{
    printf("%s\n", name);
    Serial1 = Uart(); Serial = Cdc(); TN = tunnel_t(); TN.host_ms = g_ms;
    Serial.file.resize(file_n);
    for (size_t i = 0; i < file_n; i++) Serial.file[i] = file_byte(i);
    const double per_ms = baud / 10000.0;        /* 8N1: 10 bits a byte */
    double rx_credit = 0.0, tx_credit = 0.0;
    size_t sent = 0, left = 0;
    bool closed = false;
    for (int ms = 0; ms < secs * 1000 + 500; ms++) {
        g_ms++;
        if (ms % 1000 == 0 && ms < secs * 1000) left += burst;
        /* the receiver's line */
        rx_credit = left ? rx_credit + per_ms : 0.0;
        while (rx_credit >= 1.0 && left) {
            rx_credit -= 1.0; left--;
            if (Serial1.rx.size() >= Serial1.rx_cap) Serial1.lost++;
            else Serial1.rx.push_back(nmea_byte(sent));
            sent++;
        }
        if (Serial1.rx.size() > Serial1.rx_peak) Serial1.rx_peak = Serial1.rx.size();
        /* the UART's transmitter */
        tx_credit = Serial1.tx.empty() ? 0.0 : tx_credit + per_ms;
        while (tx_credit >= 1.0 && !Serial1.tx.empty()) {
            tx_credit -= 1.0;
            Serial1.to_gps.push_back(Serial1.tx.front()); Serial1.tx.pop_front();
        }
        /* u-center filling the CDC receive queue */
        while (Serial.rx.size() < Serial.rx_cap && Serial.file_off < Serial.file.size())
            Serial.rx.push_back(Serial.file[Serial.file_off++]);
        closed = tunnel_pass(&TN) || closed;
    }
    CHECK(!closed, "never closed by a T 0 it was never sent");
    bool in_order = Serial.to_host.size() == sent - (size_t)Serial1.lost;
    for (size_t i = 0; in_order && i < Serial.to_host.size(); i++)
        in_order = Serial.to_host[i] == nmea_byte(i);
    CHECK(Serial1.lost == 0, "no byte lost from the receiver (%ld of %zu; RX peak %zu of 255)",
          Serial1.lost, sent, Serial1.rx_peak);
    CHECK(in_order, "u-center gets the receiver's bytes, all and in order (%zu of %zu)",
          Serial.to_host.size(), sent);
    if (file_n) {
        size_t n = Serial1.to_gps.size() + Serial1.tx.size();
        bool ok = n == file_n;
        for (size_t i = 0; ok && i < Serial1.to_gps.size(); i++) ok = Serial1.to_gps[i] == file_byte(i);
        CHECK(ok, "the receiver gets u-center's file, all and in order (%zu of %zu)", n, file_n);
        CHECK(Serial1.blocked == 0, "never a write into a full TX buffer (%ld)", Serial1.blocked);
    }
    printf("    %zu bytes up, %zu down, RX peak %zu\n", sent, file_n, Serial1.rx_peak);
}

/* ---- build 75: "T 0" typed into the tunnel ----
 * After `quiet` ms with nothing from the host, the bytes of `s` from it,
 * `gap` ms apart, then 4 s more. True when the tunnel took them for T 0; what
 * reached the receiver in *got, and the pass each byte left in at in *at. */
static bool typed(const char *s, size_t n, uint32_t quiet, uint32_t gap, std::string *got, std::vector<int> *at = nullptr)
{
    Serial1 = Uart(); Serial = Cdc(); TN = tunnel_t(); TN.host_ms = g_ms;
    got->clear();
    int pass = 0;
    auto run = [&](uint32_t ms) {
        for (uint32_t i = 0; i < ms; i++) {
            g_ms++; pass++;
            const bool closed = tunnel_pass(&TN);
            while (!Serial1.tx.empty()) {
                got->push_back((char)Serial1.tx.front()); Serial1.tx.pop_front();
                if (at) at->push_back(pass);
            }
            if (closed) return true;
        }
        return false;
    };
    if (run(quiet)) return true;
    for (size_t i = 0; i < n; i++) {
        Serial.rx.push_back((uint8_t)s[i]);
        if (gap && run(gap)) return true;
    }
    return run(4000);
}
static bool typed(const char *s, uint32_t quiet, uint32_t gap, std::string *got)
{
    return typed(s, strlen(s), quiet, gap, got);
}

static void escape(void)
{
    printf("T 0 typed into the tunnel after a second's quiet closes it - and nothing else does\n");
    std::string got;
    CHECK(typed("T 0\r", 1500, 0, &got) && got.empty(), "\"T 0\\r\" at once: closed, nothing to the receiver");
    CHECK(typed("T 0\r\n", 1500, 0, &got) && got.empty() && Serial.rx.size() == 1 && Serial.rx.front() == '\n',
          "\"T 0\\r\\n\": the LF left for the command line");
    CHECK(typed("t0\n", 1200, 0, &got) && got.empty(), "\"t0\\n\"");
    CHECK(typed("T  0 \r", 1200, 0, &got) && got.empty(), "spaces anywhere");
    CHECK(typed("T 0\r", 1500, 250, &got) && got.empty(), "typed by hand, a key every 250 ms");
    CHECK(!typed("T 1\r", 1500, 0, &got) && got == "T 1\r", "\"T 1\\r\": to the receiver, in order");
    CHECK(!typed("T 00\r", 1500, 0, &got) && got == "T 00\r", "\"T 00\\r\" is not it");
    CHECK(!typed("T        0\r", 1500, 0, &got) && got == "T        0\r", "more spaces than it holds: let through");
    CHECK(!typed("T 0\r", 500, 0, &got) && got == "T 0\r", "after only half a second's quiet: data");
    CHECK(!typed("xT 0\r", 1500, 0, &got) && got == "xT 0\r", "not the first byte after the quiet: data");
    std::vector<int> at;
    CHECK(!typed("T", 1, 1500, 0, &got, &at) && got == "T" && at.size() == 1 && at[0] >= 1500 + 3000 && at[0] <= 1500 + 3002,
          "a T and then nothing: let through 3 s later (pass %d)", at.empty() ? -1 : at[0]);
    /* u-center's frames: never held, each byte out in the pass it came in */
    static const char ubx[] = "\xB5\x62\x06\x8A\x09\x00\x00\x01\x00\x00\x01\x00\x31\x10\x01\x10\x5E";
    at.clear();
    CHECK(!typed(ubx, sizeof ubx - 1, 1500, 0, &got, &at) && got == std::string(ubx, sizeof ubx - 1)
          && at.front() == 1501 && at.back() == 1501, "a UBX frame after the quiet: straight through");
    static const char nmea[] = "$PUBX,41,1,0007,0003,115200,0*18\r\n";
    at.clear();
    CHECK(!typed(nmea, 1500, 0, &got) && got == nmea, "an NMEA command: straight through");
}

int main()
{
    /* a ZED-F9T's default 38400 baud, a full NMEA set each second */
    session("38400 baud, 1000-byte NMEA burst each second",          38400, 1000, 0, 10);
    /* and u-center writing a configuration or a firmware image meanwhile:
     * 20 KB takes the UART ~5 s at 38400 */
    session("38400 baud, the same, and a 20 KB file from u-center",  38400, 1000, 20000, 10);
    session("9600 baud, 600-byte burst, a 4 KB file",                 9600,  600, 4000, 10);
    session("115200 baud, 3000-byte burst, a 20 KB file",           115200, 3000, 20000, 10);
    escape();
    printf("tunnel: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
