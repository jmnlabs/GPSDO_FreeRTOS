/* ring_test.c - the flash ring's own core (gpsdo_flash_ring_core.c) on a
 * RAM-backed sector that behaves like NOR flash: erase sets every byte to
 * 0xFF, programming can only clear bits. Build 65.
 *
 * What it checks: that a wrap carries the newest record of every type across
 * the erase (up to build 64 a full ring kept only the slot being written, and
 * the settings and Kalman records were lost), that a reboot reads the same
 * records back, that a random mix of writes across many wraps always reads
 * back the newest of each type, that a slot spent by a failed program is
 * stepped over rather than retried for ever, that a boot goes on after the
 * last slot written rather than from a blank one left behind it, that a wrap
 * tries a failed erase, header or copy once more, and that CR's wipe erases
 * once and keeps the wear count.
 *
 *   tools/flashring/run.sh [other-tree]     builds in a temp dir; exit 1 on FAIL
 */
#include "gpsdo_flash_ring_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SECTOR (128u * 1024u)
static uint8_t  g_flash[SECTOR];
static int      g_fail_next = 0;      /* next program: 8 bytes go in, then it fails */
static int      g_fail_nth = 0;       /* the n-th program from now fails...         */
static int      g_fail_silent = 0;    /* ...short by its last word, reporting OK    */
static int      g_erase_fail = 0;     /* erases that fail, erasing nothing          */
static unsigned g_erases = 0;

/* build 65's wipe; on an older core this stays NULL and the check fails */
extern int fr_wipe(fr_state_t *st) __attribute__((weak));

static void hw_read(uint32_t off, uint8_t *dst, uint32_t n) { memcpy(dst, g_flash + off, n); }
static int  hw_program(uint32_t off, const uint8_t *src, uint32_t n)
{
    uint32_t i, m = n;
    int rc = 0;
    if (g_fail_next) { g_fail_next = 0; m = 8; rc = -1; }
    if (g_fail_nth && --g_fail_nth == 0) {
        if (g_fail_silent) m = n - 4; else { m = 8; rc = -1; }
    }
    for (i = 0; i < m; i++) g_flash[off + i] &= src[i];   /* bits only clear */
    return rc;
}
static int  hw_erase(void)
{
    if (g_erase_fail) { g_erase_fail--; return -1; }
    memset(g_flash, 0xFF, SECTOR); g_erases++; return 0;
}
static const fr_ops_t OPS = { hw_read, hw_program, hw_erase, SECTOR };

/* the newest payload written for each type, as the test remembers it */
typedef struct { int have; uint16_t len; uint8_t d[FR_PAYLOAD]; } model_t;
static model_t g_model[FR_TYPES];

static int g_bad = 0;
static void check(const char *name, int ok)
{
    printf("  %-58s %s\n", name, ok ? "ok" : "FAIL");
    if (!ok) g_bad = 1;
}

static int matches_model(fr_state_t *st)
{
    uint8_t buf[FR_PAYLOAD];
    for (uint8_t t = 0; t < FR_TYPES; t++) {
        uint16_t n = fr_read_newest(st, t, buf, sizeof(buf));
        if (!g_model[t].have) { if (n != 0) return 0; continue; }
        if (n != g_model[t].len || memcmp(buf, g_model[t].d, n) != 0) return 0;
    }
    return 1;
}

static int put(fr_state_t *st, uint8_t type, uint16_t len, unsigned seed)
{
    uint8_t d[FR_PAYLOAD];
    for (uint16_t i = 0; i < len; i++) d[i] = (uint8_t)(seed * 131u + i * 7u + type);
    int rc = fr_write(st, type, d, len);
    if (rc == 0) { g_model[type].have = 1; g_model[type].len = len; memcpy(g_model[type].d, d, len); }
    return rc;
}

static void fresh(fr_state_t *st)
{
    memset(g_flash, 0xFF, SECTOR); g_erases = 0;
    memset(g_model, 0, sizeof(g_model));
    fr_begin(st, &OPS);                 /* blank: formats a fresh header */
}

