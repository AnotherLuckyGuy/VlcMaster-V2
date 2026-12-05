/*
 * ac4.c — son des chaînes ATSC 3.0 (Dolby AC-4)                         (↔ ac4.h de la version Windows)
 *
 * VLC 3 ne décode pas l'AC-4 : l'image passe, le son reste muet.  Option « Son ATSC 3.0 »
 * (⚙ Paramètres › Lecture) :
 *  - le bouton télécharge ffmpeg-ac4-linux-x86_64.tar.gz (ffmpeg statique compilé depuis librempeg, qui contient
 *    un décodeur AC-4 ; workflow .github/workflows/ffmpeg-ac4-linux.yml), vérifie son SHA-256 et installe ffmpeg
 *    dans ~/.local/share/homerun-player/ffmpeg-ac4/ ;
 *  - une chaîne dont VLC ne trouve aucune piste son lisible (image présente) est notée dans
 *    ~/.config/homerun-player/ac4.ini puis relue par un relais : ffmpeg lit le flux du tuner, garde l'image telle
 *    quelle et convertit le son en AC-3 ; un petit serveur HTTP local (127.0.0.1) passe le résultat à libVLC ;
 *  - option désactivée ou ffmpeg absent : message expliquant comment avoir le son.
 * Image principale seulement (pas le PIP).  ffmpeg reçoit SIGKILL si l'appli meurt (PR_SET_PDEATHSIG).
 * Journal du dernier relais : $XDG_RUNTIME_DIR (ou /tmp)/HomeRunPlayer-ffmpeg.log.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

#include <glib/gstdio.h>

#include "app.h"

#define AC4_PKG_URL "https://github.com/" UPD_REPO "/releases/download/ffmpeg-ac4-1/ffmpeg-ac4-linux-x86_64.tar.gz"
/* archive du workflow ffmpeg-ac4-linux.yml (empreinte du run indiqué dans le README) */
#define AC4_PKG_SHA "d2d7da019fd90c1df2b2b23f84b404314347894d8ca4b5fb0d3af75af749f6ee"   /* run 46743559718 */

static char *ac4_dir;                     /* dossier de ffmpeg */
static gboolean ac4_on;                   /* image principale lue par le relais */
static gboolean ac4_busy;                 /* téléchargement en cours */
static int lsn = -1, lsn_port;
static gint gen;                          /* génération : les vieilles connexions sont refusées */
static GMutex mu;                         /* src, proc */
static char *src;
static GSubprocess *proc;
static guint check_id;

/* ---- état ---------------------------------------------------------------- */
static char *ffmpeg_path(void) { return g_build_filename(ac4_dir, "ffmpeg", NULL); }

gboolean ac4_installed(void)
{
    char *p = ffmpeg_path();
    gboolean ok = g_file_test(p, G_FILE_TEST_IS_EXECUTABLE) && !g_file_test(p, G_FILE_TEST_IS_DIR);
    g_free(p);
    return ok;
}

gboolean ac4_busy_downloading(void) { return ac4_busy; }

/* Chaînes repérées comme AC-4 (clé : empreinte de l'URL), dans ac4.ini. */
static char *chan_key(const char *url)
{
    char *h = g_compute_checksum_for_string(G_CHECKSUM_SHA1, url, -1);
    h[16] = 0;
    return h;
}

static gboolean known(const char *url)
{
    GKeyFile *k = g_key_file_new();
    char *path = cfg_path("ac4.ini"), *key = chan_key(url);
    g_key_file_load_from_file(k, path, G_KEY_FILE_NONE, NULL);
    gboolean r = g_key_file_get_boolean(k, "ac4", key, NULL);
    g_free(key);
    g_free(path);
    g_key_file_free(k);
    return r;
}

static void remember(const char *url)
{
    GKeyFile *k = g_key_file_new();
    char *path = cfg_path("ac4.ini"), *key = chan_key(url), *dir = g_path_get_dirname(path);
    g_key_file_load_from_file(k, path, G_KEY_FILE_KEEP_COMMENTS, NULL);
    g_key_file_set_boolean(k, "ac4", key, TRUE);
    g_mkdir_with_parents(dir, 0700);
    g_key_file_save_to_file(k, path, NULL);
    g_free(dir);
    g_free(key);
    g_free(path);
    g_key_file_free(k);
}

gboolean ac4_known(const char *url) { return url && known(url); }

/* ---- relais ffmpeg --------------------------------------------------------- */
static void kill_proc(void)
{
    g_mutex_lock(&mu);
    GSubprocess *p = proc;
    proc = NULL;
    g_mutex_unlock(&mu);
    if (p) {
        g_subprocess_force_exit(p);
        g_subprocess_wait(p, NULL, NULL);
        g_object_unref(p);
    }
}

