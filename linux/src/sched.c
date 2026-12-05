/*
 * sched.c — enregistrements programmés depuis le guide TV.                     (↔ sched.h, Windows)
 *
 * Une programmation = chaîne (adresse du flux) + début / fin de l'émission + titre.  Elles sont gardées
 * dans ~/.config/homerun-player/schedules.ini et vérifiées toutes les 15 s : l'enregistrement démarre
 * 1 min avant le début et s'arrête à la fin + la marge réglée (⚙ Paramètres › Guide TV).
 *
 * IMPORTANT : rien ne tourne quand HomeRun Player est fermé.  L'application doit rester ouverte (et
 * l'ordinateur allumé) à l'heure de l'enregistrement ; tant qu'une programmation est en attente ou qu'un
 * enregistrement tourne, la mise en veille automatique est bloquée (gtk_application_inhibit).  Une
 * émission ratée parce que l'appli était fermée est signalée au démarrage ; une émission déjà commencée
 * est enregistrée tout de suite.
 */
#include <stdlib.h>
#include <string.h>

#include "app.h"

static Sched *g_sch;
static int g_nsch;
static gboolean g_told;                   /* explication « l'appli doit rester ouverte » déjà montrée */
static guint g_inhibit;

int sched_count(void) { return g_nsch; }
const Sched *sched_get(int i) { return i >= 0 && i < g_nsch ? &g_sch[i] : NULL; }

static char *sched_path(void) { return cfg_path("schedules.ini"); }

int sched_find(const char *url, gint64 st)
{
    for (int i = 0; i < g_nsch; i++)
        if (g_sch[i].st == st && !g_strcmp0(g_sch[i].url, url)) return i;
    return -1;
}

static void sched_free_one(Sched *s)
{
    g_free(s->url);
    g_free(s->ch);
    g_free(s->title);
}

static void sched_save(void)
{
    GKeyFile *k = g_key_file_new();
    for (int i = 0; i < g_nsch; i++) {
        char grp[16];
        g_snprintf(grp, sizeof grp, "p%d", i);
        g_key_file_set_string(k, grp, "url", g_sch[i].url);
        g_key_file_set_int64(k, grp, "start", g_sch[i].st);
        g_key_file_set_int64(k, grp, "end", g_sch[i].en);
        g_key_file_set_string(k, grp, "channel", g_sch[i].ch);
        g_key_file_set_string(k, grp, "title", g_sch[i].title);
    }
    char *path = sched_path(), *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    GError *e = NULL;
    if (!g_key_file_save_to_file(k, path, &e)) {
        g_warning("schedules.ini : %s", e->message);
        g_error_free(e);
    }
    g_free(dir);
    g_free(path);
    g_key_file_free(k);
}

void sched_load(void)
{
    GKeyFile *k = g_key_file_new();
    char *path = sched_path();
    if (g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL)) {
        gsize n = 0;
        char **grps = g_key_file_get_groups(k, &n);
        for (gsize i = 0; i < n; i++) {
            Sched s;
            s.url = g_key_file_get_string(k, grps[i], "url", NULL);
            s.st = g_key_file_get_int64(k, grps[i], "start", NULL);
            s.en = g_key_file_get_int64(k, grps[i], "end", NULL);
            s.ch = g_key_file_get_string(k, grps[i], "channel", NULL);
            s.title = g_key_file_get_string(k, grps[i], "title", NULL);
            if (!s.url || !*s.url || s.en <= s.st) { sched_free_one(&s); continue; }
            if (!s.ch) s.ch = g_strdup("");
            if (!s.title) s.title = g_strdup("");
            g_sch = g_renew(Sched, g_sch, g_nsch + 1);
            g_sch[g_nsch++] = s;
        }
        g_strfreev(grps);
    }
    g_free(path);
    g_key_file_free(k);
}

static int cmp_sched(const void *a, const void *b)
{
    gint64 x = ((const Sched *)a)->st, y = ((const Sched *)b)->st;
    return x < y ? -1 : x > y;
}

static void sched_remove(int i)
{
    if (i < 0 || i >= g_nsch) return;
    sched_free_one(&g_sch[i]);
    memmove(&g_sch[i], &g_sch[i + 1], sizeof(Sched) * (size_t)(g_nsch - i - 1));
    g_nsch--;
}

/* Bloque la mise en veille automatique tant qu'un enregistrement tourne ou est programmé. */
void sched_power(void)
{
    gboolean need = g_nsch > 0 || rec_active_count() > 0;
    if (need && !g_inhibit && app.gapp)
        g_inhibit = gtk_application_inhibit(app.gapp, app.win, GTK_APPLICATION_INHIBIT_SUSPEND, T(S_sched_inhibit));
    else if (!need && g_inhibit) {
        gtk_application_uninhibit(app.gapp, g_inhibit);
        g_inhibit = 0;
    }
}

/* Après un changement : sauvegarde, grille du guide, fenêtre Enregistrements. */
static void sched_changed(void)
{
    if (g_nsch > 1) qsort(g_sch, (size_t)g_nsch, sizeof(Sched), cmp_sched);
    sched_save();
    sched_power();
    guide_window_refresh();
    recordings_window_refresh();
}

/* « jeu. 03/12  20:30 » (g_free) */
char *sched_when(gint64 t)
{
    char *d = dm(t), *h = hm(t);
    char *s = g_strdup_printf("%s %s  %s", day_name(t, TRUE), d, h);
    g_free(d);
    g_free(h);
    return s;
}