int main(void)
{
    fr_state_t st;
    printf("flash ring core: %u slots of %u bytes, %u record types carried\n",
           (unsigned)((SECTOR - FR_HDR_SIZE) / FR_SLOT_SIZE), (unsigned)FR_SLOT_SIZE, (unsigned)FR_TYPES);

    /* 1. Settings and a Kalman record once, then the live store for ever. */
    fresh(&st);
    put(&st, 1, 324, 1);                /* REC_SETTINGS */
    put(&st, 2, 14, 2);                 /* REC_A13 */
    int ok = 1;
    uint16_t ec0 = (uint16_t)fr_erase_count(&st);
    for (unsigned i = 0; i < 1000; i++) {
        if (put(&st, 0, 28, 100 + i) != 0) ok = 0;   /* REC_LIVE */
        if (!matches_model(&st)) ok = 0;
    }
    unsigned wraps = (unsigned)((uint16_t)fr_erase_count(&st) - ec0);
    check("1000 live writes keep the one settings and Kalman record", ok);
    check("...across three wraps or more", wraps >= 3);
    fr_state_t st2;
    fr_begin(&st2, &OPS);
    check("...and a reboot reads all three back", matches_model(&st2));

    /* 2. A wrap that a settings write causes keeps the newest live record. */
    fresh(&st);
    ok = 1;
    for (unsigned i = 0; i < 300; i++) if (put(&st, 0, 28, 7 + i) != 0) ok = 0;
    for (unsigned i = 0; i < 300; i++) { if (put(&st, 1, 324, 900 + i) != 0) ok = 0; }
    check("a wrap made by ES keeps the newest live record", ok && matches_model(&st));

    /* 3. After a wrap: one slot per type carried, plus the new one. */
    fresh(&st);
    put(&st, 1, 324, 3); put(&st, 2, 14, 4);
    while (st.next_idx < st.slot_count) put(&st, 0, 28, 5 + st.next_idx);
    uint16_t ec = (uint16_t)fr_erase_count(&st);
    put(&st, 0, 28, 77);
    check("a wrap leaves the three carried records and the new one",
          (uint16_t)fr_erase_count(&st) == (uint16_t)(ec + 1u) && st.used == 4u &&
          matches_model(&st));

    /* 4. A random mix over many wraps, rebooting now and then. */
    fresh(&st);
    srand(12345);
    ok = 1;
    ec0 = (uint16_t)fr_erase_count(&st);
    for (unsigned i = 0; i < 8000; i++) {
        uint8_t  t = (uint8_t)(rand() % FR_TYPES);
        uint16_t len = (uint16_t)(1 + rand() % FR_PAYLOAD);
        if (put(&st, t, len, (unsigned)rand()) != 0) ok = 0;
        if (!matches_model(&st)) ok = 0;
        if (i % 777u == 776u) { fr_begin(&st, &OPS); if (!matches_model(&st)) ok = 0; }
    }
    wraps = (unsigned)((uint16_t)fr_erase_count(&st) - ec0);
    check("8000 random writes, any type and length, reboots between", ok);
    check("...across thirty wraps or more", wraps >= 30);

    /* 5. A program that fails half-way spends its slot; the next write goes on. */
    fresh(&st);
    put(&st, 1, 324, 11);
    put(&st, 0, 28, 12);
    uint16_t at = st.next_idx;
    g_fail_next = 1;
    int rc1 = put(&st, 0, 28, 13);              /* fails: the model keeps 12 */
    int rc2 = put(&st, 0, 28, 14);
    check("a failed program is reported", rc1 != 0);
    check("...the slot it spoiled is stepped over", rc2 == 0 && st.next_idx == at + 2u);
    check("...and the next write reads back, also after a reboot",
          matches_model(&st) && (fr_begin(&st2, &OPS), matches_model(&st2)));

    /* 6. A failed program at the last slot leads into an ordinary wrap. */
    fresh(&st);
    put(&st, 1, 324, 21); put(&st, 2, 14, 22);
    while (st.next_idx + 1u < st.slot_count) put(&st, 0, 28, 30 + st.next_idx);
    g_fail_next = 1;
    rc1 = put(&st, 0, 28, 99);
    rc2 = put(&st, 0, 28, 100);
    check("a spoiled last slot: the next write wraps, keeps all",
          rc1 != 0 && rc2 == 0 && matches_model(&st) && st.used == 4u);

    /* 7. A blank slot behind the newest record - what two writers in one slot
     * left, each stepping on past it - is not where the next boot writes:
     * from there each write would land on a record written after it. */
    fresh(&st);
    put(&st, 1, 324, 41);
    put(&st, 0, 28, 42);
    st.next_idx++;                              /* the hole */
    put(&st, 1, 324, 43);
    put(&st, 2, 14, 44);
    put(&st, 0, 28, 45);
    fr_begin(&st2, &OPS);                       /* reboot */
    ok = (st2.next_idx == st.next_idx);
    for (unsigned i = 0; i < 3; i++) if (put(&st2, 0, 28, 46 + i) != 0) ok = 0;
    check("a blank slot behind the newest: boot writes after it",
          ok && matches_model(&st2) && (fr_begin(&st, &OPS), matches_model(&st)));

    /* 8. At a wrap the erase fails once: tried again, nothing lost. */
    fresh(&st);
    put(&st, 1, 324, 51); put(&st, 2, 14, 52);
    while (st.next_idx < st.slot_count) put(&st, 0, 28, 53 + st.next_idx);
    ec = (uint16_t)fr_erase_count(&st);
    g_erase_fail = 1;
    rc1 = put(&st, 0, 28, 60);
    check("a wrap whose erase fails once: tried again, all kept",
          rc1 == 0 && (uint16_t)fr_erase_count(&st) == (uint16_t)(ec + 1u) && matches_model(&st) &&
          (fr_begin(&st2, &OPS), matches_model(&st2)));
    g_erase_fail = 0;

    /* 9. At a wrap the new header fails - with an error, or short without
     * one: the header is read back, and the erase done again. */
    for (int silent = 0; silent < 2; silent++) {
        fresh(&st);
        put(&st, 1, 324, 61); put(&st, 2, 14, 62);
        while (st.next_idx < st.slot_count) put(&st, 0, 28, 63 + st.next_idx);
        g_fail_nth = 1; g_fail_silent = silent;           /* the header */
        rc1 = put(&st, 0, 28, 70 + silent);
        check(silent ? "...a header short without an error: read back, redone"
                     : "a wrap whose header fails: erased again, all kept",
              rc1 == 0 && matches_model(&st) && (fr_begin(&st2, &OPS), matches_model(&st2)));
        g_fail_nth = 0; g_fail_silent = 0;
    }

    /* 10. At a wrap a carried copy fails: tried again, on the next slot. The
     * settings copy - the live one would be replaced by the new slot anyway. */
    fresh(&st);
    put(&st, 1, 324, 81); put(&st, 2, 14, 82);
    while (st.next_idx < st.slot_count) put(&st, 0, 28, 83 + st.next_idx);
    g_fail_nth = 3;                       /* header, live copy, settings copy */
    rc1 = put(&st, 0, 28, 90);
    check("a wrap whose settings copy fails once: tried again",
          rc1 == 0 && matches_model(&st) && (fr_begin(&st2, &OPS), matches_model(&st2)));
    g_fail_nth = 0;

    /* 11. CR's wipe: one erase, the wear count carried on, the ring empty and
     * taking writes, also after a reboot. */
    fresh(&st);
    put(&st, 1, 324, 91); put(&st, 0, 28, 92);
    ec = (uint16_t)fr_erase_count(&st);
    {
        unsigned e0 = g_erases;
        rc1 = fr_wipe ? fr_wipe(&st) : -2;
        memset(g_model, 0, sizeof(g_model));
        ok = rc1 == 0 && g_erases == e0 + 1u && (uint16_t)fr_erase_count(&st) == (uint16_t)(ec + 1u) &&
             matches_model(&st) && put(&st, 1, 324, 93) == 0;
        fr_begin(&st2, &OPS);
        ok = ok && matches_model(&st2) && (uint16_t)fr_erase_count(&st2) == (uint16_t)(ec + 1u);
    }
    check("CR's wipe: one erase, the count kept, the ring empty", ok);

    printf(g_bad ? "flashring: FAILED\n" : "flashring: all checks passed\n");
    return g_bad;
}
