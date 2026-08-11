#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

/* ---------- process list columns ---------- */
enum {
    COL_PID = 0,
    COL_NAME,
    COL_USER,
    COL_STATE,
    COL_CPU_DISP,
    COL_CPU_VAL,
    COL_RAM_DISP,
    COL_RAM_VAL,
    COL_THREADS,
    COL_PRIO,
    COL_DISKR_DISP,
    COL_DISKR_VAL,
    COL_DISKW_DISP,
    COL_DISKW_VAL,
    COL_CMD,
    N_COLS
};

/* ---------- generic graph drawing ---------- */
typedef struct {
    double *history;
    int    *head;
    double  fixed_max;  /* <=0 means autoscale */
    double  r, g, b;
} GraphData;

static void human_bytes(double bps, char *out, size_t outlen) {
    const char *units[] = {"B/s", "KB/s", "MB/s", "GB/s"};
    int u = 0;
    double v = bps;
    while (v >= 1024.0 && u < 3) { v /= 1024.0; u++; }
    snprintf(out, outlen, "%.1f %s", v, units[u]);
}

static gboolean on_draw_graph(GtkWidget *widget, cairo_t *cr, gpointer data) {
    GraphData *gd = (GraphData *)data;
    int width = gtk_widget_get_allocated_width(widget);
    int height = gtk_widget_get_allocated_height(widget);

    cairo_set_source_rgb(cr, 0.086, 0.086, 0.086); /* #161616 */
    cairo_paint(cr);

    cairo_set_source_rgba(cr, 1, 1, 1, 0.06);
    cairo_set_line_width(cr, 1.0);
    for (int i = 1; i < 4; i++) {
        double y = height * i / 4.0;
        cairo_move_to(cr, 0, y);
        cairo_line_to(cr, width, y);
    }
    cairo_stroke(cr);

    double maxv = gd->fixed_max;
    if (maxv <= 0) {
        maxv = 1.0;
        for (int i = 0; i < HISTORY_LEN; i++)
            if (gd->history[i] > maxv) maxv = gd->history[i];
        maxv *= 1.2;
    }

    double xs[HISTORY_LEN], ys[HISTORY_LEN];
    for (int i = 0; i < HISTORY_LEN; i++) {
        int idx = (*gd->head + i) % HISTORY_LEN;
        double v = gd->history[idx];
        double x = width * (double)i / (double)(HISTORY_LEN - 1);
        double frac = v / maxv;
        if (frac > 1.0) frac = 1.0;
        if (frac < 0.0) frac = 0.0;
        double y = height - frac * height;
        xs[i] = x; ys[i] = y;
    }

    /* filled area */
    cairo_move_to(cr, xs[0], height);
    for (int i = 0; i < HISTORY_LEN; i++) cairo_line_to(cr, xs[i], ys[i]);
    cairo_line_to(cr, xs[HISTORY_LEN - 1], height);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, gd->r, gd->g, gd->b, 0.22);
    cairo_fill(cr);

    /* line */
    cairo_move_to(cr, xs[0], ys[0]);
    for (int i = 1; i < HISTORY_LEN; i++) cairo_line_to(cr, xs[i], ys[i]);
    cairo_set_source_rgba(cr, gd->r, gd->g, gd->b, 0.95);
    cairo_set_line_width(cr, 1.8);
    cairo_stroke(cr);

    return FALSE;
}

static GtkWidget *make_graph(double *history, int *head, double fixed_max,
                              double r, double g, double b, int min_h) {
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_set_size_request(area, -1, min_h);
    gtk_widget_set_vexpand(area, TRUE);
    GraphData *gd = g_new0(GraphData, 1);
    gd->history = history;
    gd->head = head;
    gd->fixed_max = fixed_max;
    gd->r = r; gd->g = g; gd->b = b;
    g_signal_connect(area, "draw", G_CALLBACK(on_draw_graph), gd);
    return area;
}

