/* settings_ui.c — fenêtre Paramètres (enregistrés à la fermeture).   (↔ SettingsActivity.kt) */
#include <stdlib.h>
#include <string.h>

#include "app.h"

static struct {
    GtkWidget *win, *playlist, *resume, *cache, *hw, *deint, *aspect, *guide, *margin, *recdir, *lang, *upd, *upd_status;
    GtkWidget *timefmt;
    GtkWidget *plsel, *plname, *epg;        /* playlists mémorisées, guide XMLTV de la playlist */
    gboolean pl_lock;
    GtkWidget *ts;                          /* pause en différé (timeshift.c) */
    GtkWidget *autoplay, *delay, *hud, *pipsz, *thin, *sizes;   /* parité avec Windows */
    GtkWidget *chlist, *chhdr;              /* chaînes : masquer, renommer, réordonner */
    gboolean ch_lock;
    GtkWidget *disc, *disc_status;          /* détection du HDHomeRun (discover.c) */
    GtkWidget *ac4, *ac4_dl, *ac4_info;     /* son des chaînes ATSC 3.0 (ac4.c) */
    gboolean ac4_lock;
} S;

static GtkWidget *dropdown(int arr, const char *cur, int defidx)
{
    GtkWidget *d = gtk_drop_down_new_from_strings((const char *const *)TA(arr));
    const char *const *v = TV(arr);
    guint sel = (guint)defidx;
    for (guint i = 0; v[i]; i++)
        if (!strcmp(v[i], cur)) sel = i;
    gtk_drop_down_set_selected(GTK_DROP_DOWN(d), sel);
    return d;
}

static const char *dd_value(GtkWidget *d, int arr)
{
    guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(d));
    const char *const *v = TV(arr);
    for (guint k = 0; v[k]; k++)
        if (k == i) return v[k];
    return v[0];
}

static int row_n;

static void add_row(GtkWidget *grid, const char *label, GtkWidget *w, const char *help)
{
    GtkWidget *l = gtk_label_new(label);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_widget_set_hexpand(w, TRUE);
    if (GTK_IS_SWITCH(w)) { gtk_widget_set_halign(w, GTK_ALIGN_START); gtk_widget_set_hexpand(w, FALSE); }
    gtk_grid_attach(GTK_GRID(grid), l, 0, row_n, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), w, 1, row_n, 1, 1);
    row_n++;
    if (help) {
        GtkWidget *h = gtk_label_new(help);
        gtk_label_set_xalign(GTK_LABEL(h), 0);
        gtk_label_set_wrap(GTK_LABEL(h), TRUE);
        gtk_widget_add_css_class(h, "dim-label");
        gtk_grid_attach(GTK_GRID(grid), h, 1, row_n++, 1, 1);
    }
}

static void add_title(GtkWidget *grid, const char *t)
{
    GtkWidget *l = gtk_label_new(t);
    gtk_widget_add_css_class(l, "heading");
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_set_margin_top(l, row_n ? 14 : 0);
    gtk_grid_attach(GTK_GRID(grid), l, 0, row_n++, 2, 1);
}

static GtkWidget *sw_new(gboolean on)
{
    GtkWidget *s = gtk_switch_new();
    gtk_switch_set_active(GTK_SWITCH(s), on);
    return s;
}

/* ---- Chaînes : liste de toutes les chaînes (case = visible), ▲ ▼, renommer, nom d'origine, tout afficher ---- */
static int ch_sel(void)
{
    GtkListBoxRow *r = S.chlist ? gtk_list_box_get_selected_row(GTK_LIST_BOX(S.chlist)) : NULL;
    return r ? gtk_list_box_row_get_index(r) : -1;
}

static void ch_header(void)
{
    if (!S.chhdr) return;
    int vis = 0;
    for (int i = 0; i < app.ch.n; i++) vis += !app.ch.v[i].hidden;
    char *t = TF(S_ch_count, app.ch.n, vis);
    gtk_label_set_text(GTK_LABEL(S.chhdr), t);
    g_free(t);
}

static void on_ch_toggled(GtkCheckButton *b, gpointer ud)
{
    if (S.ch_lock) return;
    app_channel_hide(GPOINTER_TO_INT(ud), !gtk_check_button_get_active(b));
    ch_header();
}

