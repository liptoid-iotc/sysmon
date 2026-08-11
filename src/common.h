#ifndef SYSMON_COMMON_H
#define SYSMON_COMMON_H

#include <stdint.h>

#define MAX_CORES        128
#define MAX_PROCESSES    4096
#define MAX_DISKS        64
#define MAX_NET_IFACES   32
#define MAX_NAME_LEN     256
#define MAX_CMD_LEN      512
#define HISTORY_LEN       120   /* samples kept for graphs (~2 min @ 1s) */

/* ---------- CPU ---------- */
typedef struct {
    unsigned long long user, nice, system, idle, iowait, irq, softirq, steal;
} cpu_raw_t;

typedef struct {
    double   usage_pct;                 /* 0-100 aggregate */
    double   per_core_pct[MAX_CORES];   /* 0-100 per core */
    int      core_count;
    double   freq_mhz[MAX_CORES];       /* current scaling freq */
    double   temp_c;                    /* package temp, -1 if unknown */
    double   history[HISTORY_LEN];      /* ring buffer of aggregate usage */
    int      history_head;
} cpu_stats_t;

/* ---------- Power / Voltage ---------- */
typedef struct {
    int    available;        /* 1 if RAPL/hwmon power data found */
    double package_watts;    /* current package power draw */
    double cores_watts;      /* current core-domain power draw, -1 if n/a */
    double dram_watts;       /* -1 if n/a */
    double voltage_v;        /* core voltage, -1 if unknown */
    double energy_history[HISTORY_LEN];
    int    history_head;
} power_stats_t;

/* ---------- Memory ---------- */
typedef struct {
    unsigned long long total_kb, used_kb, free_kb, available_kb;
    unsigned long long cached_kb, buffers_kb;
    unsigned long long swap_total_kb, swap_used_kb;
    double usage_pct;
    double history[HISTORY_LEN];
    int    history_head;
} mem_stats_t;

/* ---------- Disk ---------- */
typedef struct {
    char name[64];
    unsigned long long read_sectors, write_sectors;
    double read_bps, write_bps;   /* bytes/sec, computed via delta */
} disk_stats_t;

typedef struct {
    disk_stats_t disks[MAX_DISKS];
    int count;
    double total_read_history[HISTORY_LEN];
    double total_write_history[HISTORY_LEN];
    int history_head;
} disk_all_t;

/* ---------- Network ---------- */
typedef struct {
    char name[64];
    unsigned long long rx_bytes, tx_bytes;
    double rx_bps, tx_bps;
} net_iface_t;

typedef struct {
    net_iface_t ifaces[MAX_NET_IFACES];
    int count;
    double total_rx_history[HISTORY_LEN];
    double total_tx_history[HISTORY_LEN];
    int history_head;
} net_all_t;

/* ---------- Process ---------- */
typedef struct {
    int    pid;
    int    ppid;
    char   name[MAX_NAME_LEN];
    char   cmdline[MAX_CMD_LEN];
    char   state;
    double cpu_pct;
    unsigned long long rss_kb;
    unsigned long long vsz_kb;
    int    threads;
    int    priority;
    int    nice;
    char   user[64];
    unsigned long long read_bytes;
    unsigned long long write_bytes;
} process_t;

typedef struct {
    process_t procs[MAX_PROCESSES];
    int count;
} process_list_t;

#endif /* SYSMON_COMMON_H */
