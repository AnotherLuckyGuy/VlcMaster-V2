/* core.c — voir core.h. */
#include "core.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static char *xstrdup(const char *s)
{
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *d = malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static char *xstrndup(const char *s, size_t n)
{
    char *d = malloc(n + 1);
    if (!d) return NULL;
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

/* Recherche sans tenir compte de la casse (ASCII). */
static const char *ci_find(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return hay;
    }
    return NULL;
}

static void trim_inplace(char *s)
{
    size_t n = strlen(s), a = 0;
    while (a < n && isspace((unsigned char)s[a])) a++;
    while (n > a && isspace((unsigned char)s[n - 1])) n--;
    memmove(s, s + a, n - a);
    s[n - a] = 0;
}

/* ======================================================================= */
/* Playlist                                                                */
/* ======================================================================= */
int m3u_attr(const char *line, const char *key, char *out, size_t cap)
{
    size_t kl = strlen(key);
    for (const char *p = line; (p = ci_find(p, key)) != NULL; p++) {
        if (p > line && !isspace((unsigned char)p[-1])) continue;
        if (p[kl] != '=' || p[kl + 1] != '"') continue;
        const char *s = p + kl + 2, *e = strchr(s, '"');
        if (!e) return 0;
        size_t n = (size_t)(e - s);
        if (n >= cap) n = cap - 1;
        memcpy(out, s, n);
        out[n] = 0;
        return 1;
    }
    return 0;
}

int playlist_parse(const char *text, ChannelList *out)
{
    out->v = NULL;
    out->n = 0;
    if (!text) return 0;
    int cap = 0;
    char num[64] = "", name[512] = "", grp[256] = "", tid[128] = "", tname[256] = "", cty[64] = "";
    out->tvg_list = NULL;
    const char *p = text;
    while (*p) {
        const char *e = p;
        while (*e && *e != '\n') e++;
        size_t len = (size_t)(e - p);
        char *line = xstrndup(p, len);
        p = *e ? e + 1 : e;
        if (!line) break;
        if ((unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
            memmove(line, line + 3, strlen(line + 3) + 1);
        trim_inplace(line);
        if (!line[0]) { free(line); continue; }
        if (!strncmp(line, "#EXTINF", 7) || !strncmp(line, "#extinf", 7)) {
            if (!m3u_attr(line, "channel-number", num, sizeof num) && !m3u_attr(line, "tvg-chno", num, sizeof num))
                num[0] = 0;
            /* nom : après la première virgule hors guillemets (les attributs peuvent contenir des virgules) */
            int q = 0;
            const char *c = line + 7;
            for (; *c; c++) { if (*c == '"') q = !q; else if (*c == ',' && !q) break; }
            name[0] = 0;
            if (*c == ',') { snprintf(name, sizeof name, "%s", c + 1); trim_inplace(name); }
            if (!m3u_attr(line, "tvg-name", tname, sizeof tname)) tname[0] = 0;
            if (!name[0]) snprintf(name, sizeof name, "%s", tname);
            if (!m3u_attr(line, "group-title", grp, sizeof grp)) grp[0] = 0;
            if (!m3u_attr(line, "tvg-id", tid, sizeof tid)) tid[0] = 0;
            if (!m3u_attr(line, "tvg-country", cty, sizeof cty)) cty[0] = 0;
        } else if (!strncasecmp(line, "#EXTM3U", 7) && !out->tvg_list) {
            char *lst = malloc(32768);
            if (lst) {
                if (!m3u_attr(line, "url-tvg", lst, 32768) && !m3u_attr(line, "x-tvg-url", lst, 32768)) lst[0] = 0;
                out->tvg_list = xstrdup(lst);
                free(lst);
            }
        } else if (line[0] != '#') {
            if (!num[0]) {
                /* « …/auto/v5.1 » → 5.1 */
                const char *v = line, *best = NULL;
                while ((v = strstr(v, "/v")) != NULL) { if (isdigit((unsigned char)v[2])) best = v + 2; v += 2; }
                if (best) {
                    size_t n = 0;
                    while (n + 1 < sizeof num && (isdigit((unsigned char)best[n]) || (best[n] == '.' && isdigit((unsigned char)best[n + 1])))) {
                        num[n] = best[n];
                        n++;
                    }
                    num[n] = 0;
                }
            }
            if (!name[0]) {
                const char *s = strrchr(line, '/');
                snprintf(name, sizeof name, "%s", s ? s + 1 : line);
            }
            /* « 1 TF1 » : numéro en tête du nom (format HDHomeRun) */
            size_t nl = strlen(num);
            if (nl && !strncmp(name, num, nl) && name[nl] == ' ') {
                memmove(name, name + nl + 1, strlen(name + nl + 1) + 1);
                trim_inplace(name);
            }
            if (out->n == cap) {
                int nc = cap ? cap * 2 : 64;
                Channel *nv = realloc(out->v, sizeof *nv * (size_t)nc);
                if (!nv) { free(line); break; }
                out->v = nv;
                cap = nc;
            }
            Channel *ch = &out->v[out->n++];
            ch->num = xstrdup(num);
            ch->name = xstrdup(name);
            ch->url = xstrdup(line);
            ch->group = xstrdup(grp);
            ch->tvg_id = xstrdup(tid);
            ch->tvg_name = xstrdup(tname);
            ch->country = xstrdup(cty);
            ch->web = is_web_link(line);
            ch->gi = -1;
            ch->orig = xstrdup(name);
            ch->hidden = 0;
            ch->order = -1;
            ch->src = out->n - 1;
            grp[0] = tid[0] = tname[0] = cty[0] = 0;
            num[0] = name[0] = 0;
        }
        free(line);
    }
    if (!out->tvg_list) out->tvg_list = xstrdup("");
    return out->n;
}

void playlist_free(ChannelList *l)
{
    for (int i = 0; i < l->n; i++) {
        free(l->v[i].num);
        free(l->v[i].name);
        free(l->v[i].orig);
        free(l->v[i].url);
        free(l->v[i].group);
        free(l->v[i].tvg_id);
        free(l->v[i].tvg_name);
        free(l->v[i].country);
    }
    free(l->v);
    free(l->tvg_list);
    l->tvg_list = NULL;
    l->v = NULL;
    l->n = 0;
}

int playlist_find_url(const ChannelList *l, const char *url)
{
    if (!url || !*url) return -1;
    for (int i = 0; i < l->n; i++)
        if (!strcmp(l->v[i].url, url)) return i;
    return -1;
}

int playlist_find_num(const ChannelList *l, const char *num)
{
    if (!num || !*num) return -1;
    for (int i = 0; i < l->n; i++)
        if (!strcmp(l->v[i].num, num)) return i;
    return -1;
}

/* ======================================================================= */
/* Guide TV                                                                */
/* ======================================================================= */
static GuideCh *guide_get_or_add(Guide *g, const char *num, const char *name)
{
    for (int i = 0; i < g->n; i++)
        if (!strcmp(g->ch[i].num, num)) return &g->ch[i];
    if (g->n == g->cap) {
        int nc = g->cap ? g->cap * 2 : 64;
        GuideCh *nv = realloc(g->ch, sizeof *nv * (size_t)nc);
        if (!nv) return NULL;
        g->ch = nv;
        g->cap = nc;
    }
    GuideCh *c = &g->ch[g->n++];
    memset(c, 0, sizeof *c);
    c->num = xstrdup(num);
    c->name = xstrdup(name ? name : "");
    return c;
}

long long guide_merge(Guide *g, const JVal *arr)
{
    long long max_e = 0;
    if (!arr || arr->t != J_ARR) return 0;
    for (int i = 0; i < arr->cnt; i++) {
        const JVal *c = &arr->v[i];
        const char *num = json_str(c, "GuideNumber");
        const JVal *progs = json_get(c, "Guide");
        if (!num || !*num || !progs || progs->t != J_ARR) continue;
        GuideCh *gc = guide_get_or_add(g, num, json_str(c, "GuideName"));
        if (!gc) continue;
        for (int j = 0; j < progs->cnt; j++) {
            const JVal *p = &progs->v[j];
            long long st = (long long)json_num(p, "StartTime", 0), en = (long long)json_num(p, "EndTime", 0);
            if (en <= st) continue;
            if (gc->n && st < gc->p[gc->n - 1].end) continue;   /* chevauchement entre pages */
            if (gc->n == gc->cap) {
                int nc = gc->cap ? gc->cap * 2 : 32;
                Prog *nv = realloc(gc->p, sizeof *nv * (size_t)nc);
                if (!nv) break;
                gc->p = nv;
                gc->cap = nc;
            }
            const char *et = json_str(p, "EpisodeTitle"), *enr = json_str(p, "EpisodeNumber");
            if (et && !*et) et = NULL;
            if (enr && !*enr) enr = NULL;
            char *ep = NULL;
            if (et && enr) {
                size_t n = strlen(et) + strlen(enr) + 4;
                if ((ep = malloc(n))) snprintf(ep, n, "%s (%s)", et, enr);
            } else ep = xstrdup(et ? et : enr);
            const char *syn = json_str(p, "Synopsis");
            Prog *pr = &gc->p[gc->n++];
            pr->start = st;
            pr->end = en;
            pr->title = xstrdup(json_str(p, "Title") ? json_str(p, "Title") : "");
            pr->episode = ep;
            pr->synopsis = syn && *syn ? xstrdup(syn) : NULL;
            if (en > max_e) max_e = en;
        }
    }
    if (max_e > g->max_end) g->max_end = max_e;
    return max_e;
}

void guide_free(Guide *g)
{
    for (int i = 0; i < g->n; i++) {
        GuideCh *c = &g->ch[i];
        for (int j = 0; j < c->n; j++) {
            free(c->p[j].title);
            free(c->p[j].episode);
            free(c->p[j].synopsis);
        }
        free(c->p);
        free(c->num);
        free(c->name);
        free(c->id);
    }
    free(g->ch);
    memset(g, 0, sizeof *g);
}

int guide_load(const char *base, FetchFn fetch, void *ud, long long now, Guide *out, char **err)
{
    memset(out, 0, sizeof *out);
    *err = NULL;
    char url[1024];
    snprintf(url, sizeof url, "%s/discover.json", base);
    char *e = NULL, *txt = fetch(url, 8000, &e, ud);
    JVal *d = txt ? json_parse(txt) : NULL;
    free(txt);
    const char *auth = json_str(d, "DeviceAuth");
    if (!auth || !*auth) {
        json_free(d);
        free(e);
        *err = xstrdup(base);
        return GUIDE_ERR_NO_TUNER;
    }
    free(e);
    char *enc = url_encode(auth);
    json_free(d);
    if (!enc) return GUIDE_ERR_SERVICE;
    long long start = 0, end = 0;
    char *first_err = NULL;
    for (int i = 0; i < 8; i++) {
        int n = snprintf(url, sizeof url, "https://api.hdhomerun.com/api/guide.php?DeviceAuth=%s", enc);
        if (start > 0) snprintf(url + n, sizeof url - (size_t)n, "&Start=%lld", start);
        e = NULL;
        txt = fetch(url, 15000, &e, ud);
        JVal *arr = txt ? json_parse(txt) : NULL;
        if (!arr || arr->t != J_ARR) {
            if (out->n == 0 && !first_err) {
                if (e) first_err = e;
                else {          /* réponse qui n'est pas un guide : son début, lisible à l'écran */
                    char b[160]; size_t k = 0;
                    const char *q = txt ? txt : "";
                    while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
                    k = (size_t)snprintf(b, sizeof b, "réponse inattendue (%zu octets) : ", txt ? strlen(txt) : (size_t)0);
                    for (; *q && k < sizeof b - 4; q++) b[k++] = (*q == '\n' || *q == '\r' || *q == '\t') ? ' ' : *q;
                    if (*q) { b[k++] = '.'; b[k++] = '.'; b[k++] = '.'; }
                    b[k] = 0;
                    first_err = xstrdup(b);
                }
            } else free(e);
            free(txt);
            json_free(arr);
            break;
        }
        free(txt);
        free(e);
        long long before = end, m = guide_merge(out, arr);
        json_free(arr);
        if (m > end) end = m;
        if (end <= before) break;
        start = end;
        if (end >= now + 24 * 3600) break;
    }
    free(enc);
    out->max_end = end;
    if (out->n == 0) {
        if (first_err) { *err = first_err; return GUIDE_ERR_SERVICE; }
        return GUIDE_ERR_EMPTY;
    }
    free(first_err);
    return GUIDE_OK;
}

const GuideCh *guide_find(const Guide *g, const char *num)
{
    if (!g || !num) return NULL;
    for (int i = 0; i < g->n; i++)
        if (!strcmp(g->ch[i].num, num)) return &g->ch[i];
    return NULL;
}

const Prog *guide_at(const GuideCh *c, long long t)
{
    if (!c) return NULL;
    for (int i = 0; i < c->n; i++)
        if (t >= c->p[i].start && t < c->p[i].end) return &c->p[i];
    return NULL;
}

const Prog *guide_next(const GuideCh *c, long long t)
{
    if (!c) return NULL;
    for (int i = 0; i < c->n; i++)
        if (c->p[i].start >= t) return &c->p[i];
    return NULL;
}

/* ======================================================================= */
/* Pistes                                                                  */
/* ======================================================================= */
int track_bracket(const char *raw, char *out, size_t cap)
{
    const char *a = strrchr(raw, '[');
    const char *b = a ? strchr(a, ']') : NULL;
    if (!a || !b || b <= a + 1) return 0;
    size_t n = (size_t)(b - a - 1);
    if (n >= cap) n = cap - 1;
    memcpy(out, a + 1, n);
    out[n] = 0;
    trim_inplace(out);
    return out[0] != 0;
}

int track_is_ad(const char *raw)
{
    return ci_find(raw, "audio description") || ci_find(raw, "audiodescription");
}

int track_is_hoh(const char *raw)
{
    return ci_find(raw, "hard of hearing") || ci_find(raw, "hearing impaired") || ci_find(raw, "malentendants");
}

void track_key(const char *raw, char *out, size_t cap)
{
    char b[128];
    if (!track_bracket(raw, b, sizeof b)) snprintf(b, sizeof b, "%s", raw);
    for (char *p = b; *p; p++) *p = (char)tolower((unsigned char)*p);
    snprintf(out, cap, "%s%s%s", b, track_is_ad(raw) ? "|ad" : "", track_is_hoh(raw) ? "|hoh" : "");
}

/* ======================================================================= */
/* Divers                                                                  */
/* ======================================================================= */
int version_cmp(const char *a, const char *b)
{
    for (int i = 0; i < 4; i++) {
        while (*a && !isdigit((unsigned char)*a)) a++;
        while (*b && !isdigit((unsigned char)*b)) b++;
        long x = 0, y = 0;
        if (*a) x = strtol(a, (char **)&a, 10);
        if (*b) y = strtol(b, (char **)&b, 10);
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

int tuner_base(const char *u, char *out, size_t cap)
{
    if (!u) return 0;
    while (isspace((unsigned char)*u)) u++;
    if (ci_find(u, "http") != u) return 0;
    const char *s = strstr(u, "://");
    if (!s) return 0;
    s += 3;
    size_t n = strcspn(s, "/?#");
    size_t total = (size_t)(s - u) + n;
    if (!n || total + 1 > cap) return 0;
    memcpy(out, u, total);
    out[total] = 0;
    return 1;
}

void sanitize_name(const char *in, char *out, size_t cap, size_t maxlen)
{
    size_t o = 0;
    int sp = 1;   /* supprime les espaces en tête */
    if (maxlen + 1 > cap) maxlen = cap - 1;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p; p++) {
        unsigned char c = *p;
        if (c < 0x20 || c == 0x7F || strchr("\\/:*?\"<>|", c)) c = ' ';
        if (c == ' ') {
            if (sp) continue;
            sp = 1;
        } else sp = 0;
        /* ne coupe pas au milieu d'un caractère UTF-8 */
        size_t clen = 1;
        if (c >= 0xF0) clen = 4; else if (c >= 0xE0) clen = 3; else if (c >= 0xC0) clen = 2;
        if (o + clen > maxlen) break;
        out[o++] = (char)c;
        for (size_t k = 1; k < clen && p[1]; k++) out[o++] = (char)*++p;
    }
    while (o && out[o - 1] == ' ') o--;
    out[o] = 0;
}

void rec_basename(time_t t, const char *channel, const char *title, char *out, size_t cap)
{
    struct tm tm = *localtime(&t);
    char ch[256], ti[256];
    sanitize_name(channel, ch, sizeof ch, 60);
    sanitize_name(title, ti, sizeof ti, 80);
    snprintf(out, cap, "%04d-%02d-%02d %02dh%02d - %s%s%s", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
             tm.tm_hour, tm.tm_min, ch, ti[0] ? " - " : "", ti);
}

char *rec_unique_path(const char *dir, const char *base)
{
    size_t n = strlen(dir) + strlen(base) + 16;
    char *p = malloc(n);
    if (!p) return NULL;
    struct stat st;
    snprintf(p, n, "%s/%s.ts", dir, base);
    for (int k = 2; stat(p, &st) == 0 && k < 100; k++) snprintf(p, n, "%s/%s (%d).ts", dir, base, k);
    return p;
}

void fmt_dur(long long sec, char *out, size_t cap)
{
    if (sec < 0) sec = 0;
    long long h = sec / 3600, m = (sec / 60) % 60, s = sec % 60;
    if (h > 0 && m == 0) snprintf(out, cap, "%lld h", h);
    else if (h > 0) snprintf(out, cap, "%lld h %02lld", h, m);
    else if (s == 0) snprintf(out, cap, "%lld min", m);
    else snprintf(out, cap, "%lld min %02lld s", m, s);
}

char *url_encode(const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    char *o = malloc(strlen(s) * 3 + 1), *q = o;
    if (!o) return NULL;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (isalnum(*p) || strchr("-_.~", *p)) *q++ = (char)*p;
        else { *q++ = '%'; *q++ = hex[*p >> 4]; *q++ = hex[*p & 15]; }
    }
    *q = 0;
    return o;
}

/* ---- archive tar (ustar) ------------------------------------------------- */
const unsigned char *tar_find(const unsigned char *tar, size_t len, const char *name, size_t *n)
{
    size_t off = 0;
    while (off + 512 <= len) {
        const unsigned char *h = tar + off;
        if (!h[0]) break;                                         /* blocs nuls : fin de l'archive */
        char nm[260], sz[13];
        if (!memcmp(h + 257, "ustar", 5) && h[345])               /* préfixe ustar */
            snprintf(nm, sizeof nm, "%.155s/%.100s", (const char *)h + 345, (const char *)h);
        else
            snprintf(nm, sizeof nm, "%.100s", (const char *)h);
        memcpy(sz, h + 124, 12);
        sz[12] = 0;
        unsigned long long size = strtoull(sz, NULL, 8);
        if (size > len - off - 512) return NULL;
        const char *base = !strncmp(nm, "./", 2) ? nm + 2 : nm;
        if ((h[156] == '0' || h[156] == 0) && !strcmp(base, name)) {
            *n = (size_t)size;
            return h + 512;
        }
        off += 512 + (size_t)((size + 511) / 512 * 512);
    }
    return NULL;
}

/* ---- détection des HDHomeRun (protocole SiliconDust, UDP 65001) ----------- */
unsigned long disc_crc32(const unsigned char *p, size_t n)
{
    unsigned long c = 0xFFFFFFFFul;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320ul & (0ul - (c & 1)));
    }
    return (c ^ 0xFFFFFFFFul) & 0xFFFFFFFFul;
}

static size_t put_crc(unsigned char *b, size_t n)
{
    unsigned long c = disc_crc32(b, n);
    b[n] = (unsigned char)c; b[n + 1] = (unsigned char)(c >> 8);
    b[n + 2] = (unsigned char)(c >> 16); b[n + 3] = (unsigned char)(c >> 24);
    return n + 4;
}

size_t disc_packet(unsigned char *b)
{
    static const unsigned char body[] = { 0x01, 0x04, 0xFF, 0xFF, 0xFF, 0xFF,     /* type d'appareil : tous */
                                          0x02, 0x04, 0xFF, 0xFF, 0xFF, 0xFF };   /* identifiant : tous */
    b[0] = 0x00; b[1] = 0x02; b[2] = 0x00; b[3] = (unsigned char)sizeof body;
    memcpy(b + 4, body, sizeof body);
    return put_crc(b, 4 + sizeof body);
}

int disc_reply_parse(const unsigned char *b, size_t n, int *http_port)
{
    if (http_port) *http_port = 80;
    if (n < 8 || b[0] != 0x00 || b[1] != 0x03) return 0;
    size_t len = ((size_t)b[2] << 8) | b[3];
    if (4 + len + 4 > n) return 0;
    unsigned long c = disc_crc32(b, 4 + len);
    const unsigned char *t = b + 4 + len;
    if (t[0] != (c & 0xFF) || t[1] != ((c >> 8) & 0xFF) || t[2] != ((c >> 16) & 0xFF) || t[3] != ((c >> 24) & 0xFF))
        return 0;
    /* balises : type (1 octet), longueur (1 ou 2 octets), valeur ; 0x2A = adresse HTTP « http://ip:port » */
    size_t i = 4, end = 4 + len;
    while (i + 2 <= end) {
        unsigned tag = b[i++];
        size_t l = b[i++];
        if (l & 0x80) {
            if (i >= end) break;
            l = (l & 0x7F) | ((size_t)b[i++] << 7);
        }
        if (i + l > end) break;
        if (tag == 0x2A && http_port && l < 128) {
            char u[128];
            memcpy(u, b + i, l);
            u[l] = 0;
            const char *h = strstr(u, "://");
            h = h ? h + 3 : u;
            const char *colon = strchr(h, ':'), *slash = strchr(h, '/');
            if (colon && (!slash || colon < slash)) {
                int p = atoi(colon + 1);
                if (p > 0 && p < 65536) *http_port = p;
            }
        }
        i += l;
    }
    return 1;
}

/* ---- format de l'heure et de la date --------------------------------------- */
int timefmt_is_12h(const char *t_fmt)
{
    for (const char *p = t_fmt ? t_fmt : ""; *p; p++)
        if (p[0] == '%' && p[1]) {
            p++;
            while (*p == '-' || *p == '_' || *p == '0' || *p == '^' || *p == '#' || *p == 'E' || *p == 'O') p++;
            if (*p == 'I' || *p == 'l' || *p == 'r') return 1;
        }
    return 0;
}

int datefmt_month_first(const char *d_fmt)
{
    int m = -1, d = -1, i = 0;
    for (const char *p = d_fmt ? d_fmt : ""; *p; p++, i++)
        if (p[0] == '%' && p[1]) {
            p++;
            while (*p == '-' || *p == '_' || *p == '0' || *p == '^' || *p == '#' || *p == 'E' || *p == 'O') p++;
            if (*p == 'D') return 1;                                 /* %m/%d/%y */
            if ((*p == 'm' || *p == 'b' || *p == 'B' || *p == 'h') && m < 0) m = i;
            if ((*p == 'd' || *p == 'e') && d < 0) d = i;
        }
    return m >= 0 && d >= 0 && m < d;
}

void fmt_hm(int h, int m, int twelve, char *out, size_t cap)
{
    if (twelve) snprintf(out, cap, "%d:%02d %s", h % 12 ? h % 12 : 12, m, h < 12 ? "AM" : "PM");
    else snprintf(out, cap, "%02d:%02d", h, m);
}

/* ---- Playlists IPTV : liens web, groupes, pays ----------------------------- */
int is_web_link(const char *url)
{
    static const char *hosts[] = { "youtube.com", "youtu.be", "dailymotion.com", "dai.ly", "twitch.tv" };
    for (size_t k = 0; k < sizeof hosts / sizeof hosts[0]; k++)
        if (ci_find(url ? url : "", hosts[k])) return 1;
    return 0;
}

void pick_tvg(const char *lst, const char *cc, char *out, size_t cap)
{
    out[0] = 0;
    if (!lst) return;
    while (*lst == ' ') lst++;
    if (!strchr(lst, ',')) { snprintf(out, cap, "%s", lst); trim_inplace(out); return; }
    if (!cc || strlen(cc) < 2) return;
    const char *p = lst;
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        const char *e = p;
        while (*e && *e != ',') e++;
        const char *q = e;
        while (q > p && q[-1] == ' ') q--;
        for (const char *t = p; t + 3 <= q; t++)
            if ((*t == '_' || *t == '-' || *t == '/') && !strncasecmp(t + 1, cc, 2) && !isalpha((unsigned char)t[3])) {
                snprintf(out, cap, "%.*s", (int)(q - p), p);
                return;
            }
        p = e;
    }
}

