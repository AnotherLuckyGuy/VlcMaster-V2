/*
 * timeshift.c — pause en différé (option « Pause en différé », ⚙ Paramètres › Lecture)   (↔ timeshift.h, Windows)
 *
 * Avec l'option, l'image principale ne lit plus le tuner directement mais
 * http://127.0.0.1:<port>/live/<clé>/<n>, servi ici.  Pour chaque connexion de libVLC :
 *   - un thread lit le flux du tuner (libcurl) sans jamais s'arrêter et l'écrit dans des segments
 *     temporaires de 32 Mo (~/.cache/homerun-player/timeshift) ;
 *   - le thread de la connexion renvoie ces segments à libVLC à son rythme et efface chaque segment
 *     dès qu'il est lu.
 * En pause, libVLC ne lit plus : le tuner continue d'être mis en mémoire et, à la reprise, l'émission
 * repart exactement là où elle s'était arrêtée — en différé.
 *
 * Le retard sur le direct est la somme des durées de pause, limité à 30 min (la lecture reprend alors
 * toute seule).  Retour au direct : touche D, clic sur le compteur, menu du clic droit ou autre chaîne
 * (main.c).  Disque : seulement ce qui n'a pas encore été regardé ; segments effacés au fur et à mesure,
 * au retour au direct, au changement de chaîne et à la fermeture ; ceux d'une session interrompue
 * (plantage) au démarrage suivant.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include <curl/curl.h>
#include <glib/gstdio.h>

#include "app.h"

#define TS_SEG       (32LL * 1024 * 1024)        /* taille d'un segment temporaire */
#ifndef TS_MAXDELAY
#define TS_MAXDELAY  (30LL * 60 * 1000)          /* différé maximal (ms) */
#endif
#define TS_MAXBYTES  (8LL * 1024 * 1024 * 1024)  /* garde-fou disque (non lu) */
#define TS_BUF       (256 * 1024)

typedef struct {
    char *url;                      /* flux du tuner */
    char *base;                     /* préfixe des fichiers de segments */
    GMutex mu;
    GCond cv;                       /* « nouvelles données » */
    gint stop;
    int wseg, wdone;                /* segment en cours d'écriture ; flux du tuner terminé */
    gint64 written, sent;
    int fd;                         /* segment ouvert en écriture (writer) */
    gint64 seg_bytes;
} Sess;

static int lsn = -1, lsn_port;
static guint key;
static gint gen, sess_n;
static GMutex mu;                   /* src */
static char *src;
static char *dir;

/* état côté interface (thread GTK) */
static gboolean on;                 /* l'image principale lit via le différé */
static gint64 base_ms, pause_at;    /* différé cumulé ; début de la pause en cours (0 = pas en pause) */

static char *seg_path(const Sess *s, int i) { return g_strdup_printf("%s-%d.ts", s->base, i); }

/* ---- threads : tuner → segments → libVLC ------------------------------------- */
static size_t w_cb(char *p, size_t sz, size_t nm, void *ud)
{
    Sess *s = ud;
    size_t n = sz * nm;
    if (g_atomic_int_get(&s->stop)) return 0;
    g_mutex_lock(&s->mu);
    gboolean full = s->written - s->sent > TS_MAXBYTES;
    g_mutex_unlock(&s->mu);
    if (full) return n;                                      /* garde-fou : on jette */
    if (s->fd < 0) {
        char *path = seg_path(s, s->wseg);
        s->fd = g_open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        g_free(path);
        if (s->fd < 0) return 0;
        s->seg_bytes = 0;
    }
    for (size_t off = 0; off < n; ) {
        ssize_t k = write(s->fd, p + off, n - off);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return 0;                                /* disque plein */
        off += (size_t)k;
    }
    s->seg_bytes += (gint64)n;
    g_mutex_lock(&s->mu);
    s->written += (gint64)n;
    if (s->seg_bytes >= TS_SEG) { close(s->fd); s->fd = -1; s->wseg++; }
    g_cond_broadcast(&s->cv);
    g_mutex_unlock(&s->mu);
    return n;
}

static int progress_cb(void *ud, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d)
{
    (void)a; (void)b; (void)c; (void)d;
    return g_atomic_int_get(&((Sess *)ud)->stop) ? 1 : 0;
}

static gpointer writer_thread(gpointer pv)
{
    Sess *s = pv;
    CURL *c = curl_easy_init();
    if (c && !g_atomic_int_get(&s->stop)) {
        curl_easy_setopt(c, CURLOPT_URL, s->url);
        curl_easy_setopt(c, CURLOPT_USERAGENT, net_user_agent());
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 6000L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);     /* rien reçu pendant 15 s : flux coupé */
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 15L);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, w_cb);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, s);
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress_cb);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, s);
        curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 128L * 1024);
        CURLcode r = curl_easy_perform(c);
        if (hr_debug) g_message("différé : flux du tuner terminé (%s)", curl_easy_strerror(r));
    }
    if (c) curl_easy_cleanup(c);
    if (s->fd >= 0) { close(s->fd); s->fd = -1; }
    g_mutex_lock(&s->mu);
    s->wdone = 1;
    g_cond_broadcast(&s->cv);
    g_mutex_unlock(&s->mu);
    return NULL;
}