/* ---------- card helper (title + big number + detail + graph) ---------- */
typedef struct {
    GtkWidget *card;
    GtkWidget *big_label;
    GtkWidget *detail_label;
    GtkWidget *graph;
} Card;

static Card make_card(const char *title, double *history, int *head,
                       double fixed_max, double r, double g, double b) {
    Card c;
    c.card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(c.card), "card");
    gtk_widget_set_margin_start(c.card, 8);
    gtk_widget_set_margin_end(c.card, 8);
    gtk_widget_set_margin_top(c.card, 8);
    gtk_widget_set_margin_bottom(c.card, 8);
    gtk_container_set_border_width(GTK_CONTAINER(c.card), 12);

    GtkWidget *title_lbl = gtk_label_new(title);
    gtk_style_context_add_class(gtk_widget_get_style_context(title_lbl), "card-title");
    gtk_widget_set_halign(title_lbl, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(c.card), title_lbl, FALSE, FALSE, 0);

    c.big_label = gtk_label_new("--");
    gtk_style_context_add_class(gtk_widget_get_style_context(c.big_label), "metric-big");
    gtk_widget_set_halign(c.big_label, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(c.card), c.big_label, FALSE, FALSE, 0);

    c.detail_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(c.detail_label), "metric-detail");
    gtk_widget_set_halign(c.detail_label, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(c.detail_label), TRUE);
    gtk_box_pack_start(GTK_BOX(c.card), c.detail_label, FALSE, FALSE, 0);

    c.graph = make_graph(history, head, fixed_max, r, g, b, 90);
    gtk_box_pack_start(GTK_BOX(c.card), c.graph, TRUE, TRUE, 4);

    return c;
}

/* ---------- Processes tab ---------- */
static GtkWidget *build_processes_tab(AppWidgets *aw) {
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);

    aw->proc_summary_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(aw->proc_summary_label), "summary");
    gtk_widget_set_halign(aw->proc_summary_label, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vbox), aw->proc_summary_label, FALSE, FALSE, 4);

    aw->proc_store = gtk_list_store_new(N_COLS,
        G_TYPE_INT,    /* PID */
        G_TYPE_STRING, /* Name */
        G_TYPE_STRING, /* User */
        G_TYPE_STRING, /* State */
        G_TYPE_STRING, /* CPU disp */
        G_TYPE_DOUBLE, /* CPU val */
        G_TYPE_STRING, /* RAM disp */
        G_TYPE_DOUBLE, /* RAM val */
        G_TYPE_INT,    /* Threads */
        G_TYPE_INT,    /* Prio */
        G_TYPE_STRING, /* DiskR disp */
        G_TYPE_DOUBLE, /* DiskR val */
        G_TYPE_STRING, /* DiskW disp */
        G_TYPE_DOUBLE, /* DiskW val */
        G_TYPE_STRING  /* Cmd */
    );

    aw->proc_view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(aw->proc_store));
    gtk_tree_view_set_search_column(GTK_TREE_VIEW(aw->proc_view), COL_NAME);

    struct { const char *title; int disp_col; int sort_col; int width; } cols[] = {
        {"PID",       COL_PID,       COL_PID,      70},
        {"Name",      COL_NAME,      COL_NAME,     160},
        {"User",      COL_USER,      COL_USER,     100},
        {"State",     COL_STATE,     COL_STATE,    60},
        {"CPU %",     COL_CPU_DISP,  COL_CPU_VAL,  80},
        {"RAM",       COL_RAM_DISP,  COL_RAM_VAL,  90},
        {"Threads",   COL_THREADS,   COL_THREADS,  70},
        {"Priority",  COL_PRIO,      COL_PRIO,     70},
        {"Disk Read", COL_DISKR_DISP,COL_DISKR_VAL,90},
        {"Disk Write",COL_DISKW_DISP,COL_DISKW_VAL,90},
        {"Command",   COL_CMD,       COL_CMD,      260},
    };

    for (size_t i = 0; i < sizeof(cols) / sizeof(cols[0]); i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        GtkTreeViewColumn *col = gtk_tree_view_column_new_with_attributes(
            cols[i].title, r, "text", cols[i].disp_col, NULL);
        gtk_tree_view_column_set_resizable(col, TRUE);
        gtk_tree_view_column_set_fixed_width(col, cols[i].width);
        gtk_tree_view_column_set_sort_column_id(col, cols[i].sort_col);
        gtk_tree_view_append_column(GTK_TREE_VIEW(aw->proc_view), col);
    }

    /* default sort: CPU% descending, like Task Manager's typical view */
    gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(aw->proc_store),
                                          COL_CPU_VAL, GTK_SORT_DESCENDING);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                    GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(scroll), aw->proc_view);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);

    return vbox;
}

