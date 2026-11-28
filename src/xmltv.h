/*
 * xmltv.h — Guide TV au format XMLTV (inclus dans guide_data.h)
 *
 * Source au choix de l'utilisateur (⚙ Paramètres › Source, une par playlist) ou annoncée par la
 * playlist (#EXTM3U url-tvg="…") : adresse http(s) ou fichier local, .xml brut, .xml.gz ou .zip.
 * Décompression « deflate » intégrée (pas de zlib), analyse des balises <channel> et <programme>,
 * programmes gardés de 6 h avant à 4 jours après maintenant.
 */

/* ------------------------------------------------------------------ */
/* Inflate (RFC 1951), décodeur canonique minimal                       */
/* ------------------------------------------------------------------ */
typedef struct {
    const unsigned char *in; size_t inlen, inpos;
    unsigned long long bitbuf; int bitcnt, err;
    unsigned char *out; size_t outlen, outpos;
} Inf;
typedef struct { short count[16]; short symbol[288]; } Huff;

static int InfBits(Inf *s, int need)
{
    while (s->bitcnt < need) {
        if (s->inpos >= s->inlen) { s->err = 1; return 0; }
        s->bitbuf |= (unsigned long long)s->in[s->inpos++] << s->bitcnt;
        s->bitcnt += 8;
    }
    int v = (int)(s->bitbuf & ((1ull << need) - 1));
    s->bitbuf >>= need; s->bitcnt -= need;
    return v;
}

static int InfDecode(Inf *s, const Huff *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= InfBits(s, 1);
        if (s->err) return -1;
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count; first += count;
        first <<= 1; code <<= 1;
    }
    s->err = 1;
    return -1;
}

/* Construit une table de Huffman à partir des longueurs ; < 0 si sur-souscrite. */
static int InfBuild(Huff *h, const short *length, int n)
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

static int InfCodes(Inf *s, const Huff *lc, const Huff *dc)
{
    static const short lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const short lext[29]  = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const short dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,
                                     4097,6145,8193,12289,16385,24577 };
    static const short dext[30]  = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    for (;;) {
        int sym = InfDecode(s, lc);
        if (sym < 0) return -1;
        if (sym < 256) {
            if (s->outpos >= s->outlen) return -2;
            s->out[s->outpos++] = (unsigned char)sym;
        } else if (sym == 256) return 0;
        else {
            sym -= 257;
            if (sym >= 29) return -1;
            int len = lbase[sym] + InfBits(s, lext[sym]);
            int ds = InfDecode(s, dc);
            if (ds < 0 || ds >= 30) return -1;
            size_t dist = (size_t)(dbase[ds] + InfBits(s, dext[ds]));
            if (s->err || dist > s->outpos) return -1;
            if (s->outpos + (size_t)len > s->outlen) return -2;
            unsigned char *o = s->out + s->outpos;
            for (int i = 0; i < len; i++) o[i] = o[(ptrdiff_t)i - (ptrdiff_t)dist];
            s->outpos += (size_t)len;
        }
    }
}

