/*
 * xmltv.c — guide TV au format XMLTV, sans interface (testé par tests/test_core.c).   (↔ src/xmltv.h, Windows)
 *
 * Source au choix de l'utilisateur (⚙ Paramètres, une par playlist) ou annoncée par la playlist
 * (#EXTM3U url-tvg="…") : .xml brut, .xml.gz ou .zip.  Décompression « deflate » intégrée (comme
 * Windows), analyse des balises <channel> et <programme>, programmes gardés de 6 h avant à 4 jours
 * après maintenant.  Chaînes de la playlist reliées au guide par tvg-id, puis par nom normalisé
 * (NormKey), puis par début de nom (6 caractères au moins : noms tronqués par le tuner).
 */
#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "core.h"

/* ------------------------------------------------------------------ */
/* Inflate (RFC 1951), décodeur canonique minimal                       */
/* ------------------------------------------------------------------ */
typedef struct {
    const unsigned char *in; size_t inlen, inpos;
    unsigned long long bitbuf; int bitcnt, err;
    unsigned char *out; size_t outlen, outpos;
} Inf;
typedef struct { short count[16]; short symbol[288]; } Huff;

static int inf_bits(Inf *s, int need)
{
    while (s->bitcnt < need) {
        if (s->inpos >= s->inlen) { s->err = 1; return 0; }
        s->bitbuf |= (unsigned long long)s->in[s->inpos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    int v = (int)(s->bitbuf & ((1ull << need) - 1));
    s->bitbuf >>= need;
    s->bitcnt -= need;
    return v;
}

static int inf_decode(Inf *s, const Huff *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= inf_bits(s, 1);
        if (s->err) return -1;
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    s->err = 1;
    return -1;
}

static int inf_build(Huff *h, const short *length, int n)
{
    short offs[16];
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[length[i]]++;
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int len = 1; len < 16; len++) { left <<= 1; left -= h->count[len]; if (left < 0) return left; }
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = (short)(offs[len] + h->count[len]);
    for (int i = 0; i < n; i++) if (length[i]) h->symbol[offs[length[i]]++] = (short)i;
    return left;
}

static int inf_codes(Inf *s, const Huff *lc, const Huff *dc)
{
    static const short lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const short lext[29]  = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const short dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,
                                     4097,6145,8193,12289,16385,24577 };
    static const short dext[30]  = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    for (;;) {
        int sym = inf_decode(s, lc);
        if (sym < 0) return -1;
        if (sym < 256) {
            if (s->outpos >= s->outlen) return -2;
            s->out[s->outpos++] = (unsigned char)sym;
        } else if (sym == 256) return 0;
        else {
            sym -= 257;
            if (sym >= 29) return -1;
            int len = lbase[sym] + inf_bits(s, lext[sym]);
            int ds = inf_decode(s, dc);
            if (ds < 0 || ds >= 30) return -1;
            size_t dist = (size_t)(dbase[ds] + inf_bits(s, dext[ds]));
            if (s->err || dist > s->outpos) return -1;
            if (s->outpos + (size_t)len > s->outlen) return -2;
            unsigned char *o = s->out + s->outpos;
            for (int i = 0; i < len; i++) o[i] = o[(ptrdiff_t)i - (ptrdiff_t)dist];
            s->outpos += (size_t)len;
        }
    }
}

