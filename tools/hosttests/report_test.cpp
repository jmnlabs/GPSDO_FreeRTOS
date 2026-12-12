/* report_test.cpp - build 68's report writer, one port at a time.
 *
 * report_write_one() and report_write(), as pulled out of gpsdo_tasks.cpp by
 * extract.py, against ports that misbehave the ways real ones do: a CDC queue
 * that a connected host stops draining (no room, ever), a write that takes
 * less than it was offered, a USB port with no host behind it (room in the
 * queue, but write() takes nothing), a UART draining at 57600 baud behind a
 * full buffer. report_write() is built as GPSDO_BLUETOOTH_PARALLEL builds it,
 * on a tee whose two ports the test owns. Time passes as the writer polls:
 * each look at a port costs it 0.1 ms. */
#include "common.h"

class Stream {
public:
    virtual int availableForWrite() = 0;
    virtual size_t write(const uint8_t *b, size_t n) = 0;
    virtual ~Stream() {}
};

static uint32_t g_us = 0;                    /* finer clock under millis() */
static void tick_us(uint32_t us) { g_us += us; g_ms = 1000u + g_us / 1000u; }

/* room: what availableForWrite() says; take: how much of an offer write()
 * accepts (fraction); drain: bytes per ms leaving the buffer; cap: buffer. */
static int g_seq = 0;                        /* the order writes happen in */
struct Port : Stream {
    std::vector<uint8_t> got;
    int first_seq = -1;                      /* when this port was first written */
    double fill = 0, drain = 0, cap = 0, take = 1.0;
    int fixed_room = -1;                     /* >=0: a constant answer */
    uint32_t last_us = 0;
    void settle() { double dt = (g_us - last_us) / 1000.0; last_us = g_us;
                    fill -= drain * dt; if (fill < 0) fill = 0; }
    int availableForWrite() override {
        tick_us(100); settle();
        if (fixed_room >= 0) return fixed_room;
        return (int)(cap - fill);
    }
    size_t write(const uint8_t *b, size_t n) override {
        if (first_seq < 0) first_seq = g_seq;
        g_seq++;
        size_t k = (size_t)(n * take);
        if (take > 0.0 && k == 0 && n > 0) k = 1;    /* a live port takes something */
        got.insert(got.end(), b, b + k);
        fill += (double)k;
        return k;
    }
};

/* g_tee as report_write() sees it in parallel mode: port_a() the USB CDC,
 * port_b() the Bluetooth UART. */
#define GPSDO_BLUETOOTH_PARALLEL
struct Tee {
    Port usb, bt;
    Stream &port_a() { return usb; }
    Stream &port_b() { return bt; }
};
static Tee g_tee;

#include "report.inc"

static std::vector<uint8_t> report(int n)
{
    std::vector<uint8_t> r(n);
    for (int i = 0; i < n; i++) r[i] = (uint8_t)('A' + i % 26);
    return r;
}

