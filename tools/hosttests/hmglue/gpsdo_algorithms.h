/* hmglue/gpsdo_algorithms.h - CT's gain and the hand-over after a holdover. */
#pragma once
typedef struct { double Kp, Ki, Kd, I_LIMIT; } PidParams_t;
extern PidParams_t g_pid[10];
void algo_holdover_rebase(double delta_lsb);
