#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vlc_btree.h"

#define MAX_DRAW_NODES 256
#define MAX_DRAW_KEYS  32
#define DEMO_REC_SIZE  900U

typedef struct {
    uint32_t page_num;
    uint32_t parent_page;
    uint32_t level;
    int is_leaf;
    uint16_t num_keys;
    int64_t keys[MAX_DRAW_KEYS];
    uint32_t next_leaf;
    double x;
    double y;
    double w;
    double h;
} draw_node_t;

typedef struct {
    vlc_btree_t *tree;
    GtkWidget *entry_key;
    GtkWidget *label_status;
    GtkWidget *drawing_area;
    int64_t highlighted_key;
    int has_highlight;
    draw_node_t nodes[MAX_DRAW_NODES];
    int num_nodes;
} app_state_t;

static int inspect_collect_cb(const vlc_btree_node_info_t *info, void *user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    draw_node_t *dn;
    uint16_t i, lim;
    if (st->num_nodes >= MAX_DRAW_NODES) return 1;
    dn = &st->nodes[st->num_nodes++];
    memset(dn, 0, sizeof(*dn));
    dn->page_num = info->page_num;
    dn->parent_page = info->parent_page;
    dn->level = info->level;
    dn->is_leaf = info->is_leaf;
    dn->num_keys = info->num_keys;
    dn->next_leaf = info->next_leaf;
    lim = info->num_keys < MAX_DRAW_KEYS ? info->num_keys : MAX_DRAW_KEYS;
    for (i = 0; i < lim; i++) dn->keys[i] = info->keys[i];
    return 0;
}

static void refresh_tree_snapshot(app_state_t *st)
{
    st->num_nodes = 0;
    if (st->tree != NULL) {
        vlc_btree_inspect(st->tree, inspect_collect_cb, st);
    }
}

static void on_draw_tree(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    uint32_t max_level = 0;
    int i, j;
    (void)area;

    cairo_set_source_rgb(cr, 0.97, 0.98, 0.99);
    cairo_paint(cr);

    if (st->num_nodes == 0) {
        cairo_set_source_rgb(cr, 0.4, 0.45, 0.5);
        cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 16.0);
        cairo_move_to(cr, (width / 2.0) - 130.0, height / 2.0);
        cairo_show_text(cr, "Albero vuoto: inserisci una chiave!");
        return;
    }

    for (i = 0; i < st->num_nodes; i++) {
        if (st->nodes[i].level > max_level) max_level = st->nodes[i].level;
    }

    for (uint32_t lvl = 0; lvl <= max_level; lvl++) {
        int count_lvl = 0, idx_in_lvl = 0;
        for (i = 0; i < st->num_nodes; i++) if (st->nodes[i].level == lvl) count_lvl++;
        double slot_w = (double)width / (double)(count_lvl > 0 ? count_lvl : 1);
        double y = 40.0 + (double)lvl * 110.0;
        for (i = 0; i < st->num_nodes; i++) {
            if (st->nodes[i].level == lvl) {
                draw_node_t *dn = &st->nodes[i];
                dn->w = (dn->num_keys > 0 ? dn->num_keys : 1) * 44.0 + 16.0;
                dn->h = 42.0;
                dn->x = (idx_in_lvl + 0.5) * slot_w - (dn->w / 2.0);
                dn->y = y;
                idx_in_lvl++;
            }
        }
    }

    /* Archi padre -> figlio */
    cairo_set_line_width(cr, 1.6);
    for (i = 0; i < st->num_nodes; i++) {
        draw_node_t *child = &st->nodes[i];
        if (child->parent_page == 0) continue;
        for (j = 0; j < st->num_nodes; j++) {
            if (st->nodes[j].page_num == child->parent_page) {
                draw_node_t *par = &st->nodes[j];
                cairo_set_source_rgb(cr, 0.35, 0.45, 0.55);
                cairo_move_to(cr, par->x + par->w / 2.0, par->y + par->h);
                cairo_line_to(cr, child->x + child->w / 2.0, child->y);
                cairo_stroke(cr);
                break;
            }
        }
    }

    /* Collegamenti next_leaf tra foglie */
    for (i = 0; i < st->num_nodes; i++) {
        draw_node_t *leaf = &st->nodes[i];
        if (!leaf->is_leaf || leaf->next_leaf == 0) continue;
        for (j = 0; j < st->num_nodes; j++) {
            if (st->nodes[j].page_num == leaf->next_leaf) {
                draw_node_t *nxt = &st->nodes[j];
                cairo_set_source_rgb(cr, 0.0, 0.65, 0.45);
                cairo_move_to(cr, leaf->x + leaf->w, leaf->y + leaf->h / 2.0);
                cairo_line_to(cr, nxt->x, nxt->y + nxt->h / 2.0);
                cairo_stroke(cr);
                break;
            }
        }
    }

    /* Disegno box nodi e chiavi */
    cairo_select_font_face(cr, "Monospace", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 13.0);
    for (i = 0; i < st->num_nodes; i++) {
        draw_node_t *dn = &st->nodes[i];
        if (dn->is_leaf) cairo_set_source_rgb(cr, 0.88, 0.96, 0.91);
        else cairo_set_source_rgb(cr, 0.86, 0.93, 0.99);
        cairo_rectangle(cr, dn->x, dn->y, dn->w, dn->h);
        cairo_fill_preserve(cr);
        if (dn->is_leaf) cairo_set_source_rgb(cr, 0.12, 0.58, 0.32);
        else cairo_set_source_rgb(cr, 0.0, 0.47, 0.71);
        cairo_stroke(cr);

        char tag[32];
        snprintf(tag, sizeof(tag), "P%u", dn->page_num);
        cairo_set_source_rgb(cr, 0.35, 0.35, 0.4);
        cairo_move_to(cr, dn->x, dn->y - 4.0);
        cairo_show_text(cr, tag);

        for (uint16_t k = 0; k < dn->num_keys; k++) {
            double kx = dn->x + 8.0 + (double)k * 44.0;
            double ky = dn->y + 6.0;
            if (st->has_highlight && dn->keys[k] == st->highlighted_key) {
                cairo_set_source_rgb(cr, 1.0, 0.85, 0.25);
                cairo_rectangle(cr, kx, ky, 40.0, 30.0);
                cairo_fill(cr);
            }
            cairo_set_source_rgb(cr, 0.1, 0.12, 0.15);
            cairo_rectangle(cr, kx, ky, 40.0, 30.0);
            cairo_stroke(cr);
            char buf[32];
            snprintf(buf, sizeof(buf), "%lld", (long long)dn->keys[k]);
            cairo_move_to(cr, kx + 6.0, ky + 20.0);
            cairo_show_text(cr, buf);
        }
    }
}

