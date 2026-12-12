/* lcmaths_test.cpp - build 79's LC maths: the sweep rate from the counter over
 * the transit, and the ramp fit with the receiver's sawtooth taken out.
 *
 * Runs the block between the LC MATHS markers of gpsdo_control.cpp, as
 * extract.py lifts it out, against
 *
 *   - counter traces made the way TIM2 makes them: the cumulative count at
 *     each pulse is a whole number of 10 MHz cycles, the edge sits where the
 *     receiver put it (its sawtooth, +-10 ns), and the sweep moves the phase
 *     a few ns a second - the rate the trace must recover, against the avg100
 *     figure LC used up to build 78 (0.01 Hz steps: 1 ns/s);
 *   - the same traces broken the ways a board breaks them: a second missed, a
 *     gap, a counter that jumps, a reading that is not at a validated pulse,
 *     a rate that changes half way, a transit too short for the line;
 *   - an RC ramp read the way the board reads it: V = Vsat(1 - e^(-phi/tau)),
 *     phi the swept interval plus the receiver's sawtooth, plus the ADC's own
 *     noise - fitted as read, and with the sawtooth taken out of the time
 *     axis, for the scatter and for ns/V against the ramp's true slope at
 *     the anchor; and the same with the interval shrinking (a falling
 *     transit), where the rate's sign decides whether the correction takes
 *     the sawtooth out or doubles it;
 *   - and, for the fit as read, build 78's own code, carried below as it
 *     stood, which the new function must reproduce bit for bit;
 *   - the bound on the anchor's slope, lc_slope_limit(), against ramps whose
 *     true slopes are known: Dan Wiering's slower ramp, whose transit ends
 *     half a volt above the anchor (its slope is above the transit's average,
 *     and build 78 threw it away), and a transit that runs well past the
 *     anchor, where the bound must be build 78's own. */
#include "common.h"
#include <cmath>
#include <cfloat>
#include <cstdlib>

#define BASE_FREQ          10000000UL
#define LTIC_CAL_SECS      300u
#define LTIC_ANCHOR_WIN_V  0.20f
using std::isfinite;                 /* the firmware gets it from math.h */
#include "lcmaths.inc"

/* ---- a deterministic noise source, so a run is a run ---- */
static uint64_t g_rng = 88172645463325252ull;
static double urand() { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17;
                        return (double)(g_rng >> 11) / 9007199254740992.0; }
static double grand() { double a = urand(), b = urand(); if (a < 1e-12) a = 1e-12;
                        return sqrt(-2.0 * log(a)) * cos(6.283185307179586 * b); }

/* The receiver's sawtooth: an M8T's 48 MHz clock, a period of 20.83 ns, the
 * edge stepping by `step` ns a second through it. */
struct Saw {
    double ph, step;
    double next() { ph += step; const double P = 1e9 / 48e6;
                    while (ph >= P / 2) ph -= P; while (ph < -P / 2) ph += P; return ph; }
};

/* ---- the counter, pulse by pulse ----------------------------------------
 * The true interval between edges is 10^7 cycles of the oscillator, which
 * runs at rate_ns_s ns/s off 10 MHz, plus the change in the receiver's error.
 * The count at each edge is the whole cycles to that edge. */
struct Counter {
    double cyc;                     /* cycles since an arbitrary start       */
    double rate;                    /* ns/s                                  */
    double q;                       /* the receiver's error now, ns          */
    Saw saw;
    uint64_t base;
    uint64_t count() const { return base + (uint64_t)floor(cyc); }
    void second() {
        const double q1 = saw.next();
        cyc += (double)BASE_FREQ * (1.0 + rate * 1e-9) + (q1 - q) * 1e-2;  /* 10 ns = 0.1 cycle */
        q = q1;
    }
};

static Counter counter(double rate) {
    Counter c;
    c.cyc = urand(); c.rate = rate; c.q = 0.0; c.saw = {urand() * 20.0 - 10.0, 4.8};
    c.base = 123456789012ull;
    return c;
}

/* Runs a transit of `secs` seconds through the trace as do_ltic_calibrate()
 * does - start, one point a second, the last pulse again at the end - with
 * whatever the case breaks on the way. Returns the rate LC would use and the
 * reasons. */