/* Programme / déprogramme une émission du guide (chaîne idx).  Émission en cours : enregistrée tout de suite. */
void sched_toggle(int idx, const Prog *p)
{
    if (idx < 0 || idx >= app.ch.n || !p) return;
    const Channel *c = &app.ch.v[idx];
    gint64 now = now_s();
    if (p->end <= now) { app_flash(T(S_sched_ended)); return; }
    if (p->start <= now) {                                  /* en cours */
        if (rec_is_recording(c->url)) { app_flash(T(S_sched_already)); return; }
        rec_start(idx, p->title, p->end + (gint64)cfg.rec_margin * 60);
        return;
    }
    int i = sched_find(c->url, p->start);
    char *when = sched_when(p->start);
    if (i >= 0) {
        sched_remove(i);
        char *t = TF(S_sched_cancelled, p->title ? p->title : "");
        app_flash(t);
        g_free(t);
        g_free(when);
        sched_changed();
        return;
    }
    Sched s = { g_strdup(c->url), p->start, p->end, g_strdup(c->name), g_strdup(p->title ? p->title : "") };
    g_sch = g_renew(Sched, g_sch, g_nsch + 1);
    g_sch[g_nsch++] = s;
    char *t = TF(S_sched_done, s.title, when);
    char *info = g_told ? NULL : TF(S_sched_info, s.title, s.ch, when);
    sched_changed();
    app_flash_for(t, 5000);
    if (info) {                                             /* une fois par session : explication claire */
        g_told = TRUE;
        ui_message(guide_window_get() ? guide_window_get() : app.win, APP_NAME, info);
    }
    g_free(info);
    g_free(t);
    g_free(when);
}

/* Annule la programmation i (fenêtre Enregistrements). */
void sched_cancel(int i)
{
    if (i < 0 || i >= g_nsch) return;
    char *t = TF(S_sched_cancelled, g_sch[i].title);
    sched_remove(i);
    app_flash(t);
    g_free(t);
    sched_changed();
}

/* Toutes les 15 s : démarre les programmations arrivées à l'heure, signale celles qui ont été manquées. */
static gboolean sched_tick(gpointer p)
{
    (void)p;
    if (!app.ch.n) return G_SOURCE_CONTINUE;               /* liste des chaînes pas encore chargée */
    gint64 now = now_s();
    gboolean changed = FALSE;
    for (int i = 0; i < g_nsch; ) {
        Sched *s = &g_sch[i];
        if (now >= s->en) {                                 /* fini sans avoir été enregistré */
            char *t = TF(S_sched_missed, s->ch, s->title);
            app_flash_for(t, 8000);
            g_message("%s", t);
            g_free(t);
            sched_remove(i);
            changed = TRUE;
            continue;
        }
        if (now >= s->st - 60) {                            /* 1 min avant le début */
            int ci = playlist_find_url(&app.ch, s->url);
            gint64 end_at = s->en + (gint64)cfg.rec_margin * 60;
            if (ci < 0) {
                char *t = TF(S_sched_nochan, s->ch);
                app_flash_for(t, 8000);
                g_message("%s", t);
                g_free(t);
            } else if (!rec_extend(s->url, end_at)) {      /* déjà en cours : prolongé si besoin */
                g_message("programmation : %s — %s", s->ch, s->title);
                rec_start(ci, s->title, end_at);
            }
            sched_remove(i);
            changed = TRUE;
            continue;
        }
        i++;
    }
    if (changed) sched_changed();
    else sched_power();
    return G_SOURCE_CONTINUE;
}

void sched_init(void)
{
    sched_load();
    if (g_nsch > 1) qsort(g_sch, (size_t)g_nsch, sizeof(Sched), cmp_sched);
    g_timeout_add_seconds(15, sched_tick, NULL);
    sched_power();
}

void sched_shutdown(void)
{
    if (g_inhibit && app.gapp) gtk_application_uninhibit(app.gapp, g_inhibit);
    g_inhibit = 0;
}

/* ---- menu du clic droit sur une émission du guide ---------------------------------- */
typedef struct { int idx; Prog p; } SchedItem;

static void si_free(gpointer d)
{
    SchedItem *s = d;
    g_free(s->p.title);
    g_free(s);
}

static void on_watch(gpointer d) { app_play(((SchedItem *)d)->idx); }
static void on_toggle(gpointer d) { SchedItem *s = d; sched_toggle(s->idx, &s->p); }

static SchedItem *si_new(int idx, const Prog *p)
{
    SchedItem *s = g_new0(SchedItem, 1);
    s->idx = idx;
    s->p.start = p->start;
    s->p.end = p->end;
    s->p.title = g_strdup(p->title);
    return s;
}

void sched_menu(GtkWidget *anchor, double x, double y, int idx, const Prog *p)
{
    if (idx < 0 || idx >= app.ch.n || !p) return;
    gint64 now = now_s();
    GtkWidget *m = menu_new(anchor);
    menu_add(m, T(S_sched_watch), on_watch, si_new(idx, p), si_free);
    if (p->end > now) {
        if (p->start <= now) {
            if (!rec_is_recording(app.ch.v[idx].url)) {
                char *h = hm(p->end + (gint64)cfg.rec_margin * 60), *t = TF(S_sched_rec_now, h);
                menu_add(m, t, on_toggle, si_new(idx, p), si_free);
                g_free(t);
                g_free(h);
            }
        } else if (sched_find(app.ch.v[idx].url, p->start) >= 0)
            menu_add(m, T(S_sched_menu_cancel), on_toggle, si_new(idx, p), si_free);
        else
            menu_add(m, T(S_sched_menu_add), on_toggle, si_new(idx, p), si_free);
        menu_add_separator(m);
        menu_add(m, T(S_sched_menu_note), NULL, NULL, NULL);   /* grisé */
    }
    menu_popup_at(m, x, y);
}
