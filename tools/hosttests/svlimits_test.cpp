/* svlimits_test.cpp - build 72: SVA's metres, as cli_metres_mm() reads them.
 *
 * The survey-in's accuracy limit is typed in metres and kept in millimetres,
 * so it is read digit by digit - no float, nothing rounded - and anything
 * that is not plainly a number of metres is refused rather than read as
 * something else. The function is lifted out of gpsdo_cli.cpp by extract.py.
 * The range (0.01 .. 100 m) is the caller's, checked there. */
#include "common.h"
#include "svlimits.inc"

static void ok(const char *s, uint32_t want)
{
    uint32_t mm = 0xDEADBEEFu;
    const bool r = cli_metres_mm(s, &mm);
    CHECK(r && mm == want, "\"%s\" -> %u mm (%s, %u)", s, want, r ? "taken" : "refused", mm);
}
static void no(const char *s)
{
    uint32_t mm = 0xDEADBEEFu;
    const bool r = cli_metres_mm(s, &mm);
    CHECK(!r && mm == 0xDEADBEEFu, "\"%s\" refused, nothing written (%s, %u)", s, r ? "taken" : "refused", mm);
}

int main()
{
    ok("1", 1000u);       ok("5", 5000u);      ok("0.5", 500u);     ok(".5", 500u);
    ok("1.", 1000u);      ok("2.25", 2250u);   ok("2.25m", 2250u);  ok("2.25M", 2250u);
    ok("0.01", 10u);      ok("0.001", 1u);     ok("100", 100000u);  ok("100.000", 100000u);
    ok("007.5", 7500u);   ok("0", 0u);
    no("");     no(".");     no("m");      no("1.2345");  no("1,5");   no("2 m");
    no("-1");   no("+1");    no("1e2");    no("1.5mm");   no("abc");   no("1.5x");
    /* The range is the caller's; the reading only must not overflow: a number
     * of metres past a million is refused before it could. */
    ok("100001", 100001000u);
    no("99999999999");    no("4294968");
    printf("svlimits: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
