/*
 * app.h — HomeRun Player pour Linux (GTK 4 + libVLC 3).
 *
 * Fichiers (équivalents Windows src/ et Android android/…/homerun/) :
 *   main.c         fenêtre principale : lecture, liste, zapping, PIP, HUD, clavier
 *                                                     ↔ vlcmaster.c, pip.h / MainActivity.kt
 *   video.c        image libVLC rendue en mémoire puis affichée par GTK (X11 et Wayland)
 *   core.c         playlist M3U, guide, clés de pistes, versions (sans GTK, testé)
 *   json.c         lecteur JSON
 *   net.c          HTTP (libcurl) et travaux en arrière-plan
 *   config.c       réglages (~/.config/homerun-player/settings.ini)
 *   i18n.c         textes en 6 langues (strings_gen.h, généré par tools/gen_strings.py)
 *   tracks.c       langues audio / sous-titres          ↔ tracks.h / Tracks.kt
 *   guide_ui.c     grille du guide TV                   ↔ guide_ui.h / GuideActivity.kt
 *   rec.c          enregistrement, liste, lecture        ↔ record.h / RecordService.kt…
 *   tuner_ui.c     tuner : infos, firmware, scan         ↔ tuner.h / TunerActivity.kt
 *   settings_ui.c  fenêtre Paramètres                    ↔ SettingsActivity.kt
 *   update.c       bandeau de nouvelle version (GitHub)  ↔ update.h / Updater.kt
 *   discover.c     détection des HDHomeRun du réseau (UDP 65001)   ↔ discover.h
 *   ac4.c          son AC-4 des chaînes ATSC 3.0 : relais ffmpeg   ↔ ac4.h
 *   ui.c           petits outils d'interface (menus, messages)
 */
#ifndef HR_APP_H
#define HR_APP_H

#include <gtk/gtk.h>
#include <vlc/vlc.h>

#include "core.h"
#include "strings_ids.h"

#ifndef APP_VERSION
#define APP_VERSION "3.7"
#endif
#define APP_ID      "fr.popov.HomeRunPlayer"
#define APP_NAME    "HomeRun Player"
#define UPD_REPO    "Popov2026/VlcMaster-V2"
#define DEFAULT_PLAYLIST "http://192.168.1.90/lineup.m3u"

extern gboolean hr_debug;                        /* HR_DEBUG=1 : messages de diagnostic */

