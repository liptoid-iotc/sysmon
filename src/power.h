#ifndef SYSMON_POWER_H
#define SYSMON_POWER_H

#include "common.h"

void power_init(void);
void power_sample(power_stats_t *stats);

#endif
