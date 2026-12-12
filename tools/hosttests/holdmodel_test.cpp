/* holdmodel_test.cpp - build 72's holdover model (gpsdo_holdmodel_core.cpp),
 * the file itself, against a synthetic oscillator whose answer is known.
 *
 * The plant: a code that ages linearly, follows pressure and temperature
 * through a 2 h lag - the shape measured on Dan Wiering's board, with round
 * numbers - plus the loop's own noise. Pressure has a slow weather swing and
 * the 12 h atmospheric tide; temperature a daily cycle. The model is fed one
 * 60 s block at a time exactly as the control task feeds it, and the checks
 * are what the firmware relies on: it learns the three coefficients, it says
 * when it is trained and when it has earned the right to steer, its shadow
 * holdovers measure what a real one does, a holdover steered by it beats a
 * frozen code, and it leaves out what it cannot fit - a sensor that is not
 * there, an input that never moves, a coefficient no oscillator has. */
#include "gpsdo_holdmodel_core.cpp"
#include <cstdio>
#include <cmath>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { if (cond) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static const double PI2 = 6.283185307179586;
static const double G   = 2.5e-12;        /* fractional frequency per LSB, as on Dan's board */

struct Plant {
    double b = -10.0;                     /* LSB/day   */
    double cP = -5.0;                     /* LSB/hPa   */
    double cX = 2.0;                      /* LSB/degC  */
    double tau = 7200.0;
    double noise = 0.8;                   /* LSB rms of a 60 s mean */
    bool   p_flat = false;
    double pl = 0, xl = 0; bool init = false;
    unsigned seed = 12345;
    double P(double t) const { return p_flat ? 1010.0 : 1010.0 + 5.0 * sin(PI2 * t / (4.0 * 86400.0)) + 0.8 * sin(PI2 * t / 43200.0); }
    double X(double t) const { return 28.0 + 3.0 * sin(PI2 * t / 86400.0 + 1.0); }
    double gauss() {
        seed = seed * 1103515245u + 12345u; double a = ((seed >> 8) & 0xFFFFFF) / 16777216.0 + 1e-12;
        seed = seed * 1103515245u + 12345u; double c = ((seed >> 8) & 0xFFFFFF) / 16777216.0;
        return sqrt(-2.0 * log(a)) * cos(PI2 * c);
    }
    /* the code the loop needs at t (no noise): what a perfect holdover writes */
    double need(double t) {
        const double a = 1.0 - exp(-60.0 / tau);
        if (!init) { pl = P(t); xl = X(t); init = true; }
        pl += a * (P(t) - pl); xl += a * (X(t) - xl);
        return 24000.0 + b * t / 86400.0 + cP * (pl - 1010.0) + cX * (xl - 28.0);
    }
};

/* Run `hours` of locked blocks; returns the time reached. */
static double feed(hm_core_t *m, Plant &pl, double t, double hours, bool p_ok = true, bool x_ok = true,
                   bool learn = true)
{
    const int n = (int)(hours * 60.0 + 0.5);
    for (int i = 0; i < n; i++) {
        t += 60.0;
        const double y = pl.need(t) + pl.noise * pl.gauss();
        hm_core_block(m, t, y, y + 0.5 * pl.gauss(), pl.P(t), p_ok, pl.X(t), x_ok, learn);
    }
    return t;
}