/* Décompresse un flux deflate brut ; nombre d'octets produits, ou -1. */
long long inflate_raw(const unsigned char *in, size_t inlen, unsigned char *out, size_t outlen)
{
    Huff lc, dc;
    Inf s;
    memset(&s, 0, sizeof s);
    s.in = in; s.inlen = inlen; s.out = out; s.outlen = outlen;
    int last;
    do {
        last = inf_bits(&s, 1);
        int type = inf_bits(&s, 2);
        if (s.err) return -1;
        if (type == 0) {                                   /* bloc stocké */
            s.bitbuf = 0; s.bitcnt = 0;
            if (s.inpos + 4 > s.inlen) return -1;
            unsigned len = s.in[s.inpos] | (unsigned)s.in[s.inpos + 1] << 8;
            s.inpos += 4;
            if (s.inpos + len > s.inlen || s.outpos + len > s.outlen) return -1;
            memcpy(s.out + s.outpos, s.in + s.inpos, len);
            s.inpos += len; s.outpos += len;
        } else if (type == 1) {                            /* codes fixes */
            short l[288];
            int i = 0;
            for (; i < 144; i++) l[i] = 8;
            for (; i < 256; i++) l[i] = 9;
            for (; i < 280; i++) l[i] = 7;
            for (; i < 288; i++) l[i] = 8;
            inf_build(&lc, l, 288);
            for (i = 0; i < 30; i++) l[i] = 5;
            inf_build(&dc, l, 30);
            if (inf_codes(&s, &lc, &dc)) return -1;
        } else if (type == 2) {                            /* codes dynamiques */
            static const short ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
            short l[320];
            int nlen = inf_bits(&s, 5) + 257, ndist = inf_bits(&s, 5) + 1, ncode = inf_bits(&s, 4) + 4;
            if (s.err || nlen > 286 || ndist > 30) return -1;
            int i = 0;
            for (; i < ncode; i++) l[ord[i]] = (short)inf_bits(&s, 3);
            for (; i < 19; i++) l[ord[i]] = 0;
            if (s.err || inf_build(&lc, l, 19) != 0) return -1;
            for (i = 0; i < nlen + ndist; ) {
                int sym = inf_decode(&s, &lc);
                if (sym < 0) return -1;
                if (sym < 16) { l[i++] = (short)sym; continue; }
                int rep, val = 0;
                if (sym == 16) { if (!i) return -1; val = l[i - 1]; rep = 3 + inf_bits(&s, 2); }
                else if (sym == 17) rep = 3 + inf_bits(&s, 3);
                else rep = 11 + inf_bits(&s, 7);
                if (s.err || i + rep > nlen + ndist) return -1;
                while (rep--) l[i++] = (short)val;
            }
            if (!l[256]) return -1;
            int e1 = inf_build(&lc, l, nlen), e2 = inf_build(&dc, l + nlen, ndist);
            if (e1 < 0 || (e1 > 0 && nlen - lc.count[0] != 1)) return -1;
            if (e2 < 0 || (e2 > 0 && ndist - dc.count[0] != 1)) return -1;
            if (inf_codes(&s, &lc, &dc)) return -1;
        } else return -1;
    } while (!last);
    return (long long)s.outpos;
}

#define XML_MAXBYTES ((size_t)512 << 20)      /* guide décompressé : 512 Mo au plus */