/* Décompresse un flux deflate brut ; renvoie le nombre d'octets produits, ou -1. */
static long long Inflate(const unsigned char *in, size_t inlen, unsigned char *out, size_t outlen)
{
    Huff lc, dc;
    Inf s; memset(&s, 0, sizeof s);
    s.in = in; s.inlen = inlen; s.out = out; s.outlen = outlen;
    int last;
    do {
        last = InfBits(&s, 1);
        int type = InfBits(&s, 2);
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
            InfBuild(&lc, l, 288);
            for (i = 0; i < 30; i++) l[i] = 5;
            InfBuild(&dc, l, 30);
            if (InfCodes(&s, &lc, &dc)) return -1;
        } else if (type == 2) {                            /* codes dynamiques */
            static const short ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
            short l[320];
            int nlen = InfBits(&s, 5) + 257, ndist = InfBits(&s, 5) + 1, ncode = InfBits(&s, 4) + 4;
            if (s.err || nlen > 286 || ndist > 30) return -1;
            int i = 0;
            for (; i < ncode; i++) l[ord[i]] = (short)InfBits(&s, 3);
            for (; i < 19; i++) l[ord[i]] = 0;
            if (s.err || InfBuild(&lc, l, 19) != 0) return -1;
            for (i = 0; i < nlen + ndist; ) {
                int sym = InfDecode(&s, &lc);
                if (sym < 0) return -1;
                if (sym < 16) { l[i++] = (short)sym; continue; }
                int rep, val = 0;
                if (sym == 16) { if (!i) return -1; val = l[i - 1]; rep = 3 + InfBits(&s, 2); }
                else if (sym == 17) rep = 3 + InfBits(&s, 3);
                else rep = 11 + InfBits(&s, 7);
                if (s.err || i + rep > nlen + ndist) return -1;
                while (rep--) l[i++] = (short)val;
            }
            if (!l[256]) return -1;
            int e1 = InfBuild(&lc, l, nlen), e2 = InfBuild(&dc, l + nlen, ndist);
            if (e1 < 0 || (e1 > 0 && nlen - lc.count[0] != 1)) return -1;
            if (e2 < 0 || (e2 > 0 && ndist - dc.count[0] != 1)) return -1;
            if (InfCodes(&s, &lc, &dc)) return -1;
        } else return -1;
    } while (!last);
    return (long long)s.outpos;
}

#define XML_MAXBYTES ((size_t)512 << 20)      /* guide décompressé : 512 Mo au plus */

static unsigned Le16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned Le32(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24; }

/* Décompresse un paquet deflate dans un tampon alloué terminé par 0 ; NULL si échec. */
static char *InflateAlloc(const unsigned char *in, size_t inlen, size_t usize, size_t *outlen, wchar_t *err)
{
    if (!usize || usize > XML_MAXBYTES) { swprintf(err, 256, TR(L"guide XMLTV trop gros ou illisible")); return NULL; }
    char *o = (char *)malloc(usize + 1);
    if (!o) { swprintf(err, 256, TR(L"mémoire insuffisante pour le guide XMLTV")); return NULL; }
    long long n = Inflate(in, inlen, (unsigned char *)o, usize);
    if (n < 0) { free(o); swprintf(err, 256, TR(L"guide XMLTV : archive endommagée")); return NULL; }
    o[n] = 0; *outlen = (size_t)n;
    return o;
}

/* Contenu XML d'un tampon téléchargé : brut, .gz ou .zip (premier fichier .xml de l'archive).  Renvoie
   buf lui-même s'il n'est pas compressé, sinon un nouveau tampon ; NULL si échec. */
