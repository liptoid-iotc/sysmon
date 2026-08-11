#include <gtk/gtk.h>
#include <string.h>
#include "common.h"
#include "cpu.h"
#include "mem.h"
#include "power.h"
#include "disk.h"
#include "net.h"
#include "process.h"
#include "ui.h"

static AppWidgets g_aw;

static void sample_all(AppWidgets *aw) {
    cpu_sample(&aw->cpu);
    mem_sample(&aw->mem);
    disk_sample(&aw->disk);
    net_sample(&aw->net);
    power_sample(&aw->power);
    process_sample(&aw->proclist, aw->cpu.core_count > 0 ? aw->cpu.core_count : 1);
}

static gboolean on_tick(gpointer data) {
    AppWidgets *aw = (AppWidgets *)data;
    sample_all(aw);
    ui_refresh(aw);
    return G_SOURCE_CONTINUE;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
    AppWidgets *aw = (AppWidgets *)user_data;

    cpu_init();
    power_init();
    disk_init();
    net_init();
    process_init();

    /* first sample is meaningless for deltas (no previous point yet);
       take it once so the second tick already has a valid rate */
    sample_all(aw);

    GtkWidget *win = ui_build_window(app, aw);
    ui_refresh(aw);
    gtk_widget_show_all(win);

    g_timeout_add_seconds(1, on_tick, aw);
}

int main(int argc, char **argv) {
    memset(&g_aw, 0, sizeof(g_aw));

    GtkApplication *app = gtk_application_new("org.sysmon.deepmonitor",
                                               G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), &g_aw);

    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
