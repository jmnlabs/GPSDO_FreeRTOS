/* harness.cpp - runs the firmware's ltic_fit(), ltic_bend_track() and
 * ltic_bend_follow() on input read from stdin.
 * Part of tools/lticsim (see README.md). The functions themselves are not
 * copied here: run.sh cuts them out of GPSDO_FreeRTOS/gpsdo_tasks.cpp into
 * fit.inc and passes LTIC_EDGE_N from gpsdo_config.h, so this tests the code
 * that ships. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifndef LTIC_EDGE_N
#error "run.sh passes LTIC_EDGE_N from gpsdo_config.h"
#endif
typedef struct {
    uint32_t seq; int16_t code[LTIC_EDGE_N]; uint16_t t[LTIC_EDGE_N]; uint8_t dur[LTIC_EDGE_N];
    uint64_t used; float level, slope, rms, bend, bend_ref, third_off, accepted; int16_t median, vref;
    uint8_t n, how, sync, fit, edge, why; int8_t third;
} ltic_burst_t;
#include "fit.inc"
int main(void)
{
    /* one burst per line: n, the bend gate (1 = taken at the edge), the
     * board's own bend the gate counts from (codes at the edge), n codes,
     * n starts (TIM2 ticks from the edge), n lengths (ticks).
     * Or the board's own bend, as ltic_read_fast() keeps it: "R ref" sets it
     * (and empties the ring of the last bends), "T bend level lo hi" feeds one
     * burst to ltic_bend_track() and prints the bend it then holds (codes;
     * lo..hi the band, in codes); "F bend level lo hi" feeds it to
     * ltic_bend_follow() instead and prints that and 1 if it moved at once. */
    int16_t x[LTIC_EDGE_N]; uint16_t t[LTIC_EDGE_N]; uint8_t d[LTIC_EDGE_N];
    float bref = 0.0f;
    ltic_bend_win_t win; memset(&win, 0, sizeof(win));
    for (;;) {
        char tok[16];
        if (scanf("%15s", tok) != 1) return 0;
        if (tok[0] == 'R') {
            if (scanf("%f", &bref) != 1) return 2;
            memset(&win, 0, sizeof(win));
            continue;
        }
        if (tok[0] == 'T' || tok[0] == 'F') {
            float bend, level, lo, hi;
            bool moved = false;
            if (scanf("%f %f %f %f", &bend, &level, &lo, &hi) != 4) return 2;
            if (tok[0] == 'T') bref = ltic_bend_track(bref, bend, level, lo, hi);
            else               bref = ltic_bend_follow(bref, bend, level, lo, hi, &win, &moved);
            printf("%.6f %d\n", bref, moved ? 1 : 0);
            continue;
        }
        int n = atoi(tok), gate; float ref;
        if (scanf("%d %f", &gate, &ref) != 2) return 2;
        if (n < 0 || n > LTIC_EDGE_N) return 2;
        for (int i = 0; i < n; i++) { int v; if (scanf("%d", &v) != 1) return 2; x[i] = (int16_t)v; }
        for (int i = 0; i < n; i++) { unsigned v; if (scanf("%u", &v) != 1) return 2; t[i] = (uint16_t)v; }
        for (int i = 0; i < n; i++) { unsigned v; if (scanf("%u", &v) != 1) return 2; d[i] = (uint8_t)v; }
        ltic_burst_t lb; memset(&lb, 0, sizeof(lb));
        bool ok = ltic_fit(x, t, d, n, gate != 0, ref, &lb);
        /* why, as a word: the numbers are the firmware's (gpsdo_state.h) */
        const char *why = lb.why == LTIC_WHY_NONE ? "-" : lb.why == LTIC_WHY_FEW ? "few"
                        : lb.why == LTIC_WHY_OFF ? "off" : lb.why == LTIC_WHY_BEND ? "bend" : "other";
        printf("%d %.6f %.6f %.4f %llu %.4f %s %d %.4f\n", ok ? 1 : 0, lb.level, lb.slope, lb.rms,
               (unsigned long long)lb.used, lb.bend, why, lb.third, lb.third_off);
    }
}
