/* kfdist_test.cpp - build 69's disturbance test (kf_dist_step()) and KF's
 * byte in the A13 record, as pulled out of gpsdo_algorithms.cpp.
 *
 * The mode goes on when the filter's phase passes the disturbed threshold or
 * the gate gives way, and off only after two minutes in a row under the calm
 * one; from a restart or a picDIV arm it waits until the phase has once been
 * calm. The record keeps KF in the byte every earlier build wrote as 0, which
 * must read back as the default. */
#include "common.h"

#include "kfdist.inc"

static const double A = 6.0, B = 20.0;          /* the author's board: 3 and 10 x 2 ns */

static int run(kf_dist_t *d, double ax, int seconds, bool gave_way = false)
{
    int on = 0;
    for (int i = 0; i < seconds; i++) on += kf_dist_step(d, ax, A, B, gave_way && i == 0) ? 1 : 0;
    return on;
}

int main()
{
    /* A restart: blocked, whatever the phase does, until it is once calm. */
    {
        kf_dist_t d = { false, true, 0u };
        CHECK(run(&d, 150.0, 300) == 0, "blocked: 150 ns for 300 s does not switch it on");
        CHECK(run(&d, 150.0, 1, true) == 0, "blocked: nor does the gate giving way");
        CHECK(run(&d, 5.9, 1) == 0 && !d.blocked, "one calm second clears the block, mode still off");
        CHECK(run(&d, 21.0, 1) == 1 && d.on, "then 21 ns switches it on at once");
    }
    /* Between the thresholds nothing changes, either way. */
    {
        kf_dist_t d = { false, false, 0u };
        CHECK(run(&d, 19.9, 600) == 0, "19.9 ns for 10 minutes: off stays off");
        CHECK(run(&d, 20.1, 1) == 1, "20.1 ns: on");
        CHECK(run(&d, 12.0, 600) == 600 && d.on, "12 ns for 10 minutes: on stays on");
    }
    /* Off after exactly KF_DIST_CALM_S calm seconds, and only in a row. */
    {
        kf_dist_t d = { false, false, 0u };
        run(&d, 40.0, 5);
        CHECK(run(&d, 3.0, KF_DIST_CALM_S - 1) == (int)KF_DIST_CALM_S - 1 && d.on, "119 calm seconds: still on");
        CHECK(run(&d, 3.0, 1) == 0 && !d.on, "the 120th: off");
        run(&d, 40.0, 1);
        run(&d, 3.0, 100);
        run(&d, 8.0, 1);                          /* one second above the calm threshold */
        CHECK(run(&d, 3.0, 119) == 119 && d.on, "a second over 6 ns restarts the count");
        CHECK(run(&d, 3.0, 1) == 0, "...and 120 more calm ones end it");
        run(&d, 40.0, 1);
        run(&d, 3.0, 100);
        CHECK(run(&d, 3.0, 1, true) == 1, "the gate giving way while calm keeps it on");
        CHECK(run(&d, 3.0, 119) == 119 && d.on, "and restarts the count too");
    }
    /* The onset of a step: the readings are refused, the phase does not move,
     * and the gate gives way - that alone switches it on. */
    {
        kf_dist_t d = { false, false, 0u };
        CHECK(run(&d, 0.3, 13) == 0, "13 s of refused readings, |x0| 0.3 ns: off");
        CHECK(run(&d, 0.3, 1, true) == 1, "the gate gives way: on");
    }
    /* An arm: the caller sets blocked; the next step is off. */
    {
        kf_dist_t d = { false, false, 0u };
        run(&d, 50.0, 10);
        d.blocked = true; d.on = false; d.calm = 0;
        CHECK(run(&d, 300.0, 60) == 0, "after an arm a 300 ns landing does not switch it on");
        CHECK(run(&d, 4.0, 1) == 0 && !d.blocked, "settled: unblocked");
        CHECK(run(&d, 25.0, 1) == 1, "and a disturbance after that is one again");
    }
    /* KF in the record's spare byte. */
    {
        CHECK(kf_fast_from_byte(0) == 16u, "byte 0 (every record before build 69): the default 16 s");
        CHECK(kf_fast_to_byte(16) == 0u, "16 s is written as 0");
        CHECK(kf_fast_to_byte(0) == 1u && kf_fast_from_byte(1) == 0u, "off is 1, both ways");
        int bad = 0;
        for (int s = 10; s <= 250; s++)
            if (kf_fast_from_byte(kf_fast_to_byte((uint16_t)s)) != (uint16_t)s) bad++;
        CHECK(bad == 0, "10..250 s survive the round trip (%d did not)", bad);
        int odd = 0;
        for (int b = 2; b <= 9; b++)    if (kf_fast_from_byte((uint8_t)b) != 16u) odd++;
        for (int b = 251; b <= 255; b++) if (kf_fast_from_byte((uint8_t)b) != 16u) odd++;
        CHECK(odd == 0, "a byte no build writes (2..9, 251..255) reads as the default");
    }
    printf("kfdist: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
