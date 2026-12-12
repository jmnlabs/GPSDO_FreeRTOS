/* hmglue/gpsdo_dac.h - the pin, kept by the test. */
#pragma once
#include <cstdint>
void     gpsdo_dac_write16f(double v16);
double   gpsdo_dac_last16f(void);
uint16_t gpsdo_dac_last16(void);