static void ch_fill(int sel)
{
    if (!S.chlist) return;
    S.ch_lock = TRUE;
    gtk_list_box_remove_all(GTK_LIST_BOX(S.chlist));
    for (int i = 0; i < app.ch.n; i++) {
        const Channel *c = &app.ch.v[i];
        GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *cb = gtk_check_button_new();
        gtk_check_button_set_active(GTK_CHECK_BUTTON(cb), !c->hidden);
        g_signal_connect(cb, "toggled", G_CALLBACK(on_ch_toggled), GINT_TO_POINTER(i));
        gtk_box_append(GTK_BOX(row), cb);
        char n[16];
        if (!*c->num) g_snprintf(n, sizeof n, "%d", i + 1);
        GtkWidget *num = gtk_label_new(*c->num ? c->num : n);
        gtk_label_set_width_chars(GTK_LABEL(num), 5);
        gtk_label_set_xalign(GTK_LABEL(num), 1);
        gtk_box_append(GTK_BOX(row), num);
        GtkWidget *nm = gtk_label_new(c->name);
        gtk_label_set_xalign(GTK_LABEL(nm), 0);
        gtk_label_set_ellipsize(GTK_LABEL(nm), PANGO_ELLIPSIZE_END);
        gtk_widget_set_hexpand(nm, TRUE);
        if (c->hidden) gtk_widget_add_css_class(nm, "dim-label");
        gtk_box_append(GTK_BOX(row), nm);
        GtkWidget *u = gtk_label_new(ch_renamed(c) ? c->orig : c->url);    /* nom d'origine si renommée */
        gtk_label_set_ellipsize(GTK_LABEL(u), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(u), 28);
        gtk_widget_add_css_class(u, "dim-label");
        gtk_box_append(GTK_BOX(row), u);
        gtk_list_box_append(GTK_LIST_BOX(S.chlist), row);
    }
    GtkListBoxRow *r = sel >= 0 ? gtk_list_box_get_row_at_index(GTK_LIST_BOX(S.chlist), sel) : NULL;
    if (r) {
        gtk_list_box_select_row(GTK_LIST_BOX(S.chlist), r);
        gtk_widget_grab_focus(GTK_WIDGET(r));
    }
    ch_header();
    S.ch_lock = FALSE;
}

/* la liste est refaite hors des signaux de ses propres lignes */
static int ch_pending_sel = -1;
static guint ch_idle;

static gboolean ch_fill_idle(gpointer p)
{
    (void)p;
    ch_idle = 0;
    ch_fill(ch_pending_sel);
    return G_SOURCE_REMOVE;
}

static void ch_refill(int sel)
{
    ch_pending_sel = sel;
    if (!ch_idle) ch_idle = g_idle_add(ch_fill_idle, NULL);
}

void settings_channels_refresh(void) { if (S.chlist) ch_refill(ch_sel()); }

static void on_rename_activate(GtkEntry *e, gpointer ud)
{
    int i = GPOINTER_TO_INT(ud);
    app_channel_rename(i, gtk_editable_get_text(GTK_EDITABLE(e)));
    gtk_window_destroy(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(e))));
    ch_refill(i);
}

/* F2 : petite fenêtre avec le nom ; Entrée = valider (vide = nom d'origine), Échap = annuler. */
static void rename_dialog(int i)
{
    if (i < 0 || i >= app.ch.n) return;
    GtkWidget *w = ui_window(T(S_ch_menu_rename), 380, -1);
    if (S.win) gtk_window_set_transient_for(GTK_WINDOW(w), GTK_WINDOW(S.win));
    gtk_window_set_modal(GTK_WINDOW(w), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(w), TRUE);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_margin_start(box, 14);
    gtk_widget_set_margin_end(box, 14);
    gtk_widget_set_margin_top(box, 12);
    gtk_widget_set_margin_bottom(box, 12);
    char *o = g_strdup_printf("%s : %s", T(S_ch_orig), app.ch.v[i].orig ? app.ch.v[i].orig : "");
    GtkWidget *l = gtk_label_new(o);
    g_free(o);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_widget_add_css_class(l, "dim-label");
    gtk_box_append(GTK_BOX(box), l);
    GtkWidget *e = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(e), app.ch.v[i].name);
    gtk_entry_set_max_length(GTK_ENTRY(e), 120);
    g_signal_connect(e, "activate", G_CALLBACK(on_rename_activate), GINT_TO_POINTER(i));
    gtk_box_append(GTK_BOX(box), e);
    gtk_window_set_child(GTK_WINDOW(w), box);
    gtk_window_present(GTK_WINDOW(w));
    gtk_widget_grab_focus(e);
    gtk_editable_select_region(GTK_EDITABLE(e), 0, -1);
}

