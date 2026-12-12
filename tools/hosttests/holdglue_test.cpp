/* holdglue_test.cpp - build 72's holdover model as the control task runs it:
 * gpsdo_holdmodel.cpp, the file itself, on its 200 ms tick, against a loop
 * that holds a synthetic oscillator and an operator who switches holdover on
 * and off. run.sh copies the file next to the stubs in hmglue/ so that its
 * own includes find them.
 *
 * What is checked is what the hardware will do: it learns only from locked
 * minutes; a holdover before it has learned and earned it leaves the DAC
 * frozen, as every build before this one did; one after it steers, and the
 * time error that buys is measured against the frozen code on the same plant;
 * the move is handed to the loop when the holdover ends; something else
 * writing the DAC, or a calibration, stops it; a reset starts it again; and
 * the 49.7-day wrap of millis() does not break the minute it falls in.
 *
 * And what the review of build 72 found: the move is handed over as it is
 * made, so it is all there before the control task's loop step that follows
 * the holdover (that step runs before hm_tick()); a PO change is not
 * weather; an input that jumps stops the steering; nothing is learned for
 * half an hour after a holdover; and a board without CT gets no gain.
 *
 * And test mode (TEST, later in build 72): it stops the steering, a holdover
 * inside it is not steered, nothing is learned while it lasts, and nothing
 * for half an hour after it. And the report's lagged inputs each with its
 * unit - C for a thermometer, mA for the oven's current - and with no second
 * input the pressure alone.
 *
 * And build 73: an MH, TEST and a calibration cut a running virtual holdover
 * short just as a lost lock does, and the report's line names them all. */
#include "Arduino.h"
#include "gpsdo_state.h"
#include "gpsdo_dac.h"
#include "gpsdo_health.h"
#include "gpsdo_algorithms.h"

uint32_t g_ms = 1000u;
Console  OUT_SERIAL;
CtrlData_t gCtrl = { false, 11u, 24000u };
static int s_mutex_tag;
SemaphoreHandle_t xCtrlMutex = &s_mutex_tag;
float g_bmp_temp = 28.0f, g_bmp_pres = 1010.0f, g_aht_temp = 0, g_aht_humi = 0, g_ina_volt = 0, g_ina_curr = 0, g_lm75_temp = 0;
float g_pressure_offset = 1230.0f;        /* PO: added to the BMP280's own pressure, as on the board */
volatile bool g_calib_active = false;
volatile bool g_test_mode = false;
/* The firmware's compiled table, CT's slot [7] included: a Kp still at its
 * compiled value is no measurement. */