/* ---------- Performance tab ---------- */
static GtkWidget *build_performance_tab(AppWidgets *aw) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                    GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_row_homogeneous(GTK_GRID(grid), TRUE);
    gtk_widget_set_margin_start(grid, 4);
    gtk_widget_set_margin_end(grid, 4);

    Card cpu = make_card("CPU", aw->cpu.history, &aw->cpu.history_head,
                          100.0, 0.27, 0.54, 1.0); /* blue */
    aw->cpu_label_big = cpu.big_label;
    aw->cpu_label_detail = cpu.detail_label;
    aw->cpu_graph = cpu.graph;

    /* per-core mini bars live under the CPU card's detail area */
    aw->cpu_core_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(aw->cpu_core_grid), 6);
    gtk_grid_set_row_spacing(GTK_GRID(aw->cpu_core_grid), 3);
    gtk_box_pack_start(GTK_BOX(cpu.card), aw->cpu_core_grid, FALSE, FALSE, 4);

    Card mem = make_card("Memory", aw->mem.history, &aw->mem.history_head,
                          100.0, 0.65, 0.43, 1.0); /* purple */
    aw->mem_label_big = mem.big_label;
    aw->mem_label_detail = mem.detail_label;
    aw->mem_graph = mem.graph;

    Card disk = make_card("Disk", aw->disk.total_read_history, &aw->disk.history_head,
                           -1, 0.24, 0.86, 0.85); /* teal */
    aw->disk_label_big = disk.big_label;
    aw->disk_label_detail = disk.detail_label;
    aw->disk_graph = disk.graph;

    Card net = make_card("Network", aw->net.total_rx_history, &aw->net.history_head,
                          -1, 0.26, 0.75, 0.4); /* green */
    aw->net_label_big = net.big_label;
    aw->net_label_detail = net.detail_label;
    aw->net_graph = net.graph;

    gtk_grid_attach(GTK_GRID(grid), cpu.card,  0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), mem.card,  1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), disk.card, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), net.card,  1, 1, 1, 1);

    gtk_container_add(GTK_CONTAINER(scroll), grid);
    gtk_box_pack_start(GTK_BOX(outer), scroll, TRUE, TRUE, 0);
    return outer;
}

/* ---------- Power tab ---------- */
static GtkWidget *build_power_tab(AppWidgets *aw) {
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_widget_set_margin_start(grid, 4);
    gtk_widget_set_margin_end(grid, 4);

    Card power = make_card("Package Power Draw", aw->power.energy_history,
                            &aw->power.history_head, -1, 1.0, 0.51, 0.34); /* orange-red */
    aw->power_label_big = power.big_label;
    aw->power_label_detail = power.detail_label;
    aw->power_graph = power.graph;

    GtkWidget *vcard = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(vcard), "card");
    gtk_container_set_border_width(GTK_CONTAINER(vcard), 12);
    gtk_widget_set_margin_start(vcard, 8);
    gtk_widget_set_margin_end(vcard, 8);
    gtk_widget_set_margin_top(vcard, 8);

    GtkWidget *vtitle = gtk_label_new("Core Voltage");
    gtk_style_context_add_class(gtk_widget_get_style_context(vtitle), "card-title");
    gtk_widget_set_halign(vtitle, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vcard), vtitle, FALSE, FALSE, 0);

    aw->voltage_label = gtk_label_new("-- V");
    gtk_style_context_add_class(gtk_widget_get_style_context(aw->voltage_label), "metric-big");
    gtk_widget_set_halign(aw->voltage_label, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(vcard), aw->voltage_label, FALSE, FALSE, 0);

    GtkWidget *vnote = gtk_label_new(
        "قراءات RAPL/hwmon تعتمد على دعم العتاد؛ قد لا تتوفر على كل الأجهزة.");
    gtk_style_context_add_class(gtk_widget_get_style_context(vnote), "metric-detail");
    gtk_widget_set_halign(vnote, GTK_ALIGN_START);
    gtk_label_set_line_wrap(GTK_LABEL(vnote), TRUE);
    gtk_box_pack_start(GTK_BOX(vcard), vnote, FALSE, FALSE, 0);

    gtk_grid_attach(GTK_GRID(grid), power.card, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), vcard,      1, 0, 1, 1);

    gtk_box_pack_start(GTK_BOX(outer), grid, TRUE, TRUE, 0);
    return outer;
}

