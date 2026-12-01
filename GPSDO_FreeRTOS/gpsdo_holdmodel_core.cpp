/* ======================================================================
 * gpsdo_holdmodel_core.cpp — the holdover model, hardware-independent part
 *
 * Part of GPSDO v1.10.77rt
 *
 * See gpsdo_holdmodel_core.h for what the model is and why it has a pressure
 * term. No Arduino, no FreeRTOS, nothing but <math.h>: the same file is built
 * into the firmware and into tools/hosttests/holdmodel_test.cpp, which is
 * what lets a three-day log be replayed through it on a PC.
 * ====================================================================== */
#include "gpsdo_holdmodel_core.h"
#include <math.h>
#include <string.h>

const double HM_HORIZON_S[HM_NHOR] = { 2.0 * 3600.0, 6.0 * 3600.0,
                                       12.0 * 3600.0, 24.0 * 3600.0 };

/* A shadow whose truth has a hole in it (a block missed, a lock lost) is
 * thrown away rather than integrated across the hole. */
#define HM_GAP_S      (2.5 * HM_BLOCK_S)
/* The anchor is the mean of the minutes learned in the last quarter hour. */
#define HM_ANCHOR_S   (15.0 * 60.0)

/* Plausibility bounds on the fitted coefficients, as fractional frequency, so
 * they mean the same on every board whatever its LSB is worth. Generous on
 * purpose: they catch a fit gone wrong, not an unusual oscillator. */
#define HM_LIM_AGE    1e-8    /* per day                                   */
#define HM_LIM_P      1e-9    /* per hPa                                   */
#define HM_LIM_X      1e-8    /* per degree, or per mA                     */
/* And on the total move in a holdover, from the anchor. */
#define HM_LIM_MOVE   1e-8
#define HM_LIM_MOVE_LSB_NO_G  2000.0

void hm_core_init(hm_core_t *m, double tau_s, double mem_s, uint8_t use,
                  double varp_min, double varx_min)
{
    memset(m, 0, sizeof(*m));
    m->tau_s    = tau_s;
    m->mem_s    = mem_s > HM_BLOCK_S ? mem_s : HM_BLOCK_S;
    m->use      = (uint8_t)(use & (HM_R_AGE | HM_R_P | HM_R_X));
    m->varp_min = varp_min;
    m->varx_min = varx_min;
}

static double lag_alpha(double dt, double tau)
{
    if (!(tau > 0.0)) return 1.0;
    return 1.0 - exp(-dt / tau);
}

/* phi = [1, days since t0, P_lag - p0, X_lag - x0] */
static void regressors(const hm_core_t *m, double t, double phi[4])
{
    phi[0] = 1.0;
    phi[1] = (t - m->t0) / 86400.0;
    phi[2] = m->pref ? (m->p_lag - m->p0) : 0.0;
    phi[3] = m->xref ? (m->x_lag - m->x0) : 0.0;
}

/* Solve the normal equations for the intercept plus the regressors in `act`.
 * Cholesky on at most 4x4, in place, so the frame stays small on the control
 * task's stack; a non-positive pivot is a failure. */
static bool solve(const hm_core_t *m, uint8_t act, double c[4])
{
    int idx[4], k = 0;
    idx[k++] = 0;
    if (act & HM_R_AGE) idx[k++] = 1;
    if (act & HM_R_P)   idx[k++] = 2;
    if (act & HM_R_X)   idx[k++] = 3;
    double A[4][4], v[4];
    for (int i = 0; i < k; i++) {
        v[i] = m->sy[idx[i]];
        for (int j = 0; j < k; j++) A[i][j] = m->S[idx[i]][idx[j]];
        A[i][i] += 1e-12 * (A[i][i] + 1.0);      /* a whisper of ridge */
    }
    for (int i = 0; i < k; i++) {                /* A = L L', L in the lower half */
        for (int j = 0; j <= i; j++) {
            double s = A[i][j];
            for (int q = 0; q < j; q++) s -= A[i][q] * A[j][q];
            if (i == j) {
                if (!(s > 0.0)) return false;
                A[i][i] = sqrt(s);
            } else {
                A[i][j] = s / A[j][j];
            }
        }
    }
    for (int i = 0; i < k; i++) {                /* L z = v, z over v */
        double s = v[i];
        for (int q = 0; q < i; q++) s -= A[i][q] * v[q];
        v[i] = s / A[i][i];
    }
    for (int i = k - 1; i >= 0; i--) {           /* L' x = z, x over v */
        double s = v[i];
        for (int q = i + 1; q < k; q++) s -= A[q][i] * v[q];
        v[i] = s / A[i][i];
    }
    for (int i = 0; i < 4; i++) c[i] = 0.0;
    for (int i = 0; i < k; i++) c[idx[i]] = v[i];
    for (int i = 0; i < 4; i++) if (!isfinite(c[i])) return false;
    return true;
}

