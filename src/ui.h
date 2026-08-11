#ifndef SYSMON_UI_H
#define SYSMON_UI_H

#include <gtk/gtk.h>
#include "common.h"

typedef struct {
    GtkWidget *window;

    /* Processes tab */
    GtkWidget      *proc_view;
    GtkListStore   *proc_store;
    GtkWidget      *proc_summary_label;

    /* Performance tab */
    GtkWidget *cpu_graph;
    GtkWidget *cpu_core_grid;
    GtkWidget *cpu_core_bars[MAX_CORES];
    GtkWidget *cpu_core_labels[MAX_CORES];
    GtkWidget *cpu_label_big;
    GtkWidget *cpu_label_detail;

    GtkWidget *mem_graph;
    GtkWidget *mem_label_big;
    GtkWidget *mem_label_detail;

    GtkWidget *disk_graph;
    GtkWidget *disk_label_big;
    GtkWidget *disk_label_detail;

    GtkWidget *net_graph;
    GtkWidget *net_label_big;
    GtkWidget *net_label_detail;

    /* Power tab */
    GtkWidget *power_graph;
    GtkWidget *power_label_big;
    GtkWidget *power_label_detail;
    GtkWidget *voltage_label;

    /* live data, updated each tick and read by the draw callbacks */
    cpu_stats_t    cpu;
    mem_stats_t    mem;
    disk_all_t     disk;
    net_all_t      net;
    power_stats_t  power;
    process_list_t proclist;
} AppWidgets;

GtkWidget *ui_build_window(GtkApplication *app, AppWidgets *aw);
void ui_refresh(AppWidgets *aw);

#endif
