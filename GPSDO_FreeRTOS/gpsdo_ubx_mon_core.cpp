/* ======================================================================
 * gpsdo_ubx_mon_core.cpp — UBX frames for GNSS integrity and receiver
 *                          settings, hardware-independent (build 72)
 *
 * Part of GPSDO v1.10.77rt
 *
 * See gpsdo_ubx_mon_core.h for the layouts. No Arduino here: the same file is
 * built into tools/hosttests/ubxmon_test.cpp.
 * ====================================================================== */
#include "gpsdo_ubx_mon_core.h"
#include <string.h>

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static int16_t  i16(const uint8_t *p) { return (int16_t)u16(p); }
static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

void ubxm_reset(ubxm_parser_t *p) { p->st = 0; }

/* States: 0 sync1, 1 sync2, 2 class, 3 id, 4 len lo, 5 len hi, 6 payload,
 * 7 CK_A, 8 CK_B. The checksum runs over class, id, length and payload. */
bool ubxm_feed(ubxm_parser_t *p, uint8_t b)
{
    switch (p->st) {
    case 0: if (b == 0xB5) p->st = 1; return false;
    case 1: p->st = (b == 0x62) ? 2 : (b == 0xB5 ? 1 : 0); return false;
    case 2: p->cls = b; p->cka = b; p->ckb = b; p->st = 3; return false;
    case 3: p->id = b; p->cka += b; p->ckb += p->cka; p->st = 4; return false;
    case 4: p->len = b; p->cka += b; p->ckb += p->cka; p->st = 5; return false;
    case 5:
        p->len |= (uint16_t)(b << 8); p->cka += b; p->ckb += p->cka;
        p->n = 0;
        /* Nothing this firmware reads is longer than a few hundred bytes; a
         * length past that is a false sync, not a frame - start again. */
        if (p->len > 1024u) { p->st = 0; return false; }
        p->st = (p->len == 0u) ? 7 : 6;
        return false;
    case 6:
        if (p->n < UBXM_MAXPL) p->pl[p->n] = b;
        p->n++;
        p->cka += b; p->ckb += p->cka;
        if (p->n >= p->len) p->st = 7;
        return false;
    case 7:
        p->st = (b == p->cka) ? 8 : 0;
        return false;
    case 8:
        p->st = 0;
        return (b == p->ckb) && (p->len <= UBXM_MAXPL);
    default:
        p->st = 0;
        return false;
    }
}

bool ubxm_dec_monhw(const uint8_t *pl, uint16_t len, ubxm_rf_t *o)
{
    uint16_t ji;
    if (len == 60u)      ji = 45u;      /* u-blox 7, M8, F9 */
    else if (len == 68u) ji = 53u;      /* u-blox 6         */
    else return false;
    o->noise  = u16(pl + 16);
    o->agc    = u16(pl + 18);
    o->ant    = pl[20];
    o->power  = pl[21];
    o->jam    = (uint8_t)((pl[22] >> 2) & 0x03u);
    o->jamind = pl[ji];
    o->blocks = 1u;
    return true;
}

/* How bad an antenna status is, for "the worst block": a fault beats OK beats
 * not knowing. */
static uint8_t ant_rank(uint8_t a)
{
    switch (a) {
        case UBXM_ANT_SHORT: case UBXM_ANT_OPEN: return 3;
        case UBXM_ANT_OK:    return 1;
        default:             return 0;
    }
}

bool ubxm_dec_monrf(const uint8_t *pl, uint16_t len, ubxm_rf_t *o)
{
    if (len < 4u) return false;
    const uint8_t nb = pl[1];
    if (nb == 0u || len != (uint16_t)(4u + 24u * nb)) return false;
    memset(o, 0, sizeof(*o));
    o->ant = UBXM_ANT_DONTKNOW;
    o->power = 2u;
    for (uint8_t i = 0; i < nb; i++) {
        const uint8_t *b = pl + 4 + 24 * i;
        const uint8_t jam = (uint8_t)(b[1] & 0x03u);
        if (jam > o->jam) o->jam = jam;
        if (ant_rank(b[2]) > ant_rank(o->ant) || i == 0) { o->ant = b[2]; o->power = b[3]; }
        if (u16(b + 12) > o->noise) o->noise = u16(b + 12);
        if (u16(b + 14) > o->agc)   o->agc   = u16(b + 14);
        if (b[16] > o->jamind)      o->jamind = b[16];
    }
    o->blocks = nb;
    return true;
}

bool ubxm_dec_navstatus(const uint8_t *pl, uint16_t len,
                        uint8_t *spoof, uint8_t *gps_fix, bool *fix_ok)
{
    if (len != 16u) return false;
    *gps_fix = pl[4];
    *fix_ok  = (pl[5] & 0x01u) != 0u;
    *spoof   = (uint8_t)((pl[7] >> 3) & 0x03u);
    return true;
}

bool ubxm_dec_msss(const uint8_t *pl, uint16_t len, uint32_t *msss)
{
    if (len != 16u) return false;
    *msss = u32(pl + 12);
    return true;
}