static void case_learns(void)
{
    printf("learns ageing, pressure and temperature; trains, validates, steers\n");
    static hm_core_t m;
    Plant pl;
    hm_core_init(&m, 7200.0, 48.0 * 3600.0, HM_R_AGE | HM_R_P | HM_R_X, 0.09, 0.04);
    m.g = G;
    double t = feed(&m, pl, 0.0, 23.0);
    CHECK(!hm_core_trained(&m), "not trained before 24 h (%u minutes)", (unsigned)m.nlearn);
    CHECK(hm_core_te_rms(&m, 3600.0, true) < 0.0, "no time error to quote before a shadow has run");
    t = feed(&m, pl, t, 2.0);
    CHECK(hm_core_trained(&m), "trained after 24 h");
    t = feed(&m, pl, t, 72.0);
    CHECK(m.act == (HM_R_AGE | HM_R_P | HM_R_X), "all three terms in (act %u)", m.act);
    CHECK(fabs(m.c[1] - pl.b) < 1.0,   "ageing %.2f LSB/day (true %.1f)", m.c[1], pl.b);
    CHECK(fabs(m.c[2] - pl.cP) < 0.3,  "pressure %.3f LSB/hPa (true %.1f)", m.c[2], pl.cP);
    CHECK(fabs(m.c[3] - pl.cX) < 0.2,  "temperature %.3f LSB/degC (true %.1f)", m.c[3], pl.cX);
    CHECK(m.rms < 1.5 * pl.noise,      "residual %.2f LSB against %.2f of noise", m.rms, pl.noise);
    CHECK(m.sh_started >= 15u && m.sh_aborted == 0u, "shadows started every 3 h (%u, %u cut short)",
          (unsigned)m.sh_started, (unsigned)m.sh_aborted);
    CHECK(m.n[0] >= 10u && m.n[3] >= 3u, "shadows reached 2 h (%u) and 24 h (%u)", m.n[0], m.n[3]);
    CHECK(hm_core_validated(&m), "validated: the model's shadows beat the frozen code");
    CHECK(m.msM[3] < 0.25 * m.msF[3], "24 h: model %.3f us against frozen %.3f us",
          sqrt(m.msM[3]) * G * 1e6, sqrt(m.msF[3]) * G * 1e6);
    const double e1 = hm_core_te_rms(&m, 3600.0, true), e6 = hm_core_te_rms(&m, 6 * 3600.0, true),
                 e9 = hm_core_te_rms(&m, 9 * 3600.0, true), e48 = hm_core_te_rms(&m, 48 * 3600.0, true);
    CHECK(e1 > 0.0 && e1 < e6 && e6 < e9 && e9 < e48, "expected error grows with the holdover (%.0f %.0f %.0f %.0f LSB*s)",
          e1, e6, e9, e48);

    /* A real holdover from here: the model against a frozen code, against
     * the code the oscillator actually needed. */
    const double y0 = pl.need(t + 0.0) ;
    CHECK(hm_core_hold_begin(&m, t, y0), "a holdover begins");
    double accM = 0, accF = 0, first = 0;
    for (int i = 0; i < 24 * 60; i++) {
        t += 60.0;
        const double need = pl.need(t);
        hm_core_block(&m, t, need, need, pl.P(t), true, pl.X(t), true, false);
        const double tgt = hm_core_hold_target(&m, t);
        if (i == 0) first = tgt;
        accM += (tgt - need) * 60.0; accF += (y0 - need) * 60.0;
    }
    hm_core_hold_end(&m);
    CHECK(fabs(first - y0) < 3.0, "no jump at the start (%.2f LSB)", first - y0);
    CHECK(fabs(accM) < 0.2 * fabs(accF), "24 h steered: %.3f us, frozen: %.3f us", fabs(accM) * G * 1e6, fabs(accF) * G * 1e6);
    CHECK(m.sh_aborted >= 1u, "the shadows running when the lock went were cut short, not finished on no truth");
}

static void case_missing_and_flat(void)
{
    printf("an absent sensor and an input that never moves are left out\n");
    static hm_core_t m;
    Plant pl; pl.cX = 0.0; pl.p_flat = true;
    hm_core_init(&m, 7200.0, 48.0 * 3600.0, HM_R_AGE | HM_R_P | HM_R_X, 0.09, 0.04);
    m.g = G;
    feed(&m, pl, 0.0, 48.0, true, false);
    CHECK(!(m.act & HM_R_X), "no temperature sensor: no temperature term (act %u)", m.act);
    CHECK(!(m.act & HM_R_P), "pressure that never moves: no pressure term (act %u)", m.act);
    CHECK(m.act & HM_R_AGE, "ageing still fitted");
    CHECK(fabs(m.c[1] - pl.b) < 1.0, "...and right (%.2f LSB/day)", m.c[1]);
}

