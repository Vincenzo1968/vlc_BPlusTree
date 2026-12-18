// GTK4 variable-length B+Tree grid example
// Copyright (C) 2026 Vincenzo Lo Cicero

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
#include <gtk/gtk.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vlc_btree.h"

#define VLC_TYPE_ROW_ITEM (vlc_row_item_get_type())
G_DECLARE_FINAL_TYPE(VlcRowItem, vlc_row_item, VLC, ROW_ITEM, GObject)

struct _VlcRowItem
{
	GObject parent_instance;
	int64_t id;
	char *name;
	char *surname;
	char *city;
	char *email;
	uint32_t raw_len;
};

G_DEFINE_TYPE(VlcRowItem, vlc_row_item, G_TYPE_OBJECT)

static void vlc_row_item_finalize(GObject *obj)
{
	VlcRowItem *self = VLC_ROW_ITEM(obj);
	g_free(self->name);
	g_free(self->surname);
	g_free(self->city);
	g_free(self->email);
	G_OBJECT_CLASS(vlc_row_item_parent_class)->finalize(obj);
}

static void vlc_row_item_class_init(VlcRowItemClass *klass)
{
	GObjectClass *object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = vlc_row_item_finalize;
}

static void vlc_row_item_init(VlcRowItem *self)
{
	(void)self;
}

static VlcRowItem *vlc_row_item_new(int64_t id, const char *name, const char *surname, const char *city, const char *email, uint32_t raw_len)
{
	VlcRowItem *item = g_object_new(VLC_TYPE_ROW_ITEM, NULL);
	item->id = id;
	item->name = g_strdup(name != NULL ? name : "");
	item->surname = g_strdup(surname != NULL ? surname : "");
	item->city = g_strdup(city != NULL ? city : "");
	item->email = g_strdup(email != NULL ? email : "");
	item->raw_len = raw_len;
	return item;
}

static uint8_t *pack_customer_var(const char *name, const char *surname, const char *city, const char *email, uint32_t *out_len)
{
	size_t l1 = strlen(name) + 1U;
	size_t l2 = strlen(surname) + 1U;
	size_t l3 = strlen(city) + 1U;
	size_t l4 = strlen(email) + 1U;
	size_t total = l1 + l2 + l3 + l4;
	uint8_t *buf;

	if (total > UINT32_MAX)
		return NULL;
	buf = (uint8_t *)g_malloc(total);
	memcpy(buf, name, l1);
	memcpy(buf + l1, surname, l2);
	memcpy(buf + l1 + l2, city, l3);
	memcpy(buf + l1 + l2 + l3, email, l4);
	*out_len = (uint32_t)total;
	return buf;
}

static int unpack_customer_var(const uint8_t *buf, uint32_t len, const char **out_name, const char **out_surname, const char **out_city, const char **out_email)
{
	const char *p = (const char *)buf;
	const char *end = p + len;
	const char *fields[4];
	int i;

	for (i = 0; i < 4; i++)
	{
		const char *nul;
		if (p >= end)
			return 0;
		nul = (const char *)memchr(p, '\0', (size_t)(end - p));
		if (nul == NULL)
			return 0;
		fields[i] = p;
		p = nul + 1;
	}
	*out_name = fields[0];
	*out_surname = fields[1];
	*out_city = fields[2];
	*out_email = fields[3];
	return 1;
}

typedef struct
{
	vlc_btree_t *tree;
	GListStore *store;
	GtkSingleSelection *selection;
	GtkWidget *win;
	GtkWidget *column_view;
	GtkWidget *entry_min;
	GtkWidget *entry_max;
	GtkWidget *label_status;
	int filter_active;
	int64_t filter_min;
	int64_t filter_max;
} grid_app_t;

