/* hmglue/gpsdo_state.h - the shared state gpsdo_holdmodel.cpp reads. */
#pragma once
#include <cstdint>
#include "Arduino.h"
typedef struct { bool holdover_mode; uint8_t active_algo; uint16_t pwm_output; } CtrlData_t;
extern CtrlData_t gCtrl;
extern SemaphoreHandle_t xCtrlMutex;
extern float g_bmp_temp, g_bmp_pres, g_aht_temp, g_aht_humi, g_ina_volt, g_ina_curr, g_lm75_temp;
enum { SENS_BMP = 0, SENS_AHT = 1, SENS_INA = 2, SENS_LM75 = 3 };
bool sensors_present(uint8_t which);
extern volatile bool g_calib_active;
extern volatile bool g_test_mode;
bool ltic_quiet_now(void);
