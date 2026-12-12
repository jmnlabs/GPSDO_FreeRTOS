/* dacpark_test.cpp - build 69: the PWM pin while the AD5680 is live, as
 * dac_emit() in gpsdo_dac.cpp drives it.
 *
 * Every compiled path is brought up at boot, and up to build 68 the one not
 * selected kept doing what it was last told. Under EXT that left the dither
 * engine replaying the 127 written at boot, before the stored path was
 * recalled: a carrier on the PWM section of Dan's V3 (22.10). pwm_park() and
 * dac_emit() are pulled out by extract.py and compiled twice - with the
 * dither engine and with the plain timer - against stand-ins that record what
 * reached each output. The boot is replayed in the firmware's order: the
 * default path, the write of 127, the recall, the write of the recalled code. */
#include "common.h"

enum { DAC_PATH_PWM = 0, DAC_PATH_DITH = 1, DAC_PATH_EXT = 2 };
#define DAC_EXT_MAX ((1u << 18) - 1u)
#define GPSDO_DAC_EXT

namespace dith {
/* The dither engine: the code its tables hold, and how many times they were
 * refilled (a refill rewrites 2 x 2048 entries). */
static uint32_t tables = 0;
static int fills = 0;
static uint32_t ext = 0;
static int ext_writes = 0;
static volatile uint8_t g_dac_path = DAC_PATH_DITH;
static uint32_t pwm24_last(void) { return tables; }
static void pwm24_write(uint32_t c) { tables = c; fills++; }
static void dac_ext_write(uint32_t c) { ext = c; ext_writes++; }
#define GPSDO_PWM_DITHER
#include "dacpark.inc"
#undef GPSDO_PWM_DITHER
}

namespace plain {
/* The plain timer: TIM4's compare register, 50 000 counts a period. */
static struct { uint32_t CCR4; } tim4 = { 0 };
#define TIM4 (&tim4)
static uint32_t ext = 0;
static int ext_writes = 0;
static volatile uint8_t g_dac_path = DAC_PATH_PWM;   /* DITH resolves to PWM */
static void pwm16_write(uint16_t c) { tim4.CCR4 = (uint32_t)(((uint64_t)c * 50000u) / 65535u); }
static void dac_ext_write(uint32_t c) { ext = c; ext_writes++; }
#include "dacpark.inc"
#undef TIM4
}

static uint32_t c24(uint16_t v16) { return (uint32_t)v16 << 8; }

int main()
{
    /* ---- the dither engine (the shipped configuration, Dan's board) ---- */
    {
        using namespace dith;
        /* Boot: the tables start at 0, the path at its default. */
        dac_emit(c24(127), 127);
        CHECK(tables == c24(127) && ext_writes == 0, "boot: 127 reaches the engine, not the AD5680");
        g_dac_path = DAC_PATH_EXT;                       /* settings_recall() */
        dac_emit(c24(24131), 24131);
        CHECK(ext == (uint32_t)(((uint64_t)c24(24131) * DAC_EXT_MAX) / 0x00FFFFFFu),
              "boot: the recalled code reaches the AD5680, scaled as before");
        CHECK(tables == 0, "boot: the engine is parked - all 0, the pin low (build 68 left 127 there)");
        int f = fills;
        for (int s = 0; s < 3600; s++) dac_emit(c24(24131) + (uint32_t)(s % 200), 24131);
        CHECK(fills == f, "an hour under EXT: no refill after the first park (%d)", fills - f);
        CHECK(tables == 0 && ext_writes == 3601, "an hour under EXT: the AD5680 written every second, the pin still low");
        /* DAC DITH: the CLI re-issues the loop's code on the new path. */
        g_dac_path = DAC_PATH_DITH;
        int e = ext_writes;
        dac_emit(c24(24131) + 77u, 24131);
        CHECK(tables == c24(24131) + 77u, "DAC DITH: the engine carries the loop's code, fraction and all");
        CHECK(ext_writes == e, "DAC DITH: the AD5680 is left at its last code");
        /* DAC EXT again: parked again, once. */
        g_dac_path = DAC_PATH_EXT;
        f = fills;
        dac_emit(c24(24131), 24131); dac_emit(c24(24132), 24132);
        CHECK(tables == 0 && fills == f + 1, "DAC EXT: parked with one refill");
        /* DAC PWM: the engine at whole LSBs, then back to EXT. */
        g_dac_path = DAC_PATH_PWM;
        dac_emit(c24(24131) + 77u, 24131);
        CHECK(tables == c24(24131), "DAC PWM: whole LSBs on the engine");
        g_dac_path = DAC_PATH_EXT;
        dac_emit(c24(24131), 24131);
        CHECK(tables == 0, "DAC PWM -> EXT: parked");
        dac_emit(0x00FFFFFFu, 65535);
        CHECK(ext == DAC_EXT_MAX, "full scale still maps to the AD5680's full scale");
    }
    /* ---- the plain timer (a build without GPSDO_PWM_DITHER) ---- */
    {
        using namespace plain;
        dac_emit(c24(127), 127);
        CHECK(tim4.CCR4 == 96u, "boot: 127 on the plain timer is 96 of 50 000 counts (%u)", (unsigned)tim4.CCR4);
        g_dac_path = DAC_PATH_EXT;
        dac_emit(c24(24131), 24131);
        CHECK(tim4.CCR4 == 0 && ext_writes == 1, "EXT: the compare is 0, the pin low - a 1.92 kHz pulse train in build 68");
        g_dac_path = DAC_PATH_PWM;
        dac_emit(c24(24131), 24131);
        CHECK(tim4.CCR4 == (uint32_t)((24131ull * 50000u) / 65535u) && ext_writes == 1,
              "DAC PWM: the loop's code back on the timer, the AD5680 untouched");
        g_dac_path = DAC_PATH_EXT;
        dac_emit(c24(24131), 24131);
        CHECK(tim4.CCR4 == 0, "and EXT parks it again");
    }
    printf("dacpark: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