static double weighted_var(const hm_core_t *m, int j)
{
    if (!(m->w > 0.0)) return 0.0;
    double mu = m->S[0][j] / m->w;
    double v  = m->S[j][j] / m->w - mu * mu;
    return v > 0.0 ? v : 0.0;
}

/* Choose the terms, solve, and keep the result only if it is believable. */
static void refit(hm_core_t *m)
{
    uint8_t act = m->use;
    /* Ageing needs about a day of spread to be told from an offset; a term
     * whose input has not moved has nothing to fit. */
    if (weighted_var(m, 1) < 0.02)       act &= (uint8_t)~HM_R_AGE;
    if (!m->pref || weighted_var(m, 2) < m->varp_min) act &= (uint8_t)~HM_R_P;
    if (!m->xref || weighted_var(m, 3) < m->varx_min) act &= (uint8_t)~HM_R_X;
    /* Two inputs that moved as one over the memory cannot be told apart: the
     * fit would split their joint effect between them at random, and a
     * holdover in which they part company goes wrong by the difference.
     * Pressure stays, the second input is left out (r^2 over 0.99). */
    if ((act & HM_R_P) && (act & HM_R_X)) {
        const double vp = weighted_var(m, 2), vx = weighted_var(m, 3);
        const double cpx = m->S[2][3] / m->w - (m->S[0][2] / m->w) * (m->S[0][3] / m->w);
        if (cpx * cpx > 0.99 * vp * vx) act &= (uint8_t)~HM_R_X;
    }
    double c[4];
    for (int tries = 0; tries < 4; tries++) {
        if (!solve(m, act, c)) { m->solved = false; return; }
        if (!(m->g > 0.0)) break;
        uint8_t drop = 0;
        if ((act & HM_R_AGE) && fabs(c[1] * m->g) > HM_LIM_AGE) drop |= HM_R_AGE;
        if ((act & HM_R_P)   && fabs(c[2] * m->g) > HM_LIM_P)   drop |= HM_R_P;
        if ((act & HM_R_X)   && fabs(c[3] * m->g) > HM_LIM_X)   drop |= HM_R_X;
        if (!drop) break;
        act &= (uint8_t)~drop;
    }
    /* residual: (syy - 2 c.sy + c'Sc) / w, over the unregularised S */
    double r2 = m->syy;
    for (int i = 0; i < 4; i++) {
        r2 -= 2.0 * c[i] * m->sy[i];
        for (int j = 0; j < 4; j++) r2 += c[i] * m->S[i][j] * c[j];
    }
    r2 = (m->w > 0.0) ? r2 / m->w : 0.0;
    m->rms    = r2 > 0.0 ? sqrt(r2) : 0.0;
    memcpy(m->c, c, sizeof(c));
    m->act    = act;
    m->solved = true;
}

double hm_core_eval(const hm_core_t *m, const hm_pred_t *p, double t)
{
    double v = (double)p->y_a;
    if (p->act & HM_R_AGE)             v += (double)p->c[1] * (t - p->t_a) / 86400.0;
    if ((p->act & HM_R_P) && m->lp_ok) v += (double)p->c[2] * (m->p_lag - (double)p->p_a);
    if ((p->act & HM_R_X) && m->lx_ok) v += (double)p->c[3] * (m->x_lag - (double)p->x_a);
    return v;
}