static char *XmlUnpack(char *buf, size_t len, size_t *outlen, wchar_t *err)
{
    const unsigned char *b = (const unsigned char *)buf;
    if (len > 18 && b[0] == 0x1f && b[1] == 0x8b && b[2] == 8) {               /* gzip */
        int fl = b[3]; size_t p = 10;
        if (fl & 4) { if (p + 2 > len) return NULL; p += 2 + Le16(b + p); }
        if (fl & 8) { while (p < len && b[p]) p++; p++; }
        if (fl & 16) { while (p < len && b[p]) p++; p++; }
        if (fl & 2) p += 2;
        if (p + 8 > len) { swprintf(err, 256, TR(L"guide XMLTV : archive endommagée")); return NULL; }
        size_t isz = Le32(b + len - 4);
        if (isz < len) isz = len * 12 < XML_MAXBYTES ? len * 12 : XML_MAXBYTES;   /* > 4 Go : taille modulo 2^32 */
        return InflateAlloc(b + p, len - p - 8, isz, outlen, err);
    }
    if (len > 22 && b[0] == 'P' && b[1] == 'K' && b[2] == 3 && b[3] == 4) {    /* zip */
        size_t e = len - 22, stop = len > 65557 ? len - 65557 : 0;
        while (e > stop && Le32(b + e) != 0x06054b50) e--;
        if (Le32(b + e) != 0x06054b50) { swprintf(err, 256, TR(L"guide XMLTV : archive endommagée")); return NULL; }
        unsigned nent = Le16(b + e + 10);
        size_t cd = Le32(b + e + 16), pick = (size_t)-1;
        for (unsigned i = 0, p = 0; i < nent && cd + 46 <= len; i++) {
            const unsigned char *c = b + cd;
            if (Le32(c) != 0x02014b50) break;
            unsigned nl = Le16(c + 28), xl = Le16(c + 30), cl = Le16(c + 32);
            if (nl >= 4 && cd + 46 + nl <= len && !_strnicmp((const char *)c + 46 + nl - 4, ".xml", 4)) { pick = cd; break; }
            if (pick == (size_t)-1 && !p) { pick = cd; p = 1; }                 /* à défaut, le premier */
            cd += 46 + nl + xl + cl;
        }
        if (pick == (size_t)-1) { swprintf(err, 256, TR(L"guide XMLTV : archive vide")); return NULL; }
        const unsigned char *c = b + pick;
        unsigned meth = Le16(c + 10);
        size_t csz = Le32(c + 20), usz = Le32(c + 24), loc = Le32(c + 42);
        if (loc + 30 > len || Le32(b + loc) != 0x04034b50) { swprintf(err, 256, TR(L"guide XMLTV : archive endommagée")); return NULL; }
        size_t data = loc + 30 + Le16(b + loc + 26) + Le16(b + loc + 28);
        if (data + csz > len) { swprintf(err, 256, TR(L"guide XMLTV : archive endommagée")); return NULL; }
        if (meth == 0) {
            char *o = (char *)malloc(csz + 1);
            if (!o) return NULL;
            memcpy(o, b + data, csz); o[csz] = 0; *outlen = csz;
            return o;
        }
        if (meth != 8) { swprintf(err, 256, TR(L"guide XMLTV : compression non prise en charge")); return NULL; }
        return InflateAlloc(b + data, csz, usz, outlen, err);
    }
    *outlen = len;
    return buf;
}

/* ------------------------------------------------------------------ */
/* Analyse XMLTV                                                        */
/* ------------------------------------------------------------------ */

/* Jours depuis le 1er janvier 1970 (calendrier grégorien). */
static long long DaysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    long long yoe = y - era * 400;
    long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* Heure XMLTV « AAAAMMJJhhmmss +hhmm » en secondes depuis 1970 (UTC) ; 0 si illisible. */
static long long XmltvTime(const char *s)
{
    int v[6] = { 0 }, w[6] = { 4, 2, 2, 2, 2, 2 };
    for (int k = 0; k < 6; k++) {
        if (k >= 4 && (*s < '0' || *s > '9')) break;                    /* secondes / minutes facultatives */
        for (int i = 0; i < w[k]; i++, s++) { if (*s < '0' || *s > '9') return 0; v[k] = v[k] * 10 + (*s - '0'); }
    }
    long long t = DaysFromCivil(v[0], v[1], v[2]) * 86400 + v[3] * 3600 + v[4] * 60 + v[5];
    while (*s == ' ') s++;
    if ((*s == '+' || *s == '-') && s[1] >= '0' && s[4] >= '0') {
        int off = ((s[1] - '0') * 10 + (s[2] - '0')) * 3600 + ((s[3] - '0') * 10 + (s[4] - '0')) * 60;
        t -= *s == '+' ? off : -off;
    }
    return t;
}

/* Copie un texte XML en décodant les entités et les sections CDATA ; o reçoit au plus cap-1 octets. */
static void XmlDecode(const char *p, const char *e, char *o, size_t cap)
{
    char *q = o, *qe = o + cap - 5;
    while (p < e && q < qe) {
        if (*p == '<' && !strncmp(p, "<![CDATA[", 9)) {
            const char *c = strstr(p + 9, "]]>");
            if (!c || c > e) c = e;
            for (p += 9; p < c && q < qe; ) *q++ = *p++;
            p = c + 3; continue;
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
            if (c && c < 0x110000) JPutUtf8(&q, c);
        } else { *q++ = *p++; continue; }
        p = sc + 1;
    }
    *q = 0;
}