static void case_collinear(void)
{
    printf("a second input that moves as pressure does is left out\n");
    static hm_core_t m;
    Plant pl; pl.cX = 0.0;
    hm_core_init(&m, 7200.0, 48.0 * 3600.0, HM_R_AGE | HM_R_P | HM_R_X, 0.09, 0.04);
    m.g = G;
    double t = 0.0;
    for (int i = 0; i < 60 * 60; i++) {                  /* 60 h; X = 0.6 P, to the last digit */
        t += 60.0;
        const double y = pl.need(t) + pl.noise * pl.gauss();
        hm_core_block(&m, t, y, y, pl.P(t), true, 28.0 + 0.6 * (pl.P(t) - 1010.0), true, true);
    }
    CHECK((m.act & HM_R_P) && !(m.act & HM_R_X), "pressure in, the copy of it out (act %u)", m.act);
    CHECK(fabs(m.c[2] - pl.cP) < 0.3, "...and the pressure coefficient is the whole effect (%.3f)", m.c[2]);
}

static void case_bounds(void)
{
    printf("a coefficient no oscillator has is refused\n");
    static hm_core_t m;
    Plant pl; pl.cX = 8000.0;               /* 2e-8 per degree: past HM_LIM_X */
    pl.noise = 0.5;
    hm_core_init(&m, 7200.0, 48.0 * 3600.0, HM_R_AGE | HM_R_P | HM_R_X, 0.09, 0.04);
    m.g = G;
    feed(&m, pl, 0.0, 30.0);
    CHECK(!(m.act & HM_R_X), "the temperature term is dropped (act %u, c %.0f)", m.act, m.c[3]);
    /* and with no gain known there are no bounds to apply: it stays */
    static hm_core_t n;
    Plant p2; p2.cX = 8000.0; p2.noise = 0.5;
    hm_core_init(&n, 7200.0, 48.0 * 3600.0, HM_R_AGE | HM_R_P | HM_R_X, 0.09, 0.04);
    feed(&n, p2, 0.0, 30.0);
    CHECK(n.act & HM_R_X, "without CT's gain the bound cannot be applied (act %u)", n.act);
    /* the move in a holdover is bounded all the same */
    CHECK(hm_core_hold_begin(&n, 30 * 3600.0, 24000.0), "begin");
    n.hp.c[1] = 1e6f; n.hp.act |= HM_R_AGE;
    const double v = hm_core_hold_target(&n, 40 * 3600.0);
    CHECK(fabs(v - n.hp.y_a) <= 2000.0 + 1e-6, "a runaway prediction stops at the bound (%.0f)", v - n.hp.y_a);
}

static void case_gaps(void)
{
    printf("a gap in the learning, and time that goes backwards\n");
    static hm_core_t m;
    Plant pl;
    hm_core_init(&m, 7200.0, 48.0 * 3600.0, HM_R_AGE | HM_R_P | HM_R_X, 0.09, 0.04);
    m.g = G;
    double t = feed(&m, pl, 0.0, 30.0);
    const uint32_t ab = m.sh_aborted, nl = m.nlearn;
    t = feed(&m, pl, t, 3.0, true, true, false);          /* unlocked for 3 h */
    CHECK(m.sh_aborted > ab, "shadows running through an unlock are cut short");
    CHECK(m.nlearn == nl, "nothing learned while unlocked");
    t = feed(&m, pl, t, 30.0);
    CHECK(fabs(m.c[1] - pl.b) < 1.5 && fabs(m.c[2] - pl.cP) < 0.4, "the fit survives the gap (%.2f, %.3f)", m.c[1], m.c[2]);
    const double lag = m.p_lag;
    const uint32_t nl2 = m.nlearn;
    hm_core_block(&m, t - 600.0, 0.0, 0.0, 2000.0, true, 99.0, true, true);
    CHECK(m.p_lag == lag && m.nlearn == nl2, "a block from the past is ignored (lag %g, learned %u)",
          m.p_lag - lag, (unsigned)(m.nlearn - nl2));
}

int main()
{
    case_learns();
    case_missing_and_flat();
    case_collinear();
    case_bounds();
    case_gaps();
    printf("holdmodel: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