static unsigned le16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned le32(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

static char *inflate_alloc(const unsigned char *in, size_t inlen, size_t usize, size_t *outlen, int *err)
{
    if (!usize || usize > XML_MAXBYTES) { *err = XMLTV_ERR_TOOBIG; return NULL; }
    char *o = malloc(usize + 1);
    if (!o) { *err = XMLTV_ERR_NOMEM; return NULL; }
    long long n = inflate_raw(in, inlen, (unsigned char *)o, usize);
    if (n < 0) { free(o); *err = XMLTV_ERR_DAMAGED; return NULL; }
    o[n] = 0;
    *outlen = (size_t)n;
    return o;
}

char *xml_unpack(const char *buf, size_t len, size_t *outlen, int *err)
{
    const unsigned char *b = (const unsigned char *)buf;
    *err = 0;
    if (len > 18 && b[0] == 0x1f && b[1] == 0x8b && b[2] == 8) {               /* gzip */
        int fl = b[3];
        size_t p = 10;
        if (fl & 4) { if (p + 2 > len) { *err = XMLTV_ERR_DAMAGED; return NULL; } p += 2 + le16(b + p); }
        if (fl & 8) { while (p < len && b[p]) p++; p++; }
        if (fl & 16) { while (p < len && b[p]) p++; p++; }
        if (fl & 2) p += 2;
        if (p + 8 > len) { *err = XMLTV_ERR_DAMAGED; return NULL; }
        size_t isz = le32(b + len - 4);
        if (isz < len) isz = len * 12 < XML_MAXBYTES ? len * 12 : XML_MAXBYTES;   /* > 4 Go : taille modulo 2^32 */
        return inflate_alloc(b + p, len - p - 8, isz, outlen, err);
    }
    if (len > 22 && b[0] == 'P' && b[1] == 'K' && b[2] == 3 && b[3] == 4) {    /* zip */
        size_t e = len - 22, stop = len > 65557 ? len - 65557 : 0;
        while (e > stop && le32(b + e) != 0x06054b50) e--;
        if (le32(b + e) != 0x06054b50) { *err = XMLTV_ERR_DAMAGED; return NULL; }
        unsigned nent = le16(b + e + 10);
        size_t cd = le32(b + e + 16), pick = (size_t)-1;
        for (unsigned i = 0, p = 0; i < nent && cd + 46 <= len; i++) {
            const unsigned char *c = b + cd;
            if (le32(c) != 0x02014b50) break;
            unsigned nl = le16(c + 28), xl = le16(c + 30), cl = le16(c + 32);
            if (nl >= 4 && cd + 46 + nl <= len && !strncasecmp((const char *)c + 46 + nl - 4, ".xml", 4)) { pick = cd; break; }
            if (pick == (size_t)-1 && !p) { pick = cd; p = 1; }                 /* à défaut, le premier */
            cd += 46 + nl + xl + cl;
        }
        if (pick == (size_t)-1) { *err = XMLTV_ERR_EMPTY_ZIP; return NULL; }
        const unsigned char *c = b + pick;
        unsigned meth = le16(c + 10);
        size_t csz = le32(c + 20), usz = le32(c + 24), loc = le32(c + 42);
        if (loc + 30 > len || le32(b + loc) != 0x04034b50) { *err = XMLTV_ERR_DAMAGED; return NULL; }
        size_t data = loc + 30 + le16(b + loc + 26) + le16(b + loc + 28);
        if (data + csz > len) { *err = XMLTV_ERR_DAMAGED; return NULL; }
        if (meth == 0) {
            char *o = malloc(csz + 1);
            if (!o) { *err = XMLTV_ERR_NOMEM; return NULL; }
            memcpy(o, b + data, csz);
            o[csz] = 0;
            *outlen = csz;
            return o;
        }
        if (meth != 8) { *err = XMLTV_ERR_METHOD; return NULL; }
        return inflate_alloc(b + data, csz, usz, outlen, err);
    }
    char *o = malloc(len + 1);
    if (!o) { *err = XMLTV_ERR_NOMEM; return NULL; }
    memcpy(o, buf, len);
    o[len] = 0;
    *outlen = len;
    return o;
}

/* ------------------------------------------------------------------ */
/* Analyse XMLTV                                                        */
/* ------------------------------------------------------------------ */
static long long days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

long long xmltv_time(const char *s)
{
    int v[6] = { 0 }, w[6] = { 4, 2, 2, 2, 2, 2 };
    for (int k = 0; k < 6; k++) {
        if (k >= 4 && (*s < '0' || *s > '9')) break;                    /* secondes / minutes facultatives */
        for (int i = 0; i < w[k]; i++, s++) { if (*s < '0' || *s > '9') return 0; v[k] = v[k] * 10 + (*s - '0'); }
    }
    long long t = days_from_civil(v[0], v[1], v[2]) * 86400 + v[3] * 3600 + v[4] * 60 + v[5];
    while (*s == ' ') s++;
    if ((*s == '+' || *s == '-') && s[1] >= '0' && s[1] <= '9' && s[2] && s[3] && s[4] >= '0' && s[4] <= '9') {
        int off = ((s[1] - '0') * 10 + (s[2] - '0')) * 3600 + ((s[3] - '0') * 10 + (s[4] - '0')) * 60;
        t -= *s == '+' ? off : -off;
    }
    return t;
}

static void put_utf8(char **q, unsigned c)
{
    char *o = *q;
    if (c < 0x80) *o++ = (char)c;
    else if (c < 0x800) { *o++ = (char)(0xC0 | (c >> 6)); *o++ = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { *o++ = (char)(0xE0 | (c >> 12)); *o++ = (char)(0x80 | ((c >> 6) & 0x3F)); *o++ = (char)(0x80 | (c & 0x3F)); }
    else {
        *o++ = (char)(0xF0 | (c >> 18)); *o++ = (char)(0x80 | ((c >> 12) & 0x3F));
        *o++ = (char)(0x80 | ((c >> 6) & 0x3F)); *o++ = (char)(0x80 | (c & 0x3F));
    }
    *q = o;
}

/* Copie un texte XML en décodant les entités et les sections CDATA ; o reçoit au plus cap-1 octets. */
static void xml_decode(const char *p, const char *e, char *o, size_t cap)
{
    char *q = o, *qe = o + cap - 5;
    while (p < e && q < qe) {
        if (*p == '<' && !strncmp(p, "<![CDATA[", 9)) {
            const char *c = strstr(p + 9, "]]>");
            if (!c || c > e) c = e;
            for (p += 9; p < c && q < qe; ) *q++ = *p++;
            p = c + 3;
            continue;
        }
        if (*p != '&') { *q++ = *p++; continue; }
        const char *sc = memchr(p, ';', (size_t)(e - p) < 12 ? (size_t)(e - p) : 12);
        if (!sc) { *q++ = *p++; continue; }
        size_t n = (size_t)(sc - p - 1);
        const char *nm = p + 1;
        if (n == 3 && !strncmp(nm, "amp", 3)) *q++ = '&';
        else if (n == 2 && !strncmp(nm, "lt", 2)) *q++ = '<';
        else if (n == 2 && !strncmp(nm, "gt", 2)) *q++ = '>';
        else if (n == 4 && !strncmp(nm, "quot", 4)) *q++ = '"';
        else if (n == 4 && !strncmp(nm, "apos", 4)) *q++ = '\'';
        else if (n >= 2 && nm[0] == '#') {
            unsigned c = (nm[1] == 'x' || nm[1] == 'X') ? (unsigned)strtoul(nm + 2, NULL, 16) : (unsigned)strtoul(nm + 1, NULL, 10);
            if (c && c < 0x110000) put_utf8(&q, c);
        } else { *q++ = *p++; continue; }
        p = sc + 1;
    }
    *q = 0;
}

static int xml_attr(const char *t, const char *te, const char *name, char *o, size_t cap)
{
    size_t nl = strlen(name);
    o[0] = 0;
    for (const char *p = t + 1; p + nl + 2 < te; p++) {
        if ((p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n' || p[-1] == '\r') && !strncmp(p, name, nl) && p[nl] == '=' &&
            (p[nl + 1] == '"' || p[nl + 1] == '\'')) {
            char qc = p[nl + 1];
            const char *v = p + nl + 2, *ve = v;
            while (ve < te && *ve != qc) ve++;
            xml_decode(v, ve, o, cap);
            return 1;
        }
    }
    return 0;
}

/* Élément enfant suivant <tag …>texte</tag> dans [*pp, e) : bornes de la balise ouvrante et du texte. */
static int xml_child(const char **pp, const char *e, const char *tag, const char **ts, const char **tse,
                     const char **xs, const char **xe)
{
    size_t tl = strlen(tag);
    const char *p = *pp;
    while ((p = strchr(p, '<')) && p < e) {
        p++;
        if (strncmp(p, tag, tl) || !(p[tl] == '>' || p[tl] == ' ' || p[tl] == '/' || p[tl] == '\t' || p[tl] == '\n' || p[tl] == '\r'))
            continue;
        const char *gt = strchr(p, '>');
        if (!gt || gt >= e) return 0;
        *ts = p + tl;
        *tse = gt;
        if (gt[-1] == '/') { *xs = *xe = gt; *pp = gt + 1; return 1; }
        char close[40];
        snprintf(close, sizeof close, "</%s>", tag);
        const char *c = strstr(gt + 1, close);
        if (!c || c > e) return 0;
        *xs = gt + 1;
        *xe = c;
        *pp = c + strlen(close);
        return 1;
    }
    return 0;
}

static char *xml_child_text(const char *s, const char *e, const char *tag, size_t cap)
{
    const char *ts, *tse, *xs, *xe;
    if (!xml_child(&s, e, tag, &ts, &tse, &xs, &xe)) return NULL;
    char *b = malloc(cap);
    if (!b) return NULL;
    xml_decode(xs, xe, b, cap);
    if (!b[0]) { free(b); return NULL; }
    return b;
}

/* Lettre latine accentuée (U+00C0–U+017F) → lettre de base, 0 si aucune. */
static char unaccent(unsigned c)
{
    static const char *l1 = "AAAAAA?CEEEEIIIIDNOOOOO?OUUUUY??aaaaaa?ceeeeiiiidnooooo?ouuuuy?y";   /* U+00C0–U+00FF */
    static const char *ea = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIi??JjKk?LlLlLlLlLlNnNnNn???OoOoOo??RrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";   /* U+0100–U+017F */
    char r = c >= 0xC0 && c <= 0xFF ? l1[c - 0xC0] : c >= 0x100 && c <= 0x17F ? ea[c - 0x100] : '?';
    return r == '?' ? 0 : r;
    return 0;
}

void norm_key(const char *s, char *o, size_t cap)
{
    size_t n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && n + 6 < cap) {
        unsigned c = *p;
        int len = 1;
        if (c >= 0xF0 && p[1] && p[2] && p[3]) { c = (c & 7) << 18 | (p[1] & 0x3Fu) << 12 | (p[2] & 0x3Fu) << 6 | (p[3] & 0x3Fu); len = 4; }
        else if (c >= 0xE0 && p[1] && p[2]) { c = (c & 15) << 12 | (p[1] & 0x3Fu) << 6 | (p[2] & 0x3Fu); len = 3; }
        else if (c >= 0xC0 && p[1]) { c = (c & 31) << 6 | (p[1] & 0x3Fu); len = 2; }
        if (c == '+') { memcpy(o + n, "plus", 4); n += 4; }
        else if (c < 0x80) { if (isalnum((int)c)) o[n++] = (char)tolower((int)c); }
        else if (c >= 0x300 && c <= 0x36F) { /* accent séparé */ }
        else if (unaccent(c)) o[n++] = (char)tolower((unsigned char)unaccent(c));
        else if (c == 0xDF) { o[n++] = 's'; o[n++] = 's'; }
        else if (c >= 0x370) { memcpy(o + n, p, (size_t)len); n += (size_t)len; }   /* autres écritures : gardées */
        p += len;
    }
    o[n] = 0;
    static const char *suf[] = { "fhd", "uhd", "hd", "4k", "sd" };
    for (int k = 0; k < 5; k++) {
        size_t sl = strlen(suf[k]);
        if (n > sl + 1 && !strcmp(o + n - sl, suf[k])) { o[n - sl] = 0; break; }
    }
}

static GuideCh *xml_ch(Guide *g, const char *id)
{
    for (int k = g->n - 1; k >= 0; k--)
        if (!strcmp(g->ch[k].id, id)) return &g->ch[k];
    if (g->n == g->cap) {
        int nc = g->cap ? g->cap * 2 : 64;
        GuideCh *nb = realloc(g->ch, (size_t)nc * sizeof *nb);
        if (!nb) return NULL;
        g->ch = nb;
        g->cap = nc;
    }
    GuideCh *c = &g->ch[g->n++];
    memset(c, 0, sizeof *c);
    c->id = strdup(id);
    c->num = strdup("");
    return c;
}

static int cmp_prog(const void *a, const void *b)
{
    long long x = ((const Prog *)a)->start, y = ((const Prog *)b)->start;
    return x < y ? -1 : x > y;
}

int xmltv_parse(char *x, long long now, Guide *out)
{
    memset(out, 0, sizeof *out);
    out->xml = 1;
    long long lo = now - 6 * 3600, hi = now + 4 * 86400;
    int last = -1;
    char *p = x;
    char a1[64], a2[64], id[256];
    while ((p = strchr(p, '<'))) {
        int is_ch = !strncmp(p, "<channel", 8) && (p[8] == ' ' || p[8] == '\t' || p[8] == '\n' || p[8] == '\r');
        int is_pr = !is_ch && !strncmp(p, "<programme", 10) && (p[10] == ' ' || p[10] == '\t' || p[10] == '\n' || p[10] == '\r');
        if (!is_ch && !is_pr) { p++; continue; }
        char *gt = strchr(p, '>');
        if (!gt) break;
        char *e = gt[-1] == '/' ? gt : strstr(gt, is_ch ? "</channel>" : "</programme>");
        if (!e) break;
        xml_attr(p, gt, is_ch ? "id" : "channel", id, sizeof id);
        if (is_ch && id[0]) {
            GuideCh *g = xml_ch(out, id);
            const char *s = gt, *ts, *tse, *xs, *xe;
            int k = 0;
            while (g && k < 4 && xml_child(&s, e, "display-name", &ts, &tse, &xs, &xe)) {
                char b[256];
                xml_decode(xs, xe, b, sizeof b);
                if (!g->name) g->name = strdup(b);
                norm_key(b, g->key[k], sizeof g->key[k]);
                if (g->key[k][0]) k++;
            }
            if (g) last = (int)(g - out->ch);
        } else if (is_pr && id[0]) {
            xml_attr(p, gt, "start", a1, sizeof a1);
            xml_attr(p, gt, "stop", a2, sizeof a2);
            long long st = xmltv_time(a1), en = xmltv_time(a2);
            if (st && en > st && en > lo && st < hi) {
                GuideCh *g = (last >= 0 && !strcmp(out->ch[last].id, id)) ? &out->ch[last] : xml_ch(out, id);
                last = g ? (int)(g - out->ch) : -1;
                if (g && g->n == g->cap) {
                    int nc = g->cap ? g->cap * 2 : 32;
                    Prog *np = realloc(g->p, (size_t)nc * sizeof *np);
                    if (np) { g->p = np; g->cap = nc; } else g = NULL;
                }
                if (g) {
                    Prog *q = &g->p[g->n++];
                    q->start = st;
                    q->end = en;
                    q->title = xml_child_text(gt, e, "title", 512);
                    if (!q->title) q->title = strdup("");
                    q->synopsis = xml_child_text(gt, e, "desc", 2048);
                    /* épisode : sous-titre et numéro (« onscreen », sinon xmltv_ns « s.e.p » compté depuis 0) */
                    char *sub = xml_child_text(gt, e, "sub-title", 512);
                    char epn[64] = "";
                    const char *s = gt, *ts, *tse, *xs, *xe;
                    while (xml_child(&s, e, "episode-num", &ts, &tse, &xs, &xe)) {
                        char sys[32], v[64];
                        xml_attr(ts, tse, "system", sys, sizeof sys);
                        xml_decode(xs, xe, v, sizeof v);
                        if (!strcmp(sys, "onscreen")) { snprintf(epn, sizeof epn, "%s", v); break; }
                        if (!strcmp(sys, "xmltv_ns") && !epn[0]) {
                            int se = -1, ep = -1;
                            char *d1 = strchr(v, '.');
                            if (v[0] != '.' && v[0]) se = atoi(v);
                            if (d1 && d1[1] && d1[1] != '.') ep = atoi(d1 + 1);
                            if (se >= 0 && ep >= 0) snprintf(epn, sizeof epn, "S%02dE%02d", se + 1, ep + 1);
                            else if (ep >= 0) snprintf(epn, sizeof epn, "E%02d", ep + 1);
                        }
                    }
                    if (sub && epn[0]) {
                        size_t n = strlen(sub) + strlen(epn) + 4;
                        q->episode = malloc(n);
                        if (q->episode) snprintf(q->episode, n, "%s (%s)", sub, epn);
                        free(sub);
                    } else q->episode = sub ? sub : (epn[0] ? strdup(epn) : NULL);
                }
            }
        }
        p = e + 1;
    }
    /* tri par heure, chevauchements retirés, chaînes sans programme supprimées */
    int w = 0;
    for (int i = 0; i < out->n; i++) {
        GuideCh *g = &out->ch[i];
        if (g->n > 1) qsort(g->p, (size_t)g->n, sizeof(Prog), cmp_prog);
        int k = 0;
        for (int j = 0; j < g->n; j++) {
            if (k && g->p[j].start < g->p[k - 1].end) {
                free(g->p[j].title); free(g->p[j].episode); free(g->p[j].synopsis);
                continue;
            }
            g->p[k++] = g->p[j];
        }
        g->n = k;
        if (!k) { free(g->p); free(g->id); free(g->num); free(g->name); continue; }
        if (g->p[k - 1].end > out->max_end) out->max_end = g->p[k - 1].end;
        if (!g->name) g->name = strdup(g->id);
        out->ch[w++] = *g;
    }
    out->n = w;
    return w;
}

/* ------------------------------------------------------------------ */
/* Chaînes de la playlist reliées au guide                              */
/* ------------------------------------------------------------------ */
int guide_link(ChannelList *l, const Guide *g)
{
    int linked = 0;
    for (int i = 0; i < l->n; i++) {
        Channel *c = &l->v[i];
        c->gi = -1;
        if (!g || !g->n) continue;
        if (!g->xml) {                          /* SiliconDust : channel-number du m3u = GuideNumber */
            char key[16];
            if (c->num && c->num[0]) snprintf(key, sizeof key, "%s", c->num);
            else {
                int k = 0;
                const char *nm = c->orig ? c->orig : c->name;      /* nom de la playlist, même renommée */
                while (k < 15 && nm[k] >= '0' && nm[k] <= '9') { key[k] = nm[k]; k++; }
                key[k] = 0;
            }
            if (key[0])
                for (int k = 0; k < g->n; k++)
                    if (g->ch[k].num && !strcmp(g->ch[k].num, key)) { c->gi = k; break; }
        } else {                                /* XMLTV : tvg-id, sinon nom de la chaîne */
            if (c->tvg_id && c->tvg_id[0])
                for (int k = 0; k < g->n; k++)
                    if (g->ch[k].id && !strcasecmp(g->ch[k].id, c->tvg_id)) { c->gi = k; break; }
            if (c->gi < 0) {
                char nk[2][48];
                int nn = 0;
                const char *o = c->orig ? c->orig : c->name;
                size_t nl = c->num ? strlen(c->num) : 0;           /* « 1 TF1 » (lineup HDHomeRun) → « TF1 » */
                if (nl && !strncmp(o, c->num, nl) && o[nl] == ' ') o += nl + 1;
                if (c->tvg_name && c->tvg_name[0]) norm_key(c->tvg_name, nk[nn++], 48);
                norm_key(o, nk[nn++], 48);
                for (int k = 0; k < g->n && c->gi < 0; k++)
                    for (int j = 0; j < 4 && g->ch[k].key[j][0] && c->gi < 0; j++)
                        for (int m = 0; m < nn; m++)
                            if (nk[m][0] && !strcmp(nk[m], g->ch[k].key[j])) { c->gi = k; break; }
                /* nom tronqué par le tuner (« TF1 Séries Fil ») : début d'un nom du guide (6 caractères au moins) */
                for (int k = 0; k < g->n && c->gi < 0; k++)
                    for (int j = 0; j < 4 && g->ch[k].key[j][0] && c->gi < 0; j++)
                        for (int m = 0; m < nn; m++) {
                            size_t len = strlen(nk[m]);
                            if (len >= 6 && !strncmp(nk[m], g->ch[k].key[j], len)) { c->gi = k; break; }
                        }
            }
        }
        if (c->gi >= 0) linked++;
    }
    return linked;
}