static void reload_grid_from_btree(grid_app_t *app)
{
	vlc_btree_cursor_t *cur = NULL;
	vlc_btree_stats_t stats;
	vlc_btree_err_t err;
	uint32_t shown = 0;
	uint64_t payload_bytes = 0;
	char status[256];

	g_list_store_remove_all(app->store);
	if (vlc_btree_cursor_open(app->tree, &cur) == VLC_BTREE_OK)
	{
		err = app->filter_active ? vlc_btree_cursor_seek(cur, app->filter_min)
								 : vlc_btree_cursor_first(cur);
		while (err == VLC_BTREE_OK)
		{
			int64_t k = 0;
			uint8_t buf[VLC_BTREE_PAGE_SIZE];
			uint32_t len = 0;
			if (vlc_btree_cursor_current_var(cur, &k, buf, sizeof(buf), &len) == VLC_BTREE_OK)
			{
				const char *n = NULL, *s = NULL, *c = NULL, *em = NULL;
				if (app->filter_active && k > app->filter_max)
					break;
				if (unpack_customer_var(buf, len, &n, &s, &c, &em))
				{
					VlcRowItem *row = vlc_row_item_new(k, n, s, c, em, len);
					g_list_store_append(app->store, row);
					g_object_unref(row);
					shown++;
					payload_bytes += len;
				}
			}
			err = vlc_btree_cursor_next(cur);
		}
		vlc_btree_cursor_close(cur);
	}

	vlc_btree_get_stats(app->tree, &stats);
	snprintf(status, sizeof(status),
			 "Rows displayed: %u (%llu B) | Total in B+Tree: %llu | Pages: %u (Free: %u)",
			 shown, (unsigned long long)payload_bytes,
			 (unsigned long long)stats.num_records, stats.num_pages, stats.free_pages);
	gtk_label_set_text(GTK_LABEL(app->label_status), status);
}

static void on_cell_setup(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data)
{
	int col = GPOINTER_TO_INT(user_data);
	GtkWidget *lbl = gtk_label_new("");
	(void)factory;
	gtk_label_set_xalign(GTK_LABEL(lbl), (col == 0 || col == 5) ? 1.0f : 0.0f);
	gtk_widget_set_margin_start(lbl, 8);
	gtk_widget_set_margin_end(lbl, 8);
	gtk_widget_set_margin_top(lbl, 4);
	gtk_widget_set_margin_bottom(lbl, 4);
	gtk_list_item_set_child(list_item, lbl);
}

static void on_cell_bind(GtkSignalListItemFactory *factory, GtkListItem *list_item, gpointer user_data)
{
	int col = GPOINTER_TO_INT(user_data);
	GtkWidget *lbl = gtk_list_item_get_child(list_item);
	VlcRowItem *item = VLC_ROW_ITEM(gtk_list_item_get_item(list_item));
	char buf[64];
	(void)factory;
	if (item == NULL)
		return;
	if (col == 0)
	{
		snprintf(buf, sizeof(buf), "%lld", (long long)item->id);
		gtk_label_set_text(GTK_LABEL(lbl), buf);
	}
	else if (col == 1)
		gtk_label_set_text(GTK_LABEL(lbl), item->name);
	else if (col == 2)
		gtk_label_set_text(GTK_LABEL(lbl), item->surname);
	else if (col == 3)
		gtk_label_set_text(GTK_LABEL(lbl), item->city);
	else if (col == 4)
		gtk_label_set_text(GTK_LABEL(lbl), item->email);
	else if (col == 5)
	{
		snprintf(buf, sizeof(buf), "%u B", item->raw_len);
		gtk_label_set_text(GTK_LABEL(lbl), buf);
	}
}

static void add_grid_column(GtkColumnView *cv, const char *title, int col_id, int fixed_width, gboolean expand)
{
	GtkListItemFactory *factory = gtk_signal_list_item_factory_new();
	GtkColumnViewColumn *col;
	g_signal_connect(factory, "setup", G_CALLBACK(on_cell_setup), GINT_TO_POINTER(col_id));
	g_signal_connect(factory, "bind", G_CALLBACK(on_cell_bind), GINT_TO_POINTER(col_id));
	col = gtk_column_view_column_new(title, factory);
	gtk_column_view_column_set_resizable(col, TRUE);
	if (fixed_width > 0)
		gtk_column_view_column_set_fixed_width(col, fixed_width);
	gtk_column_view_column_set_expand(col, expand);
	gtk_column_view_append_column(cv, col);
	g_object_unref(col);
}

typedef struct
{
	grid_app_t *app;
	GtkWidget *dialog;
	GtkWidget *ent_id;
	GtkWidget *ent_name;
	GtkWidget *ent_surname;
	GtkWidget *ent_city;
	GtkWidget *ent_email;
	int is_edit;
	int64_t edit_id;
} record_dialog_t;

