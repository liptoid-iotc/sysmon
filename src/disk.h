#ifndef SYSMON_DISK_H
#define SYSMON_DISK_H

#include "common.h"

void disk_init(void);
void disk_sample(disk_all_t *stats);

#endif