int ch_listed(const Channel *c, int show_web) { return !c->hidden && (show_web || !c->web); }

/* Même base que Fnv() de la version Windows (1469598103934665603, à laquelle il manque un chiffre par rapport à la
   base FNV standard) : channels.ini et l'INI de Windows ont ainsi les mêmes clés. */
unsigned long long url_key(const char *url)
{
    unsigned long long h = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *)(url ? url : ""); *p; p++) { h ^= *p; h *= 1099511628211ULL; }
    return h;
}

void ch_set_name(Channel *c, const char *name)
{
    const char *b = name ? name : "";
    while (*b == ' ' || *b == '\t') b++;
    size_t n = strlen(b);
    while (n && (b[n - 1] == ' ' || b[n - 1] == '\t' || b[n - 1] == '\n' || b[n - 1] == '\r')) n--;
    char *v = n ? malloc(n + 1) : xstrdup(c->orig ? c->orig : "");
    if (!v) return;
    if (n) { memcpy(v, b, n); v[n] = 0; }
    free(c->name);
    c->name = v;
}

int ch_renamed(const Channel *c) { return c->orig && c->name && strcmp(c->orig, c->name) != 0; }

static int ch_sort_key(const Channel *c) { return c->order >= 0 ? c->order : 1000000 + c->src; }

