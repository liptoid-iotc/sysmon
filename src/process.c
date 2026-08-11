#include "process.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <ctype.h>
#include <unistd.h>
#include <pwd.h>
#include <sys/types.h>
#include <time.h>

typedef struct {
    int pid;
    unsigned long long utime, stime;
} prev_cpu_t;

static prev_cpu_t g_prev[MAX_PROCESSES];
static int g_prev_count = 0;
static struct timespec g_prev_ts;
static long g_hz = 0;
static int inited = 0;

void process_init(void) {
    g_prev_count = 0;
    g_hz = sysconf(_SC_CLK_TCK);
    if (g_hz <= 0) g_hz = 100;
    clock_gettime(CLOCK_MONOTONIC, &g_prev_ts);
    inited = 1;
}

static unsigned long long find_prev_ticks(int pid) {
    for (int i = 0; i < g_prev_count; i++)
        if (g_prev[i].pid == pid) return g_prev[i].utime + g_prev[i].stime;
    return (unsigned long long)-1; /* sentinel: not found */
}

static const char *username_for_uid(uid_t uid) {
    struct passwd *pw = getpwuid(uid);
    return pw ? pw->pw_name : "?";
}

static void read_io_bytes(int pid, unsigned long long *rd, unsigned long long *wr) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/io", pid);
    FILE *f = fopen(path, "r");
    *rd = 0; *wr = 0;
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, "read_bytes:", 11)) sscanf(line + 11, "%llu", rd);
        else if (!strncmp(line, "write_bytes:", 12)) sscanf(line + 12, "%llu", wr);
    }
    fclose(f);
}

static void read_cmdline(int pid, char *out, size_t outlen) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/cmdline", pid);
    FILE *f = fopen(path, "r");
    out[0] = '\0';
    if (!f) return;
    size_t n = fread(out, 1, outlen - 1, f);
    fclose(f);
    if (n == 0) return;
    out[n] = '\0';
    for (size_t i = 0; i < n - 1; i++)
        if (out[i] == '\0') out[i] = ' ';
}