static void ch_move(int dir)
{
    int t = app_channel_move(ch_sel(), dir);
    if (t >= 0) ch_refill(t);
}

static void on_ch_up(GtkButton *b, gpointer ud) { (void)b; (void)ud; ch_move(-1); }
static void on_ch_down(GtkButton *b, gpointer ud) { (void)b; (void)ud; ch_move(1); }
static void on_ch_rename(GtkButton *b, gpointer ud) { (void)b; (void)ud; rename_dialog(ch_sel()); }
static void on_ch_orig(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    int s = ch_sel();
    if (s < 0) return;
    app_channel_rename(s, "");
    ch_refill(s);
}
static void on_ch_showall(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    app_channels_show_all();
    ch_refill(ch_sel());
}

static void on_ch_activated(GtkListBox *lb, GtkListBoxRow *r, gpointer ud)
{
    (void)lb; (void)ud;
    app_play(gtk_list_box_row_get_index(r));
}

static gboolean on_ch_key(GtkEventControllerKey *c, guint kv, guint code, GdkModifierType st, gpointer ud)
{
    (void)c; (void)code; (void)ud;
    if (kv == GDK_KEY_F2) { rename_dialog(ch_sel()); return TRUE; }
    if ((st & GDK_ALT_MASK) && (kv == GDK_KEY_Up || kv == GDK_KEY_KP_Up)) { ch_move(-1); return TRUE; }
    if ((st & GDK_ALT_MASK) && (kv == GDK_KEY_Down || kv == GDK_KEY_KP_Down)) { ch_move(1); return TRUE; }
    return FALSE;
}

static void add_channels_section(GtkWidget *grid)
{
    S.chhdr = gtk_label_new("");
    gtk_widget_add_css_class(S.chhdr, "heading");
    gtk_label_set_xalign(GTK_LABEL(S.chhdr), 0);
    gtk_widget_set_margin_top(S.chhdr, 14);
    gtk_grid_attach(GTK_GRID(grid), S.chhdr, 0, row_n++, 2, 1);
    GtkWidget *h = gtk_label_new(T(S_ch_help));
    gtk_label_set_xalign(GTK_LABEL(h), 0);
    gtk_label_set_wrap(GTK_LABEL(h), TRUE);
    gtk_widget_add_css_class(h, "dim-label");
    gtk_grid_attach(GTK_GRID(grid), h, 0, row_n++, 2, 1);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(sw), 300);
    gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(sw), TRUE);
    S.chlist = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(S.chlist), GTK_SELECTION_SINGLE);
    gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(S.chlist), FALSE);
    g_signal_connect(S.chlist, "row-activated", G_CALLBACK(on_ch_activated), NULL);
    GtkEventController *k = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
    g_signal_connect(k, "key-pressed", G_CALLBACK(on_ch_key), NULL);
    gtk_widget_add_controller(S.chlist, k);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), S.chlist);
    gtk_widget_set_hexpand(sw, TRUE);
    gtk_grid_attach(GTK_GRID(grid), sw, 0, row_n++, 2, 1);
    GtkWidget *br = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    struct { int s; GCallback cb; } bt[] = {
        { S_ch_up, G_CALLBACK(on_ch_up) }, { S_ch_down, G_CALLBACK(on_ch_down) }, { S_ch_rename, G_CALLBACK(on_ch_rename) },
        { S_ch_orig, G_CALLBACK(on_ch_orig) }, { S_ch_showall, G_CALLBACK(on_ch_showall) } };
    for (size_t i = 0; i < G_N_ELEMENTS(bt); i++) {
        GtkWidget *b = gtk_button_new_with_label(T(bt[i].s));
        g_signal_connect(b, "clicked", bt[i].cb, NULL);
        gtk_box_append(GTK_BOX(br), b);
    }
    gtk_grid_attach(GTK_GRID(grid), br, 0, row_n++, 2, 1);
    ch_fill(app.cur);
}