/* ---- config.c ---------------------------------------------------------- */
#define NPL 5                                    /* playlists mémorisées (⚙ Paramètres, Ctrl+1…5) */
typedef struct {
    char *playlist_url;
    gboolean resume, hw, show_guide, check_updates, panel, ac4;
    gboolean playlist_user;                      /* adresse choisie par l'utilisateur (sinon : détection au démarrage) */
    int caching, rec_margin, volume, pip_corner, win_w, win_h;
    int time_fmt;                                /* 0 = celui du système, 1 = 24 h, 2 = 12 h */
    char *deint, *aspect, *rec_dir, *lang;
    char *last_channel, *audio_pref, *spu_pref, *skipped_version;
    char *group;                                 /* filtre de groupe (playlists IPTV) : "" = pas encore choisi, "*" = toutes,
                                                    ":none:" = sans groupe, sinon group-title */
    gboolean show_web;                           /* afficher les liens YouTube, Dailymotion et Twitch */
    gboolean timeshift;                          /* pause en différé (timeshift.c) */
    gboolean autoplay;                           /* lancer la lecture au démarrage (dernière chaîne ou première de la liste) */
    gboolean thin;                               /* bordure fine : fenêtre sans barre de titre (B) */
    int hud_secs;                                /* durée du HUD en secondes, 0 = jamais */
    int audio_delay;                             /* synchro audio en ms (−10000…10000) */
    int pip_size;                                /* largeur du PIP en % de l'image (15…50) */
    char *sizes;                                 /* tailles prédéfinies de l'image (« 1080p, 720p, 1280x720 ») */
    int size_idx;                                /* dernière taille choisie (T), -1 = aucune */
    /* playlists mémorisées : playlist_url, last_channel et group sont ceux de la playlist pl_cur */
    int pl_cur;
    char *pl_name[NPL], *pl_url[NPL], *pl_epg[NPL], *pl_last[NPL], *pl_group[NPL];
} Config;
extern Config cfg;
void cfg_load(void);
void cfg_save(void);
void cfg_set(char **field, const char *value);   /* remplace une chaîne de Config */
const char *pl_url(int i);                       /* adresse de la playlist i ("" si vide) */
int pl_count(void);                              /* playlists renseignées */
char *pl_label(int i);                           /* « 2 · nom », sinon l'hôte ou le nom du fichier (g_free) */
const char *pl_epg(void);                        /* guide XMLTV choisi pour la playlist en cours, "" si aucun */
char *cfg_tuner_base(void);                      /* « http://hôte[:port] » ou NULL (g_free) */
char *cfg_path(const char *name);                /* ~/.config/homerun-player/<name> (g_free) */
char *cfg_rec_dir(void);                         /* dossier des enregistrements (g_free) */
void app_ui_options_changed(void);               /* bordure fine, synchro audio : appliqués tout de suite */
/* chaînes renommées / masquées / réordonnées (channels.ini, clés = hash de l'URL comme sous Windows) */
void app_channel_rename(int idx, const char *name);   /* name vide = nom d'origine */
void app_channel_hide(int idx, gboolean hidden);
void app_channels_show_all(void);
int app_channel_move(int idx, int dir);          /* dir = -1 / +1 ; nouvelle position, -1 si impossible */

/* ---- i18n.c ------------------------------------------------------------ */
void i18n_init(const char *lang);                /* "" = langue du système */
int i18n_lang(void);                             /* 0 fr, 1 en, 2 es, 3 de, 4 it, 5 pt */
const char *T(int id);
char *TF(int id, ...);                           /* g_strdup_printf du texte traduit (g_free) */
const char *TP(int id, int n);                   /* pluriel */
const char *const *TA(int id);                   /* libellés d'une liste (NULL à la fin) */
const char *const *TV(int id);                   /* valeurs correspondantes */

/* ---- net.c ------------------------------------------------------------- */
void net_init(void);
char *net_get(const char *url, int timeout_ms, char **err);   /* texte (g_free) ou NULL + *err (g_free) */
gboolean net_post(const char *url, int timeout_ms, char **err);
char *net_get_bin(const char *url, int timeout_ms, gsize *len, char **err);   /* données binaires (g_free) */
char *net_fetch(const char *url, int timeout_ms, char **err, void *ud);   /* FetchFn (malloc/free) */
/* Lance work(data) dans un thread puis done(data) dans la boucle GTK. */
void bg_run(void (*work)(gpointer), void (*done)(gpointer), gpointer data);
const char *net_user_agent(void);

/* ---- video.c ----------------------------------------------------------- */
typedef struct VideoOut VideoOut;
/* pic : image GTK ; frame : cadre d'aspect (ratio) ; max_h : hauteur maxi décodée. */
VideoOut *video_new(GtkPicture *pic, GtkAspectFrame *frame, int max_h);
void video_attach(VideoOut *v, libvlc_media_player_t *mp);
void video_set_media(VideoOut *v, libvlc_media_t *m);
void video_update_aspect(VideoOut *v);           /* format choisi ou d'après la piste vidéo */
void video_clear(VideoOut *v);
void video_free(VideoOut *v);

/* ---- main.c ------------------------------------------------------------ */
typedef struct {
    GtkApplication *gapp;
    GtkWindow *win;
    libvlc_instance_t *vlc;
    libvlc_media_player_t *mp, *pip;
    ChannelList ch;
    int cur, last, pip_idx;
    gboolean sound_on_pip, live_paused;
    Guide guide;
    gint64 guide_loaded_at;   /* secondes (temps réel), 0 = jamais */
} App;
extern App app;