static void update_status_bar(app_state_t *st, const char *msg)
{
    vlc_btree_stats_t stats;
    char full[256];
    vlc_btree_get_stats(st->tree, &stats);
    snprintf(full, sizeof(full), "%s  |  Record: %llu | Pagine: %u (Libere: %u) | Radice: P%u",
             msg, (unsigned long long)stats.num_records, stats.num_pages, stats.free_pages, stats.root_page);
    gtk_label_set_text(GTK_LABEL(st->label_status), full);
    refresh_tree_snapshot(st);
    gtk_widget_queue_draw(st->drawing_area);
}

static int parse_entry_key(app_state_t *st, int64_t *out_key)
{
    const char *txt = gtk_editable_get_text(GTK_EDITABLE(st->entry_key));
    char *endp = NULL;
    if (txt == NULL || *txt == '\0') return 0;
    *out_key = g_ascii_strtoll(txt, &endp, 10);
    return (endp != txt && *endp == '\0');
}

static void on_btn_insert(GtkButton *btn, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    int64_t k;
    uint8_t dummy[DEMO_REC_SIZE];
    (void)btn;
    if (!parse_entry_key(st, &k)) { update_status_bar(st, "Inserisci un intero valido"); return; }
    memset(dummy, 0, sizeof(dummy));
    snprintf((char *)dummy, sizeof(dummy), "Record_%lld", (long long)k);
    vlc_btree_err_t err = vlc_btree_insert(st->tree, k, dummy);
    st->highlighted_key = k; st->has_highlight = (err == VLC_BTREE_OK);
    update_status_bar(st, err == VLC_BTREE_OK ? "Chiave inserita" : (err == VLC_BTREE_ERR_DUPLICATE ? "Chiave duplicata!" : "Errore insert"));
}

static void on_btn_find(GtkButton *btn, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    int64_t k;
    uint8_t dummy[DEMO_REC_SIZE];
    (void)btn;
    if (!parse_entry_key(st, &k)) { update_status_bar(st, "Inserisci un intero valido"); return; }
    vlc_btree_err_t err = vlc_btree_find(st->tree, k, dummy);
    st->highlighted_key = k; st->has_highlight = (err == VLC_BTREE_OK);
    update_status_bar(st, err == VLC_BTREE_OK ? "Chiave trovata!" : "Chiave non trovata");
}