static void on_dialog_save(GtkButton *btn, gpointer user_data)
{
	record_dialog_t *dlg = (record_dialog_t *)user_data;
	int64_t id = dlg->edit_id;
	uint8_t *payload = NULL;
	uint32_t plen = 0;
	vlc_btree_err_t err;
	(void)btn;

	if (!dlg->is_edit)
	{
		const char *id_txt = gtk_editable_get_text(GTK_EDITABLE(dlg->ent_id));
		char *endp = NULL;
		if (id_txt == NULL || *id_txt == '\0')
		{
			gtk_label_set_text(GTK_LABEL(dlg->app->label_status), "Error: ID is required!");
			return;
		}
		id = g_ascii_strtoll(id_txt, &endp, 10);
		if (endp == id_txt || *endp != '\0')
		{
			gtk_label_set_text(GTK_LABEL(dlg->app->label_status), "Error: invalid integer ID!");
			return;
		}
	}

	payload = pack_customer_var(
		gtk_editable_get_text(GTK_EDITABLE(dlg->ent_name)),
		gtk_editable_get_text(GTK_EDITABLE(dlg->ent_surname)),
		gtk_editable_get_text(GTK_EDITABLE(dlg->ent_city)),
		gtk_editable_get_text(GTK_EDITABLE(dlg->ent_email)),
		&plen);
	if (payload == NULL)
	{
		gtk_label_set_text(GTK_LABEL(dlg->app->label_status), "Error: record too large!");
		return;
	}

	err = dlg->is_edit ? vlc_btree_update_var(dlg->app->tree, id, payload, plen)
					   : vlc_btree_insert_var(dlg->app->tree, id, payload, plen);
	g_free(payload);

	if (err == VLC_BTREE_OK)
	{
		reload_grid_from_btree(dlg->app);
		gtk_window_destroy(GTK_WINDOW(dlg->dialog));
	}
	else if (err == VLC_BTREE_ERR_DUPLICATE)
		gtk_label_set_text(GTK_LABEL(dlg->app->label_status), "Error: ID already exists!");
	else if (err == VLC_BTREE_ERR_TOO_BIG)
		gtk_label_set_text(GTK_LABEL(dlg->app->label_status), "Error: record exceeds max page payload (4064 bytes)!");
	else
		gtk_label_set_text(GTK_LABEL(dlg->app->label_status), "Save error!");
}

static void on_dialog_cancel(GtkButton *btn, gpointer user_data)
{
	record_dialog_t *dlg = (record_dialog_t *)user_data;
	(void)btn;
	gtk_window_destroy(GTK_WINDOW(dlg->dialog));
}

static void open_record_dialog(grid_app_t *app, int is_edit, VlcRowItem *row)
{
	record_dialog_t *dlg = g_new0(record_dialog_t, 1);
	GtkWidget *grid = gtk_grid_new();
	GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *btn_ok = gtk_button_new_with_label("Save to B+Tree");
	GtkWidget *btn_cancel = gtk_button_new_with_label("Cancel");
	char id_buf[32];

	dlg->app = app;
	dlg->is_edit = is_edit;
	dlg->dialog = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(dlg->dialog), is_edit ? "Edit Variable-Length Record" : "New Variable-Length Record");
	gtk_window_set_transient_for(GTK_WINDOW(dlg->dialog), GTK_WINDOW(app->win));
	gtk_window_set_modal(GTK_WINDOW(dlg->dialog), TRUE);
	gtk_window_set_default_size(GTK_WINDOW(dlg->dialog), 460, 270);
	g_signal_connect_swapped(dlg->dialog, "destroy", G_CALLBACK(g_free), dlg);

	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_widget_set_margin_start(vbox, 14);
	gtk_widget_set_margin_end(vbox, 14);
	gtk_widget_set_margin_top(vbox, 14);
	gtk_widget_set_margin_bottom(vbox, 14);

	dlg->ent_id = gtk_entry_new();
	dlg->ent_name = gtk_entry_new();
	dlg->ent_surname = gtk_entry_new();
	dlg->ent_city = gtk_entry_new();
	dlg->ent_email = gtk_entry_new();
	gtk_widget_set_hexpand(dlg->ent_email, TRUE);

	if (is_edit && row != NULL)
	{
		dlg->edit_id = row->id;
		snprintf(id_buf, sizeof(id_buf), "%lld", (long long)row->id);
		gtk_editable_set_text(GTK_EDITABLE(dlg->ent_id), id_buf);
		gtk_editable_set_editable(GTK_EDITABLE(dlg->ent_id), FALSE);
		gtk_editable_set_text(GTK_EDITABLE(dlg->ent_name), row->name);
		gtk_editable_set_text(GTK_EDITABLE(dlg->ent_surname), row->surname);
		gtk_editable_set_text(GTK_EDITABLE(dlg->ent_city), row->city);
		gtk_editable_set_text(GTK_EDITABLE(dlg->ent_email), row->email);
	}

	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("ID (Key):"), 0, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), dlg->ent_id, 1, 0, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Name:"), 0, 1, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), dlg->ent_name, 1, 1, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Last Name:"), 0, 2, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), dlg->ent_surname, 1, 2, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("City:"), 0, 3, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), dlg->ent_city, 1, 3, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), gtk_label_new("EMail:"), 0, 4, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), dlg->ent_email, 1, 4, 1, 1);

	gtk_box_append(GTK_BOX(hbox), btn_ok);
	gtk_box_append(GTK_BOX(hbox), btn_cancel);
	gtk_box_append(GTK_BOX(vbox), grid);
	gtk_box_append(GTK_BOX(vbox), hbox);
	gtk_window_set_child(GTK_WINDOW(dlg->dialog), vbox);

	g_signal_connect(btn_ok, "clicked", G_CALLBACK(on_dialog_save), dlg);
	g_signal_connect(btn_cancel, "clicked", G_CALLBACK(on_dialog_cancel), dlg);
	gtk_window_present(GTK_WINDOW(dlg->dialog));
}