void app_play(int idx);
void app_play_url(const char *url);
void app_flash(const char *msg);
void app_flash_for(const char *msg, int ms);
void app_play_restart(void);                    /* relit la chaîne en cours (relais AC-4 activé / désactivé) */
void app_pause_live(gboolean pause);             /* coupe / reprend le direct (lecture d'un enregistrement, scan) */
void app_reload_playlist(void);
void app_refresh_guide(gboolean force);
void app_options_changed(gboolean playlist_changed);
void app_rec_changed(void);                      /* enregistrements commencés / finis */
void app_start_pip(int idx);
libvlc_media_t *app_new_media(const char *url, gboolean small);
void app_apply_deinterlace(libvlc_media_player_t *mp);
libvlc_media_player_t *app_sound_player(void);
const Prog *app_prog_at(int idx, gint64 t);
gint64 now_s(void);
const char *user_country(void);
/* ---- timeshift.c : pause en différé ---- */
char *ts_play_url(const char *url);              /* adresse locale (g_free) si l'option est active, sinon NULL ;
                                                    remet le différé à zéro (nouvelle connexion = direct) */
gboolean ts_active(void);                        /* l'image principale lit via le différé */
gboolean ts_paused(void);
gint64 ts_delay_ms(void);                        /* retard sur le direct */
void ts_on_pause(gboolean pausing);              /* juste avant la pause / la reprise */
gboolean ts_max_reached(void);                   /* 30 min de pause : TRUE une fois (reprendre la lecture) */
void ts_reset(void);                             /* lecture arrêtée */
char *ts_fmt(gint64 ms);                         /* « 05:12 » (g_free) */
void ts_shutdown(void);
/* ---- sched.c : enregistrements programmés depuis le guide ---- */
typedef struct { char *url; gint64 st, en; char *ch, *title; } Sched;
void sched_init(void);
void sched_shutdown(void);
int sched_count(void);
const Sched *sched_get(int i);
int sched_find(const char *url, gint64 st);       /* programmation de la chaîne url pour l'émission à st, ou -1 */
void sched_toggle(int idx, const Prog *p);         /* programme / déprogramme (en cours : enregistre tout de suite) */
void sched_cancel(int i);
void sched_power(void);                            /* veille bloquée tant qu'il y a des programmations / enregistrements */
char *sched_when(gint64 t);                        /* « jeu. 03/12  20:30 » (g_free) */
void sched_menu(GtkWidget *anchor, double x, double y, int idx, const Prog *p);   /* clic droit dans le guide */
void app_pl_switch(int i);                       /* passe à la playlist mémorisée i */
void app_playlists_changed(void);                /* noms / adresses changés : menu des playlists refait */
const GuideCh *app_guide_ch(int idx);            /* chaîne du guide reliée à la chaîne idx, ou NULL */                 /* « FR » (locale), "" si inconnu */
char *hm(gint64 t);                              /* heure au format choisi : « 20:30 » ou « 8:30 PM » (g_free) */
char *dm(gint64 t);                              /* jour / mois dans l'ordre du système : « 03/12 » ou « 12/03 » (g_free) */
char *date_hm(gint64 t);                         /* date courte + heure (g_free) */
const char *day_name(gint64 t, gboolean abbr);  /* jour de la semaine dans la langue de l'appli */
gboolean time_12h(void);                         /* heures sur 12 h ? (réglage, sinon GNOME, sinon locale) */
void app_time_format_changed(void);
void app_show_keys(void);

/* ---- ui.c -------------------------------------------------------------- */
typedef void (*MenuFn)(gpointer data);
GtkWidget *menu_new(GtkWidget *anchor);          /* popover vertical de boutons */
void menu_add(GtkWidget *menu, const char *label, MenuFn fn, gpointer data, GDestroyNotify destroy);
void menu_add_separator(GtkWidget *menu);
void menu_popup(GtkWidget *menu);
void menu_popup_at(GtkWidget *menu, double x, double y);
gboolean menu_any_open(void);
void ui_message(GtkWindow *parent, const char *title, const char *msg);
/* Question oui / non ; fn(data) si l'utilisateur choisit ok_label. */
void ui_confirm(GtkWindow *parent, const char *title, const char *msg, const char *ok_label, MenuFn fn, gpointer data,
                GDestroyNotify destroy);