/* Valeur d'un attribut dans la balise ouvrante [t, te). */
static int XmlAttr(const char *t, const char *te, const char *name, char *o, size_t cap)
{
    size_t nl = strlen(name);
    o[0] = 0;
    for (const char *p = t + 1; p + nl + 2 < te; p++) {
        if ((p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n' || p[-1] == '\r') && !strncmp(p, name, nl) && p[nl] == '=' &&
            (p[nl + 1] == '"' || p[nl + 1] == '\'')) {
            char qc = p[nl + 1];
            const char *v = p + nl + 2, *ve = v;
            while (ve < te && *ve != qc) ve++;
            XmlDecode(v, ve, o, cap);
            return 1;
        }
    }
    return 0;
}

/* Élément enfant suivant <tag …>texte</tag> à partir de *pp dans [*pp, e) : bornes de la balise
   ouvrante et du texte.  *pp avance après l'élément. */
static int XmlChild(const char **pp, const char *e, const char *tag, const char **ts, const char **tse,
                    const char **xs, const char **xe)
{
    size_t tl = strlen(tag);
    const char *p = *pp;
    while ((p = strstr(p, "<")) && p < e) {
        p++;
        if (strncmp(p, tag, tl) || !(p[tl] == '>' || p[tl] == ' ' || p[tl] == '/' || p[tl] == '\t' || p[tl] == '\n' || p[tl] == '\r'))
            continue;
        const char *gt = strchr(p, '>');
        if (!gt || gt >= e) return 0;
        *ts = p + tl; *tse = gt;
        if (gt[-1] == '/') { *xs = *xe = gt; *pp = gt + 1; return 1; }
        char close[40]; snprintf(close, sizeof close, "</%s>", tag);
        const char *c = strstr(gt + 1, close);
        if (!c || c > e) return 0;
        *xs = gt + 1; *xe = c; *pp = c + strlen(close);
        return 1;
    }
    return 0;
}

/* Texte d'un enfant (premier trouvé), copie allouée UTF-16 limitée à cap octets UTF-8. */
static wchar_t *XmlChildText(const char *s, const char *e, const char *tag, size_t cap)
{
    const char *ts, *tse, *xs, *xe;
    if (!XmlChild(&s, e, tag, &ts, &tse, &xs, &xe)) return NULL;
    char *b = (char *)malloc(cap);
    if (!b) return NULL;
    XmlDecode(xs, xe, b, cap);
    wchar_t *w = WDup8(b);
    free(b);
    return w;
}

/* Clé de comparaison d'un nom de chaîne : minuscules, sans accents ni ponctuation, « + » → « plus »,
   suffixe HD / FHD / UHD / 4K / SD retiré (« TF1 HD » = « tf1 », « Canal+ » = « canalplus »). */
static void NormKey(const wchar_t *s, wchar_t *o, int cap)
{
    wchar_t t[160];
    if (!FoldStringW(MAP_COMPOSITE, s, -1, t, 160)) { wcsncpy(t, s, 159); t[159] = 0; }
    int n = 0;
    for (const wchar_t *p = t; *p && n < cap - 5; p++) {
        if (*p >= 0x300 && *p <= 0x36F) continue;                    /* accents séparés par MAP_COMPOSITE */
        if (*p == L'+') { wcscpy(o + n, L"plus"); n += 4; continue; }
        if (iswalnum(*p)) o[n++] = towlower(*p);
    }
    o[n] = 0;
    static const wchar_t *suf[] = { L"fhd", L"uhd", L"hd", L"4k", L"sd" };
    for (int k = 0; k < 5; k++) {
        int sl = (int)wcslen(suf[k]);
        if (n > sl + 1 && !wcscmp(o + n - sl, suf[k])) { o[n - sl] = 0; break; }
    }
}

/* Chaîne du guide d'identifiant id (ajoutée si absente). */
static GuideCh *XmlCh(GuideResult *r, const char *id)
{
    for (int k = r->n - 1; k >= 0; k--) if (!strcmp(r->ch[k].id, id)) return &r->ch[k];
    if (r->n == r->cap) {
        int nc = r->cap ? r->cap * 2 : 64;
        GuideCh *nb = (GuideCh *)realloc(r->ch, (size_t)nc * sizeof(GuideCh));
        if (!nb) return NULL;
        r->ch = nb; r->cap = nc;
    }
    GuideCh *g = &r->ch[r->n++];
    memset(g, 0, sizeof *g);
    strncpy(g->id, id, sizeof g->id - 1);
    return g;
}

static int CmpProg(const void *a, const void *b)
{
    long long x = ((const Prog *)a)->st, y = ((const Prog *)b)->st;
    return x < y ? -1 : x > y;
}

/* Analyse un document XMLTV : chaînes (identifiant, noms) et programmes de la fenêtre utile. */
static void ParseXmltv(char *x, GuideResult *r)
{
    long long now = NowEpoch(), lo = now - 6 * 3600, hi = now + 4 * 86400;
    int last = -1;                                   /* chaîne du programme précédent (souvent la même) */
    char *p = x;
    char a1[64], a2[64], id[64];
    while ((p = strchr(p, '<'))) {
        int isCh = !strncmp(p, "<channel", 8) && (p[8] == ' ' || p[8] == '\t' || p[8] == '\n' || p[8] == '\r');
        int isPr = !isCh && !strncmp(p, "<programme", 10) && (p[10] == ' ' || p[10] == '\t' || p[10] == '\n' || p[10] == '\r');
        if (!isCh && !isPr) { p++; continue; }
        char *gt = strchr(p, '>');
        if (!gt) break;
        char *e = gt[-1] == '/' ? gt : strstr(gt, isCh ? "</channel>" : "</programme>");
        if (!e) break;
        XmlAttr(p, gt, isCh ? "id" : "channel", id, sizeof id);
        if (isCh && id[0]) {
            GuideCh *g = XmlCh(r, id);
            const char *s = gt, *ts, *tse, *xs, *xe;
            int k = 0;
            while (g && k < 4 && XmlChild(&s, e, "display-name", &ts, &tse, &xs, &xe)) {
                char b[256]; XmlDecode(xs, xe, b, sizeof b);
                wchar_t w[128]; Utf8ToW(b, w, 128);
                if (!k) { wcsncpy(g->name, w, 63); g->name[63] = 0; }
                NormKey(w, g->key[k], 48);
                if (g->key[k][0]) k++;
            }
        } else if (isPr && id[0]) {
            XmlAttr(p, gt, "start", a1, sizeof a1);
            XmlAttr(p, gt, "stop", a2, sizeof a2);
            long long st = XmltvTime(a1), en = XmltvTime(a2);
            if (st && en > st && en > lo && st < hi) {
                GuideCh *g = (last >= 0 && !strcmp(r->ch[last].id, id)) ? &r->ch[last] : XmlCh(r, id);
                last = g ? (int)(g - r->ch) : -1;
                if (g && g->n == g->cap) {
                    int nc = g->cap ? g->cap * 2 : 32;
                    Prog *np = (Prog *)realloc(g->p, (size_t)nc * sizeof(Prog));
                    if (np) { g->p = np; g->cap = nc; } else g = NULL;
                }
                if (g) {
                    Prog *q = &g->p[g->n++];
                    q->st = st; q->en = en;
                    q->title = XmlChildText(gt, e, "title", 512);
                    q->syn = XmlChildText(gt, e, "desc", 2048);
                    /* épisode : sous-titre et numéro (« onscreen », sinon xmltv_ns « s.e.p » compté depuis 0) */
                    wchar_t *sub = XmlChildText(gt, e, "sub-title", 512);
                    char epn[64] = "";
                    const char *s = gt, *ts, *tse, *xs, *xe;
                    while (XmlChild(&s, e, "episode-num", &ts, &tse, &xs, &xe)) {
                        char sys[32], v[64]; XmlAttr(ts, tse, "system", sys, sizeof sys);
                        XmlDecode(xs, xe, v, sizeof v);
                        if (!strcmp(sys, "onscreen")) { strcpy(epn, v); break; }
                        if (!strcmp(sys, "xmltv_ns") && !epn[0]) {
                            int se = -1, ep = -1; char *d1 = strchr(v, '.');
                            if (v[0] != '.' && v[0]) se = atoi(v);
                            if (d1 && d1[1] && d1[1] != '.') ep = atoi(d1 + 1);
                            if (se >= 0 && ep >= 0) snprintf(epn, sizeof epn, "S%02dE%02d", se + 1, ep + 1);
                            else if (ep >= 0) snprintf(epn, sizeof epn, "E%02d", ep + 1);
                        }
                    }
                    if (sub && epn[0]) {
                        wchar_t we[64]; Utf8ToW(epn, we, 64);
                        size_t n = wcslen(sub) + wcslen(we) + 4;
                        q->ep = (wchar_t *)malloc(n * sizeof(wchar_t));
                        if (q->ep) swprintf(q->ep, n, L"%ls (%ls)", sub, we);
                        free(sub);
                    } else q->ep = sub ? sub : WDup8(epn);
                }
            }
        }
        p = e + 1;
    }
    /* Tri par heure, chevauchements retirés, chaînes vides supprimées. */
    int w = 0;
    for (int i = 0; i < r->n; i++) {
        GuideCh *g = &r->ch[i];
        if (g->n > 1) qsort(g->p, (size_t)g->n, sizeof(Prog), CmpProg);
        int k = 0;
        for (int j = 0; j < g->n; j++) {
            if (k && g->p[j].st < g->p[k - 1].en) {
                free(g->p[j].title); free(g->p[j].ep); free(g->p[j].syn);
                continue;
            }
            g->p[k++] = g->p[j];
        }
        g->n = k;
        if (!k) { free(g->p); continue; }
        if (g->p[k - 1].en > r->maxEnd) r->maxEnd = g->p[k - 1].en;
        if (!g->name[0]) Utf8ToW(g->id, g->name, 64);
        r->ch[w++] = *g;
    }
    r->n = w;
}

/* Thread : télécharge (ou lit) le guide XMLTV, le décompresse et l'analyse ; résultat par WM_APP_GUIDE. */
static DWORD WINAPI XmlGuideThread(LPVOID pv)
{
    GuideArg *a = (GuideArg *)pv;
    GuideResult *r = (GuideResult *)calloc(1, sizeof *r);
    if (!r) { free(a); return 0; }
    r->xml = 1;
    size_t len = 0, xl = 0;
    char *buf = wcsstr(a->xml, L"://") ? ReadHttpEx(a->xml, &len, r->err, (size_t)256 << 20)
                                       : ReadLocalEx(a->xml, &len, r->err, (size_t)256 << 20);
    if (buf) {
        char *x = XmlUnpack(buf, len, &xl, r->err);
        if (x) {
            if (strstr(x, "<tv")) ParseXmltv(x, r);
            else swprintf(r->err, 256, TR(L"ce fichier n'est pas un guide XMLTV"));
            if (x != buf) free(x);
        }
        free(buf);
    }
    if (!r->n && !r->err[0]) swprintf(r->err, 256, TR(L"le guide XMLTV ne contient aucun programme pour les prochains jours"));
    PostMessageW(g_main, WM_APP_GUIDE, (WPARAM)a->gen, (LPARAM)r);
    free(a);
    return 0;
}