static void on_btn_add(GtkButton *btn, gpointer user_data)
{
	(void)btn;
	open_record_dialog((grid_app_t *)user_data, 0, NULL);
}

static void on_btn_edit(GtkButton *btn, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	GObject *sel = gtk_single_selection_get_selected_item(app->selection);
	(void)btn;
	if (sel != NULL)
		open_record_dialog(app, 1, VLC_ROW_ITEM(sel));
}

static void on_row_activated(GtkColumnView *cv, guint position, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	GObject *item = g_list_model_get_item(G_LIST_MODEL(app->selection), position);
	(void)cv;
	if (item != NULL)
	{
		open_record_dialog(app, 1, VLC_ROW_ITEM(item));
		g_object_unref(item);
	}
}

static void on_btn_delete(GtkButton *btn, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	GObject *sel = gtk_single_selection_get_selected_item(app->selection);
	(void)btn;
	if (sel != NULL)
	{
		vlc_btree_delete(app->tree, VLC_ROW_ITEM(sel)->id);
		reload_grid_from_btree(app);
	}
}

static void on_btn_populate(GtkButton *btn, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	const char *names[5] = {"Ada", "Massimiliano Alessandro", "Luca", "Elena Sofia", "Marco"};
	const char *surnames[5] = {"Re", "Castelnuovo-Montefeltro", "Verdi", "De Santis", "Ferrari"};
	const char *cities[5] = {"Palermo", "San Benedetto del Tronto", "Roma", "Torino", "Napoli"};
	int64_t i;
	(void)btn;

	for (i = 1; i <= 200; i++)
	{
		char email_buf[128];
		uint32_t plen = 0;
		uint8_t *payload;
		snprintf(email_buf, sizeof(email_buf),
				 (i % 3 == 0) ? "customer.long.account.%lld@enterprise-example.it" : "u%lld@ex.it",
				 (long long)i);
		payload = pack_customer_var(names[i % 5], surnames[(i * 3) % 5], cities[(i * 7) % 5], email_buf, &plen);
		if (payload != NULL)
		{
			vlc_btree_insert_var(app->tree, i * 10, payload, plen);
			g_free(payload);
		}
	}
	reload_grid_from_btree(app);
}

static void on_btn_filter(GtkButton *btn, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	const char *smin = gtk_editable_get_text(GTK_EDITABLE(app->entry_min));
	const char *smax = gtk_editable_get_text(GTK_EDITABLE(app->entry_max));
	(void)btn;
	if (smin != NULL && *smin != '\0' && smax != NULL && *smax != '\0')
	{
		app->filter_active = 1;
		app->filter_min = g_ascii_strtoll(smin, NULL, 10);
		app->filter_max = g_ascii_strtoll(smax, NULL, 10);
		reload_grid_from_btree(app);
	}
}

static void on_btn_reset_filter(GtkButton *btn, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	(void)btn;
	app->filter_active = 0;
	gtk_editable_set_text(GTK_EDITABLE(app->entry_min), "");
	gtk_editable_set_text(GTK_EDITABLE(app->entry_max), "");
	reload_grid_from_btree(app);
}