static gboolean send_all(int c, const char *p, size_t n)
{
    while (n > 0) {
        ssize_t k = send(c, p, n, MSG_NOSIGNAL);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return FALSE;
        p += k;
        n -= (size_t)k;
    }
    return TRUE;
}

/* attend des données (ou la fin) au plus ms millisecondes ; à appeler mutex pris */
static void wait_data(Sess *s, int ms)
{
    g_cond_wait_until(&s->cv, &s->mu, g_get_monotonic_time() + ms * G_TIME_SPAN_MILLISECOND);
}

/* Une connexion de libVLC : lance la copie du tuner, puis envoie les segments dans l'ordre. */
static gpointer client_thread(gpointer pv)
{
    int c = GPOINTER_TO_INT(pv);
    char req[2048];
    size_t got = 0;
    while (got < sizeof req - 1) {                            /* en-tête HTTP jusqu'à la ligne vide */
        ssize_t k = recv(c, req + got, sizeof req - 1 - got, 0);
        if (k <= 0) break;
        got += (size_t)k;
        req[got] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    req[got] = 0;
    unsigned k = 0;
    int g = -1;
    Sess *s = NULL;
    if (sscanf(req, "GET /live/%x/%d", &k, &g) == 2) {
        g_mutex_lock(&mu);
        if (k == key && g == g_atomic_int_get(&gen) && src && *src) {
            s = g_new0(Sess, 1);
            s->url = g_strdup(src);
        }
        g_mutex_unlock(&mu);
    }
    if (!s) {
        static const char nf[] = "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(c, nf, sizeof nf - 1);
        close(c);
        return NULL;
    }
    if (hr_debug) g_message("différé : connexion de libVLC (%s)", s->url);
    g_mutex_init(&s->mu);
    g_cond_init(&s->cv);
    s->fd = -1;
    s->base = g_strdup_printf("%s/%d-%d", dir, (int)getpid(), g_atomic_int_add(&sess_n, 1) + 1);
    GThread *wt = g_thread_try_new("ts-writer", writer_thread, s, NULL);

    /* premières données du tuner : sans elles (aucun tuner libre…), erreur 503 */
    gboolean ok = FALSE;
    g_mutex_lock(&s->mu);
    for (int i = 0; wt && i < 200; i++) {
        if (s->written > 0) { ok = TRUE; break; }
        if (s->wdone) break;
        wait_data(s, 100);
    }
    g_mutex_unlock(&s->mu);
    if (hr_debug) g_message("différé : %s", ok ? "premières données du tuner, lecture via les segments" : "aucune donnée du tuner (503)");
    if (ok) {
        static const char hdr[] = "HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n";
        ok = send_all(c, hdr, sizeof hdr - 1);
    } else {
        static const char un[] = "HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(c, un, sizeof un - 1);
    }

    char *buf = g_malloc(TS_BUF);
    int rseg = 0, rf = -1;
    char *path = NULL;
    while (ok) {
        if (rf < 0) {
            g_free(path);
            path = seg_path(s, rseg);
            rf = g_open(path, O_RDONLY | O_CLOEXEC, 0);
            if (rf < 0) {                                      /* pas encore créé par le writer */
                g_mutex_lock(&s->mu);
                int d = s->wdone;
                if (!d) wait_data(s, 200);
                g_mutex_unlock(&s->mu);
                if (d) break;
                continue;
            }
        }
        ssize_t n = read(rf, buf, TS_BUF);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) break;
        if (n > 0) {
            if (!send_all(c, buf, (size_t)n)) break;          /* libVLC a fermé (zapping, arrêt) */
            g_mutex_lock(&s->mu);
            s->sent += n;
            g_mutex_unlock(&s->mu);
            continue;
        }
        g_mutex_lock(&s->mu);
        int complete = rseg < s->wseg, d = s->wdone;
        if (!complete && !d) wait_data(s, 300);
        g_mutex_unlock(&s->mu);
        if (complete || d) {
            /* le writer a fini ce segment : une dernière lecture récupère ce qui a pu arriver entre-temps */
            n = read(rf, buf, TS_BUF);
            if (n > 0) {
                if (!send_all(c, buf, (size_t)n)) break;
                g_mutex_lock(&s->mu);
                s->sent += n;
                g_mutex_unlock(&s->mu);
                continue;
            }
            if (!complete) break;                              /* flux du tuner terminé */
            close(rf);
            rf = -1;
            g_unlink(path);
            rseg++;
        }
    }

    /* fin : arrête la copie du tuner (libère le tuner), efface les segments restants */
    g_atomic_int_set(&s->stop, 1);
    if (wt) g_thread_join(wt);
    if (rf >= 0) close(rf);
    for (int i = rseg; i <= s->wseg; i++) {
        char *p = seg_path(s, i);
        g_unlink(p);
        g_free(p);
    }
    shutdown(c, SHUT_RDWR);
    close(c);
    g_free(path);
    g_free(buf);
    g_cond_clear(&s->cv);
    g_mutex_clear(&s->mu);
    g_free(s->url);
    g_free(s->base);
    g_free(s);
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
        GThread *t = g_thread_try_new("ts-client", client_thread, GINT_TO_POINTER(c), NULL);
        if (t) g_thread_unref(t); else close(c);
    }
    return NULL;
}

