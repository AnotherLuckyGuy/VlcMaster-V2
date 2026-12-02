/*
 * discover.c — détection des HDHomeRun du réseau local                  (↔ discover.h de la version Windows)
 *
 * Protocole de découverte de SiliconDust : un paquet UDP diffusé sur le port 65001 (« qui est là ? »,
 * type 0x0002, tous types d'appareils), auquel chaque HDHomeRun répond (type 0x0003) depuis son adresse IP.
 * Le paquet part vers 255.255.255.255 et vers l'adresse de diffusion de chaque carte réseau (getifaddrs),
 * deux fois (paquet UDP perdu), avec ~1 s d'écoute après chaque envoi.  Chaque réponse est confirmée en
 * lisant http://IP/discover.json (modèle, nom, identifiant).  Tout reste sur le réseau local.
 * Paquet, CRC et analyse des réponses : core.c (testés par tests/test_core.c).
 *
 * Utilisée par le bouton « Détecter le HDHomeRun » (⚙ Paramètres) et au démarrage, sans rien dire, quand
 * l'adresse par défaut de la playlist ne répond pas et que l'utilisateur n'en a jamais saisi d'autre.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app.h"

#define DISC_PORT 65001

typedef struct {
    DiscDev d[DISC_MAX];
    int n;
    DiscDoneFn done;
    gpointer ud;
} DiscJob;

static gboolean busy;

gboolean discover_busy(void) { return busy; }

static void add_target(in_addr_t *t, int *nt, in_addr_t a)
{
    for (int i = 0; i < *nt; i++)
        if (t[i] == a) return;
    if (*nt < 32) t[(*nt)++] = a;
}

static void udp_search(DiscJob *j)
{
    int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (s < 0) return;
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    struct sockaddr_in me;
    memset(&me, 0, sizeof me);
    me.sin_family = AF_INET;
    bind(s, (struct sockaddr *)&me, sizeof me);

    /* destinations : diffusion générale + diffusion de chaque carte (255.255.255.255 ne sort que par une seule) */
    in_addr_t tg[32];
    int nt = 0;
    add_target(tg, &nt, htonl(INADDR_BROADCAST));
    struct ifaddrs *ifs = NULL;
    if (!getifaddrs(&ifs)) {
        for (struct ifaddrs *i = ifs; i; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) ||
                !(i->ifa_flags & IFF_RUNNING) || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr)
                continue;
            add_target(tg, &nt, ((struct sockaddr_in *)i->ifa_broadaddr)->sin_addr.s_addr);
        }
        freeifaddrs(ifs);
    }
    const char *extra = g_getenv("HR_DISC_TARGETS");   /* essais : adresses supplémentaires (virgules) */
    if (extra && *extra) {
        char **v = g_strsplit(extra, ",", -1);
        for (char **p = v; *p; p++) {
            struct in_addr a;
            if (inet_pton(AF_INET, g_strstrip(*p), &a) == 1) add_target(tg, &nt, a.s_addr);
        }
        g_strfreev(v);
    }

    unsigned char pk[32];
    size_t pn = disc_packet(pk);
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < nt; i++) {
            struct sockaddr_in to;
            memset(&to, 0, sizeof to);
            to.sin_family = AF_INET;
            to.sin_port = htons(DISC_PORT);
            to.sin_addr.s_addr = tg[i];
            if (sendto(s, pk, pn, 0, (struct sockaddr *)&to, sizeof to) < 0 && hr_debug) {
                char a[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &to.sin_addr, a, sizeof a);
                g_message("détection : envoi vers %s impossible : %s", a, g_strerror(errno));
            }
        }
        gint64 end = g_get_monotonic_time() + G_USEC_PER_SEC;
        for (;;) {
            gint64 left = (end - g_get_monotonic_time()) / 1000;
            if (left <= 0) break;
            struct pollfd pf = { s, POLLIN, 0 };
            if (poll(&pf, 1, (int)left) <= 0) break;
            unsigned char b[2048];
            struct sockaddr_in from;
            socklen_t fl = sizeof from;
            ssize_t n = recvfrom(s, b, sizeof b, 0, (struct sockaddr *)&from, &fl);
            int port = 80;
            if (n <= 0 || !disc_reply_parse(b, (size_t)n, &port)) continue;
            char ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
            gboolean dup = FALSE;
            for (int i = 0; i < j->n; i++)
                if (!strcmp(j->d[i].ip, ip) && j->d[i].port == port) dup = TRUE;
            if (hr_debug) g_message("détection : réponse de %s (port HTTP %d)%s", ip, port, dup ? ", déjà vue" : "");
            if (!dup && j->n < DISC_MAX) {
                g_strlcpy(j->d[j->n].ip, ip, sizeof j->d[j->n].ip);
                j->d[j->n].port = port;
                j->n++;
            }
        }
    }
    close(s);
}

