#include "power.h"
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <time.h>

#define RAPL_BASE "/sys/class/powercap"

static long long prev_pkg_uj = -1, prev_core_uj = -1, prev_dram_uj = -1;
static struct timespec prev_ts;
static int have_rapl = 0;
static char pkg_path[320] = {0}, core_path[320] = {0}, dram_path[320] = {0};

static long long read_energy_uj(const char *dir) {
    char path[300];
    snprintf(path, sizeof(path), "%s/energy_uj", dir);
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    long long v = -1;
    if (fscanf(f, "%lld", &v) != 1) v = -1;
    fclose(f);
    return v;
}

static void find_rapl_paths(void) {
    DIR *d = opendir(RAPL_BASE);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strncmp(ent->d_name, "intel-rapl:", 11) != 0) continue;
        /* skip subdomains like intel-rapl:0:0 for the package match */
        char namep[320], namebuf[64];
        snprintf(namep, sizeof(namep), "%s/%s/name", RAPL_BASE, ent->d_name);
        FILE *f = fopen(namep, "r");
        if (!f) continue;
        if (!fgets(namebuf, sizeof(namebuf), f)) { fclose(f); continue; }
        fclose(f);
        char full[320];
        snprintf(full, sizeof(full), "%s/%s", RAPL_BASE, ent->d_name);
        if (strstr(namebuf, "package")) {
            strncpy(pkg_path, full, sizeof(pkg_path) - 1);
        } else if (strstr(namebuf, "core")) {
            strncpy(core_path, full, sizeof(core_path) - 1);
        } else if (strstr(namebuf, "dram")) {
            strncpy(dram_path, full, sizeof(dram_path) - 1);
        }
    }
    closedir(d);
    have_rapl = pkg_path[0] != '\0';
}

static double read_voltage(void) {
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
        /* look for a vcore-ish sensor: coretemp doesn't expose voltage, but
           many boards expose it via nct6775/it87/k10temp 'in' inputs */
        char inpath[320];
        for (int i = 0; i <= 8; i++) {
            snprintf(inpath, sizeof(inpath), "/sys/class/hwmon/%s/in%d_input", ent->d_name, i);
            FILE *vf = fopen(inpath, "r");
            if (!vf) continue;
            long mv = 0;
            if (fscanf(vf, "%ld", &mv) == 1 && mv > 0 && mv < 20000) {
                result = mv / 1000.0;
                fclose(vf);
                break;
            }
            fclose(vf);
        }
        if (result > -1.0) break;
    }
    closedir(d);
    return result;
}

void power_init(void) {
    find_rapl_paths();
    clock_gettime(CLOCK_MONOTONIC, &prev_ts);
    if (have_rapl) {
        prev_pkg_uj = read_energy_uj(pkg_path);
        if (core_path[0]) prev_core_uj = read_energy_uj(core_path);
        if (dram_path[0]) prev_dram_uj = read_energy_uj(dram_path);
    }
}

void power_sample(power_stats_t *stats) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double dt = (now.tv_sec - prev_ts.tv_sec) + (now.tv_nsec - prev_ts.tv_nsec) / 1e9;
    if (dt <= 0) dt = 1.0;

    stats->package_watts = -1;
    stats->cores_watts = -1;
    stats->dram_watts = -1;
    stats->available = have_rapl;

    if (have_rapl) {
        long long cur_pkg = read_energy_uj(pkg_path);
        if (cur_pkg >= 0 && prev_pkg_uj >= 0) {
            long long delta = cur_pkg - prev_pkg_uj;
            if (delta < 0) delta += 1000000000LL; /* counter wraparound guard */
            stats->package_watts = (delta / 1e6) / dt;
        }
        prev_pkg_uj = cur_pkg;

        if (core_path[0]) {
            long long cur_core = read_energy_uj(core_path);
            if (cur_core >= 0 && prev_core_uj >= 0) {
                long long delta = cur_core - prev_core_uj;
                if (delta < 0) delta += 1000000000LL;
                stats->cores_watts = (delta / 1e6) / dt;
            }
            prev_core_uj = cur_core;
        }
        if (dram_path[0]) {
            long long cur_dram = read_energy_uj(dram_path);
            if (cur_dram >= 0 && prev_dram_uj >= 0) {
                long long delta = cur_dram - prev_dram_uj;
                if (delta < 0) delta += 1000000000LL;
                stats->dram_watts = (delta / 1e6) / dt;
            }
            prev_dram_uj = cur_dram;
        }
    }

    stats->voltage_v = read_voltage();
    prev_ts = now;

    stats->energy_history[stats->history_head] =
        stats->package_watts > 0 ? stats->package_watts : 0;
    stats->history_head = (stats->history_head + 1) % HISTORY_LEN;
}