GtkWidget *ui_build_window(GtkApplication *app, AppWidgets *aw) {
    aw->window = gtk_application_window_new(app);
    gtk_window_set_default_size(GTK_WINDOW(aw->window), 1150, 720);

    GtkWidget *header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_title(GTK_HEADER_BAR(header), "System Monitor");
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(header), "مراقب النظام العميق");
    gtk_window_set_titlebar(GTK_WINDOW(aw->window), header);

    GtkWidget *notebook = gtk_notebook_new();
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_processes_tab(aw),
                              gtk_label_new("Processes"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_performance_tab(aw),
                              gtk_label_new("Performance"));
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), build_power_tab(aw),
                              gtk_label_new("Power"));

    gtk_container_add(GTK_CONTAINER(aw->window), notebook);

    /* load Carbon dark theme: try a few likely locations so it works both
       from the build directory and after `make install` */
    const char *candidates[] = {
        "theme.css",
        "src/theme.css",
        "./theme.css",
        "/usr/local/share/sysmon/theme.css",
        "/usr/share/sysmon/theme.css",
        NULL
    };
    GtkCssProvider *provider = gtk_css_provider_new();
    int loaded = 0;
    for (int i = 0; candidates[i]; i++) {
        if (g_file_test(candidates[i], G_FILE_TEST_EXISTS)) {
            GError *err = NULL;
            gtk_css_provider_load_from_path(provider, candidates[i], &err);
            if (err) {
                g_warning("Could not load %s: %s", candidates[i], err->message);
                g_error_free(err);
            } else {
                loaded = 1;
            }
            break;
        }
    }
    if (!loaded)
        g_warning("theme.css not found; running with default GTK theme");
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

    return aw->window;
}

/* ---------- refresh: push sampled data into widgets ---------- */
static const char *core_bar_class(double pct) {
    if (pct >= 85.0) return "core-hot";
    if (pct >= 60.0) return "core-warm";
    return "";
}

