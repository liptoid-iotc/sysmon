#include "cpu.h"
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <stdlib.h>

static cpu_raw_t prev_total;
static cpu_raw_t prev_core[MAX_CORES];
static int inited = 0;

static unsigned long long cpu_busy(const cpu_raw_t *c) {
    return c->user + c->nice + c->system + c->irq + c->softirq + c->steal;
}
static unsigned long long cpu_total(const cpu_raw_t *c) {
    return cpu_busy(c) + c->idle + c->iowait;
}

static int parse_stat_line(const char *line, cpu_raw_t *out) {
    /* line already past the "cpuN " / "cpu " token */
    unsigned long long user, nice_, system, idle, iowait, irq, softirq, steal;
    int n = sscanf(line, "%llu %llu %llu %llu %llu %llu %llu %llu",
                   &user, &nice_, &system, &idle, &iowait, &irq, &softirq, &steal);
    if (n < 4) return 0;
    if (n < 5) iowait = 0;
    if (n < 6) irq = 0;
    if (n < 7) softirq = 0;
    if (n < 8) steal = 0;
    out->user = user; out->nice = nice_; out->system = system; out->idle = idle;
    out->iowait = iowait; out->irq = irq; out->softirq = softirq; out->steal = steal;
    return 1;
}

void cpu_init(void) {
    memset(&prev_total, 0, sizeof(prev_total));
    memset(prev_core, 0, sizeof(prev_core));
    inited = 1;
}

static double read_core_freq_mhz(int core_idx) {
    char path[128];
    snprintf(path, sizeof(path),
             "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", core_idx);
    FILE *f = fopen(path, "r");
    if (!f) return -1.0;
    long khz = 0;
    if (fscanf(f, "%ld", &khz) != 1) { fclose(f); return -1.0; }
    fclose(f);
    return khz / 1000.0;
}

static double read_package_temp(void) {
    /* Search hwmon for a coretemp/k10temp "package" or first temp input. */
    DIR *d = opendir("/sys/class/hwmon");
    if (!d) return -1.0;
    struct dirent *ent;
    double result = -1.0;
    char namebuf[64];
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char namepath[320];
        snprintf(namepath, sizeof(namepath), "/sys/class/hwmon/%s/name", ent->d_name);
        FILE *nf = fopen(namepath, "r");
        if (!nf) continue;
        if (!fgets(namebuf, sizeof(namebuf), nf)) { fclose(nf); continue; }
        fclose(nf);
        if (strstr(namebuf, "coretemp") || strstr(namebuf, "k10temp") || strstr(namebuf, "zenpower")) {
            char inpath[320];
            for (int i = 1; i <= 8; i++) {
                snprintf(inpath, sizeof(inpath),
                         "/sys/class/hwmon/%s/temp%d_input", ent->d_name, i);
                FILE *tf = fopen(inpath, "r");
                if (!tf) continue;
                long milli = 0;
                if (fscanf(tf, "%ld", &milli) == 1) {
                    result = milli / 1000.0;
                    fclose(tf);
                    break;
                }
                fclose(tf);
            }
            if (result > -1.0) break;
        }
    }
    closedir(d);
    return result;
}

void cpu_sample(cpu_stats_t *stats) {
    if (!inited) cpu_init();

    FILE *f = fopen("/proc/stat", "r");
    if (!f) { memset(stats, 0, sizeof(*stats)); return; }

    char line[512];
    int core_count = 0;

    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "cpu", 3) != 0) break;

        if (line[3] == ' ') {
            /* aggregate line: "cpu  ..." */
            cpu_raw_t cur;
            if (parse_stat_line(line + 4, &cur)) {
                unsigned long long dbusy = cpu_busy(&cur) - cpu_busy(&prev_total);
                unsigned long long dtotal = cpu_total(&cur) - cpu_total(&prev_total);
                stats->usage_pct = (dtotal > 0) ? (100.0 * dbusy / dtotal) : 0.0;
                prev_total = cur;
            }
        } else {
            int idx = -1;
            char *sp = strchr(line, ' ');
            if (sp) {
                sscanf(line + 3, "%d", &idx);
                if (idx >= 0 && idx < MAX_CORES) {
                    cpu_raw_t cur;
                    if (parse_stat_line(sp + 1, &cur)) {
                        unsigned long long dbusy = cpu_busy(&cur) - cpu_busy(&prev_core[idx]);
                        unsigned long long dtotal = cpu_total(&cur) - cpu_total(&prev_core[idx]);
                        stats->per_core_pct[idx] = (dtotal > 0) ? (100.0 * dbusy / dtotal) : 0.0;
                        prev_core[idx] = cur;
                        stats->freq_mhz[idx] = read_core_freq_mhz(idx);
                        core_count++;
                    }
                }
            }
        }
    }
    fclose(f);

    stats->core_count = core_count;
    stats->temp_c = read_package_temp();

    stats->history[stats->history_head] = stats->usage_pct;
    stats->history_head = (stats->history_head + 1) % HISTORY_LEN;
}