void ac4_stop(void)
{
    if (check_id) { g_source_remove(check_id); check_id = 0; }
    if (!ac4_on) return;
    ac4_on = FALSE;
    g_atomic_int_inc(&gen);
    kill_proc();
}

static void child_setup(gpointer ud)
{
    (void)ud;
#ifdef __linux__
    prctl(PR_SET_PDEATHSIG, SIGKILL);   /* l'appli (ou le thread du relais) disparaît : ffmpeg aussi */
#endif
}

static char *log_path(void)
{
    return g_build_filename(g_get_user_runtime_dir(), "HomeRunPlayer-ffmpeg.log", NULL);
}

/* Lance ffmpeg sur url ; renvoie le processus (sortie MPEG-TS sur stdout), ou NULL. */
static GSubprocess *spawn(const char *url)
{
    char *exe = ffmpeg_path(), *lg = log_path();
    GSubprocessLauncher *l = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE);
    g_subprocess_launcher_set_stderr_file_path(l, lg);
    g_subprocess_launcher_set_child_setup(l, child_setup, NULL, NULL);
    g_subprocess_launcher_set_cwd(l, ac4_dir);
    GError *e = NULL;
    GSubprocess *p = g_subprocess_launcher_spawn(l, &e, exe, "-hide_banner", "-nostdin", "-loglevel", "warning",
        "-fflags", "+genpts+discardcorrupt", "-probesize", "5000000", "-analyzeduration", "3000000", "-i", url,
        "-map", "0:v:0?", "-map", "0:a?", "-c:v", "copy", "-c:a", "ac3", "-b:a", "384k", "-ar", "48000",
        "-f", "mpegts", "pipe:1", NULL);
    if (!p) {
        g_warning("ffmpeg AC-4 : %s", e ? e->message : "?");
        if (e) g_error_free(e);
    } else if (hr_debug) {
        g_message("relais AC-4 : ffmpeg lancé sur %s (journal %s)", url, lg);
    }
    g_object_unref(l);
    g_free(lg);
    g_free(exe);
    return p;
}

static gboolean send_all(int s, const void *b, size_t n)
{
    const char *p = b;
    while (n) {
        ssize_t k = send(s, p, n, MSG_NOSIGNAL);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return FALSE;
        p += k;
        n -= (size_t)k;
    }
    return TRUE;
}

/* Une connexion de libVLC : « GET /ac4/<gen> », puis le flux converti jusqu'à la fin ou au zapping. */
static gpointer client_thread(gpointer pv)
{
    int s = GPOINTER_TO_INT(pv);
    char req[1024];
    int n = 0;
    ssize_t r;
    while (n < (int)sizeof req - 1 && (r = recv(s, req + n, sizeof req - 1 - (size_t)n, 0)) > 0) {
        n += (int)r;
        req[n] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    req[n] = 0;
    int g = -1;
    if (sscanf(req, "GET /ac4/%d", &g) != 1 || g != g_atomic_int_get(&gen)) {
        static const char nf[] = "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n";
        send_all(s, nf, sizeof nf - 1);
        close(s);
        return NULL;
    }
    if (hr_debug) g_message("relais AC-4 : connexion de libVLC (/ac4/%d)", g);
    g_mutex_lock(&mu);
    char *url = g_strdup(src);
    g_mutex_unlock(&mu);
    GSubprocess *p = url ? spawn(url) : NULL;
    g_free(url);
    if (!p) {
        static const char er[] = "HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\n\r\n";
        send_all(s, er, sizeof er - 1);
        close(s);
        return NULL;
    }
    g_mutex_lock(&mu);
    GSubprocess *old = proc;
    proc = g_object_ref(p);
    g_mutex_unlock(&mu);
    if (old) { g_subprocess_force_exit(old); g_subprocess_wait(old, NULL, NULL); g_object_unref(old); }

    static const char ok[] = "HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\nCache-Control: no-cache\r\n\r\n";
    if (send_all(s, ok, sizeof ok - 1)) {
        GInputStream *in = g_subprocess_get_stdout_pipe(p);
        char *buf = g_malloc(188 * 1024);
        gssize rd;
        while (g == g_atomic_int_get(&gen) && (rd = g_input_stream_read(in, buf, 188 * 1024, NULL, NULL)) > 0)
            if (!send_all(s, buf, (size_t)rd)) break;
        g_free(buf);
    }
    close(s);
    /* fin du flux, zapping ou libVLC parti : ce ffmpeg-là s'arrête */
    g_mutex_lock(&mu);
    if (proc == p) { g_object_unref(proc); proc = NULL; }
    g_mutex_unlock(&mu);
    g_subprocess_force_exit(p);
    g_subprocess_wait(p, NULL, NULL);
    g_object_unref(p);
    if (hr_debug) g_message("relais AC-4 : connexion /ac4/%d terminée", g);
    return NULL;
}

static gpointer server_thread(gpointer pv)
{
    int l = GPOINTER_TO_INT(pv);
    for (;;) {
        int c = accept(l, NULL, NULL);
        if (c < 0) {
            if (errno == EINTR || errno == ECONNABORTED) continue;
            break;
        }
        GThread *t = g_thread_try_new("ac4-client", client_thread, GINT_TO_POINTER(c), NULL);
        if (t) g_thread_unref(t); else close(c);
    }
    return NULL;
}

/* Démarre le serveur local au premier besoin ; FALSE si impossible. */
static gboolean server_up(void)
{
    if (lsn >= 0) return TRUE;
    int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (l < 0) return FALSE;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t al = sizeof a;
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 4) || getsockname(l, (struct sockaddr *)&a, &al)) {
        close(l);
        return FALSE;
    }
    lsn_port = ntohs(a.sin_port);
    lsn = l;
    GThread *t = g_thread_try_new("ac4-server", server_thread, GINT_TO_POINTER(l), NULL);
    if (t) g_thread_unref(t);
    return TRUE;
}