void process_sample(process_list_t *list, int n_cores) {
    if (!inited) process_init();
    if (n_cores < 1) n_cores = 1;

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double dt = (now.tv_sec - g_prev_ts.tv_sec) + (now.tv_nsec - g_prev_ts.tv_nsec) / 1e9;
    if (dt <= 0) dt = 1.0;

    DIR *d = opendir("/proc");
    if (!d) { list->count = 0; return; }

    prev_cpu_t *new_prev = malloc(sizeof(prev_cpu_t) * MAX_PROCESSES);
    int new_prev_count = 0;
    int count = 0;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && count < MAX_PROCESSES) {
        if (!isdigit((unsigned char)ent->d_name[0])) continue;
        int pid = atoi(ent->d_name);

        char statpath[64];
        snprintf(statpath, sizeof(statpath), "/proc/%d/stat", pid);
        FILE *sf = fopen(statpath, "r");
        if (!sf) continue;

        char buf[1024];
        size_t n = fread(buf, 1, sizeof(buf) - 1, sf);
        fclose(sf);
        if (n == 0) continue;
        buf[n] = '\0';

        /* comm is in parens and may contain spaces; find last ')' */
        char *lp = strchr(buf, '(');
        char *rp = strrchr(buf, ')');
        if (!lp || !rp) continue;

        char comm[MAX_NAME_LEN];
        size_t clen = (size_t)(rp - lp - 1);
        if (clen >= sizeof(comm)) clen = sizeof(comm) - 1;
        strncpy(comm, lp + 1, clen);
        comm[clen] = '\0';

        /* Fields after ') ' (0-indexed): state(0) ppid(1) pgrp(2) session(3)
           tty_nr(4) tpgid(5) flags(6) minflt(7) cminflt(8) majflt(9)
           cmajflt(10) utime(11) stime(12) cutime(13) cstime(14) priority(15)
           nice(16) num_threads(17) ...
           Tokenize manually (safer than a scanf with mixed int/long long
           destinations, which risks writing the wrong width). */
        char state = '?';
        int ppid = 0;
        unsigned long long utime = 0, stime = 0;
        long priority = 0, nice_ = 0, num_threads = 0;
        {
            char fieldbuf[768];
            strncpy(fieldbuf, rp + 2, sizeof(fieldbuf) - 1);
            fieldbuf[sizeof(fieldbuf) - 1] = '\0';
            char *save = NULL;
            char *tok = strtok_r(fieldbuf, " \t\n", &save);
            int idx = 0;
            while (tok) {
                switch (idx) {
                    case 0: state = tok[0]; break;
                    case 1: ppid = atoi(tok); break;
                    case 11: utime = strtoull(tok, NULL, 10); break;
                    case 12: stime = strtoull(tok, NULL, 10); break;
                    case 15: priority = strtol(tok, NULL, 10); break;
                    case 16: nice_ = strtol(tok, NULL, 10); break;
                    case 17: num_threads = strtol(tok, NULL, 10); break;
                }
                tok = strtok_r(NULL, " \t\n", &save);
                idx++;
            }
        }

        process_t *p = &list->procs[count];
        p->pid = pid;
        p->ppid = ppid;
        strncpy(p->name, comm, sizeof(p->name) - 1);
        p->state = state;
        p->priority = (int)priority;
        p->nice = (int)nice_;
        p->threads = (int)num_threads;

        unsigned long long prev_ticks = find_prev_ticks(pid);
        unsigned long long cur_ticks = utime + stime;
        if (prev_ticks != (unsigned long long)-1 && dt > 0) {
            double delta_secs = (cur_ticks - prev_ticks) / (double)g_hz;
            p->cpu_pct = (delta_secs / dt) * 100.0 / n_cores;
            if (p->cpu_pct < 0) p->cpu_pct = 0;
        } else {
            p->cpu_pct = 0;
        }

        if (new_prev_count < MAX_PROCESSES) {
            new_prev[new_prev_count].pid = pid;
            new_prev[new_prev_count].utime = utime;
            new_prev[new_prev_count].stime = stime;
            new_prev_count++;
        }

        /* memory from statm: size resident shared ... (pages) */
        char statmpath[64];
        snprintf(statmpath, sizeof(statmpath), "/proc/%d/statm", pid);
        FILE *mf = fopen(statmpath, "r");
        p->vsz_kb = 0; p->rss_kb = 0;
        if (mf) {
            unsigned long long vsz_pages = 0, rss_pages = 0;
            if (fscanf(mf, "%llu %llu", &vsz_pages, &rss_pages) == 2) {
                long pagesize = sysconf(_SC_PAGESIZE);
                p->vsz_kb = vsz_pages * pagesize / 1024;
                p->rss_kb = rss_pages * pagesize / 1024;
            }
            fclose(mf);
        }

        /* owner */
        char statuspath[64];
        snprintf(statuspath, sizeof(statuspath), "/proc/%d/status", pid);
        FILE *stf = fopen(statuspath, "r");
        p->user[0] = '\0';
        if (stf) {
            char line[256];
            while (fgets(line, sizeof(line), stf)) {
                if (!strncmp(line, "Uid:", 4)) {
                    uid_t uid;
                    sscanf(line + 4, "%u", &uid);
                    strncpy(p->user, username_for_uid(uid), sizeof(p->user) - 1);
                    break;
                }
            }
            fclose(stf);
        }

        read_io_bytes(pid, &p->read_bytes, &p->write_bytes);
        read_cmdline(pid, p->cmdline, sizeof(p->cmdline));
        if (p->cmdline[0] == '\0') {
            char namecopy[MAX_NAME_LEN];
            strncpy(namecopy, p->name, sizeof(namecopy) - 1);
            namecopy[sizeof(namecopy) - 1] = '\0';
            snprintf(p->cmdline, sizeof(p->cmdline), "[%s]", namecopy);
        }

        count++;
    }
    closedir(d);

    list->count = count;

    memcpy(g_prev, new_prev, sizeof(prev_cpu_t) * new_prev_count);
    g_prev_count = new_prev_count;
    free(new_prev);
    g_prev_ts = now;
}