static void on_btn_delete(GtkButton *btn, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    int64_t k;
    (void)btn;
    if (!parse_entry_key(st, &k)) { update_status_bar(st, "Inserisci un intero valido"); return; }
    vlc_btree_err_t err = vlc_btree_delete(st->tree, k);
    st->has_highlight = 0;
    update_status_bar(st, err == VLC_BTREE_OK ? "Chiave cancellata (ribilanciamento eseguito)" : "Chiave non trovata");
}

static void on_btn_demo(GtkButton *btn, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    int64_t seq[] = {10, 20, 30, 40, 50, 5, 15, 25, 35, 45, 55, 60};
    uint8_t dummy[DEMO_REC_SIZE];
    (void)btn;
    memset(dummy, 0, sizeof(dummy));
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
        vlc_btree_insert(st->tree, seq[i], dummy);
    }
    st->has_highlight = 0;
    update_status_bar(st, "Caricate 12 chiavi demo (max 4 chiavi/foglia)");
}

static void on_btn_clear(GtkButton *btn, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    (void)btn;
    vlc_btree_close(st->tree);
    remove("gtk4_demo.db");
    vlc_btree_open(&st->tree, "gtk4_demo.db", DEMO_REC_SIZE);
    st->has_highlight = 0;
    update_status_bar(st, "Database azzerato");
}

static void on_activate(GtkApplication *app, gpointer user_data)
{
    app_state_t *st = (app_state_t *)user_data;
    GtkWidget *win = gtk_application_window_new(app);
    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *btn_ins = gtk_button_new_with_label("Inserisci");
    GtkWidget *btn_fnd = gtk_button_new_with_label("Cerca");
    GtkWidget *btn_del = gtk_button_new_with_label("Cancella");
    GtkWidget *btn_dem = gtk_button_new_with_label("Demo 12 chiavi");
    GtkWidget *btn_clr = gtk_button_new_with_label("Svuota");

    gtk_window_set_title(GTK_WINDOW(win), "libvlcbtree - Visualizzatore Interattivo B+Tree (GTK4)");
    gtk_window_set_default_size(GTK_WINDOW(win), 1024, 620);

    st->entry_key = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(st->entry_key), "Chiave (es. 25)");
    st->label_status = gtk_label_new("Pronto");
    st->drawing_area = gtk_drawing_area_new();
    gtk_widget_set_vexpand(st->drawing_area, TRUE);
    gtk_widget_set_hexpand(st->drawing_area, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->drawing_area), on_draw_tree, st, NULL);

    gtk_box_append(GTK_BOX(hbox), st->entry_key);
    gtk_box_append(GTK_BOX(hbox), btn_ins);
    gtk_box_append(GTK_BOX(hbox), btn_fnd);
    gtk_box_append(GTK_BOX(hbox), btn_del);
    gtk_box_append(GTK_BOX(hbox), btn_dem);
    gtk_box_append(GTK_BOX(hbox), btn_clr);

    gtk_box_append(GTK_BOX(vbox), hbox);
    gtk_box_append(GTK_BOX(vbox), st->drawing_area);
    gtk_box_append(GTK_BOX(vbox), st->label_status);
    gtk_window_set_child(GTK_WINDOW(win), vbox);

    g_signal_connect(btn_ins, "clicked", G_CALLBACK(on_btn_insert), st);
    g_signal_connect(btn_fnd, "clicked", G_CALLBACK(on_btn_find), st);
    g_signal_connect(btn_del, "clicked", G_CALLBACK(on_btn_delete), st);
    g_signal_connect(btn_dem, "clicked", G_CALLBACK(on_btn_demo), st);
    g_signal_connect(btn_clr, "clicked", G_CALLBACK(on_btn_clear), st);

    update_status_bar(st, "Pronto (max 4 chiavi per foglia)");
    gtk_window_present(GTK_WINDOW(win));
}

int main(int argc, char **argv)
{
    app_state_t st;
    GtkApplication *app;
    int status;
    memset(&st, 0, sizeof(st));
    remove("gtk4_demo.db");
    if (vlc_btree_open(&st.tree, "gtk4_demo.db", DEMO_REC_SIZE) != VLC_BTREE_OK) return 1;
    app = gtk_application_new("it.vincenzo.vlcbtree.viewer", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), &st);
    status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    vlc_btree_close(st.tree);
    remove("gtk4_demo.db");
    return status;
}