/* Cette chaîne passe-t-elle par le relais ?  Si oui, adresse locale à donner à libVLC (g_free). */
char *ac4_play_url(const char *url)
{
    if (check_id) { g_source_remove(check_id); check_id = 0; }
    if (!cfg.ac4 || !url || !ac4_installed() || !known(url) || !server_up()) { ac4_stop(); return NULL; }
    g_mutex_lock(&mu);
    g_free(src);
    src = g_strdup(url);
    g_mutex_unlock(&mu);
    int g = g_atomic_int_add(&gen, 1) + 1;
    kill_proc();
    ac4_on = TRUE;
    return g_strdup_printf("http://127.0.0.1:%d/ac4/%d", lsn_port, g);
}

gboolean ac4_active(void) { return ac4_on; }

/* ---- détection : image sans aucune piste son que VLC sait décoder ------------ */
static gboolean audio_codec_ok(uint32_t f)
{
    static const char *ok[] = { "mp4a", "a52 ", "eac3", "mpga", "mp3 ", "mp2 ", "lpcm", "araw", "dts ", "opus",
                                "vorb", "flac", "alac", "mlp ", "trhd", "s16l", "s16b", "f32l" };
    char s[4];
    memcpy(s, &f, 4);
    for (size_t i = 0; i < G_N_ELEMENTS(ok); i++)
        if (!memcmp(s, ok[i], 4)) return TRUE;
    return FALSE;
}

static gboolean check_cb(gpointer p)
{
    int idx = GPOINTER_TO_INT(p);
    check_id = 0;
    if (ac4_on || idx != app.cur || idx < 0 || idx >= app.ch.n || !app.mp || app.live_paused ||
        libvlc_media_player_get_state(app.mp) != libvlc_Playing)
        return G_SOURCE_REMOVE;
    libvlc_media_t *m = libvlc_media_player_get_media(app.mp);
    if (!m) return G_SOURCE_REMOVE;
    libvlc_media_track_t **tr = NULL;
    unsigned n = libvlc_media_tracks_get(m, &tr);
    int video = 0, audio_ok = 0;
    for (unsigned i = 0; i < n; i++) {
        if (tr[i]->i_type == libvlc_track_video) video++;
        else if (tr[i]->i_type == libvlc_track_audio && audio_codec_ok(tr[i]->i_codec)) audio_ok++;
    }
    if (tr) libvlc_media_tracks_release(tr, n);
    libvlc_media_release(m);
    if (hr_debug) g_message("AC-4 ? %d piste(s) vidéo, %d piste(s) son lisible(s)", video, audio_ok);
    if (!video || audio_ok) return G_SOURCE_REMOVE;
    const char *url = app.ch.v[idx].url;
    remember(url);
    if (hr_debug) g_message("AC-4 : chaîne « %s » notée (son illisible par VLC)", app.ch.v[idx].name);
    if (cfg.ac4 && ac4_installed()) {
        app_flash(T(S_ac4_converting));
        app_play_restart();
    } else {
        app_flash_for(T(S_ac4_unplayable_desk), 8000);
    }
    return G_SOURCE_REMOVE;
}

/* Appelée quand la lecture d'une chaîne commence (événement Playing de l'image principale). */
void ac4_on_playing(void)
{
    if (ac4_on || app.cur < 0) return;
    if (check_id) g_source_remove(check_id);
    check_id = g_timeout_add_seconds(4, check_cb, GINT_TO_POINTER(app.cur));
}

/* ---- téléchargement de ffmpeg-ac4-linux-x86_64.tar.gz ------------------------- */
typedef struct { char *err; gint64 size; } Dl;