int main()
{
    std::vector<uint8_t> rep = report(440);       /* a report's usual size */

    { Port p; p.cap = 1e9; uint32_t t0 = g_ms;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(ok && p.got == rep, "a port with room takes the report whole");
      CHECK(g_ms - t0 <= 1, "...at once (%u ms)", (unsigned)(g_ms - t0)); }

    { Port p; p.fixed_room = 64; p.cap = 1e9; uint32_t t0 = g_ms;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(ok && p.got == rep, "64 bytes at a time: whole and in order");
      CHECK(g_ms - t0 <= 2, "...in a few looks (%u ms)", (unsigned)(g_ms - t0)); }

    { Port p; p.fixed_room = 64; p.cap = 1e9; p.take = 0.5;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(ok && p.got == rep, "a write that takes half of each offer: nothing skipped, nothing doubled (%d of %d)",
            (int)p.got.size(), (int)rep.size()); }

    { Port p; p.fixed_room = 0; uint32_t t0 = g_ms;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(!ok && p.got.empty(), "a CDC that is not drained: nothing written, tail given up");
      CHECK(g_ms - t0 >= 25 && g_ms - t0 <= 26, "...after its 25 ms (%u ms)", (unsigned)(g_ms - t0)); }

    { Port p; p.fixed_room = 64; p.cap = 1e9; p.take = 0.3; uint32_t t0 = g_ms;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(ok && p.got == rep && g_ms - t0 <= 3, "a write that takes 30%% of each offer: whole, in a few ms (%u ms)",
            (unsigned)(g_ms - t0)); }

    /* USBSerial with no host (no DTR, or a transfer stalled past 3 ms): room
     * in the queue, and write() takes nothing. Every board with nothing on
     * its USB port meets this every second. */
    { Port p; p.fixed_room = 128; p.take = 0.0; uint32_t t0 = g_ms;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(!ok && p.got.empty() && g_ms - t0 <= 1, "room but write() takes nothing (no host): out at once (%u ms)",
            (unsigned)(g_ms - t0)); }

    /* the UART: 57600 baud = 5.76 bytes/ms, 512-byte buffer, already full */
    { Port p; p.cap = 511; p.fill = 511; p.drain = 5.76; p.last_us = g_us; uint32_t t0 = g_ms;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_BT_BUDGET_MS);
      CHECK(ok && p.got == rep, "a UART behind a full buffer gets the whole report within 200 ms");
      CHECK(g_ms - t0 < 100, "...in %u ms", (unsigned)(g_ms - t0)); }
    { Port p; p.cap = 511; p.fill = 511; p.drain = 5.76; p.last_us = g_us;
      bool ok = report_write_one(p, rep.data(), (int)rep.size(), REPORT_USB_BUDGET_MS);
      CHECK(!ok, "...where the old single 25 ms budget dropped its tail (%d of %d)",
            (int)p.got.size(), (int)rep.size()); }

    /* report_write() in parallel mode: both ports well */
    { g_tee = Tee(); g_tee.bt.cap = 511; g_tee.bt.drain = 5.76; g_tee.bt.last_us = g_us;
      g_tee.usb.cap = 128; g_tee.usb.drain = 1000.0; g_tee.usb.last_us = g_us;
      uint32_t t0 = g_ms;
      bool ok = report_write(rep.data(), (int)rep.size());
      CHECK(ok && g_tee.bt.got == rep && g_tee.usb.got == rep, "parallel: each port gets the whole report");
      CHECK(g_tee.bt.first_seq >= 0 && g_tee.bt.first_seq < g_tee.usb.first_seq,
            "...Bluetooth first, so its UART drains while USB is served");
      CHECK(g_ms - t0 <= 3, "...in %u ms", (unsigned)(g_ms - t0)); }

    /* a USB host that is connected and not reading (the queue full) */
    { g_tee = Tee(); g_tee.bt.cap = 511; g_tee.bt.drain = 5.76; g_tee.bt.last_us = g_us;
      g_tee.usb.fixed_room = 0;
      uint32_t t0 = g_ms;
      bool ok = report_write(rep.data(), (int)rep.size());
      CHECK(!ok && g_tee.bt.got == rep && g_tee.usb.got.empty(), "a stalled USB costs Bluetooth nothing");
      CHECK(g_ms - t0 <= 27, "...and the display task its 25 ms (%u ms)", (unsigned)(g_ms - t0)); }

    /* nothing on the USB port at all - the usual Bluetooth board */
    { g_tee = Tee(); g_tee.bt.cap = 511; g_tee.bt.drain = 5.76; g_tee.bt.last_us = g_us;
      g_tee.usb.fixed_room = 128; g_tee.usb.take = 0.0;
      uint32_t t0 = g_ms;
      bool ok = report_write(rep.data(), (int)rep.size());
      CHECK(!ok && g_tee.bt.got == rep && g_tee.usb.got.empty(), "no USB host: Bluetooth gets it all");
      CHECK(g_ms - t0 <= 1, "...and it costs nothing (%u ms)", (unsigned)(g_ms - t0)); }

    /* a Bluetooth UART behind a full buffer, USB fine: both whole */
    { g_tee = Tee(); g_tee.bt.cap = 511; g_tee.bt.fill = 511; g_tee.bt.drain = 5.76; g_tee.bt.last_us = g_us;
      g_tee.usb.cap = 128; g_tee.usb.drain = 1000.0; g_tee.usb.last_us = g_us;
      bool ok = report_write(rep.data(), (int)rep.size());
      CHECK(ok && g_tee.bt.got == rep && g_tee.usb.got == rep, "a Bluetooth UART behind a full buffer: both whole"); }

    /* ---- the buffer the reports are built in (build 72) ----
     * sa() stops SBUF_TAIL short of the end; everything else the reports
     * write is single characters, counted from the source by extract.py. A
     * report that fills up anywhere must still end inside the buffer. */
    { static char big[SBUF_SIZE + 64];
      memset(big, 0x5A, sizeof(big));
      std::string lng(3 * SBUF_SIZE, 'x');
      int p = sa(big, 0, lng.c_str());
      CHECK(p == SBUF_SIZE - SBUF_TAIL, "sa() stops %d short of the end (at %d of %d)",
            (int)SBUF_TAIL, p, (int)SBUF_SIZE);
      CHECK(sa(big, p, "more") == p, "...and a full buffer takes no more from it");
      CHECK(TAB_SINGLES <= SBUF_TAIL && HUMAN_SINGLES <= SBUF_TAIL,
            "the margin holds every single character a report writes (tab %d, human %d, margin %d)",
            (int)TAB_SINGLES, (int)HUMAN_SINGLES, (int)SBUF_TAIL);
      /* the worst case as the firmware would write it: full, then all of them */
      const int singles = TAB_SINGLES > HUMAN_SINGLES ? TAB_SINGLES : HUMAN_SINGLES;
      for (int i = 0; i + 1 < singles; i += 2) p = s2(big, p, 59);
      if (singles & 1) big[p++] = '\n';
      bool canary = true;
      for (size_t i = SBUF_SIZE; i < sizeof(big); i++) if (big[i] != 0x5A) canary = false;
      CHECK(p <= SBUF_SIZE && canary, "a report full at its first field still ends inside the buffer (%d of %d)",
            p, (int)SBUF_SIZE);
      CHECK(SBUF_SIZE - SBUF_TAIL >= 700, "room for the longest report: %d characters before the margin",
            (int)(SBUF_SIZE - SBUF_TAIL)); }

    /* su64() (build 79): a uint64_t in decimal, as the host's own printf
     * writes it. Up to build 79 it wrote hi * 10^10 + lo, so the RD report's
     * cumulative count jumped by 5 705 032 704 at every TIM2 overflow. */
    { static const uint64_t vals[] = {
          0ull, 9ull, 10ull, 4294967295ull, 4294967296ull, 4294967297ull,
          9999999999ull, 10000000000ull, 103438136541ull,
          (5ull << 32) + 12345ull, 18446744073709551615ull };
      int same = 0;
      for (uint64_t v : vals) {
          char got[64] = {0}, want[32];
          const int p = su64(got, 0, v);
          got[p] = '\0';
          snprintf(want, sizeof(want), "%llu", (unsigned long long)v);
          if (strcmp(got, want) == 0) same++;
          else printf("  su64(%s) wrote %s\n", want, got);
      }
      CHECK(same == (int)(sizeof(vals) / sizeof(vals[0])),
            "su64() writes every value as printf's %%llu does (%d of %d)",
            same, (int)(sizeof(vals) / sizeof(vals[0])));
      /* a count over a TIM2 overflow: the printed difference is 10^7 */
      char a[32] = {0}, b[32] = {0};
      a[su64(a, 0, 4294967296ull - 4000000ull)] = '\0';
      b[su64(b, 0, 4294967296ull + 6000000ull)] = '\0';
      CHECK(strtoull(b, nullptr, 10) - strtoull(a, nullptr, 10) == 10000000ull,
            "one second across the overflow reads as 10 000 000 counts (%s -> %s)", a, b);
      /* and it appends: the field lands after what was there */
      char c[32] = "x=";
      c[su64(c, 2, 42ull)] = '\0';
      CHECK(strcmp(c, "x=42") == 0, "su64() appends at pos (%s)", c); }

    printf("report: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
