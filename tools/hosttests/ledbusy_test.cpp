/* ledbusy_test.cpp - build 73's LED clock frame for a running procedure, as
 * pulled out of gpsdo_tasks.cpp (led_busy_frame()).
 *
 * The words are read back through a seven-segment font written here from the
 * segments each letter lights, not from the firmware's table, so a wrong bit
 * in a glyph reads as a wrong letter. The fourth digit is the spinner: the
 * G->C->D->E chase, one step every 200 ms, under a word that stays put. And the
 * order is the clocks' own: the warm-up, then the survey-in, then a
 * calibration. */
#include "common.h"

#define CALIB_NONE 0u
#define CALIB_C    1u
#define CALIB_CT   2u
#define CALIB_LC   3u
static volatile bool    g_warmup_active, g_svin_active, g_calib_active;
static volatile uint8_t g_calib_kind;

#include "ledbusy.inc"

enum { S_A = 0x01, S_B = 0x02, S_C = 0x04, S_D = 0x08, S_E = 0x10, S_F = 0x20, S_G = 0x40 };
static char letter(uint8_t s)
{
    switch (s) {
    case 0:                                return ' ';
    case S_A | S_B | S_C | S_D | S_E | S_F: return 'O';
    case S_C | S_D | S_E:                  return 'u';
    case S_A | S_B | S_E | S_F | S_G:      return 'P';
    case S_A | S_C | S_D | S_F | S_G:      return 'S';
    case S_E | S_G:                        return 'r';
    case S_A | S_D | S_E | S_F:            return 'C';
    case S_A | S_B | S_C | S_E | S_F | S_G: return 'A';
    case S_D | S_E | S_F:                  return 'L';
    case S_D | S_E | S_F | S_G:            return 't';
    default:                               return '?';
    }
}
static std::string word(const uint8_t fr[4])
{
    std::string s;
    for (int i = 0; i < 3; i++) s += letter(fr[i]);
    return s;
}

static void set(bool warm, bool svin, bool cal, uint8_t kind)
{
    g_warmup_active = warm; g_svin_active = svin; g_calib_active = cal; g_calib_kind = kind;
}

static void expect(const char *what, const char *want)
{
    static const uint8_t chase[4] = { S_G, S_C, S_D, S_E };
    uint8_t fr[4] = { 0xAA, 0xAA, 0xAA, 0xAA };
    g_ms = 0u;
    bool on = led_busy_frame(fr);
    CHECK(on && word(fr) == want, "%s: \"%s\" (wanted \"%s\")", what, word(fr).c_str(), want);
    bool walks = true;
    for (uint32_t k = 0; k < 12; k++) {          /* three turns of the chase */
        g_ms = 200u * k + 199u;                  /* the last ms of each step  */
        on = led_busy_frame(fr);
        if (!on || fr[3] != chase[k % 4u] || word(fr) != want) walks = false;
    }
    CHECK(walks, "%s: the spinner walks G, C, D, E on the fourth digit, the word stays", what);
}

int main()
{
    printf("ledbusy_test: what the LED clocks show while a procedure runs\n");
    set(true,  false, false, CALIB_NONE); expect("the OCXO warm-up", "OuP");
    set(false, true,  false, CALIB_NONE); expect("survey-in", "Sur");
    set(false, false, true,  CALIB_C);    expect("C", "CAL");
    set(false, false, true,  CALIB_CT);   expect("CT", "Ctu");
    set(false, false, true,  CALIB_LC);   expect("LC", "LC ");
    set(false, false, true,  CALIB_NONE); expect("a calibration of no known kind", "CAL");
    /* the order the clocks always had */
    set(true,  true,  true,  CALIB_CT);   expect("warm-up, survey-in and CT at once", "OuP");
    set(false, true,  true,  CALIB_LC);   expect("survey-in and LC at once", "Sur");
    /* nothing running: no frame, and the caller's buffer is left alone */
    set(false, false, false, CALIB_CT);
    uint8_t fr[4] = { 1, 2, 3, 4 };
    CHECK(!led_busy_frame(fr) && fr[0] == 1 && fr[1] == 2 && fr[2] == 3 && fr[3] == 4,
          "nothing running: false, and the frame untouched");
    printf("ledbusy: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