static void refresh_cpu(AppWidgets *aw) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%.1f%%", aw->cpu.usage_pct);
    gtk_label_set_text(GTK_LABEL(aw->cpu_label_big), buf);

    if (aw->cpu.temp_c > -1)
        snprintf(buf, sizeof(buf), "%d cores · %.0f°C package",
                 aw->cpu.core_count, aw->cpu.temp_c);
    else
        snprintf(buf, sizeof(buf), "%d cores", aw->cpu.core_count);
    gtk_label_set_text(GTK_LABEL(aw->cpu_label_detail), buf);
    gtk_widget_queue_draw(aw->cpu_graph);

    /* build per-core bars lazily on first pass */
    static int built = 0;
    static int built_count = 0;
    if (!built || built_count != aw->cpu.core_count) {
        GList *children = gtk_container_get_children(GTK_CONTAINER(aw->cpu_core_grid));
        for (GList *l = children; l; l = l->next) gtk_widget_destroy(GTK_WIDGET(l->data));
        g_list_free(children);

        int cols = 4;
        for (int i = 0; i < aw->cpu.core_count && i < MAX_CORES; i++) {
            GtkWidget *lbl = gtk_label_new(NULL);
            gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "core-label");
            GtkWidget *bar = gtk_progress_bar_new();
            gtk_widget_set_size_request(bar, 44, -1);
            aw->cpu_core_labels[i] = lbl;
            aw->cpu_core_bars[i] = bar;

            GtkWidget *cell = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
            gtk_box_pack_start(GTK_BOX(cell), lbl, FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(cell), bar, FALSE, FALSE, 0);
            gtk_grid_attach(GTK_GRID(aw->cpu_core_grid), cell, i % cols, i / cols, 1, 1);
        }
        gtk_widget_show_all(aw->cpu_core_grid);
        built = 1;
        built_count = aw->cpu.core_count;
    }

    for (int i = 0; i < aw->cpu.core_count && i < MAX_CORES; i++) {
        double pct = aw->cpu.per_core_pct[i];
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(aw->cpu_core_bars[i]), pct / 100.0);
        char lb[32];
        if (aw->cpu.freq_mhz[i] > 0)
            snprintf(lb, sizeof(lb), "C%d %.0f%%", i, pct);
        else
            snprintf(lb, sizeof(lb), "C%d %.0f%%", i, pct);
        gtk_label_set_text(GTK_LABEL(aw->cpu_core_labels[i]), lb);

        GtkStyleContext *sc = gtk_widget_get_style_context(aw->cpu_core_bars[i]);
        gtk_style_context_remove_class(sc, "core-hot");
        gtk_style_context_remove_class(sc, "core-warm");
        const char *cls = core_bar_class(pct);
        if (cls[0]) gtk_style_context_add_class(sc, cls);
    }
}

static void refresh_mem(AppWidgets *aw) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%.1f%%", aw->mem.usage_pct);
    gtk_label_set_text(GTK_LABEL(aw->mem_label_big), buf);
    snprintf(buf, sizeof(buf), "%.1f / %.1f GB used · %.1f GB cached · swap %.1f/%.1f GB",
             aw->mem.used_kb / 1048576.0, aw->mem.total_kb / 1048576.0,
             aw->mem.cached_kb / 1048576.0,
             aw->mem.swap_used_kb / 1048576.0, aw->mem.swap_total_kb / 1048576.0);
    gtk_label_set_text(GTK_LABEL(aw->mem_label_detail), buf);
    gtk_widget_queue_draw(aw->mem_graph);
}

static void refresh_disk(AppWidgets *aw) {
    double total_r = 0, total_w = 0;
    for (int i = 0; i < aw->disk.count; i++) {
        total_r += aw->disk.disks[i].read_bps;
        total_w += aw->disk.disks[i].write_bps;
    }
    char rbuf[32], wbuf[32], buf[256];
    human_bytes(total_r, rbuf, sizeof(rbuf));
    human_bytes(total_w, wbuf, sizeof(wbuf));
    snprintf(buf, sizeof(buf), "R %s", rbuf);
    gtk_label_set_text(GTK_LABEL(aw->disk_label_big), buf);
    snprintf(buf, sizeof(buf), "Write %s · %d device(s) tracked", wbuf, aw->disk.count);
    gtk_label_set_text(GTK_LABEL(aw->disk_label_detail), buf);
    gtk_widget_queue_draw(aw->disk_graph);
}

static void refresh_net(AppWidgets *aw) {
    double total_rx = 0, total_tx = 0;
    for (int i = 0; i < aw->net.count; i++) {
        total_rx += aw->net.ifaces[i].rx_bps;
        total_tx += aw->net.ifaces[i].tx_bps;
    }
    char rbuf[32], tbuf[32], buf[256];
    human_bytes(total_rx, rbuf, sizeof(rbuf));
    human_bytes(total_tx, tbuf, sizeof(tbuf));
    snprintf(buf, sizeof(buf), "↓ %s", rbuf);
    gtk_label_set_text(GTK_LABEL(aw->net_label_big), buf);
    snprintf(buf, sizeof(buf), "↑ %s · %d interface(s)", tbuf, aw->net.count);
    gtk_label_set_text(GTK_LABEL(aw->net_label_detail), buf);
    gtk_widget_queue_draw(aw->net_graph);
}