/* Clic droit › Renommer… sur la liste principale : Paramètres ouverts sur la chaîne, renommage proposé. */
void settings_channels_rename(int idx)
{
    settings_window_show();
    if (!S.chlist || idx < 0 || idx >= app.ch.n) return;
    ch_fill(idx);
    rename_dialog(idx);
}

static GtkWidget *spin_new(int lo, int hi, int step, int val)
{
    GtkWidget *s = gtk_spin_button_new_with_range(lo, hi, step);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(s), val);
    gtk_widget_set_halign(s, GTK_ALIGN_START);
    return s;
}

static void on_folder_chosen(GObject *src, GAsyncResult *res, gpointer ud)
{
    (void)ud;
    GFile *f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (f && S.recdir) {
        char *p = g_file_get_path(f);
        if (p) gtk_editable_set_text(GTK_EDITABLE(S.recdir), p);
        g_free(p);
    }
    if (f) g_object_unref(f);
}

static void on_choose(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    GtkFileDialog *d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, T(S_set_rec_dir));
    char *cur = cfg_rec_dir();
    GFile *f = g_file_new_for_path(cur);
    gtk_file_dialog_set_initial_folder(d, f);
    g_object_unref(f);
    g_free(cur);
    gtk_file_dialog_select_folder(d, GTK_WINDOW(S.win), NULL, on_folder_chosen, NULL);
    g_object_unref(d);
}

static void on_tuner(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    tuner_window_show();
}

static void on_upd_result(const char *msg, gpointer ud)
{
    (void)ud;
    if (S.upd_status) gtk_label_set_text(GTK_LABEL(S.upd_status), msg);
}

static void on_check_now(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    gtk_label_set_text(GTK_LABEL(S.upd_status), T(S_update_checking));
    update_check(on_upd_result, NULL);
}

static void on_keys(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    app_show_keys();
}

/* ---- son ATSC 3.0 (AC-4) ---------------------------------------------------- */
void settings_ac4_refresh(void)
{
    if (!S.win || !S.ac4) return;
    gboolean inst = ac4_installed(), busy = ac4_busy_downloading();
    S.ac4_lock = TRUE;
    gtk_switch_set_active(GTK_SWITCH(S.ac4), cfg.ac4 && inst);
    S.ac4_lock = FALSE;
    gtk_widget_set_sensitive(S.ac4_dl, !busy);
    gtk_button_set_label(GTK_BUTTON(S.ac4_dl), T(inst ? S_ac4_redownload : S_ac4_download));
    gtk_label_set_text(GTK_LABEL(S.ac4_info), T(busy ? S_ac4_downloading : inst ? S_ac4_installed : S_ac4_help));
}

static void on_ac4_toggled(GObject *o, GParamSpec *ps, gpointer ud)
{
    (void)ps; (void)ud;
    if (S.ac4_lock) return;
    ac4_set_enabled(gtk_switch_get_active(GTK_SWITCH(o)));
    settings_ac4_refresh();
}

static void on_ac4_dl(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    ac4_download();
}

/* ---- playlists mémorisées et guide XMLTV ------------------------------------------- */
static void fill_plsel(void)
{
    S.pl_lock = TRUE;
    GtkStringList *sl = gtk_string_list_new(NULL);
    for (int i = 0; i < NPL; i++) {
        char *t = pl_label(i);
        gtk_string_list_append(sl, t);
        g_free(t);
    }
    gtk_drop_down_set_model(GTK_DROP_DOWN(S.plsel), G_LIST_MODEL(sl));
    g_object_unref(sl);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(S.plsel), (guint)cfg.pl_cur);
    S.pl_lock = FALSE;
}

