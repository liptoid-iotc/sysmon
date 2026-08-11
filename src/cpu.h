#ifndef SYSMON_CPU_H
#define SYSMON_CPU_H

#include "common.h"

/* Initialize internal previous-sample buffers. Call once at startup. */
void cpu_init(void);

/* Sample /proc/stat, /proc/cpuinfo (freq), and hwmon (temp) and fill stats. */
void cpu_sample(cpu_stats_t *stats);

#endif