struct Run { double rate; const char *why_ends, *why_line; bool line; double ends; };
static Run transit(double rate, unsigned secs, double rate2 = NAN,
                   bool (*skip)(unsigned) = nullptr, long jump_at = -1, long jump = 0,
                   long incoherent_at = -1, long dup_at = -1)
{
    static LcRateTrace tr;
    Counter c = counter(rate);
    uint32_t pps = 4000;
    tr.start(c.count(), pps, true);
    for (unsigned t = 1; t <= secs; t++) {
        if (!std::isnan(rate2) && t == secs / 2) c.rate = rate2;
        c.second(); pps++;
        if ((long)t == jump_at) c.base += (uint64_t)jump;
        if (skip && skip(t)) { tr.missed++; continue; }
        tr.add(c.count(), pps, (long)t != incoherent_at);
        if ((long)t == dup_at) tr.add(c.count(), pps, true);
    }
    tr.add(c.count(), pps, true);              /* the last pulse, read again */
    Run r = {}; r.ends = 0.0; r.rate = NAN;
    r.why_ends = lc_validate_endpoint(tr, c.count(), pps, secs, r.ends);
    double line = 0.0;
    r.why_line = r.why_ends ? r.why_ends : lc_select_rate(tr, pps - tr.pps0, r.ends, line);
    if (!r.why_ends) { r.rate = r.why_line ? r.ends : line; r.line = (r.why_line == nullptr); }
    return r;
}

/* avg100 as LC read it up to build 78: the mean of a hundred whole-hertz
 * counts, so 0.01 Hz steps - in ns/s, 1 ns/s. */
static double avg100_rate(double rate)
{
    Counter c = counter(rate);
    uint64_t c0 = c.count();
    for (int i = 0; i < 100; i++) c.second();
    const double hz = (double)(c.count() - c0) / 100.0 - (double)BASE_FREQ;
    return hz / (double)BASE_FREQ * 1e9;
}

/* ---- build 78's fit, as it stood in do_ltic_calibrate() -------------------
 * The reference the new lc_fit_ramp() must reproduce with use and q NULL. */
static void fit_b78(const float *s_v, const uint16_t *s_t, uint16_t cnt, float vlow,
                    float vhigh, double span, double phase_rate,
                    double *nsv_out, double *zero_out, int *anchor_n_out, double *vsat_out)
{
    double nsv = 0.0, zero_off = (double)vlow + 0.5 * span;
    int anchor_n = 0;
    double best_res = 1e300, best_vsat = 0.0;
    for (double vs = (double)vhigh + 0.01; vs <= 3.30; vs += 0.01) {
        double sx = 0, sy = 0, sxx = 0, sxy = 0; int m = 0; bool ok = true;
        for (uint16_t i = 0; i < cnt; i++) {
            double v = (double)s_v[i];
            if (v >= vs) { ok = false; break; }
            double y = -log(1.0 - v / vs), x = (double)s_t[i];
            sx += x; sy += y; sxx += x * x; sxy += x * y; m++;
        }
        if (!ok || m < 5) continue;
        double den = (double)m * sxx - sx * sx;
        if (fabs(den) < 1e-9) continue;
        double B = ((double)m * sxy - sx * sy) / den;
        double A = (sy - B * sx) / (double)m;
        double res = 0.0;
        for (uint16_t i = 0; i < cnt; i++) {
            double v = (double)s_v[i];
            if (v >= vs) continue;
            double y = -log(1.0 - v / vs), x = (double)s_t[i];
            double e = y - (A + B * x); res += e * e;
        }
        if (res < best_res) { best_res = res; best_vsat = vs; }
    }
    double anchor_v = (double)vlow + 0.5 * span;
    if (best_vsat > 0.0) {
        double a = 0.63212 * best_vsat;
        if (a >= (double)vlow + 0.05 && a <= (double)vhigh - 0.05) anchor_v = a;
    }
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (uint16_t i = 0; i < cnt; i++) {
        if (fabs((double)s_v[i] - anchor_v) <= LTIC_ANCHOR_WIN_V) {
            double tt = (double)s_t[i], vv = (double)s_v[i];
            sx += tt; sy += vv; sxx += tt * tt; sxy += tt * vv; anchor_n++;
        }
    }
    double denom = (double)anchor_n * sxx - sx * sx;
    if (anchor_n >= 5 && fabs(denom) > 1e-9) {
        double dvdt = ((double)anchor_n * sxy - sx * sy) / denom;
        if (fabs(dvdt) > 1e-6) { nsv = fabs(phase_rate) / fabs(dvdt); zero_off = anchor_v; }
    }
    *nsv_out = nsv; *zero_out = zero_off; *anchor_n_out = anchor_n; *vsat_out = best_vsat;
}

