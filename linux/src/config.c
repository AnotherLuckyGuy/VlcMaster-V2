/* config.c — réglages, dans ~/.config/homerun-player/settings.ini (GKeyFile). */
#include <string.h>

#include "app.h"

Config cfg;

#define GROUP "main"

char *cfg_path(const char *name)
{
    return g_build_filename(g_get_user_config_dir(), "homerun-player", name, NULL);
}

void cfg_set(char **field, const char *value)
{
    char *n = g_strdup(value ? value : "");
    g_free(*field);
    *field = n;
}

static char *get_s(GKeyFile *k, const char *key, const char *def)
{
    char *v = g_key_file_get_string(k, GROUP, key, NULL);
    return v ? v : g_strdup(def);
}

static int get_i(GKeyFile *k, const char *key, int def)
{
    GError *e = NULL;
    int v = g_key_file_get_integer(k, GROUP, key, &e);
    if (e) { g_error_free(e); return def; }
    return v;
}

static gboolean get_b(GKeyFile *k, const char *key, gboolean def)
{
    GError *e = NULL;
    gboolean v = g_key_file_get_boolean(k, GROUP, key, &e);
    if (e) { g_error_free(e); return def; }
    return v;
}

void cfg_load(void)
{
    GKeyFile *k = g_key_file_new();
    char *path = cfg_path("settings.ini");
    g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL);
    g_free(path);
    cfg.playlist_url = get_s(k, "playlist_url", DEFAULT_PLAYLIST);
    if (!*g_strstrip(cfg.playlist_url)) cfg_set(&cfg.playlist_url, DEFAULT_PLAYLIST);
    cfg.resume = get_b(k, "resume", TRUE);
    cfg.caching = get_i(k, "caching", 1000);
    cfg.hw = get_b(k, "hw_decoding", TRUE);
    cfg.deint = get_s(k, "deinterlace", "yadif");
    cfg.aspect = get_s(k, "aspect", "");
    cfg.show_guide = get_b(k, "show_guide", TRUE);
    cfg.rec_margin = get_i(k, "rec_margin", 10);
    cfg.rec_dir = get_s(k, "rec_dir", "");
    cfg.lang = get_s(k, "lang", "");
    cfg.check_updates = get_b(k, "check_updates", TRUE);
    cfg.panel = get_b(k, "panel", TRUE);
    cfg.ac4 = get_b(k, "ac4", FALSE);
    cfg.time_fmt = CLAMP(get_i(k, "time_format", 0), 0, 2);
    /* adresse saisie par l'utilisateur (ou adoptée par la détection) ; une adresse autre que celle par défaut
       vient forcément de lui (versions précédentes) */
    cfg.playlist_user = get_b(k, "playlist_user", strcmp(cfg.playlist_url, DEFAULT_PLAYLIST) != 0);
    cfg.last_channel = get_s(k, "last_channel", "");
    cfg.group = get_s(k, "group", "");
    cfg.show_web = get_b(k, "show_web", FALSE);
    cfg.timeshift = get_b(k, "timeshift", FALSE);
    cfg.autoplay = get_b(k, "autoplay", TRUE);
    cfg.thin = get_b(k, "thin_border", FALSE);
    cfg.hud_secs = CLAMP(get_i(k, "hud_seconds", 3), 0, 60);
    cfg.audio_delay = CLAMP(get_i(k, "audio_delay_ms", 0), -10000, 10000);
    cfg.pip_size = CLAMP(get_i(k, "pip_size", 30), 15, 50);
    cfg.sizes = get_s(k, "sizes", "1080p, 720p, 480p, 240p");
    cfg.size_idx = get_i(k, "size_index", -1);
    cfg.pl_cur = CLAMP(get_i(k, "pl_cur", 0), 0, NPL - 1);
    for (int i = 0; i < NPL; i++) {
        char key[24];
#define PL_GET(f, n) g_snprintf(key, sizeof key, "pl%d_" n, i + 1); cfg.f[i] = get_s(k, key, "")
        PL_GET(pl_name, "name");
        PL_GET(pl_url, "url");
        PL_GET(pl_epg, "epg");
        PL_GET(pl_last, "last");
        PL_GET(pl_group, "group");
#undef PL_GET
    }
    /* playlist en cours : adresse, dernière chaîne et groupe des clés habituelles ; une playlist autre que la
       première peut être vide */
    if (cfg.pl_cur > 0) {
        char *u = get_s(k, "playlist_url", "");
        cfg_set(&cfg.playlist_url, g_strstrip(u));
        g_free(u);
    }
    cfg.volume = CLAMP(get_i(k, "volume", 100), 0, 150);
    cfg.audio_pref = get_s(k, "audio_pref", "");
    cfg.spu_pref = get_s(k, "spu_pref", "");
    cfg.skipped_version = get_s(k, "skipped_version", "");
    cfg.pip_corner = CLAMP(get_i(k, "pip_corner", 3), 0, 3);
    cfg.win_w = get_i(k, "win_w", 1200);
    cfg.win_h = get_i(k, "win_h", 720);
    g_key_file_free(k);
}