/* Efface les segments laissés par une session précédente (programme fermé brutalement). */
static void clean_old(void)
{
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d) return;
    const char *n;
    while ((n = g_dir_read_name(d))) {
        if (!g_str_has_suffix(n, ".ts")) continue;
        long pid = strtol(n, NULL, 10);
        gboolean alive = pid > 0 && pid != (long)getpid() && (kill((pid_t)pid, 0) == 0 || errno == EPERM);
        if (!alive) {
            char *f = g_build_filename(dir, n, NULL);
            g_unlink(f);
            g_free(f);
        }
    }
    g_dir_close(d);
}

/* Démarre le petit serveur local (une fois) ; FALSE si impossible. */
static gboolean server_up(void)
{
    static gboolean failed;
    if (lsn >= 0) return TRUE;
    if (failed) return FALSE;
    failed = TRUE;
    int l = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (l < 0) return FALSE;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t al = sizeof a;
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 8) || getsockname(l, (struct sockaddr *)&a, &al)) {
        close(l);
        return FALSE;
    }
    if (!dir) dir = g_build_filename(g_get_user_cache_dir(), "homerun-player", "timeshift", NULL);
    g_mkdir_with_parents(dir, 0700);
    clean_old();
    key = g_random_int();
    lsn_port = ntohs(a.sin_port);
    lsn = l;
    GThread *t = g_thread_try_new("ts-server", server_thread, GINT_TO_POINTER(l), NULL);
    if (!t) { close(l); lsn = -1; return FALSE; }
    g_thread_unref(t);
    failed = FALSE;
    return TRUE;
}

/* Fermeture du programme : les segments encore ouverts sont effacés. */
void ts_shutdown(void)
{
    if (lsn < 0 || !dir) return;
    char pre[24];
    g_snprintf(pre, sizeof pre, "%d-", (int)getpid());
    GDir *d = g_dir_open(dir, 0, NULL);
    if (!d) return;
    const char *n;
    while ((n = g_dir_read_name(d))) {
        if (!g_str_has_prefix(n, pre)) continue;
        char *f = g_build_filename(dir, n, NULL);
        g_unlink(f);
        g_free(f);
    }
    g_dir_close(d);
}

/* ---- interface : différé ------------------------------------------------------- */
static gint64 now_ms(void) { return g_get_monotonic_time() / 1000; }

char *ts_play_url(const char *url)
{
    base_ms = pause_at = 0;
    on = cfg.timeshift && url && *url && server_up();
    if (!on) return NULL;
    g_mutex_lock(&mu);
    g_free(src);
    src = g_strdup(url);
    g_mutex_unlock(&mu);
    int g = g_atomic_int_add(&gen, 1) + 1;
    return g_strdup_printf("http://127.0.0.1:%d/live/%x/%d", lsn_port, key, g);
}

gboolean ts_active(void) { return on; }
gboolean ts_paused(void) { return on && pause_at != 0; }

gint64 ts_delay_ms(void)
{
    if (!on) return 0;
    return base_ms + (pause_at ? now_ms() - pause_at : 0);
}

void ts_on_pause(gboolean pausing)
{
    if (!on) return;
    gint64 t = now_ms();
    if (pausing) { if (!pause_at) pause_at = t; }
    else if (pause_at) { base_ms += t - pause_at; pause_at = 0; }
    if (base_ms > TS_MAXDELAY) base_ms = TS_MAXDELAY;
}

/* Pause arrivée au différé maximal : TRUE une fois (la lecture doit reprendre). */
gboolean ts_max_reached(void)
{
    if (!on || !pause_at || ts_delay_ms() < TS_MAXDELAY) return FALSE;
    base_ms = TS_MAXDELAY;
    pause_at = 0;
    return TRUE;
}

void ts_reset(void)
{
    on = FALSE;
    base_ms = pause_at = 0;
}

/* « 12:34 » (ou « 1:02:03 ») */
char *ts_fmt(gint64 ms)
{
    unsigned s = (unsigned)(ms / 1000);
    if (s >= 3600) return g_strdup_printf("%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60);
    return g_strdup_printf("%02u:%02u", s / 60, s % 60);
}