/* ---- a ramp, read the way the board reads it ------------------------------
 * The interval grows by `rate` ns a second from phi0 (the arm's landing), the
 * receiver adds its sawtooth to it, the RC turns it into volts, the ADC adds
 * its own noise and quantises to 0.8 mV. LC's dedup (2 mV) and its rail test
 * as in do_ltic_calibrate(). */
struct Ramp {
    float v[300]; uint16_t t[300]; float q[300]; bool ok[300];
    uint16_t cnt; float vlow, vhigh; double span; bool falling;
};
static const double TAU = 1100.0, VSAT = 2.98;   /* ns, V: the author's V3-like board */
static void make_ramp(Ramp &r, double rate, double adc_mv, double saw_step, bool fall = false,
                      double tau = TAU, double vsat = VSAT, double phi0 = 150.0)
{
    Saw saw = {urand() * 20.0 - 10.0, saw_step};
    /* where the transit is first seen; a falling one (the interval shrinking,
     * as with the other LPOL) starts high on the ramp and runs down it */
    double phi = fall ? phi0 + fabs(rate) * (double)LTIC_CAL_SECS : phi0;
    r.cnt = 0; r.vlow = 3.3f; r.vhigh = 0.0f;
    float v_prev = -1.0f; int consec = 0;
    for (uint16_t t = 1; t <= LTIC_CAL_SECS; t++) {
        phi += fall ? -fabs(rate) : fabs(rate);
        const double q = saw.next();
        double v = vsat * (1.0 - exp(-(phi + q) / tau)) + adc_mv * 1e-3 * grand();
        v = floor(v / 0.000806 + 0.5) * 0.000806;
        const float vf = (float)v;
        if (vf >= 3.28f || vf <= 0.02f) { if (r.cnt >= 10 && ++consec >= 8) break; v_prev = vf; continue; }
        consec = 0;
        if (v_prev >= 0.0f && fabsf(vf - v_prev) <= 0.002f) continue;
        if (r.cnt < 300) { r.v[r.cnt] = vf; r.t[r.cnt] = t; r.q[r.cnt] = (float)q; r.ok[r.cnt] = true; r.cnt++; }
        if (vf < r.vlow) r.vlow = vf;
        if (vf > r.vhigh) r.vhigh = vf;
        v_prev = vf;
    }
    r.span = (double)(r.vhigh - r.vlow);
    r.falling = fall;
}

