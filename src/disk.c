#include "disk.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static unsigned long long prev_read[MAX_DISKS];
static unsigned long long prev_write[MAX_DISKS];
static char prev_names[MAX_DISKS][64];
static int prev_count = 0;
static struct timespec prev_ts;
static int inited = 0;

static int should_skip(const char *name) {
    if (!strncmp(name, "loop", 4)) return 1;
    if (!strncmp(name, "ram", 3)) return 1;
    return 0;
}

void disk_init(void) {
    memset(prev_read, 0, sizeof(prev_read));
    memset(prev_write, 0, sizeof(prev_write));
    memset(prev_names, 0, sizeof(prev_names));
    prev_count = 0;
    clock_gettime(CLOCK_MONOTONIC, &prev_ts);
    inited = 1;
}

void disk_sample(disk_all_t *stats) {
    if (!inited) disk_init();

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double dt = (now.tv_sec - prev_ts.tv_sec) + (now.tv_nsec - prev_ts.tv_nsec) / 1e9;
    if (dt <= 0) dt = 1.0;

    FILE *f = fopen("/proc/diskstats", "r");
    if (!f) return;

    char line[512];
    int count = 0;
    double total_read_bps = 0, total_write_bps = 0;

    while (fgets(line, sizeof(line), f) && count < MAX_DISKS) {
        unsigned major, minor;
        char name[64];
        unsigned long long rd_ios, rd_merges, rd_sectors, rd_ticks;
        unsigned long long wr_ios, wr_merges, wr_sectors, wr_ticks;

        int n = sscanf(line, "%u %u %63s %llu %llu %llu %llu %llu %llu %llu %llu",
                        &major, &minor, name,
                        &rd_ios, &rd_merges, &rd_sectors, &rd_ticks,
                        &wr_ios, &wr_merges, &wr_sectors, &wr_ticks);
        if (n < 11) continue;
        if (should_skip(name)) continue;
        /* skip partitions (keep whole disks only): heuristic - name ends in digit
           AND a shorter prefix exists earlier in this pass is complex; instead
           just include everything except loop/ram - partitions are still useful info */

        disk_stats_t *ds = &stats->disks[count];
        strncpy(ds->name, name, sizeof(ds->name) - 1);
        ds->read_sectors = rd_sectors;
        ds->write_sectors = wr_sectors;

        double rbps = 0, wbps = 0;
        for (int i = 0; i < prev_count; i++) {
            if (!strcmp(prev_names[i], name)) {
                unsigned long long dr = rd_sectors >= prev_read[i] ? rd_sectors - prev_read[i] : 0;
                unsigned long long dw = wr_sectors >= prev_write[i] ? wr_sectors - prev_write[i] : 0;
                rbps = (dr * 512.0) / dt;
                wbps = (dw * 512.0) / dt;
                break;
            }
        }
        ds->read_bps = rbps;
        ds->write_bps = wbps;
        total_read_bps += rbps;
        total_write_bps += wbps;

        strncpy(prev_names[count], name, sizeof(prev_names[count]) - 1);
        prev_read[count] = rd_sectors;
        prev_write[count] = wr_sectors;

        count++;
    }
    fclose(f);

    stats->count = count;
    prev_count = count;
    prev_ts = now;

    stats->total_read_history[stats->history_head] = total_read_bps;
    stats->total_write_history[stats->history_head] = total_write_bps;
    stats->history_head = (stats->history_head + 1) % HISTORY_LEN;
}