PidParams_t g_pid[10] = { {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {70.0, 0.70, 175.0, 9000.0},
                          {1000.0, 0.020, 2.0, 7000.0}, {1000.0, 0.020, 2.0, 10000.0}, {205.0, 0.264, 14950.0, 13000.0},
                          {1000.0, 0.020, 2.0, 10000.0}, {0, 0, 0, 13000.0}, {0, 0, 0, 450.0} };
static bool s_locked = true;
static bool s_bmp = true;
static bool s_ina = false;                 /* an INA219 on the bus (the report's scenario) */
static bool s_p_stuck = false; static float s_p_stuck_v = 0.0f;   /* a BMP280 failed to a constant */
bool sensors_present(uint8_t w) { return (w == SENS_BMP && s_bmp) || (w == SENS_INA && s_ina); }
bool ltic_quiet_now(void) { return false; }
bool health_loop_locked(void) { return s_locked; }
static double s_pin = 24000.0;
static int    s_model_writes = 0;
void     gpsdo_dac_write16f(double v) { s_pin = v; s_model_writes++; }
double   gpsdo_dac_last16f(void) { return s_pin; }
uint16_t gpsdo_dac_last16(void) { return (uint16_t)(s_pin + 0.5); }
static double s_rebased = 0.0; static int s_rebase_calls = 0;
void algo_holdover_rebase(double d) { s_rebased += d; s_rebase_calls++; }

#include "gpsdo_holdmodel_core.cpp"
#include "gpsdo_holdmodel.cpp"

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { if (cond) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* The oscillator: ageing, pressure and temperature through a 2 h lag, as on
 * Dan Wiering's board (rounded); 2.5e-12 per LSB, CT's Kp to match. */
static const double PI2 = 6.283185307179586, G = 2.5e-12;
static double s_t = 0.0, s_pl = 1010.0, s_xl = 28.0;
static double P_of(double t) { return 1010.0 + 5.0 * sin(PI2 * t / (4.0 * 86400.0)) + 0.8 * sin(PI2 * t / 43200.0); }
static double X_of(double t) { return 28.0 + 3.0 * sin(PI2 * t / 86400.0 + 1.0); }
static double need(void) { return 24000.0 - 10.0 * s_t / 86400.0 - 5.0 * (s_pl - 1010.0) + 2.0 * (s_xl - 28.0); }
static unsigned s_seed = 7;
static double noise(void) { s_seed = s_seed * 1103515245u + 12345u; return ((double)((s_seed >> 8) & 0xFFFF) / 65536.0 - 0.5) * 1.6; }

/* Run `secs` on the 200 ms tick. In lock the loop writes the code the
 * oscillator needs (with its own noise) every second; in a holdover nobody
 * but the model writes. Integrates (pin - need) into s_accM and, for the
 * comparison, (s_frozen - need) into s_accF - the code the firmware before
 * this build would have held - both in LSB*s. */
static double s_accM = 0.0, s_accF = 0.0, s_frozen = 0.0;
static void run(double secs)
{
    const long n = (long)(secs * 5.0 + 0.5);
    for (long i = 0; i < n; i++) {
        g_ms += 200u; s_t += 0.2;
        const double a = 1.0 - exp(-0.2 / 7200.0);
        s_pl += a * (P_of(s_t) - s_pl); s_xl += a * (X_of(s_t) - s_xl);
        g_bmp_pres = s_p_stuck ? s_p_stuck_v : (float)(P_of(s_t) + g_pressure_offset / 100.0);
        g_bmp_temp = (float)X_of(s_t);
        /* the loop: not in a holdover, a calibration or test mode */
        if (!gCtrl.holdover_mode && (i % 5) == 0 && !g_calib_active && !g_test_mode) s_pin = need() + noise();
        hm_tick();
        s_accM += (s_pin - need()) * 0.2;
        s_accF += (s_frozen - need()) * 0.2;
    }
}

static void reset_world(uint32_t ms0)
{
    g_ms = ms0; s_t = 0.0; s_pl = 1010.0; s_xl = 28.0; s_pin = need();
    gCtrl.holdover_mode = false; gCtrl.active_algo = 11u; g_calib_active = false; s_locked = true; s_bmp = true;
    s_p_stuck = false; g_pressure_offset = 1230.0f;
    s_rebased = 0.0; s_rebase_calls = 0; s_model_writes = 0;
    g_pid[7].Kp = 0.40 / (G * 1e7);      /* CT's Kp: lsb_per_hz = Kp / 0.40 */
    OUT_SERIAL.lines.clear();
}

static void scenario_learn_and_steer(uint32_t ms0)
{
    printf("learns 48 h in lock, then a 6 h holdover it steers (millis from %u)\n", (unsigned)ms0);
    reset_world(ms0);
    run(20.0 * 3600.0);
    CHECK(!strcmp(hm_state_word(), "LEARN"), "still learning at 20 h (%s)", hm_state_word());
    gCtrl.holdover_mode = true;                         /* MH this early: held */
    const double pin0 = s_pin; const int w0 = s_model_writes;
    run(600.0);
    CHECK(OUT_SERIAL.count("DAC held where the loop left it (model still learning") == 1, "an early holdover is held, and says why");
    CHECK(s_model_writes == w0 && s_pin == pin0, "...and the DAC is not touched");
    gCtrl.holdover_mode = false;
    run(60.0);
    CHECK(s_rebase_calls == 0 || fabs(s_rebased) < 1e-12, "nothing handed to the loop after a held holdover");

    run(30.0 * 3600.0);                                 /* 50 h in all */
    CHECK(!strcmp(hm_state_word(), "READY"), "trained and validated by 50 h (%s)", hm_state_word());

    /* the 6 h holdover, with the frozen code integrated beside it */
    const double frozen = s_pin;
    s_frozen = frozen; s_accM = s_accF = 0.0;
    gCtrl.holdover_mode = true;
    run(6.0 * 3600.0);
    const double accM = s_accM, accF = s_accF;
    CHECK(OUT_SERIAL.count("Holdover: the model steers the DAC") == 1, "the holdover is steered, and says so");
    const std::string *l = OUT_SERIAL.last("Holdover: the model steers the DAC");
    CHECK(l && l->find("Expected time error") != std::string::npos, "...with the expected time error (%s)", l ? l->c_str() : "-");
    CHECK(OUT_SERIAL.count("Holdover 1h00m: the model has moved the DAC") == 1, "an hourly line while steering");
    CHECK(fabs(accM) < 0.3 * fabs(accF), "6 h steered: %.3f us against frozen %.3f us", fabs(accM) * G * 1e6, fabs(accF) * G * 1e6);
    const double moved = s_pin - frozen;
    /* The control task steps the loop BEFORE hm_tick() in the pass that ends
     * the holdover: the whole move must already be handed over by then. */
    CHECK(fabs(s_rebased - moved) < 1e-9, "the whole move is handed over before the holdover ends (%+.3f of %+.3f LSB)",
          s_rebased, moved);
    const double rb = s_rebased;
    gCtrl.holdover_mode = false;
    run(2.0);
    CHECK(s_rebased == rb, "...and nothing more at its end (%+.3f)", s_rebased - rb);
    CHECK(OUT_SERIAL.count("Holdover over after 6h00m: the model moved the DAC") == 1, "and the end is reported");
    /* half an hour of no learning after it, then learning again */
    const uint32_t n0 = s_m.nlearn;
    run(29.0 * 60.0);
    CHECK(s_m.nlearn == n0, "nothing learned in the half hour after a holdover (%u minutes)", (unsigned)(s_m.nlearn - n0));
    run(5.0 * 60.0);
    CHECK(s_m.nlearn > n0, "...then learning again");
}

static void scenario_stops(void)
{
    printf("an operator's DAC write and a calibration stop the steering; HM 0 holds; a reset relearns\n");
    reset_world(1000u);
    run(50.0 * 3600.0);
    gCtrl.holdover_mode = true;
    const double pin0 = s_pin;
    run(1200.0);
    CHECK(OUT_SERIAL.count("the model steers the DAC") == 1, "steering");
    const double own = s_pin - pin0;                   /* the model's own move so far */
    s_pin += 37.0;                                      /* SP 24037 from the CLI */
    const int w = s_model_writes;
    run(180.0);
    CHECK(OUT_SERIAL.count("steering stopped (something else moved the DAC)") == 1, "an SP stops it");
    CHECK(OUT_SERIAL.count("steering stopped (something else moved the DAC); the DAC stays where it is (model move") == 1,
          "...said in full, not cut short");
    CHECK(s_model_writes == w, "...and the model writes nothing more");
    gCtrl.holdover_mode = false; run(2.0);
    CHECK(fabs(s_rebased - own) < 1e-9, "the model's own move is still handed over, the SP's is not (%+.3f of %+.3f)",
          s_rebased, own);

    run(3600.0);
    gCtrl.holdover_mode = true; run(120.0);
    g_calib_active = true; run(120.0);
    CHECK(OUT_SERIAL.count("steering stopped (calibration running)") == 1, "a calibration stops it");
    g_calib_active = false; gCtrl.holdover_mode = false; run(3600.0);

    g_hm_mode = HM_MODE_OFF;
    gCtrl.holdover_mode = true; const int w2 = s_model_writes; run(600.0);
    CHECK(OUT_SERIAL.count("DAC held where the loop left it (model: HM 0)") == 1, "HM 0: held, and says why");
    CHECK(s_model_writes == w2, "...nothing written");
    gCtrl.holdover_mode = false; g_hm_mode = HM_MODE_AUTO; run(60.0);

    hm_request_reset("test");
    run(120.0);
    CHECK(OUT_SERIAL.count("Holdover model: learning from scratch (test)") == 1, "a reset is said");
    CHECK(!strcmp(hm_state_word(), "LEARN"), "...and it learns again (%s)", hm_state_word());
}

static void scenario_unlocked(void)
{
    printf("minutes without lock are not learned; another algorithm is not steered\n");
    reset_world(1000u);
    s_locked = false;
    run(30.0 * 3600.0);
    CHECK(!strcmp(hm_state_word(), "LEARN"), "30 h unlocked: nothing learned (%s)", hm_state_word());
    s_locked = true;
    run(50.0 * 3600.0);
    gCtrl.active_algo = 9u;
    gCtrl.holdover_mode = true; const int w = s_model_writes; run(600.0);
    CHECK(OUT_SERIAL.count("model: the loop is not 10-13") == 1 && s_model_writes == w,
          "algorithm 9 keeps its own holdover");
}

static void scenario_inputs(void)
{
    printf("a PO change in a holdover is not weather; a pressure sensor stuck far off stops the steering\n");
    reset_world(1000u);
    run(50.0 * 3600.0);
    gCtrl.holdover_mode = true;
    run(600.0);
    CHECK(OUT_SERIAL.count("the model steers the DAC") == 1, "steering");
    g_pressure_offset = 0.0f;                           /* PO 0: the display drops 12.3 hPa */
    run(1200.0);
    CHECK(OUT_SERIAL.count("steering stopped") == 0, "PO is taken out of the model's pressure: still steering");
    s_p_stuck = true; s_p_stuck_v = 1050.0f;             /* the BMP280 reads a constant, in range */
    const int w = s_model_writes;
    run(180.0);
    CHECK(OUT_SERIAL.count("steering stopped (the pressure input jumped") == 1, "a pressure that jumps stops the steering");
    CHECK(s_model_writes <= w + 1, "...and nothing more is written");
    gCtrl.holdover_mode = false; run(2.0);
}

static void scenario_no_ct(void)
{
    printf("a board without CT: no gain, LSB*h instead of us, and HM 2 still steers\n");
    reset_world(1000u);
    g_pid[7].Kp = 1000.0;                                /* the compiled value: CT never ran */
    CHECK(gain_per_lsb() == 0.0, "the compiled Kp is no gain (%g)", gain_per_lsb());
    g_hm_mode = HM_MODE_ON;
    run(31.0 * 3600.0);                                  /* 24 h, then shadows with 2 h and 6 h results */
    gCtrl.holdover_mode = true;
    run(120.0);
    const std::string *l = OUT_SERIAL.last("Holdover: the model steers the DAC");
    CHECK(l && l->find("(no CT)") != std::string::npos && l->back() == ')', "steers, in LSB*h, and the line is whole (%s)",
          l ? l->c_str() : "-");
    gCtrl.holdover_mode = false; g_hm_mode = HM_MODE_AUTO;
    g_pid[7].Kp = 0.40 / (G * 1e7);
    CHECK(gain_per_lsb() > 0.0, "CT's Kp is a gain");
}

/* The HM report's lagged inputs (build 72): each with its unit, the way the
 * fit lines give theirs - "AHT 44.74" on Dan Wiering's board had none. */
static std::vector<std::string> s_rep;
static void rep_put(const char *l) { s_rep.push_back(l); }
static const std::string *rep_line(const char *head)
{
    for (const std::string &l : s_rep) if (l.find(head) != std::string::npos) return &l;
    return nullptr;
}
static bool ends_with(const std::string *l, const char *tail)
{
    const size_t n = strlen(tail);
    return l && l->size() >= n && l->compare(l->size() - n, n, tail) == 0;
}
static void scenario_report(void)
{
    printf("the report: each lagged input with its unit, and with no second input the pressure alone\n");
    reset_world(1000u);
    run(30.0 * 3600.0);
    s_rep.clear(); hm_report(rep_put);
    const std::string *l = rep_line("  lagged now: ");
    CHECK(l && l->find(" hPa, BMP ") != std::string::npos && ends_with(l, " C"), "BMP: degrees C (%s)", l ? l->c_str() : "-");
    l = rep_line("    BMP ");
    CHECK(l && l->find(" LSB/C  = ") != std::string::npos && ends_with(l, "/C"), "...as in its fit line (%s)", l ? l->c_str() : "-");

    s_ina = true; g_ina_curr = 412.0f;
    g_hm_xsrc = HM_X_INA; hm_request_reset("its inputs changed");
    run(600.0);
    s_rep.clear(); hm_report(rep_put);
    l = rep_line("  lagged now: ");
    CHECK(l && l->find(" hPa, INA 412.00 mA") != std::string::npos && ends_with(l, " mA"), "INA: mA (%s)", l ? l->c_str() : "-");

    g_hm_xsrc = HM_X_NONE; hm_request_reset("its inputs changed");
    run(600.0);
    s_rep.clear(); hm_report(rep_put);
    l = rep_line("  lagged now: ");
    CHECK(l && ends_with(l, " hPa") && l->find("OFF") == std::string::npos, "no second input: the pressure alone (%s)",
          l ? l->c_str() : "-");
    CHECK(l && l->find("- hPa") == std::string::npos, "...and no unit after a missing value");
    g_hm_xsrc = HM_X_BMP; s_ina = false;
}

/* What cuts a virtual holdover short (build 73): anything that stops the
 * learning. Build 72's report said "by a lost lock" for every one, so an MH
 * before the model had earned its holdover - Dan Wiering's question - would
 * have read as a lost lock. */
static void scenario_cut_short(void)
{
    printf("an MH, TEST and a calibration each cut a running virtual holdover short, and the report names them\n");
    reset_world(1000u);
    run(25.0 * 3600.0);                                  /* trained at 24 h: the first one is running */
    CHECK(s_m.sh_started == 1u && s_m.sh_aborted == 0u, "one virtual holdover running at 25 h (%u started, %u cut short)",
          (unsigned)s_m.sh_started, (unsigned)s_m.sh_aborted);
    gCtrl.holdover_mode = true; run(600.0); gCtrl.holdover_mode = false;      /* MH ... MD */
    CHECK(s_m.sh_aborted == 1u, "an MH cuts it short (%u)", (unsigned)s_m.sh_aborted);
    run(2.5 * 3600.0);                                   /* half an hour of settling; the next one at 27 h */
    CHECK(s_m.sh_started == 2u, "the next one starts (%u)", (unsigned)s_m.sh_started);
    g_test_mode = true; run(600.0); g_test_mode = false;                       /* TEST ON ... TEST OFF */
    CHECK(s_m.sh_aborted == 2u, "TEST cuts it short (%u)", (unsigned)s_m.sh_aborted);
    run(3.0 * 3600.0);
    CHECK(s_m.sh_started == 3u, "...and the next one starts (%u)", (unsigned)s_m.sh_started);
    g_calib_active = true; run(300.0); g_calib_active = false;                 /* a CT */
    CHECK(s_m.sh_aborted == 3u, "a calibration cuts it short (%u)", (unsigned)s_m.sh_aborted);
    s_rep.clear(); hm_report(rep_put);
    const std::string *l = rep_line("  virtual holdovers: ");
    CHECK(l && *l == "  virtual holdovers: 3 started, 3 cut short (lost lock, holdover, test or calibration)",
          "the report names what cuts one short (%s)", l ? l->c_str() : "-");
}

/* Each scenario in its own process: the file keeps its state in statics. */
#include <sys/wait.h>
#include <unistd.h>
static void scenario_test_mode(void)
{
    printf("test mode: the steering stops and comes back at TEST OFF, a holdover begun in it is steered after it, nothing is learned, then half an hour of settling\n");
    reset_world(1000u);
    run(50.0 * 3600.0);
    gCtrl.holdover_mode = true; run(1200.0);
    CHECK(OUT_SERIAL.count("the model steers the DAC") == 1, "steering");
    int w = s_model_writes;
    g_test_mode = true; run(120.0);
    CHECK(OUT_SERIAL.count("steering stopped (test mode)") == 1, "TEST stops it");
    CHECK(s_model_writes == w, "...and the model writes nothing more");
    g_test_mode = false; run(600.0);
    CHECK(OUT_SERIAL.count("the model steers the DAC") == 2 && s_model_writes > w,
          "TEST OFF in the same holdover: the model steers again");
    g_test_mode = true; run(60.0);
    gCtrl.holdover_mode = false; run(60.0);
    w = s_model_writes;
    gCtrl.holdover_mode = true; run(600.0);
    CHECK(OUT_SERIAL.count("DAC held where it is (model: test mode)") == 1 && s_model_writes == w,
          "a holdover begun in test mode is not steered, and says why");
    g_test_mode = false; run(600.0);
    CHECK(OUT_SERIAL.count("the model steers the DAC") == 3 && s_model_writes > w,
          "...and is steered once the test ends");
    g_test_mode = true; run(60.0);
    gCtrl.holdover_mode = false; run(40.0 * 60.0);
    const uint32_t n0 = s_m.nlearn;
    run(3600.0);
    CHECK(s_m.nlearn == n0, "nothing learned in test mode (%u minutes)", (unsigned)(s_m.nlearn - n0));
    g_test_mode = false;
    run(29.0 * 60.0);
    CHECK(s_m.nlearn == n0, "...nor in the half hour after it (%u minutes)", (unsigned)(s_m.nlearn - n0));
    run(5.0 * 60.0);
    CHECK(s_m.nlearn > n0, "...then learning again");
}
static void wrap_learn(void) { scenario_learn_and_steer(0xFFFFFFFFu - 30u * 3600u * 1000u); }
static void plain_learn(void) { scenario_learn_and_steer(1000u); }
int main()
{
    void (*sc[])(void) = { plain_learn, wrap_learn, scenario_stops, scenario_unlocked, scenario_inputs, scenario_no_ct,
                           scenario_test_mode, scenario_report, scenario_cut_short };
    int pass = 0, total = 0;
    for (auto fn : sc) {
        int fd[2];
        if (pipe(fd) != 0) return 2;
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            fn();
            if (g_fail) OUT_SERIAL.dump();
            fflush(stdout);
            int r[2] = { g_pass, g_fail };
            if (write(fd[1], r, sizeof r) != (ssize_t)sizeof r) _exit(2);
            _exit(0);
        }
        int r[2] = { 0, 1 };
        if (read(fd[0], r, sizeof r) != (ssize_t)sizeof r) { r[0] = 0; r[1] = 1; }
        waitpid(pid, nullptr, 0);
        close(fd[0]); close(fd[1]);
        pass += r[0]; total += r[0] + r[1];
    }
    printf("holdglue: %d/%d\n", pass, total);
    return pass == total ? 0 : 1;
}