uint8_t ubxm_monver_gen(const char *hw, const char *protver)
{
    static const struct { const char *hw; uint8_t gen; } T[] = {
        { "00040005", 5u }, { "00040007", 6u }, { "00070000", 7u }, { "00080000", 8u },
        { "00190000", 9u }, { "000A0000", 10u }, { "000a0000", 10u } };
    if (hw)
        for (unsigned i = 0; i < sizeof(T) / sizeof(T[0]); i++)
            if (strcmp(hw, T[i].hw) == 0) return T[i].gen;
    unsigned major = 0, digits = 0;
    for (const char *p = protver; p && *p >= '0' && *p <= '9' && digits < 3u; p++, digits++)
        major = major * 10u + (unsigned)(*p - '0');
    if (digits == 0u) return 0u;
    if (major >= 32u) return 10u;
    if (major >= 24u) return 9u;
    if (major >= 15u) return 8u;
    return 0u;
}

uint8_t ubxm_monver_kind(uint8_t gen, const char *fwver)
{
    if (fwver && fwver[0]) {
        if (strncmp(fwver, "TIM", 3) == 0 || strncmp(fwver, "FTS", 3) == 0)
            return (uint8_t)UBXM_KIND_TIMING;
        if (strncmp(fwver, "HPG", 3) == 0 && gen >= 9u)
            return (uint8_t)UBXM_KIND_UNKNOWN;       /* a ZED-F9P: tried */
        return (uint8_t)UBXM_KIND_OTHER;
    }
    return (gen == 7u) ? (uint8_t)UBXM_KIND_OTHER : (uint8_t)UBXM_KIND_UNKNOWN;
}

bool ubxm_dec_tp5(const uint8_t *pl, uint16_t len, ubxm_tp5_t *o)
{
    if (len != 32u) return false;
    o->cable_ns   = i16(pl + 4);
    o->rfgroup_ns = i16(pl + 6);
    o->user_ns    = (int32_t)u32(pl + 24);
    return true;
}

bool ubxm_dec_ack(uint8_t cls, uint8_t id, const uint8_t *pl, uint16_t len,
                  uint8_t *acls, uint8_t *aid, bool *ack)
{
    if (cls != 0x05u || (id != 0x00u && id != 0x01u) || len != 2u) return false;
    *acls = pl[0]; *aid = pl[1]; *ack = (id == 0x01u);
    return true;
}

bool ubxm_dec_gnss(const uint8_t *pl, uint16_t len, uint8_t *enabled)
{
    if (len < 4u) return false;
    const uint8_t nb = pl[3];
    if (len != (uint16_t)(4u + 8u * nb)) return false;
    uint8_t m = 0;
    for (uint8_t i = 0; i < nb; i++) {
        const uint8_t *b = pl + 4 + 8 * i;
        if (b[0] < 8u && (u32(b + 4) & 1u)) m |= (uint8_t)(1u << b[0]);
    }
    *enabled = m;
    return true;
}

uint16_t ubxm_frame(uint8_t *out, uint16_t cap, uint8_t cls, uint8_t id,
                    const uint8_t *pl, uint16_t len)
{
    if ((uint32_t)len + 8u > cap) return 0;
    out[0] = 0xB5; out[1] = 0x62; out[2] = cls; out[3] = id;
    put16(out + 4, len);
    if (len && pl != out + 6) memmove(out + 6, pl, len);
    uint8_t a = 0, b = 0;
    for (uint16_t i = 2; i < 6u + len; i++) { a += out[i]; b += a; }
    out[6 + len] = a; out[7 + len] = b;
    return (uint16_t)(len + 8u);
}

uint16_t ubxm_build_poll(uint8_t *out, uint16_t cap, uint8_t cls, uint8_t id)
{
    return ubxm_frame(out, cap, cls, id, 0, 0);
}

uint16_t ubxm_build_tp5_poll(uint8_t *out, uint16_t cap)
{
    const uint8_t tp = 0;
    return ubxm_frame(out, cap, 0x06, 0x31, &tp, 1);
}

uint16_t ubxm_build_nav5_elev(uint8_t *out, uint16_t cap, int8_t min_elev)
{
    uint8_t pl[36];
    memset(pl, 0, sizeof(pl));
    put16(pl, 0x0002u);                                            /* minEl only */
    pl[12] = (uint8_t)min_elev;
    return ubxm_frame(out, cap, 0x06, 0x24, pl, sizeof(pl));
}

uint16_t ubxm_build_navx5_mincno(uint8_t *out, uint16_t cap, const uint8_t *pl,
                                 uint16_t len, uint8_t min_cno)
{
    if ((len != 40u && len != 44u) || (uint32_t)len + 8u > cap) return 0;
    memmove(out + 6, pl, len);
    uint8_t *q = out + 6;
    put16(q + 2, 0x0008u);                                         /* mask1: minCno only */
    put32(q + 4, 0u);                                              /* mask2: nothing     */
    q[12] = min_cno;
    return ubxm_frame(out, cap, 0x06, 0x23, q, len);
}

