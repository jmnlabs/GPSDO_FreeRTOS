/* gnglue/gpsdo_state.h - the survey-in flag and the PPS edge's window that
 * gpsdo_gnss.cpp stands back for. */
#pragma once
#include "Arduino.h"
extern volatile bool g_svin_pending;
bool ltic_quiet_now(void);
