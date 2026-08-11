#ifndef SYSMON_PROCESS_H
#define SYSMON_PROCESS_H

#include "common.h"

void process_init(void);
/* n_cores is used to normalize CPU% the way top/btop do (100% = 1 core) */
void process_sample(process_list_t *list, int n_cores);

#endif