bool ubxm_dec_nav5_elev(const uint8_t *pl, uint16_t len, int8_t *min_elev)
{
    if (len != 36u) return false;
    *min_elev = (int8_t)pl[12];
    return true;
}

bool ubxm_dec_navx5_mincno(const uint8_t *pl, uint16_t len, uint8_t *min_cno)
{
    if (len != 40u && len != 44u) return false;
    *min_cno = pl[12];
    return true;
}

uint16_t ubxm_build_tp5(uint8_t *out, uint16_t cap, const uint8_t *pl, uint16_t len,
                        int16_t cable_ns, int32_t user_ns)
{
    if (len != 32u || cap < 40u) return 0;
    uint8_t q[32];
    memcpy(q, pl, 32);
    put16(q + 4, (uint16_t)cable_ns);
    put32(q + 24, (uint32_t)user_ns);
    return ubxm_frame(out, cap, 0x06, 0x31, q, 32);
}

uint16_t ubxm_build_gnss(uint8_t *out, uint16_t cap, const uint8_t *pl, uint16_t len,
                         uint8_t want)
{
    if (len < 4u) return 0;
    const uint8_t nb = pl[3];
    if (len != (uint16_t)(4u + 8u * nb) || (uint32_t)len + 8u > cap) return 0;
    memmove(out + 6, pl, len);
    uint8_t *q = out + 6;
    for (uint8_t i = 0; i < nb; i++) {
        uint8_t *b = q + 4 + 8 * i;
        const uint8_t g = b[0];
        if (g >= 8u || !((UBXM_SYS_ALL >> g) & 1u)) continue;     /* IMES etc.: as it was */
        uint32_t f = u32(b + 4);
        if ((want >> g) & 1u) f |= 1u; else f &= ~1u;
        put32(b + 4, f);
    }
    return ubxm_frame(out, cap, 0x06, 0x3E, q, len);
}

static uint8_t key_size(uint32_t key)
{
    switch ((key >> 28) & 0x07u) {
        case 1: case 2: return 1;      /* L (one bit, sent as a byte), U1/I1 */
        case 3:         return 2;
        case 4:         return 4;
        default:        return 0;      /* 8-byte values: not used here      */
    }
}

uint16_t ubxm_build_valset(uint8_t *out, uint16_t cap, const ubxm_kv_t *kv, uint8_t n)
{
    uint16_t len = 4;
    for (uint8_t i = 0; i < n; i++) {
        const uint8_t s = key_size(kv[i].key);
        if (!s) return 0;
        len = (uint16_t)(len + 4u + s);
    }
    if ((uint32_t)len + 8u > cap) return 0;
    uint8_t *q = out + 6;
    q[0] = 0x00; q[1] = 0x01; q[2] = 0x00; q[3] = 0x00;           /* version 0, RAM */
    uint16_t k = 4;
    for (uint8_t i = 0; i < n; i++) {
        put32(q + k, kv[i].key); k += 4;
        const uint8_t s = key_size(kv[i].key);
        const uint32_t v = (uint32_t)kv[i].val;
        for (uint8_t j = 0; j < s; j++) q[k++] = (uint8_t)(v >> (8 * j));
    }
    return ubxm_frame(out, cap, 0x06, 0x8A, q, len);
}

uint16_t ubxm_build_valget(uint8_t *out, uint16_t cap, const uint32_t *keys, uint8_t n)
{
    const uint16_t len = (uint16_t)(4u + 4u * n);
    if ((uint32_t)len + 8u > cap) return 0;
    uint8_t *q = out + 6;
    q[0] = 0x00; q[1] = 0x00; q[2] = 0x00; q[3] = 0x00;           /* version 0, RAM, pos 0 */
    for (uint8_t i = 0; i < n; i++) put32(q + 4 + 4 * i, keys[i]);
    return ubxm_frame(out, cap, 0x06, 0x8B, q, len);
}

bool ubxm_dec_valget(const uint8_t *pl, uint16_t len, uint32_t key, int32_t *val)
{
    if (len < 4u || pl[0] != 0x01u) return false;                  /* a response is version 1 */
    uint16_t k = 4;
    while ((uint32_t)k + 4u <= len) {
        const uint32_t kk = u32(pl + k);
        const uint8_t s = key_size(kk);
        if (!s || (uint32_t)k + 4u + s > len) return false;
        if (kk == key) {
            const uint8_t *v = pl + k + 4;
            const uint8_t ty = (uint8_t)((kk >> 28) & 0x07u);
            if (s == 1) *val = (ty == 2 && key == UBXM_K_MINELEV) ? (int32_t)(int8_t)v[0] : (int32_t)v[0];
            else if (s == 2) *val = (int32_t)i16(v);
            else *val = (int32_t)u32(v);
            return true;
        }
        k = (uint16_t)(k + 4u + s);
    }
    return false;
}