static void refresh_power(AppWidgets *aw) {
    char buf[256];
    if (aw->power.available && aw->power.package_watts >= 0) {
        snprintf(buf, sizeof(buf), "%.2f W", aw->power.package_watts);
    } else {
        snprintf(buf, sizeof(buf), "n/a");
    }
    gtk_label_set_text(GTK_LABEL(aw->power_label_big), buf);

    if (aw->power.available) {
        snprintf(buf, sizeof(buf), "cores %.2f W · dram %.2f W",
                 aw->power.cores_watts >= 0 ? aw->power.cores_watts : 0.0,
                 aw->power.dram_watts >= 0 ? aw->power.dram_watts : 0.0);
    } else {
        snprintf(buf, sizeof(buf), "RAPL غير متوفر على هذا الجهاز/الصلاحيات");
    }
    gtk_label_set_text(GTK_LABEL(aw->power_label_detail), buf);
    gtk_widget_queue_draw(aw->power_graph);

    if (aw->power.voltage_v > 0)
        snprintf(buf, sizeof(buf), "%.3f V", aw->power.voltage_v);
    else
        snprintf(buf, sizeof(buf), "n/a");
    gtk_label_set_text(GTK_LABEL(aw->voltage_label), buf);
}

static void refresh_processes(AppWidgets *aw) {
    gtk_list_store_clear(aw->proc_store);

    double total_cpu = 0;
    for (int i = 0; i < aw->proclist.count; i++) total_cpu += aw->proclist.procs[i].cpu_pct;

    char summary[256];
    snprintf(summary, sizeof(summary), "%d processes · total CPU %.1f%% · RAM in use %.1f%%",
             aw->proclist.count, total_cpu, aw->mem.usage_pct);
    gtk_label_set_text(GTK_LABEL(aw->proc_summary_label), summary);

    for (int i = 0; i < aw->proclist.count; i++) {
        process_t *p = &aw->proclist.procs[i];
        char cpu_disp[16], ram_disp[16], rd_disp[16], wr_disp[16];
        snprintf(cpu_disp, sizeof(cpu_disp), "%.1f", p->cpu_pct);
        if (p->rss_kb >= 1048576)
            snprintf(ram_disp, sizeof(ram_disp), "%.2f GB", p->rss_kb / 1048576.0);
        else
            snprintf(ram_disp, sizeof(ram_disp), "%llu MB", p->rss_kb / 1024);
        human_bytes((double)p->read_bytes, rd_disp, sizeof(rd_disp));
        human_bytes((double)p->write_bytes, wr_disp, sizeof(wr_disp));

        char state_str[2] = { p->state, '\0' };

        GtkTreeIter iter;
        gtk_list_store_append(aw->proc_store, &iter);
        gtk_list_store_set(aw->proc_store, &iter,
            COL_PID, p->pid,
            COL_NAME, p->name,
            COL_USER, p->user,
            COL_STATE, state_str,
            COL_CPU_DISP, cpu_disp,
            COL_CPU_VAL, p->cpu_pct,
            COL_RAM_DISP, ram_disp,
            COL_RAM_VAL, (double)p->rss_kb,
            COL_THREADS, p->threads,
            COL_PRIO, p->priority,
            COL_DISKR_DISP, rd_disp,
            COL_DISKR_VAL, (double)p->read_bytes,
            COL_DISKW_DISP, wr_disp,
            COL_DISKW_VAL, (double)p->write_bytes,
            COL_CMD, p->cmdline,
            -1);
    }
}

void ui_refresh(AppWidgets *aw) {
    refresh_cpu(aw);
    refresh_mem(aw);
    refresh_disk(aw);
    refresh_net(aw);
    refresh_power(aw);
    refresh_processes(aw);
}