void cfg_save(void)
{
    GKeyFile *k = g_key_file_new();
    g_key_file_set_string(k, GROUP, "playlist_url", cfg.playlist_url);
    g_key_file_set_boolean(k, GROUP, "resume", cfg.resume);
    g_key_file_set_integer(k, GROUP, "caching", cfg.caching);
    g_key_file_set_boolean(k, GROUP, "hw_decoding", cfg.hw);
    g_key_file_set_string(k, GROUP, "deinterlace", cfg.deint);
    g_key_file_set_string(k, GROUP, "aspect", cfg.aspect);
    g_key_file_set_boolean(k, GROUP, "show_guide", cfg.show_guide);
    g_key_file_set_integer(k, GROUP, "rec_margin", cfg.rec_margin);
    g_key_file_set_string(k, GROUP, "rec_dir", cfg.rec_dir);
    g_key_file_set_string(k, GROUP, "lang", cfg.lang);
    g_key_file_set_boolean(k, GROUP, "check_updates", cfg.check_updates);
    g_key_file_set_boolean(k, GROUP, "panel", cfg.panel);
    g_key_file_set_boolean(k, GROUP, "ac4", cfg.ac4);
    g_key_file_set_integer(k, GROUP, "time_format", cfg.time_fmt);
    g_key_file_set_boolean(k, GROUP, "playlist_user", cfg.playlist_user);
    g_key_file_set_string(k, GROUP, "last_channel", cfg.last_channel);
    g_key_file_set_string(k, GROUP, "group", cfg.group);
    g_key_file_set_boolean(k, GROUP, "show_web", cfg.show_web);
    g_key_file_set_boolean(k, GROUP, "timeshift", cfg.timeshift);
    g_key_file_set_boolean(k, GROUP, "autoplay", cfg.autoplay);
    g_key_file_set_boolean(k, GROUP, "thin_border", cfg.thin);
    g_key_file_set_integer(k, GROUP, "hud_seconds", cfg.hud_secs);
    g_key_file_set_integer(k, GROUP, "audio_delay_ms", cfg.audio_delay);
    g_key_file_set_integer(k, GROUP, "pip_size", cfg.pip_size);
    g_key_file_set_string(k, GROUP, "sizes", cfg.sizes);
    g_key_file_set_integer(k, GROUP, "size_index", cfg.size_idx);
    cfg_set(&cfg.pl_url[cfg.pl_cur], cfg.playlist_url);
    cfg_set(&cfg.pl_last[cfg.pl_cur], cfg.last_channel);
    cfg_set(&cfg.pl_group[cfg.pl_cur], cfg.group);
    g_key_file_set_integer(k, GROUP, "pl_cur", cfg.pl_cur);
    for (int i = 0; i < NPL; i++) {
        char key[24];
#define PL_SET(f, n) g_snprintf(key, sizeof key, "pl%d_" n, i + 1); g_key_file_set_string(k, GROUP, key, cfg.f[i] ? cfg.f[i] : "")
        PL_SET(pl_name, "name");
        PL_SET(pl_url, "url");
        PL_SET(pl_epg, "epg");
        PL_SET(pl_last, "last");
        PL_SET(pl_group, "group");
#undef PL_SET
    }
    g_key_file_set_integer(k, GROUP, "volume", cfg.volume);
    g_key_file_set_string(k, GROUP, "audio_pref", cfg.audio_pref);
    g_key_file_set_string(k, GROUP, "spu_pref", cfg.spu_pref);
    g_key_file_set_string(k, GROUP, "skipped_version", cfg.skipped_version);
    g_key_file_set_integer(k, GROUP, "pip_corner", cfg.pip_corner);
    g_key_file_set_integer(k, GROUP, "win_w", cfg.win_w);
    g_key_file_set_integer(k, GROUP, "win_h", cfg.win_h);
    char *path = cfg_path("settings.ini");
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    GError *e = NULL;
    if (!g_key_file_save_to_file(k, path, &e)) {
        g_warning("settings.ini : %s", e->message);
        g_error_free(e);
    }
    g_free(dir);
    g_free(path);
    g_key_file_free(k);
}

/* ---- playlists mémorisées ---- */
const char *pl_url(int i)
{
    if (i < 0 || i >= NPL) return "";
    const char *u = i == cfg.pl_cur ? cfg.playlist_url : cfg.pl_url[i];
    return u ? u : "";
}

int pl_count(void)
{
    int n = 0;
    for (int i = 0; i < NPL; i++) n += *pl_url(i) != 0;
    return n;
}

char *pl_label(int i)
{
    const char *u = pl_url(i), *s;
    if (cfg.pl_name[i] && *cfg.pl_name[i]) return g_strdup_printf("%d · %s", i + 1, cfg.pl_name[i]);
    if (!*u) return g_strdup_printf("%d · %s", i + 1, T(S_pl_empty));
    if ((s = strstr(u, "://")) && strncmp(u, "file:", 5)) {
        s += 3;
        return g_strdup_printf("%d · %.*s", i + 1, (int)strcspn(s, "/:?#"), s);
    }
    const char *b = strrchr(u, '/');
    return g_strdup_printf("%d · %s", i + 1, b ? b + 1 : u);
}

const char *pl_epg(void)
{
    const char *e = cfg.pl_epg[cfg.pl_cur];
    while (e && *e == ' ') e++;
    return e ? e : "";
}

char *cfg_tuner_base(void)
{
    char b[512];
    return tuner_base(cfg.playlist_url, b, sizeof b) ? g_strdup(b) : NULL;
}

char *cfg_rec_dir(void)
{
    if (cfg.rec_dir && *cfg.rec_dir) return g_strdup(cfg.rec_dir);
    const char *v = g_get_user_special_dir(G_USER_DIRECTORY_VIDEOS);
    return g_build_filename(v ? v : g_get_home_dir(), "HomeRun", NULL);
}