/* A prediction from the current solution, anchored on the minutes learned in
 * the last quarter hour - their mean, not the last code, which carries the
 * loop's own second-to-second noise - or on y_now when there are fewer than
 * three of them. */
static void make_pred(const hm_core_t *m, double t, double y_now, hm_pred_t *p)
{
    double st = 0, sy = 0, sp = 0, sx = 0;
    int k = 0;
    for (int i = 0; i < m->rn; i++) {
        if (m->rt[i] >= t - HM_ANCHOR_S) {
            st += m->rt[i]; sy += m->ry[i]; sp += m->rp[i]; sx += m->rx[i]; k++;
        }
    }
    if (k >= 3) {
        p->t_a = st / k; p->y_a = (float)(sy / k);
        p->p_a = (float)(sp / k); p->x_a = (float)(sx / k);
    } else {
        p->t_a = t; p->y_a = (float)y_now;
        p->p_a = (float)m->p_lag; p->x_a = (float)m->x_lag;
    }
    for (int i = 0; i < 4; i++) p->c[i] = (float)m->c[i];
    p->act = m->solved ? m->act : 0u;
}

static void stat_add(hm_core_t *m, int h, double vM, double vF)
{
    uint16_t n = m->n[h];
    if (n < HM_STAT_N) {
        m->msM[h] = (m->msM[h] * n + vM * vM) / (n + 1);
        m->msF[h] = (m->msF[h] * n + vF * vF) / (n + 1);
        m->n[h] = (uint16_t)(n + 1);
    } else {
        m->msM[h] += (vM * vM - m->msM[h]) / HM_STAT_N;
        m->msF[h] += (vF * vF - m->msF[h]) / HM_STAT_N;
        if (m->n[h] < 0xFFFFu) m->n[h]++;
    }
}

void hm_core_block(hm_core_t *m, double t, double y_mean, double y_now,
                   double p, bool p_ok, double x, bool x_ok, bool learn)
{
    const double dt = m->have_prev ? (t - m->t_prev) : HM_BLOCK_S;
    if (m->have_prev && !(dt > 0.0)) return;          /* time went backwards */

    /* ---- the lagged inputs follow the sensors, locked or not ---- */
    const double a = lag_alpha(dt > 0.0 ? dt : HM_BLOCK_S, m->tau_s);
    if (p_ok && isfinite(p)) {
        if (!m->lp_ok) { m->p_lag = p; m->lp_ok = true; }
        else           m->p_lag += a * (p - m->p_lag);
    }
    if (x_ok && isfinite(x)) {
        if (!m->lx_ok) { m->x_lag = x; m->lx_ok = true; }
        else           m->x_lag += a * (x - m->x_lag);
    }
    m->have_prev = true;
    m->t_prev    = t;

    /* ---- virtual holdovers: compare with what the loop wrote ---- */
    for (int i = 0; i < HM_NSHADOW; i++) {
        hm_shadow_t *s = &m->sh[i];
        if (!s->on) continue;
        if (!learn || dt > HM_GAP_S || !isfinite(y_mean)) {
            s->on = false; m->sh_aborted++; continue;
        }
        const double pr = hm_core_eval(m, &s->p, t);
        s->accM += (pr - y_mean) * dt;
        s->accF += ((double)s->y_frozen - y_mean) * dt;
        const double el = t - s->t_start;
        while (s->next_h < HM_NHOR && el >= HM_HORIZON_S[s->next_h] - 0.5 * dt) {
            stat_add(m, s->next_h, s->accM, s->accF);
            s->next_h++;
        }
        if (s->next_h >= HM_NHOR) s->on = false;
    }

    if (!learn || !isfinite(y_mean)) return;

    /* ---- learn this minute ---- */
    if (!m->ref_set) { m->t0 = t; m->ref_set = true; }
    /* Each input's reference is its first value seen while learning, so an
     * input that came up later than the others still starts its column at
     * zero (its earlier minutes carry 0 there, which is no information). */
    if (m->lp_ok && !m->pref) { m->p0 = m->p_lag; m->pref = true; }
    if (m->lx_ok && !m->xref) { m->x0 = m->x_lag; m->xref = true; }
    double phi[4];
    regressors(m, t, phi);
    const double lam = (m->nlearn > 0u) ? exp(-(t - m->t_learn) / m->mem_s) : 0.0;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) m->S[i][j] = lam * m->S[i][j] + phi[i] * phi[j];
        m->sy[i] = lam * m->sy[i] + phi[i] * y_mean;
    }
    m->syy = lam * m->syy + y_mean * y_mean;
    m->w   = lam * m->w + 1.0;
    m->t_learn = t;
    if (m->nlearn < 0xFFFFFFFFu) m->nlearn++;

    m->rt[m->ri] = t;
    m->ry[m->ri] = (float)y_mean; m->rp[m->ri] = (float)m->p_lag; m->rx[m->ri] = (float)m->x_lag;
    m->ri = (uint8_t)((m->ri + 1u) % HM_RING);
    if (m->rn < HM_RING) m->rn++;

    refit(m);

    /* ---- and start the next virtual holdover when one is due ---- */
    if (hm_core_trained(m) && t >= m->next_sh_t) {
        m->next_sh_t = t + HM_SHADOW_EVERY_S;
        for (int i = 0; i < HM_NSHADOW; i++) {
            hm_shadow_t *s = &m->sh[i];
            if (s->on) continue;
            make_pred(m, t, y_now, &s->p);
            s->y_frozen = (float)y_now;
            s->t_start  = t;
            s->accM = s->accF = 0.0;
            s->next_h = 0;
            s->on = true;
            m->sh_started++;
            break;
        }
    }
}

