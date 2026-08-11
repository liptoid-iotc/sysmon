#include "net.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static unsigned long long prev_rx[MAX_NET_IFACES];
static unsigned long long prev_tx[MAX_NET_IFACES];
static char prev_names[MAX_NET_IFACES][64];
static int prev_count = 0;
static struct timespec prev_ts;
static int inited = 0;

void net_init(void) {
    memset(prev_rx, 0, sizeof(prev_rx));
    memset(prev_tx, 0, sizeof(prev_tx));
    memset(prev_names, 0, sizeof(prev_names));
    prev_count = 0;
    clock_gettime(CLOCK_MONOTONIC, &prev_ts);
    inited = 1;
}

void net_sample(net_all_t *stats) {
    if (!inited) net_init();

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    double dt = (now.tv_sec - prev_ts.tv_sec) + (now.tv_nsec - prev_ts.tv_nsec) / 1e9;
    if (dt <= 0) dt = 1.0;

    FILE *f = fopen("/proc/net/dev", "r");
    if (!f) return;

    char line[512];
    int lineno = 0;
    int count = 0;
    double total_rx_bps = 0, total_tx_bps = 0;

    while (fgets(line, sizeof(line), f) && count < MAX_NET_IFACES) {
        lineno++;
        if (lineno <= 2) continue; /* header lines */

        char name[64];
        unsigned long long rx_bytes, rx_packets, rx_errs, rx_drop, rx_fifo, rx_frame, rx_compressed, rx_multicast;
        unsigned long long tx_bytes;

        char *colon = strchr(line, ':');
        if (!colon) continue;
        *colon = '\0';
        char *p = line;
        while (*p == ' ') p++;
        strncpy(name, p, sizeof(name) - 1);
        name[sizeof(name)-1] = '\0';

        int n = sscanf(colon + 1, "%llu %llu %llu %llu %llu %llu %llu %llu %llu",
                        &rx_bytes, &rx_packets, &rx_errs, &rx_drop, &rx_fifo,
                        &rx_frame, &rx_compressed, &rx_multicast, &tx_bytes);
        if (n < 9) continue;
        if (!strcmp(name, "lo")) continue; /* skip loopback */

        net_iface_t *ni = &stats->ifaces[count];
        strncpy(ni->name, name, sizeof(ni->name) - 1);
        ni->rx_bytes = rx_bytes;
        ni->tx_bytes = tx_bytes;

        double rbps = 0, tbps = 0;
        for (int i = 0; i < prev_count; i++) {
            if (!strcmp(prev_names[i], name)) {
                unsigned long long dr = rx_bytes >= prev_rx[i] ? rx_bytes - prev_rx[i] : 0;
                unsigned long long dt_ = tx_bytes >= prev_tx[i] ? tx_bytes - prev_tx[i] : 0;
                rbps = dr / dt;
                tbps = dt_ / dt;
                break;
            }
        }
        ni->rx_bps = rbps;
        ni->tx_bps = tbps;
        total_rx_bps += rbps;
        total_tx_bps += tbps;

        strncpy(prev_names[count], name, sizeof(prev_names[count]) - 1);
        prev_rx[count] = rx_bytes;
        prev_tx[count] = tx_bytes;
        count++;
    }
    fclose(f);

    stats->count = count;
    prev_count = count;
    prev_ts = now;

    stats->total_rx_history[stats->history_head] = total_rx_bps;
    stats->total_tx_history[stats->history_head] = total_tx_bps;
    stats->history_head = (stats->history_head + 1) % HISTORY_LEN;
}