static void on_activate(GtkApplication *gtk_app, gpointer user_data)
{
	grid_app_t *app = (grid_app_t *)user_data;
	GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *scroll = gtk_scrolled_window_new();
	GtkWidget *btn_add = gtk_button_new_with_label("Add");
	GtkWidget *btn_edit = gtk_button_new_with_label("Edit");
	GtkWidget *btn_del = gtk_button_new_with_label("Delete");
	GtkWidget *btn_pop = gtk_button_new_with_label("Populate 200");
	GtkWidget *btn_flt = gtk_button_new_with_label("Filter Range");
	GtkWidget *btn_all = gtk_button_new_with_label("Show All");
	GtkCssProvider *css = gtk_css_provider_new();

	gtk_css_provider_load_from_string(css,
									  "columnview listview row cell { border-right: 1px solid #d0d7de; border-bottom: 1px solid #d0d7de; }"
									  "columnview header button { font-weight: bold; background: #f6f8fa; border-right: 1px solid #d0d7de; }");
	gtk_style_context_add_provider_for_display(gdk_display_get_default(),
											   GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(css);

	app->win = gtk_application_window_new(gtk_app);
	gtk_window_set_title(GTK_WINDOW(app->win), "libvlcbtree - Variable-Length Tabular Grid (GtkColumnView)");
	gtk_window_set_default_size(GTK_WINDOW(app->win), 1040, 620);

	app->store = g_list_store_new(VLC_TYPE_ROW_ITEM);
	app->selection = gtk_single_selection_new(G_LIST_MODEL(app->store));
	app->column_view = gtk_column_view_new(GTK_SELECTION_MODEL(app->selection));
	gtk_column_view_set_show_row_separators(GTK_COLUMN_VIEW(app->column_view), TRUE);
	gtk_column_view_set_show_column_separators(GTK_COLUMN_VIEW(app->column_view), TRUE);

	add_grid_column(GTK_COLUMN_VIEW(app->column_view), "ID (Key)", 0, 100, FALSE);
	add_grid_column(GTK_COLUMN_VIEW(app->column_view), "Name", 1, 160, FALSE);
	add_grid_column(GTK_COLUMN_VIEW(app->column_view), "Last Name", 2, 180, FALSE);
	add_grid_column(GTK_COLUMN_VIEW(app->column_view), "City", 3, 180, FALSE);
	add_grid_column(GTK_COLUMN_VIEW(app->column_view), "EMail", 4, 260, TRUE);
	add_grid_column(GTK_COLUMN_VIEW(app->column_view), "Bytes", 5, 80, FALSE);

	app->entry_min = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(app->entry_min), "From ID");
	gtk_editable_set_width_chars(GTK_EDITABLE(app->entry_min), 8);
	app->entry_max = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(app->entry_max), "To ID");
	gtk_editable_set_width_chars(GTK_EDITABLE(app->entry_max), 8);
	app->label_status = gtk_label_new("Ready");

	gtk_box_append(GTK_BOX(toolbar), btn_add);
	gtk_box_append(GTK_BOX(toolbar), btn_edit);
	gtk_box_append(GTK_BOX(toolbar), btn_del);
	gtk_box_append(GTK_BOX(toolbar), btn_pop);
	gtk_box_append(GTK_BOX(toolbar), app->entry_min);
	gtk_box_append(GTK_BOX(toolbar), app->entry_max);
	gtk_box_append(GTK_BOX(toolbar), btn_flt);
	gtk_box_append(GTK_BOX(toolbar), btn_all);

	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), app->column_view);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(vbox), toolbar);
	gtk_box_append(GTK_BOX(vbox), scroll);
	gtk_box_append(GTK_BOX(vbox), app->label_status);
	gtk_window_set_child(GTK_WINDOW(app->win), vbox);

	g_signal_connect(btn_add, "clicked", G_CALLBACK(on_btn_add), app);
	g_signal_connect(btn_edit, "clicked", G_CALLBACK(on_btn_edit), app);
	g_signal_connect(btn_del, "clicked", G_CALLBACK(on_btn_delete), app);
	g_signal_connect(btn_pop, "clicked", G_CALLBACK(on_btn_populate), app);
	g_signal_connect(btn_flt, "clicked", G_CALLBACK(on_btn_filter), app);
	g_signal_connect(btn_all, "clicked", G_CALLBACK(on_btn_reset_filter), app);
	g_signal_connect(app->column_view, "activate", G_CALLBACK(on_row_activated), app);

	reload_grid_from_btree(app);
	gtk_window_present(GTK_WINDOW(app->win));
}

int main(int argc, char **argv)
{
	grid_app_t app;
	GtkApplication *gtk_app;
	int status;
	memset(&app, 0, sizeof(app));
	if (vlc_btree_open(&app.tree, "anagrafica_gtk4_varlen.db", 0) != VLC_BTREE_OK)
		return 1;
	gtk_app = gtk_application_new("it.vincenzo.vlcbtree.gridvarlen", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), &app);
	status = g_application_run(G_APPLICATION(gtk_app), argc, argv);
	g_object_unref(gtk_app);
	vlc_btree_close(app.tree);
	return status;
}