bool hm_core_trained(const hm_core_t *m)
{
    return m->solved && m->nlearn >= HM_TRAIN_BLOCKS;
}

bool hm_core_validated(const hm_core_t *m)
{
    if (!hm_core_trained(m)) return false;
    if (m->n[1] < 4u || m->msM[1] > m->msF[1]) return false;          /*  6 h */
    if (m->n[2] >= 3u && m->msM[2] > m->msF[2]) return false;          /* 12 h */
    if (m->n[3] >= 2u && m->msM[3] > m->msF[3]) return false;          /* 24 h */
    return true;
}

bool hm_core_hold_begin(hm_core_t *m, double t, double y_now)
{
    if (!m->solved) return false;
    make_pred(m, t, y_now, &m->hp);
    m->hold    = true;
    m->hold_t0 = t;
    return true;
}

double hm_core_hold_target(const hm_core_t *m, double t)
{
    double v = hm_core_eval(m, &m->hp, t);
    const double lim = (m->g > 0.0) ? HM_LIM_MOVE / m->g : HM_LIM_MOVE_LSB_NO_G;
    const double ya = (double)m->hp.y_a;
    if (v > ya + lim) v = ya + lim;
    if (v < ya - lim) v = ya - lim;
    return v;
}

void hm_core_hold_end(hm_core_t *m)
{
    m->hold = false;
}

double hm_core_te_rms(const hm_core_t *m, double el, bool model)
{
    double hx[HM_NHOR], hv[HM_NHOR];
    int k = 0;
    for (int h = 0; h < HM_NHOR; h++) {
        if (m->n[h] == 0u) continue;
        hx[k] = HM_HORIZON_S[h];
        hv[k] = sqrt(model ? m->msM[h] : m->msF[h]);
        k++;
    }
    if (k == 0 || !(el > 0.0)) return k == 0 ? -1.0 : 0.0;
    /* Inside the first horizon a time error grows between t (a frequency
     * offset) and t^2 (a drift): t^1.5. Past the last one, t^2. Between two,
     * a straight line in log-log. */
    if (el <= hx[0]) return hv[0] * pow(el / hx[0], 1.5);
    for (int i = 1; i < k; i++) {
        if (el <= hx[i]) {
            if (!(hv[i - 1] > 0.0) || !(hv[i] > 0.0))
                return hv[i - 1] + (hv[i] - hv[i - 1]) * (el - hx[i - 1]) / (hx[i] - hx[i - 1]);
            const double f = log(el / hx[i - 1]) / log(hx[i] / hx[i - 1]);
            return hv[i - 1] * pow(hv[i] / hv[i - 1], f);
        }
    }
    return hv[k - 1] * pow(el / hx[k - 1], 2.0);
}