static void disc_work(gpointer p)
{
    DiscJob *j = p;
    udp_search(j);
    /* confirmation et nom de chaque tuner */
    for (int i = 0; i < j->n; i++) {
        DiscDev *d = &j->d[i];
        char *base = disc_base_url(d), *url = g_strconcat(base, "/discover.json", NULL);
        char *txt = net_get(url, 4000, NULL);
        JVal *v = txt ? json_parse(txt) : NULL;
        if (v && v->t == J_OBJ) {
            const char *m = json_str(v, "ModelNumber"), *nm = json_str(v, "FriendlyName"), *id = json_str(v, "DeviceID");
            g_strlcpy(d->model, m ? m : "", sizeof d->model);
            g_strlcpy(d->name, nm ? nm : "", sizeof d->name);
            g_strlcpy(d->id, id ? id : "", sizeof d->id);
            d->confirmed = TRUE;
        }
        json_free(v);
        g_free(txt);
        g_free(url);
        g_free(base);
    }
    /* un même tuner joint par deux cartes réseau : une seule fois (même DeviceID) */
    for (int i = 0; i < j->n; i++)
        for (int k = 0; k < i; k++)
            if (j->d[i].id[0] && !strcmp(j->d[i].id, j->d[k].id)) {
                memmove(&j->d[i], &j->d[i + 1], (size_t)(j->n - i - 1) * sizeof j->d[0]);
                j->n--;
                i--;
                break;
            }
    /* les tuners confirmés d'abord */
    int k = 0;
    for (int i = 0; i < j->n; i++)
        if (j->d[i].confirmed) { DiscDev t = j->d[k]; j->d[k++] = j->d[i]; j->d[i] = t; }
}

static void disc_done(gpointer p)
{
    DiscJob *j = p;
    busy = FALSE;
    if (hr_debug) g_message("détection : %d HDHomeRun", j->n);
    j->done(j->d, j->n, j->ud);
    g_free(j);
}

void discover_run(DiscDoneFn done, gpointer ud)
{
    if (busy) return;
    busy = TRUE;
    DiscJob *j = g_new0(DiscJob, 1);
    j->done = done;
    j->ud = ud;
    bg_run(disc_work, disc_done, j);
}

char *disc_base_url(const DiscDev *d)
{
    return d->port == 80 ? g_strdup_printf("http://%s", d->ip) : g_strdup_printf("http://%s:%d", d->ip, d->port);
}

const char *disc_label(const DiscDev *d)
{
    return d->name[0] ? d->name : d->model[0] ? d->model : "HDHomeRun";
}

/* Adopte un tuner : sa lineup devient la playlist, rechargée tout de suite. */
void discover_use(const DiscDev *d)
{
    char *base = disc_base_url(d), *url = g_strconcat(base, "/lineup.m3u", NULL);
    cfg_set(&cfg.playlist_url, url);
    cfg.playlist_user = TRUE;
    cfg_save();
    char *msg = TF(S_disc_found, disc_label(d), d->ip);
    g_message("détection : %s → %s", msg, url);
    app_flash(msg);
    settings_playlist_changed(msg);
    g_free(msg);
    g_free(url);
    g_free(base);
    app_reload_playlist();
}