static int cmp_order(const void *a, const void *b)
{
    const Channel *x = a, *y = b;
    int ka = ch_sort_key(x), kb = ch_sort_key(y);
    if (ka != kb) return ka < kb ? -1 : 1;
    return x->src < y->src ? -1 : x->src > y->src;      /* égalité : ordre de la playlist (tri stable) */
}

void playlist_apply_order(ChannelList *l)
{
    if (l && l->n > 1) qsort(l->v, (size_t)l->n, sizeof *l->v, cmp_order);
}

const char *ch_group_key(const Channel *c) { return c->group && c->group[0] ? c->group : GRP_NONE; }

int playlist_groups(const ChannelList *l, int show_web, const char ***keys, int **counts)
{
    *keys = NULL;
    if (counts) *counts = NULL;
    if (!l->n) return 0;
    const char **k = malloc(sizeof *k * (size_t)l->n);
    int *cnt = calloc((size_t)l->n, sizeof *cnt);
    int n = 0, named = 0;
    for (int i = 0; k && cnt && i < l->n; i++) {
        if (!ch_listed(&l->v[i], show_web)) continue;
        const char *g = ch_group_key(&l->v[i]);
        if (strcmp(g, GRP_NONE)) named = 1;
        int j = 0;
        while (j < n && strcmp(k[j], g)) j++;
        if (j == n) k[n++] = g;
        cnt[j]++;
    }
    if (!k || !cnt || !named || n < 2) { free(k); free(cnt); return 0; }
    *keys = k;
    if (counts) *counts = cnt; else free(cnt);
    return n;
}