/* Contenu décompressé d'un .tar.gz (g_bytes) ou NULL. */
static GBytes *gunzip(const char *data, gsize len)
{
    GInputStream *mem = g_memory_input_stream_new_from_data(data, (gssize)len, NULL);
    GConverter *z = G_CONVERTER(g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP));
    GInputStream *in = g_converter_input_stream_new(mem, z);
    GByteArray *out = g_byte_array_new();
    char buf[65536];
    gssize r;
    gboolean ok = TRUE;
    while ((r = g_input_stream_read(in, buf, sizeof buf, NULL, NULL)) > 0) {
        g_byte_array_append(out, (guint8 *)buf, (guint)r);
        if (out->len > (256u << 20)) { ok = FALSE; break; }
    }
    if (r < 0) ok = FALSE;
    g_object_unref(in);
    g_object_unref(z);
    g_object_unref(mem);
    if (!ok) { g_byte_array_unref(out); return NULL; }
    return g_byte_array_free_to_bytes(out);
}

static void dl_work(gpointer p)
{
    Dl *d = p;
    gsize len = 0;
    char *e = NULL, *buf = net_get_bin(AC4_PKG_URL, 600000, &len, &e);
    if (!buf) { d->err = e ? e : g_strdup("?"); return; }
    char *hex = g_compute_checksum_for_data(G_CHECKSUM_SHA256, (const guchar *)buf, len);
    if (g_ascii_strcasecmp(hex, AC4_PKG_SHA)) {
        d->err = g_strdup(T(S_ac4_bad_sha));
    } else {
        GBytes *tar = gunzip(buf, len);
        if (!tar) d->err = g_strdup(T(S_ac4_bad_sha));
        static const char *files[3] = { "ffmpeg", "LICENSE.txt", "SOURCE.txt" };
        g_mkdir_with_parents(ac4_dir, 0755);
        for (int i = 0; tar && i < 3 && !d->err; i++) {
            gsize tl = 0, n = 0;
            const guint8 *t = g_bytes_get_data(tar, &tl);
            const guint8 *f = tar_find(t, tl, files[i], &n);
            char *q = g_build_filename(ac4_dir, files[i], NULL), *part = g_strconcat(q, ".part", NULL);
            if (!f || !g_file_set_contents(part, (const char *)f, (gssize)n, NULL) ||
                g_chmod(part, i ? 0644 : 0755) || g_rename(part, q))
                d->err = TF(S_ac4_install_failed, files[i], ac4_dir);
            if (!i) d->size = (gint64)n;
            g_free(part);
            g_free(q);
        }
        if (tar) g_bytes_unref(tar);
    }
    g_free(hex);
    g_free(buf);
}

static void dl_done(gpointer p)
{
    Dl *d = p;
    ac4_busy = FALSE;
    if (!d->err) {
        cfg.ac4 = TRUE;
        cfg_save();
        /* chaîne AC-4 en cours : elle reprend tout de suite avec le son */
        if (app.cur >= 0 && app.cur < app.ch.n && known(app.ch.v[app.cur].url) && !app.live_paused) app_play_restart();
    } else {
        char *m = TF(S_ac4_dl_failed, d->err);
        ui_message(app.win, APP_NAME, m);
        g_free(m);
        g_free(d->err);
    }
    g_free(d);
    settings_ac4_refresh();
}

/* Bouton « Télécharger ffmpeg AC-4 et activer ». */
void ac4_download(void)
{
    if (ac4_busy) return;
    ac4_busy = TRUE;
    settings_ac4_refresh();
    bg_run(dl_work, dl_done, g_new0(Dl, 1));
}

/* Option activée / désactivée dans ⚙ Paramètres : la chaîne AC-4 en cours change de lecture. */
void ac4_set_enabled(gboolean on)
{
    if (on && !ac4_installed()) { ac4_download(); return; }
    if (cfg.ac4 == on) return;
    cfg.ac4 = on;
    cfg_save();
    if (app.cur >= 0 && app.cur < app.ch.n && known(app.ch.v[app.cur].url) && !app.live_paused) app_play_restart();
}

void ac4_init(void)
{
    const char *o = g_getenv("HR_AC4_DIR");   /* essais : autre dossier de ffmpeg */
    ac4_dir = o && *o ? g_strdup(o) : g_build_filename(g_get_user_data_dir(), "homerun-player", "ffmpeg-ac4", NULL);
}

const char *ac4_folder(void) { return ac4_dir; }

void ac4_shutdown(void)
{
    if (check_id) { g_source_remove(check_id); check_id = 0; }
    g_atomic_int_inc(&gen);
    kill_proc();
    if (lsn >= 0) { shutdown(lsn, SHUT_RDWR); close(lsn); lsn = -1; }
}