/* Champs de la playlist en cours → réglages ; TRUE si son adresse a changé. */
static gboolean commit_source(gboolean *epg_changed)
{
    char *url = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(S.playlist))));
    if (!*url && cfg.pl_cur == 0) cfg_set(&url, DEFAULT_PLAYLIST);     /* la première playlist n'est jamais vide */
    gboolean pl_changed = strcmp(url, cfg.playlist_url) != 0;
    if (pl_changed) cfg.playlist_user = TRUE;
    cfg_set(&cfg.playlist_url, url);
    g_free(url);
    char *name = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(S.plname))));
    cfg_set(&cfg.pl_name[cfg.pl_cur], name);
    g_free(name);
    char *epg = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(S.epg))));
    if (epg_changed) *epg_changed = strcmp(epg, cfg.pl_epg[cfg.pl_cur]) != 0;
    cfg_set(&cfg.pl_epg[cfg.pl_cur], epg);
    g_free(epg);
    return pl_changed;
}

static void source_fields(void)
{
    gtk_editable_set_text(GTK_EDITABLE(S.playlist), cfg.playlist_url);
    gtk_editable_set_text(GTK_EDITABLE(S.plname), cfg.pl_name[cfg.pl_cur]);
    gtk_editable_set_text(GTK_EDITABLE(S.epg), cfg.pl_epg[cfg.pl_cur]);
}

static gboolean pl_switch_idle(gpointer p)
{
    app_pl_switch((int)GPOINTER_TO_UINT(p));
    return G_SOURCE_REMOVE;
}

/* Autre playlist choisie : la saisie de la playlist quittée est gardée, puis on passe à l'autre. */
static void on_plsel(GObject *o, GParamSpec *ps, gpointer ud)
{
    (void)ps; (void)ud;
    if (S.pl_lock) return;
    guint sel = gtk_drop_down_get_selected(GTK_DROP_DOWN(o));
    if (sel >= NPL || (int)sel == cfg.pl_cur) return;
    gboolean epg_changed = FALSE;
    commit_source(&epg_changed);
    cfg_save();
    /* après le signal du menu (qui sera rempli à nouveau) ; rappelle settings_playlist_changed */
    g_idle_add(pl_switch_idle, GUINT_TO_POINTER(sel));
}

static void on_epg_chosen(GObject *src, GAsyncResult *res, gpointer ud)
{
    (void)ud;
    GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
    if (f && S.epg) {
        char *p = g_file_get_path(f);
        if (p) gtk_editable_set_text(GTK_EDITABLE(S.epg), p);
        g_free(p);
    }
    if (f) g_object_unref(f);
}

static void on_epg_browse(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    GtkFileDialog *d = gtk_file_dialog_new();
    gtk_file_dialog_set_title(d, T(S_xmltv_choose));
    GtkFileFilter *ff = gtk_file_filter_new();
    gtk_file_filter_set_name(ff, "XMLTV (*.xml, *.xml.gz, *.zip)");
    gtk_file_filter_add_suffix(ff, "xml");
    gtk_file_filter_add_suffix(ff, "gz");
    gtk_file_filter_add_suffix(ff, "zip");
    GListStore *fl = g_list_store_new(GTK_TYPE_FILE_FILTER);
    g_list_store_append(fl, ff);
    gtk_file_dialog_set_filters(d, G_LIST_MODEL(fl));
    g_object_unref(fl);
    g_object_unref(ff);
    gtk_file_dialog_open(d, GTK_WINDOW(S.win), NULL, on_epg_chosen, NULL);
    g_object_unref(d);
}

/* ---- détection du HDHomeRun ---------------------------------------------------- */
void settings_playlist_changed(const char *status)
{
    if (!S.win) return;
    fill_plsel();
    source_fields();
    if (status) gtk_label_set_text(GTK_LABEL(S.disc_status), status);
}

static void on_disc_pick(gpointer p) { discover_use(p); }

static void on_disc_done(DiscDev *d, int n, gpointer ud)
{
    (void)ud;
    if (S.win) {
        gtk_widget_set_sensitive(S.disc, TRUE);
        gtk_label_set_text(GTK_LABEL(S.disc_status), "");
    }
    if (n == 0) {
        ui_message(S.win ? GTK_WINDOW(S.win) : app.win, T(S_disc_button), T(S_disc_none_desk));
    } else if (n == 1 || !S.win) {
        discover_use(&d[0]);
    } else {
        GtkWidget *m = menu_new(S.disc);
        for (int i = 0; i < n; i++) {
            char *t = g_strdup_printf("%s  —  %s%s%s", disc_label(&d[i]), d[i].ip, d[i].model[0] ? "  ·  " : "", d[i].model);
            menu_add(m, t, on_disc_pick, g_memdup2(&d[i], sizeof d[i]), g_free);
            g_free(t);
        }
        menu_popup(m);
    }
}

