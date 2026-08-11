#include "mem.h"
#include <stdio.h>
#include <string.h>

static unsigned long long get_val(const char *line) {
    unsigned long long v = 0;
    sscanf(strchr(line, ':') + 1, "%llu", &v);
    return v;
}

void mem_sample(mem_stats_t *stats) {
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return;

    char line[256];
    unsigned long long total = 0, free_ = 0, avail = 0, buffers = 0, cached = 0;
    unsigned long long swap_total = 0, swap_free = 0;

    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "MemTotal:", 9)) total = get_val(line);
        else if (!strncmp(line, "MemFree:", 8)) free_ = get_val(line);
        else if (!strncmp(line, "MemAvailable:", 13)) avail = get_val(line);
        else if (!strncmp(line, "Buffers:", 8)) buffers = get_val(line);
        else if (!strncmp(line, "Cached:", 7)) cached = get_val(line);
        else if (!strncmp(line, "SwapTotal:", 10)) swap_total = get_val(line);
        else if (!strncmp(line, "SwapFree:", 9)) swap_free = get_val(line);
    }
    fclose(f);

    stats->total_kb = total;
    stats->free_kb = free_;
    stats->available_kb = avail ? avail : free_;
    stats->buffers_kb = buffers;
    stats->cached_kb = cached;
    stats->used_kb = total > stats->available_kb ? total - stats->available_kb : 0;
    stats->swap_total_kb = swap_total;
    stats->swap_used_kb = swap_total > swap_free ? swap_total - swap_free : 0;
    stats->usage_pct = total > 0 ? (100.0 * stats->used_kb / total) : 0.0;

    stats->history[stats->history_head] = stats->usage_pct;
    stats->history_head = (stats->history_head + 1) % HISTORY_LEN;
}