const char *group_for_country(const ChannelList *l, int show_web, const char *cc)
{
    if (!cc || strlen(cc) < 2) return NULL;
    for (int i = 0; i < l->n; i++) {
        const Channel *c = &l->v[i];
        if (!ch_listed(c, show_web) || !c->group || !c->group[0] || !c->country) continue;
        for (const char *t = c->country; *t; t++)
            if ((t == c->country || t[-1] == ';' || t[-1] == ',' || t[-1] == ' ') && !strncasecmp(t, cc, 2) &&
                !isalpha((unsigned char)t[2]))
                return c->group;
    }
    return NULL;
}

/* ---- Tailles prédéfinies ------------------------------------------------------ */
int parse_sizes(const char *s, SizePreset *out, int max)
{
    int n = 0;
    if (!s) return 0;
    while (*s && n < max) {
        s += strspn(s, ",; \t");
        size_t len = strcspn(s, ",; \t");
        if (!len) break;
        char t[48];
        size_t k = 0;
        for (size_t i = 0; i < len && k + 1 < sizeof t; i++) {
            if ((unsigned char)s[i] == 0xC3 && i + 1 < len && (unsigned char)s[i + 1] == 0x97) { t[k++] = 'x'; i++; }
            else t[k++] = s[i] == 'X' ? 'x' : s[i];
        }
        t[k] = 0;
        s += len;
        int w = 0, h = 0, p = k > 1 && (t[k - 1] == 'p' || t[k - 1] == 'P');
        char end = 0;
        if (p) {
            if (sscanf(t, "%d%c", &h, &end) != 2) continue;
            w = ((h * 16) / 9 + 1) & ~1;
        } else if (sscanf(t, "%dx%d%c", &w, &h, &end) != 2) continue;
        if (w < 64 || h < 64 || w > 8192 || h > 8192) continue;
        if (p) snprintf(out[n].label, sizeof out[n].label, "%dp", h);
        else snprintf(out[n].label, sizeof out[n].label, "%d\xC3\x97%d", w, h);
        out[n].w = w;
        out[n].h = h;
        n++;
    }
    return n;
}