static void on_disc(GtkButton *b, gpointer ud)
{
    (void)b; (void)ud;
    if (discover_busy()) return;
    gtk_widget_set_sensitive(S.disc, FALSE);
    gtk_label_set_text(GTK_LABEL(S.disc_status), T(S_disc_searching));
    discover_run(on_disc_done, NULL);
}

static gboolean on_close(GtkWindow *w, gpointer ud)
{
    (void)w; (void)ud;
    gboolean epg_changed = FALSE;
    gboolean pl_changed = commit_source(&epg_changed);
    const char *lang = dd_value(S.lang, A_lang);
    gboolean lang_changed = strcmp(lang, cfg.lang) != 0;
    int time_fmt = atoi(dd_value(S.timefmt, A_timefmt));
    gboolean time_changed = time_fmt != cfg.time_fmt;
    cfg.time_fmt = time_fmt;
    int caching = atoi(dd_value(S.cache, A_cache));
    gboolean hw = gtk_switch_get_active(GTK_SWITCH(S.hw)), guide = gtk_switch_get_active(GTK_SWITCH(S.guide));
    const char *deint = dd_value(S.deint, A_deint), *aspect = dd_value(S.aspect, A_aspect);
    gboolean ts = gtk_switch_get_active(GTK_SWITCH(S.ts));
    gboolean play_changed = caching != cfg.caching || hw != cfg.hw || strcmp(deint, cfg.deint) || strcmp(aspect, cfg.aspect) ||
                            guide != cfg.show_guide || ts != cfg.timeshift;
    cfg.timeshift = ts;
    cfg.resume = gtk_switch_get_active(GTK_SWITCH(S.resume));
    cfg.autoplay = gtk_switch_get_active(GTK_SWITCH(S.autoplay));
    gtk_spin_button_update(GTK_SPIN_BUTTON(S.delay));
    gtk_spin_button_update(GTK_SPIN_BUTTON(S.hud));
    gtk_spin_button_update(GTK_SPIN_BUTTON(S.pipsz));
    cfg.audio_delay = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(S.delay));
    cfg.hud_secs = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(S.hud));
    cfg.pip_size = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(S.pipsz));
    cfg.thin = gtk_switch_get_active(GTK_SWITCH(S.thin));
    char *sizes = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(S.sizes))));
    if (strcmp(sizes, cfg.sizes)) cfg.size_idx = -1;
    cfg_set(&cfg.sizes, sizes);
    g_free(sizes);
    cfg.caching = caching;
    cfg.hw = hw;
    cfg_set(&cfg.deint, deint);
    cfg_set(&cfg.aspect, aspect);
    cfg.show_guide = guide;
    cfg.rec_margin = atoi(dd_value(S.margin, A_margin));
    char *dir = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(S.recdir))));
    cfg_set(&cfg.rec_dir, dir);
    g_free(dir);
    cfg_set(&cfg.lang, lang);
    cfg.check_updates = gtk_switch_get_active(GTK_SWITCH(S.upd));
    cfg_save();
    app_ui_options_changed();
    if (lang_changed) ui_message(app.win, T(S_set_lang), T(S_set_lang_restart));
    if (time_changed) app_time_format_changed();
    app_playlists_changed();
    if (pl_changed || play_changed) app_options_changed(pl_changed);
    else if (epg_changed) app_refresh_guide(TRUE);
    memset(&S, 0, sizeof S);
    return FALSE;
}