int main()
{
    printf("lcmaths_test: build 79's LC maths (counter trace, ramp fit with the sawtooth)\n");

    /* ==== 1. the rate from a clean trace ==================================== */
    {
        double worst_line = 0.0, worst_ends = 0.0, worst_avg = 0.0;
        int lines = 0;
        for (int k = 0; k < 40; k++) {
            const double rate = -4.0 - 5.0 * urand();          /* LC's band: -9..-4 ns/s */
            Run r = transit(rate, 250);
            CHECK(r.why_ends == nullptr, "clean trace: ends refused (%s)", r.why_ends ? r.why_ends : "");
            if (!r.why_ends) {
                if (r.line) { lines++; worst_line = fmax(worst_line, fabs(r.rate - rate)); }
                worst_ends = fmax(worst_ends, fabs(r.ends - rate));
            }
            worst_avg = fmax(worst_avg, fabs(avg100_rate(rate) - rate));
        }
        printf("  clean, 250 s: the line used in %d of 40; worst error line %.3f ns/s, "
               "ends %.3f, avg100 (build 78) %.3f\n", lines, worst_line, worst_ends, worst_avg);
        CHECK(lines >= 38, "the line should stand on a clean trace (%d of 40)", lines);
        CHECK(worst_line < 0.12, "the line's rate is %.3f ns/s off", worst_line);
        CHECK(worst_ends <= 1e9 / BASE_FREQ / 250.0 * 1.6, "the ends are %.3f ns/s off", worst_ends);
        CHECK(worst_line < worst_avg / 5.0, "the line (%.3f) should beat avg100 (%.3f) by far", worst_line, worst_avg);
    }

    /* ==== 2. a trace broken the ways a board breaks it ====================== */
    {
        /* one second in fifty missed (a busy mutex): still covered */
        Run r = transit(-6.0, 250, NAN, [](unsigned t) { return t % 50u == 25u; });
        CHECK(r.why_ends == nullptr && r.line, "a missed second in fifty must not spoil the line (%s)",
              r.why_line ? r.why_line : "");
        /* one in ten missed: below 95 % coverage - the 100 s figure stays */
        r = transit(-6.0, 250, NAN, [](unsigned t) { return t % 10u == 5u; });
        CHECK(r.why_ends != nullptr, "a trace missing a tenth of its seconds must be refused");
        /* a gap of five seconds */
        r = transit(-6.0, 250, NAN, [](unsigned t) { return t >= 100u && t < 105u; });
        CHECK(r.why_ends != nullptr && strstr(r.why_ends, "gap"), "a 5 s gap must be refused (%s)",
              r.why_ends ? r.why_ends : "accepted");
        /* the counter jumps by a thousand counts */
        r = transit(-6.0, 250, NAN, nullptr, 120, 1000);
        CHECK(r.why_ends != nullptr && strstr(r.why_ends, "jumped"), "a counter jump must be refused (%s)",
              r.why_ends ? r.why_ends : "accepted");
        /* ...or by two counts only: a pair of cycles that was never swept,
         * which the fork's ten-a-second limit let through */
        r = transit(-6.0, 250, NAN, nullptr, 120, 2);
        CHECK(r.why_ends != nullptr, "a 2-count jump must be refused (rate %.3f)", r.rate);
        r = transit(-6.0, 250, NAN, nullptr, 120, (long)-2);
        CHECK(r.why_ends != nullptr, "a -2-count jump must be refused (rate %.3f)", r.rate);
        /* a fast sweep, as an unverified fallback rate can be, is still traced */
        r = transit(-25.0, 250);
        CHECK(r.why_ends == nullptr && fabs(r.rate + 25.0) < 0.2, "a -25 ns/s sweep must trace (%s, %.3f)",
              r.why_ends ? r.why_ends : "ok", r.rate);
        /* ...and two missed seconds in a row - points three seconds apart,
         * the most the trace calls no gap - at the fast edge of LC's band */
        r = transit(-9.0, 250, NAN, [](unsigned t) { return t >= 100u && t < 102u; });
        CHECK(r.why_ends == nullptr, "a two-second hole is no gap (%s)", r.why_ends ? r.why_ends : "");
        /* a reading not at a validated pulse */
        r = transit(-6.0, 250, NAN, nullptr, -1, 0, 77);
        CHECK(r.why_ends != nullptr && strstr(r.why_ends, "validated"), "an incoherent reading must be refused (%s)",
              r.why_ends ? r.why_ends : "accepted");
        /* the same pulse read twice: a duplicate, not an error */
        r = transit(-6.0, 250, NAN, nullptr, -1, 0, -1, 60);
        CHECK(r.why_ends == nullptr && r.line, "a pulse read twice is a duplicate (%s)", r.why_line ? r.why_line : "");
        /* the rate changes half way: the line is refused, the ends stand */
        r = transit(-6.0, 250, -7.5);
        CHECK(r.why_ends == nullptr && !r.line && r.why_line && strstr(r.why_line, "changed"),
              "a rate that changes must leave the ends (%s)", r.why_line ? r.why_line : "line used");
        /* too short for the line: the ends */
        r = transit(-6.0, 150);
        CHECK(r.why_ends == nullptr && !r.line, "a 150 s transit uses the ends");
        CHECK(fabs(r.rate + 6.0) < 1e9 / BASE_FREQ / 150.0 * 1.6, "...to a count: %.3f", r.rate);
        /* too short even for the ends */
        r = transit(-6.0, 50);
        CHECK(r.why_ends != nullptr, "a 50 s transit gives no counter rate");
        /* a trace that never started */
        static LcRateTrace tr; tr.start(0, 0, false);
        double e = 0.0;
        CHECK(lc_validate_endpoint(tr, 5, 5, 100, e) != nullptr, "an unstarted trace gives nothing");
    }

    /* ==== 3. the fit as read is build 78's, bit for bit ===================== */
    {
        int same = 0, runs = 0;
        for (int k = 0; k < 30; k++) {
            static Ramp r;
            const double rate = -4.0 - 5.0 * urand();
            make_ramp(r, rate, 0.8 + 2.0 * urand(), 3.0 + 4.0 * urand());
            double nsv0, zero0, vsat0; int an0;
            fit_b78(r.v, r.t, r.cnt, r.vlow, r.vhigh, r.span, rate, &nsv0, &zero0, &an0, &vsat0);
            const lc_ramp_fit_t f = lc_fit_ramp(r.v, r.t, r.cnt, NULL, NULL, 0.0, r.vlow, r.vhigh, r.span);
            const double nsv1  = (f.dvdt != 0.0) ? fabs(rate) / fabs(f.dvdt) : 0.0;
            const double zero1 = (f.dvdt != 0.0) ? f.anchor_v : (double)r.vlow + 0.5 * r.span;
            runs++;
            if (nsv0 == nsv1 && zero0 == zero1 && an0 == f.anchor_n && vsat0 == f.vsat) same++;
        }
        printf("  the fit as read, against build 78's code: identical in %d of %d ramps\n", same, runs);
        CHECK(same == runs, "lc_fit_ramp() with use and q NULL must be build 78's fit (%d of %d)", same, runs);
    }

    /* ==== 4. the sawtooth taken out =========================================
     * The truth: the ramp's slope at the anchor, dphi/dV = tau / (Vsat - V). */
    {
        double sum_raw = 0.0, sum_cor = 0.0, err_raw = 0.0, err_cor = 0.0;
        int better = 0, runs = 0, chosen = 0;
        for (int k = 0; k < 60; k++) {
            static Ramp r;
            const double rate = -4.0 - 5.0 * urand();
            make_ramp(r, rate, 1.0, 2.0 + 6.0 * urand());
            const double rs = r.falling ? -fabs(rate) : fabs(rate);
            const lc_ramp_fit_t raw = lc_fit_ramp(r.v, r.t, r.cnt, r.ok, NULL, 0.0, r.vlow, r.vhigh, r.span);
            const lc_ramp_fit_t cor = lc_fit_ramp(r.v, r.t, r.cnt, r.ok, r.q, rs, r.vlow, r.vhigh, r.span);
            if (raw.dvdt == 0.0 || cor.dvdt == 0.0) continue;
            runs++;
            sum_raw += raw.rms_mv; sum_cor += cor.rms_mv;
            if (cor.rms_mv < raw.rms_mv) better++;
            if (cor.rms_mv <= raw.rms_mv) chosen++;
            const double truth_raw = TAU / (VSAT - raw.anchor_v), truth_cor = TAU / (VSAT - cor.anchor_v);
            err_raw += fabs(fabs(rate) / fabs(raw.dvdt) / truth_raw - 1.0);
            err_cor += fabs(fabs(rate) / fabs(cor.dvdt) / truth_cor - 1.0);
        }
        printf("  sawtooth: scatter %.2f -> %.2f mV on average, less in %d of %d ramps; "
               "ns/V off the true slope %.1f %% -> %.1f %% on average\n",
               sum_raw / runs, sum_cor / runs, better, runs, 100.0 * err_raw / runs, 100.0 * err_cor / runs);
        CHECK(runs >= 50, "the fits should have a slope in nearly every ramp (%d)", runs);
        CHECK(better >= runs * 9 / 10, "taking the sawtooth out should cut the scatter (%d of %d)", better, runs);
        CHECK(err_cor < err_raw, "...and bring ns/V closer to the ramp's own (%.3f vs %.3f)", err_cor / runs, err_raw / runs);
    }

    /* ==== 4b. a falling transit ===============================================
     * The same detector, the interval shrinking: the sample still belongs at
     * t + q/rate, and rate is now negative - do_ltic_calibrate() signs it by
     * the way the ramp runs. With the sign the other way the correction
     * doubles the sawtooth instead of taking it out. */
    {
        double sum_raw = 0.0, sum_cor = 0.0, sum_wrong = 0.0;
        int runs = 0, falling_slope = 0;
        for (int k = 0; k < 20; k++) {
            static Ramp r;
            const double rate = -4.0 - 5.0 * urand();
            make_ramp(r, rate, 1.0, 2.0 + 6.0 * urand(), true);
            const double rs = r.falling ? -fabs(rate) : fabs(rate);
            const lc_ramp_fit_t raw   = lc_fit_ramp(r.v, r.t, r.cnt, r.ok, NULL, 0.0, r.vlow, r.vhigh, r.span);
            const lc_ramp_fit_t cor   = lc_fit_ramp(r.v, r.t, r.cnt, r.ok, r.q, rs, r.vlow, r.vhigh, r.span);
            const lc_ramp_fit_t wrong = lc_fit_ramp(r.v, r.t, r.cnt, r.ok, r.q, -rs, r.vlow, r.vhigh, r.span);
            if (raw.rms_mv < 0.0 || cor.rms_mv < 0.0 || wrong.rms_mv < 0.0) continue;
            runs++;
            sum_raw += raw.rms_mv; sum_cor += cor.rms_mv; sum_wrong += wrong.rms_mv;
            if (cor.dvdt < 0.0) falling_slope++;
        }
        printf("  falling transit: scatter %.2f mV as read, %.2f with the sawtooth out, "
               "%.2f with the rate's sign the wrong way (%d ramps)\n",
               sum_raw / runs, sum_cor / runs, sum_wrong / runs, runs);
        CHECK(runs >= 18, "falling ramps should fit (%d of 20)", runs);
        CHECK(falling_slope == runs, "a falling ramp fits with a falling slope (%d of %d)", falling_slope, runs);
        CHECK(sum_cor < 0.5 * sum_raw, "the sawtooth out of a falling ramp should cut its scatter (%.2f vs %.2f)",
              sum_cor / runs, sum_raw / runs);
        CHECK(sum_wrong > sum_raw, "...and the opposite sign should add to it (%.2f vs %.2f)",
              sum_wrong / runs, sum_raw / runs);
    }

    /* ==== 5. pairs left out are left out ==================================== */
    {
        static Ramp r;
        make_ramp(r, -6.0, 1.0, 4.8);
        int n = 0;
        for (uint16_t i = 0; i < r.cnt; i++) { r.ok[i] = (i % 3u) != 0u; if (r.ok[i]) n++; }
        const lc_ramp_fit_t f = lc_fit_ramp(r.v, r.t, r.cnt, r.ok, r.q, 6.0, r.vlow, r.vhigh, r.span);
        CHECK(f.used == n, "the fit takes exactly the paired samples (%d of %d)", f.used, n);
        const lc_ramp_fit_t g = lc_fit_ramp(r.v, r.t, r.cnt, NULL, NULL, 0.0, r.vlow, r.vhigh, r.span);
        CHECK(g.used == r.cnt, "...and all of them with use NULL (%d of %u)", g.used, (unsigned)r.cnt);
    }

    /* ==== 6. the anchor slope's bound ====================================== */
    {
        /* Dan Wiering's V3, its hold capacitor moved onto PA1, as his LC log
         * gives it sample by sample: Vsat 3.04 V, tau 1.47 us at 6 ns/s, the
         * transit from 0.98 V (569 ns up the ramp) through LC's 300 s to about
         * 2.43 V. The average is LC's own - over the band from the 10 % to the
         * 90 % point - taken here from the ramp itself, and the truth is the
         * ramp's slope at the fitted anchor. */
        const double TAU_D = 1467.0, VSAT_D = 3.04, PHI0_D = 569.5;
        static Ramp r;
        int runs = 0, above = 0, kept = 0, caught = 0;
        double worst = 0.0, rsum = 0.0;
        for (int k = 0; k < 24; k++) {
            const bool fall = (k % 4) == 3;            /* a quarter of them falling */
            make_ramp(r, -6.0, 1.0, 4.8, fall, TAU_D, VSAT_D, PHI0_D);
            const lc_ramp_fit_t f = lc_fit_ramp(r.v, r.t, r.cnt, NULL, NULL, 0.0,
                                                r.vlow, r.vhigh, r.span);
            if (f.dvdt == 0.0 || f.vsat <= 0.0) continue;
            runs++;
            const double nsv = 6.0 / fabs(f.dvdt);
            const double a = (double)r.vlow + 0.1 * r.span, b = (double)r.vlow + 0.9 * r.span;
            const double avg = TAU_D / (b - a) * log((VSAT_D - a) / (VSAT_D - b));
            const double truth = TAU_D / (VSAT_D - f.anchor_v);
            double ratio = 0.0;
            const double lim = lc_slope_limit(avg, f.vsat, f.anchor_v, (double)r.vlow, r.span, &ratio);
            if (nsv > avg) above++;
            if (nsv <= lim) kept++;
            if (1.5 * truth > lim) caught++;            /* build 45's fault: 1.5x the slope */
            if (fabs(nsv / truth - 1.0) > worst) worst = fabs(nsv / truth - 1.0);
            rsum += ratio;
        }
        printf("  anchor slope, Dan's ramp: above the average in %d of %d, kept by the bound in %d; "
               "fitted to %.1f %% of the ramp's; r %.3f\n", above, runs, kept, 100.0 * worst,
               runs ? rsum / runs : 0.0);
        CHECK(runs >= 22, "Dan's ramps should fit (%d of 24)", runs);
        CHECK(above == runs, "on that transit the anchor's slope is above the average (%d of %d)", above, runs);
        CHECK(kept == runs, "...and the bound keeps it, where build 78 refused it (%d of %d)", kept, runs);
        CHECK(caught == runs, "a slope half as large again as the ramp's is still refused (%d of %d)", caught, runs);
        /* A straight line through +-0.2 V of the curve reads ns/V 1.1 % high by
         * itself, and the receiver's sawtooth, fitted as read here, adds up to
         * two points more on one ramp: 3.0 % at worst in these 24. */
        CHECK(worst < 0.04, "the fitted slope is the ramp's own to 4 %% (%.3f)", worst);
        CHECK(runs && fabs(rsum / runs - 1.115) < 0.03, "r should be about 1.12 (%.3f)", runs ? rsum / runs : 0.0);

        /* A transit well past the anchor - the reference board's geometry,
         * Vsat 3.29 V, 0.80..3.22 V in 300 s: r is 0.81, so the bound is the
         * average itself, to the bit, as up to build 78. */
        int same = 0, n2 = 0;
        for (int k = 0; k < 8; k++) {
            make_ramp(r, -6.0, 1.0, 4.8, false, 504.0, 3.29, 140.5);
            const lc_ramp_fit_t f = lc_fit_ramp(r.v, r.t, r.cnt, NULL, NULL, 0.0,
                                                r.vlow, r.vhigh, r.span);
            if (f.vsat <= 0.0) continue;
            n2++;
            const double avg = 1000.0 + 50.0 * k;
            double ratio = 0.0;
            const double lim = lc_slope_limit(avg, f.vsat, f.anchor_v, (double)r.vlow, r.span, &ratio);
            if (lim == avg && ratio > 0.70 && ratio < 0.83) same++;
        }
        printf("  anchor slope, a transit well past the anchor: the bound is the average in %d of %d\n",
               same, n2);
        CHECK(n2 >= 7 && same == n2, "past the anchor the bound must be build 78's (%d of %d)", same, n2);

        /* nothing to go on: the average alone, and no ratio */
        double rr = 1.0;
        CHECK(lc_slope_limit(1172.6, 0.0, 1.92, 0.95, 1.452, &rr) == 1172.6 && rr == 0.0,
              "no Vsat: the average");
        CHECK(lc_slope_limit(1172.6, 2.20, 1.92, 0.95, 1.452, &rr) == 1172.6 && rr == 0.0,
              "a Vsat below the band's 90 %% point: the average");
        CHECK(lc_slope_limit(1172.6, 3.04, 3.10, 0.95, 1.452, &rr) == 1172.6 && rr == 0.0,
              "an anchor at or above Vsat: the average");
        CHECK(lc_slope_limit(1172.6, NAN, 1.92, 0.95, 1.452, &rr) == 1172.6 && rr == 0.0,
              "a Vsat that is not a number: the average");
        CHECK(lc_slope_limit(1172.6, 3.04, 1.92, 0.95, 1.452, NULL) > 1.3 * 1172.6,
              "...and with no ratio wanted, Dan's bound still");
        /* Dan's LC as printed (build 78): local 1339.5, average 1172.6, the
         * band from 0.978 V, 1.452 V wide */
        const double lim_d = lc_slope_limit(1172.6, 3.04, 0.63212 * 3.04, 0.978, 1.452, &rr);
        printf("  Dan's LC: anchor 1339.5 against average 1172.6, r %.3f, bound %.1f ns/V\n", rr, lim_d);
        CHECK(1339.5 <= lim_d && fabs(rr - 1.115) < 0.005, "Dan's LC keeps its anchor slope (bound %.1f)", lim_d);
        CHECK(1.5 * 1339.5 > lim_d, "...and would not keep one 1.5x as large (bound %.1f)", lim_d);
    }

    printf("lcmaths_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