void ui_open_uri(GtkWindow *parent, const char *uri);
GtkWidget *ui_window(const char *title, int w, int h);   /* fenêtre secondaire (Échap ferme) */
char *fmt_size(gint64 bytes);

/* ---- tracks.c ---------------------------------------------------------- */
void tracks_apply_prefs(libvlc_media_player_t *mp);
char *tracks_cycle_audio(libvlc_media_player_t *mp);   /* nom de la piste choisie ou NULL (g_free) */
char *tracks_cycle_spu(libvlc_media_player_t *mp);
void tracks_menu(GtkWidget *anchor, libvlc_media_player_t *mp);

/* ---- guide_ui.c -------------------------------------------------------- */
void guide_window_show(void);
GtkWindow *guide_window_get(void);              /* fenêtre du guide si ouverte, sinon NULL */
void guide_window_refresh(void);
void guide_window_set_status(const char *msg);

/* ---- rec.c ------------------------------------------------------------- */
void rec_menu(GtkWidget *anchor, int idx);
gboolean rec_extend(const char *url, gint64 end_at);   /* enregistrement en cours de url prolongé ; FALSE si aucun */
void rec_start(int idx, const char *title, gint64 end_at);
gboolean rec_is_recording(const char *url);
int rec_active_count(void);
void rec_stop_all(void);
void recordings_window_show(void);
void recordings_window_refresh(void);

/* ---- tuner_ui.c -------------------------------------------------------- */
void tuner_window_show(void);
void tuner_check_firmware(void);

/* ---- settings_ui.c ----------------------------------------------------- */
void settings_window_show(void);
void settings_ac4_refresh(void);
void settings_channels_refresh(void);           /* liste de la section Chaînes (si la fenêtre est ouverte) */
void settings_channels_rename(int idx);         /* ouvre ⚙ Paramètres et le renommage de la chaîne idx */
void settings_playlist_changed(const char *status);   /* adresse adoptée par la détection */                 /* état de l'option AC-4, si la fenêtre est ouverte */

/* ---- update.c ---------------------------------------------------------- */
void update_init(GtkWidget *banner_box);         /* bandeau (GtkBox horizontale, cachée) */
void update_check(void (*manual_cb)(const char *msg, gpointer), gpointer ud);

/* ---- discover.c -------------------------------------------------------- */
#define DISC_MAX 8
typedef struct { char ip[16]; int port; char model[40], name[80], id[16]; gboolean confirmed; } DiscDev;
typedef void (*DiscDoneFn)(DiscDev *d, int n, gpointer ud);   /* d valable pendant l'appel seulement */
void discover_run(DiscDoneFn done, gpointer ud); /* ≈ 2 s, puis discover.json de chaque tuner */
gboolean discover_busy(void);
char *disc_base_url(const DiscDev *d);           /* « http://ip[:port] » (g_free) */
const char *disc_label(const DiscDev *d);        /* nom, modèle ou « HDHomeRun » */
void discover_use(const DiscDev *d);             /* sa lineup.m3u devient la playlist */

/* ---- ac4.c ------------------------------------------------------------- */
void ac4_init(void);
void ac4_shutdown(void);
gboolean ac4_installed(void);
gboolean ac4_busy_downloading(void);
gboolean ac4_known(const char *url);             /* chaîne notée comme AC-4 */
char *ac4_play_url(const char *url);             /* adresse du relais pour cette chaîne, ou NULL (g_free) */
void ac4_stop(void);
gboolean ac4_active(void);
void ac4_on_playing(void);                       /* début de lecture : détection quelques secondes plus tard */
void ac4_download(void);
void ac4_set_enabled(gboolean on);
const char *ac4_folder(void);

#endif