void settings_window_show(void)
{
    if (S.win) { gtk_window_present(GTK_WINDOW(S.win)); return; }
    S.win = ui_window(T(S_settings), 640, 640);
    g_signal_connect(S.win, "close-request", G_CALLBACK(on_close), NULL);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_window_set_child(GTK_WINDOW(S.win), sw);
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 14);
    gtk_widget_set_margin_start(grid, 18);
    gtk_widget_set_margin_end(grid, 18);
    gtk_widget_set_margin_top(grid, 16);
    gtk_widget_set_margin_bottom(grid, 16);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), grid);
    row_n = 0;

    add_title(grid, T(S_set_cat_play));
    GtkWidget *pr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    S.plsel = gtk_drop_down_new(G_LIST_MODEL(gtk_string_list_new(NULL)), NULL);
    gtk_widget_set_tooltip_text(S.plsel, "Ctrl+1…5");
    gtk_box_append(GTK_BOX(pr), S.plsel);
    GtkWidget *nl = gtk_label_new(T(S_pl_name));
    gtk_box_append(GTK_BOX(pr), nl);
    S.plname = gtk_entry_new();
    gtk_entry_set_max_length(GTK_ENTRY(S.plname), 40);
    gtk_widget_set_hexpand(S.plname, TRUE);
    gtk_box_append(GTK_BOX(pr), S.plname);
    add_row(grid, T(S_pl_playlist), pr, NULL);
    S.playlist = gtk_entry_new();
    add_row(grid, T(S_set_playlist), S.playlist, T(S_set_playlist_help));
    GtkWidget *er = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    S.epg = gtk_entry_new();
    gtk_widget_set_hexpand(S.epg, TRUE);
    gtk_box_append(GTK_BOX(er), S.epg);
    GtkWidget *eb = gtk_button_new_with_label("…");
    gtk_widget_set_tooltip_text(eb, T(S_xmltv_choose));
    g_signal_connect(eb, "clicked", G_CALLBACK(on_epg_browse), NULL);
    gtk_box_append(GTK_BOX(er), eb);
    add_row(grid, "XMLTV", er, T(S_xmltv_label));
    fill_plsel();
    source_fields();
    g_signal_connect(S.plsel, "notify::selected", G_CALLBACK(on_plsel), NULL);
    GtkWidget *drow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    S.disc = gtk_button_new_with_label(T(S_disc_button));
    gtk_widget_set_sensitive(S.disc, !discover_busy());
    g_signal_connect(S.disc, "clicked", G_CALLBACK(on_disc), NULL);
    gtk_box_append(GTK_BOX(drow), S.disc);
    S.disc_status = gtk_label_new(discover_busy() ? T(S_disc_searching) : "");
    gtk_label_set_wrap(GTK_LABEL(S.disc_status), TRUE);
    gtk_label_set_xalign(GTK_LABEL(S.disc_status), 0);
    gtk_box_append(GTK_BOX(drow), S.disc_status);
    gtk_grid_attach(GTK_GRID(grid), drow, 1, row_n++, 1, 1);
    S.resume = sw_new(cfg.resume);
    add_row(grid, T(S_set_resume), S.resume, NULL);
    S.autoplay = sw_new(cfg.autoplay);
    add_row(grid, T(S_set_autoplay), S.autoplay, NULL);
    char cache[16];
    g_snprintf(cache, sizeof cache, "%d", cfg.caching);
    S.cache = dropdown(A_cache, cache, 1);
    add_row(grid, T(S_set_cache), S.cache, NULL);
    S.hw = sw_new(cfg.hw);
    add_row(grid, T(S_set_hw), S.hw, T(S_set_hw_help));
    S.deint = dropdown(A_deint, cfg.deint, 1);
    add_row(grid, T(S_set_deint), S.deint, NULL);
    S.aspect = dropdown(A_aspect, cfg.aspect, 0);
    add_row(grid, T(S_set_aspect), S.aspect, NULL);
    S.delay = spin_new(-10000, 10000, 10, cfg.audio_delay);
    add_row(grid, T(S_set_audio_delay), S.delay, NULL);
    S.ts = sw_new(cfg.timeshift);
    add_row(grid, T(S_ts_option), S.ts, T(S_ts_help));
    S.ac4 = sw_new(FALSE);
    g_signal_connect(S.ac4, "notify::active", G_CALLBACK(on_ac4_toggled), NULL);
    add_row(grid, T(S_ac4_option), S.ac4, NULL);
    S.ac4_info = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(S.ac4_info), 0);
    gtk_label_set_wrap(GTK_LABEL(S.ac4_info), TRUE);
    gtk_widget_add_css_class(S.ac4_info, "dim-label");
    gtk_grid_attach(GTK_GRID(grid), S.ac4_info, 1, row_n++, 1, 1);
    S.ac4_dl = gtk_button_new_with_label("");
    gtk_widget_set_halign(S.ac4_dl, GTK_ALIGN_START);
    g_signal_connect(S.ac4_dl, "clicked", G_CALLBACK(on_ac4_dl), NULL);
    gtk_grid_attach(GTK_GRID(grid), S.ac4_dl, 1, row_n++, 1, 1);

    add_title(grid, T(S_set_cat_guide));
    S.guide = sw_new(cfg.show_guide);
    add_row(grid, T(S_set_guide), S.guide, T(S_set_guide_help));
    char margin[16];
    g_snprintf(margin, sizeof margin, "%d", cfg.rec_margin);
    S.margin = dropdown(A_margin, margin, 2);
    add_row(grid, T(S_set_margin), S.margin, NULL);
    GtkWidget *dr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    S.recdir = gtk_entry_new();
    char *dir = cfg_rec_dir();
    gtk_editable_set_text(GTK_EDITABLE(S.recdir), dir);
    g_free(dir);
    gtk_widget_set_hexpand(S.recdir, TRUE);
    gtk_box_append(GTK_BOX(dr), S.recdir);
    GtkWidget *ch = gtk_button_new_with_label(T(S_choose));
    g_signal_connect(ch, "clicked", G_CALLBACK(on_choose), NULL);
    gtk_box_append(GTK_BOX(dr), ch);
    add_row(grid, T(S_set_rec_dir), dr, NULL);

    add_title(grid, T(S_set_cat_ui));
    S.lang = dropdown(A_lang, cfg.lang, 0);
    add_row(grid, T(S_set_lang), S.lang, NULL);
    char tf[4];
    g_snprintf(tf, sizeof tf, "%d", cfg.time_fmt);
    S.timefmt = dropdown(A_timefmt, tf, 0);
    add_row(grid, T(S_set_timefmt), S.timefmt, NULL);
    S.hud = spin_new(0, 60, 1, cfg.hud_secs);
    add_row(grid, T(S_set_hud), S.hud, NULL);
    S.pipsz = spin_new(15, 50, 1, cfg.pip_size);
    add_row(grid, T(S_set_pip_size), S.pipsz, NULL);
    S.thin = sw_new(cfg.thin);
    add_row(grid, T(S_menu_thin), S.thin, NULL);
    S.sizes = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(S.sizes), cfg.sizes);
    add_row(grid, T(S_set_sizes), S.sizes, T(S_set_sizes_help));
    GtkWidget *kb = gtk_button_new_with_label(T(S_keys_title));
    gtk_widget_set_halign(kb, GTK_ALIGN_START);
    g_signal_connect(kb, "clicked", G_CALLBACK(on_keys), NULL);
    gtk_grid_attach(GTK_GRID(grid), kb, 1, row_n++, 1, 1);

    add_title(grid, T(S_set_cat_tuner));
    GtkWidget *tb = gtk_button_new_with_label(T(S_tuner_title));
    gtk_widget_set_halign(tb, GTK_ALIGN_START);
    g_signal_connect(tb, "clicked", G_CALLBACK(on_tuner), NULL);
    add_row(grid, T(S_set_tuner_help), tb, NULL);
    S.upd = sw_new(cfg.check_updates);
    add_row(grid, T(S_set_updchk), S.upd, NULL);
    GtkWidget *ur = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *ub = gtk_button_new_with_label(T(S_set_updnow));
    g_signal_connect(ub, "clicked", G_CALLBACK(on_check_now), NULL);
    gtk_box_append(GTK_BOX(ur), ub);
    char *v = TF(S_version_current, APP_VERSION);
    S.upd_status = gtk_label_new(v);
    g_free(v);
    gtk_label_set_wrap(GTK_LABEL(S.upd_status), TRUE);
    gtk_label_set_xalign(GTK_LABEL(S.upd_status), 0);
    gtk_box_append(GTK_BOX(ur), S.upd_status);
    gtk_grid_attach(GTK_GRID(grid), ur, 1, row_n++, 1, 1);

    add_channels_section(grid);

    settings_ac4_refresh();
    gtk_window_present(GTK_WINDOW(S.win));
}
