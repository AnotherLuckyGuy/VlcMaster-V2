/*
 * guide_data.h — Guide TV : données (inclus dans vlcmaster.c)
 *
 * Sources :
 *  - un guide XMLTV choisi pour la playlist active (⚙ Paramètres › Source) ou annoncé par la
 *    playlist (url-tvg) : voir xmltv.h ;
 *  - sinon le service guide de SiliconDust (api.hdhomerun.com), interrogé avec le DeviceAuth publié
 *    par le tuner (http://<tuner>/discover.json).  Chaque requête renvoie ~10 h de programmes ; on
 *    enchaîne jusqu'à 24 h.
 * GuideMap relie chaque chaîne de la playlist à une chaîne du guide (Channel.gi) : par numéro avec
 * SiliconDust, par tvg-id puis par nom avec XMLTV.
 */

/* ------------------------------------------------------------------ */
/* Mini-lecteur JSON (arbre en mémoire)                                */
/* ------------------------------------------------------------------ */
enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct JV { int t; double n; char *s; int cnt, cap; struct JV *v; char **k; } JV;

/* Libère un arbre JSON. */
static void JFree(JV *j)
{
    if (!j) return;
    free(j->s);
    for (int i = 0; i < j->cnt; i++) { JFree(&j->v[i]); if (j->k) free(j->k[i]); }
    free(j->v); free(j->k);
    memset(j, 0, sizeof *j);
}

static const char *JWs(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return p; }

/* Écrit un point de code Unicode en UTF-8. */
static void JPutUtf8(char **o, unsigned c)
{
    char *q = *o;
    if (c < 0x80) *q++ = (char)c;
    else if (c < 0x800) { *q++ = (char)(0xC0 | (c >> 6)); *q++ = (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { *q++ = (char)(0xE0 | (c >> 12)); *q++ = (char)(0x80 | ((c >> 6) & 63)); *q++ = (char)(0x80 | (c & 63)); }
    else { *q++ = (char)(0xF0 | (c >> 18)); *q++ = (char)(0x80 | ((c >> 12) & 63)); *q++ = (char)(0x80 | ((c >> 6) & 63)); *q++ = (char)(0x80 | (c & 63)); }
    *o = q;
}

/* Lit 4 chiffres hexadécimaux (séquence \uXXXX). */
static unsigned JHex4(const char *p)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i]; v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return 0xFFFFFFFFu;
    }
    return v;
}

/* Lit une chaîne JSON (avec échappements) ; renvoie la position après le guillemet fermant. */
static const char *JStr(const char *p, char **out)
{
    p++;
    const char *e = p;
    while (*e && *e != '"') { if (*e == '\\' && e[1]) e++; e++; }
    if (*e != '"') return NULL;
    char *o = (char *)malloc((size_t)(e - p) * 2 + 1), *q = o;
    if (!o) return NULL;
    while (p < e) {
        if (*p != '\\') { *q++ = *p++; continue; }
        p++;
        switch (*p) {
        case 'n': *q++ = '\n'; break;
        case 't': *q++ = '\t'; break;
        case 'r': case 'b': case 'f': break;
        case 'u': {
            unsigned c = JHex4(p + 1);
            if (c == 0xFFFFFFFFu) break;
            p += 4;
            if (c >= 0xD800 && c < 0xDC00 && p[1] == '\\' && p[2] == 'u') {
                unsigned d = JHex4(p + 3);
                if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); p += 6; }
            }
            JPutUtf8(&q, c);
            break; }
        default: *q++ = *p;
        }
        p++;
    }
    *q = 0; *out = o;
    return e + 1;
}

/* Lit une valeur JSON (objet, tableau, chaîne, nombre, booléen, null) ; renvoie NULL si invalide. */
static const char *JVal(const char *p, JV *j, int depth)
{
    memset(j, 0, sizeof *j);
    p = JWs(p);
    if (depth > 64) return NULL;
    if (*p == '{' || *p == '[') {
        int obj = (*p == '{');
        char close = obj ? '}' : ']';
        j->t = obj ? J_OBJ : J_ARR;
        p = JWs(p + 1);
        if (*p == close) return p + 1;
        for (;;) {
            char *key = NULL;
            if (obj) {
                if (*p != '"') return NULL;
                p = JStr(p, &key); if (!p) return NULL;
                p = JWs(p);
                if (*p != ':') { free(key); return NULL; }
                p++;
            }
            if (j->cnt == j->cap) {
                int nc = j->cap ? j->cap * 2 : 8;
                JV *nv = (JV *)realloc(j->v, (size_t)nc * sizeof(JV));
                if (!nv) { free(key); return NULL; }
                j->v = nv;
                if (obj) {
                    char **nk = (char **)realloc(j->k, (size_t)nc * sizeof(char *));
                    if (!nk) { free(key); return NULL; }
                    j->k = nk;
                }
                j->cap = nc;
            }
            p = JVal(p, &j->v[j->cnt], depth + 1);
            if (obj) j->k[j->cnt] = key;
            j->cnt++;
            if (!p) return NULL;
            p = JWs(p);
            if (*p == ',') { p = JWs(p + 1); continue; }
            if (*p == close) return p + 1;
            return NULL;
        }
    }
    if (*p == '"') { j->t = J_STR; return JStr(p, &j->s); }
    if (!strncmp(p, "true", 4))  { j->t = J_BOOL; j->n = 1; return p + 4; }
    if (!strncmp(p, "false", 5)) { j->t = J_BOOL; return p + 5; }
    if (!strncmp(p, "null", 4))  { j->t = J_NULL; return p + 4; }
    char *e; j->n = strtod(p, &e);
    if (e == p) return NULL;
    j->t = J_NUM;
    return e;
}

/* Membre k d'un objet JSON, ou NULL. */
static const JV *JGet(const JV *o, const char *k)
{
    if (!o || o->t != J_OBJ) return NULL;
    for (int i = 0; i < o->cnt; i++) if (o->k[i] && !strcmp(o->k[i], k)) return &o->v[i];
    return NULL;
}
static const char *JGetS(const JV *o, const char *k) { const JV *v = JGet(o, k); return v && v->t == J_STR ? v->s : NULL; }
static double JGetN(const JV *o, const char *k) { const JV *v = JGet(o, k); return v && v->t == J_NUM ? v->n : 0; }

/* ------------------------------------------------------------------ */
/* Programmes                                                          */
/* ------------------------------------------------------------------ */
typedef struct { long long st, en; wchar_t *title, *ep, *syn; } Prog;
typedef struct {
    wchar_t num[16]; wchar_t name[64];
    char id[64]; wchar_t key[4][48];          /* XMLTV : identifiant et noms normalisés (NormKey) */
    Prog *p; int n, cap;
} GuideCh;
typedef struct { GuideCh *ch; int n, cap; long long maxEnd; wchar_t err[256]; int xml; } GuideResult;
typedef struct { wchar_t base[256]; wchar_t xml[1024]; LONG gen; } GuideArg;

static GuideCh  *g_gd;
static int       g_ngd;
static long long g_gdEnd;
static wchar_t   g_gdInfo[200] = L"";   /* rempli au démarrage (traduit) */
static LONG      g_gdGen;
static HWND      g_gw, g_grid;           /* fenêtre Guide TV (guide_ui.h) */
static int       g_gdXml;                /* guide affiché : 0 = SiliconDust, 1 = XMLTV */
static wchar_t   g_gdKey[1100];          /* source demandée (« X:adresse » ou « H:tuner ») */
static ULONGLONG g_gdAt;                 /* dernier chargement réussi (GetTickCount64) */
static wchar_t   g_plTvg[1024];          /* guide annoncé par la playlist (#EXTM3U url-tvg) */

/* Heure actuelle en secondes depuis 1970 (UTC). */
static long long NowEpoch(void)
{
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    return (long long)(u.QuadPart / 10000000ULL) - 11644473600LL;
}

/* Convertit une heure epoch en heure locale. */
static void EpochToLocal(long long t, SYSTEMTIME *st)
{
    ULARGE_INTEGER u; u.QuadPart = (unsigned long long)(t + 11644473600LL) * 10000000ULL;
    FILETIME ft; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    SYSTEMTIME utc; FileTimeToSystemTime(&ft, &utc);
    if (!SystemTimeToTzSpecificLocalTime(NULL, &utc, st)) *st = utc;
}

/* Formate une heure epoch en heure locale (format choisi, voir FmtTimeST) ; o : 16 caractères. */
static void FmtHM(long long t, wchar_t *o)
{
    SYSTEMTIME s; EpochToLocal(t, &s);
    FmtTimeST(&s, o, 16);
}

/* Copie UTF-16 allouée d'une chaîne UTF-8 (NULL si vide). */
static wchar_t *WDup8(const char *s)
{
    if (!s || !*s) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}

/* Libère les données du guide. */
static void FreeGuide(GuideCh *g, int n)
{
    if (!g) return;
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < g[i].n; j++) { free(g[i].p[j].title); free(g[i].p[j].ep); free(g[i].p[j].syn); }
        free(g[i].p);
    }
    free(g);
}

/* Ajoute une page de programmes (réponse guide.php) au guide, sans doublons, triée par heure. */
static void MergeGuide(GuideResult *r, const JV *arr)
{
    for (int i = 0; i < arr->cnt; i++) {
        const JV *c = &arr->v[i];
        const char *num = JGetS(c, "GuideNumber");
        const JV *progs = JGet(c, "Guide");
        if (!num || !progs || progs->t != J_ARR) continue;
        wchar_t wnum[16]; Utf8ToW(num, wnum, 16);
        GuideCh *g = NULL;
        for (int k = 0; k < r->n; k++) if (!wcscmp(r->ch[k].num, wnum)) { g = &r->ch[k]; break; }
        if (!g) {
            if (r->n == r->cap) {
                int nc = r->cap ? r->cap * 2 : 32;
                GuideCh *nb = (GuideCh *)realloc(r->ch, (size_t)nc * sizeof(GuideCh));
                if (!nb) return;
                r->ch = nb; r->cap = nc;
            }
            g = &r->ch[r->n++];
            memset(g, 0, sizeof *g);
            wcscpy(g->num, wnum);
            const char *nm = JGetS(c, "GuideName");
            Utf8ToW(nm ? nm : "", g->name, 64);
        }
        for (int j = 0; j < progs->cnt; j++) {
            const JV *p = &progs->v[j];
            long long st = (long long)JGetN(p, "StartTime"), en = (long long)JGetN(p, "EndTime");
            if (en <= st) continue;
            if (g->n && st < g->p[g->n - 1].en) continue;          /* chevauchement entre pages */
            if (g->n == g->cap) {
                int nc = g->cap ? g->cap * 2 : 16;
                Prog *np = (Prog *)realloc(g->p, (size_t)nc * sizeof(Prog));
                if (!np) break;
                g->p = np; g->cap = nc;
            }
            Prog *q = &g->p[g->n++];
            q->st = st; q->en = en;
            q->title = WDup8(JGetS(p, "Title"));
            const char *et = JGetS(p, "EpisodeTitle"), *en_ = JGetS(p, "EpisodeNumber");
            if (et && en_) {
                char b[512]; snprintf(b, sizeof b, "%s (%s)", et, en_); q->ep = WDup8(b);
            } else q->ep = WDup8(et ? et : en_);
            q->syn = WDup8(JGetS(p, "Synopsis"));
            if (en > r->maxEnd) r->maxEnd = en;
        }
    }
}

/* Thread : récupère DeviceAuth sur le tuner puis jusqu'à ~24 h de programmes chez SiliconDust. */
static DWORD WINAPI GuideThread(LPVOID pv)
{
    GuideArg *a = (GuideArg *)pv;
    GuideResult *r = (GuideResult *)calloc(1, sizeof *r);
    if (!r) { free(a); return 0; }
    wchar_t url[700]; size_t len = 0;
    char auth[128] = "";

    swprintf(url, 700, L"%ls/discover.json", a->base);
    char *buf = ReadHttp(url, &len, r->err);
    if (buf) {
        JV j; JVal(buf, &j, 0);
        const char *s = JGetS(&j, "DeviceAuth");
        if (s) { strncpy(auth, s, sizeof auth - 1); auth[sizeof auth - 1] = 0; }
        JFree(&j); free(buf);
    }
    if (!auth[0]) {
        if (!r->err[0]) swprintf(r->err, 256, TR(L"aucun HDHomeRun détecté sur %ls"), a->base);
    } else {
        wchar_t wa[128]; Utf8ToW(auth, wa, 128);
        long long now = NowEpoch(), start = 0;
        for (int i = 0; i < 8; i++) {
            if (start) swprintf(url, 700, L"https://api.hdhomerun.com/api/guide.php?DeviceAuth=%ls&Start=%lld", wa, start);
            else       swprintf(url, 700, L"https://api.hdhomerun.com/api/guide.php?DeviceAuth=%ls", wa);
            wchar_t e[256] = L"";
            buf = ReadHttp(url, &len, e);
            if (!buf) { if (!r->n) wcscpy(r->err, e); break; }
            JV j; const char *ok = JVal(buf, &j, 0);
            long long before = r->maxEnd;
            if (ok && j.t == J_ARR) MergeGuide(r, &j);
            else if (!r->n && !r->err[0]) {   /* réponse qui n'est pas un guide : son début, lisible à l'écran */
                const char *q = buf; while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
                char sn[121]; int k = 0;
                for (; q[k] && k < 120; k++) sn[k] = (q[k] == '\n' || q[k] == '\r' || q[k] == '\t') ? ' ' : q[k];
                sn[k] = 0;
                wchar_t ws[128]; Utf8ToW(sn, ws, 128);
                swprintf(r->err, 256, TR(L"réponse inattendue du service guide (%u octets) : %ls%ls"), (unsigned)len, ws, q[k] ? L"…" : L"");
            }
            JFree(&j); free(buf);
            if (r->maxEnd <= before) break;
            start = r->maxEnd;
            if (r->maxEnd >= now + 24 * 3600) break;
        }
        if (!r->n && !r->err[0]) swprintf(r->err, 256, TR(L"le service guide n'a renvoyé aucun programme"));
    }
    PostMessageW(g_main, WM_APP_GUIDE, (WPARAM)a->gen, (LPARAM)r);
    free(a);
    return 0;
}

/* Base « http://hôte » de la playlist (le tuner HDHomeRun). */
static int PlaylistHost(wchar_t *out, int cap)
{
    const wchar_t *p = C.playlist, *s = wcsstr(p, L"://");
    if (!s || _wcsnicmp(p, L"http", 4)) return 0;
    s += 3;
    size_t n = wcscspn(s, L"/:?#");
    if (!n || (size_t)(s - p) + n + 1 > (size_t)cap) return 0;
    swprintf(out, (size_t)cap, L"http://%.*ls", (int)n, s);
    return 1;
}

static void GuideRefreshUI(void);
static void GuideFonts(void);

#include "xmltv.h"

/* Guide XMLTV de la playlist active : celui choisi dans les paramètres, sinon celui qu'elle annonce. */
static const wchar_t *GuideXmlSrc(void)
{
    const wchar_t *x = C.plEpg[C.plCur];
    while (*x == L' ') x++;
    return *x ? x : g_plTvg;
}

/* Clé de la source du guide (change quand on passe à une autre playlist / un autre guide). */
static void GuideKey(wchar_t *k, int cap)
{
    wchar_t b[256];
    if (GuideXmlSrc()[0]) swprintf(k, (size_t)cap, L"X:%ls", GuideXmlSrc());
    else if (PlaylistHost(b, 256)) swprintf(k, (size_t)cap, L"H:%ls", b);
    else k[0] = 0;
}

/* Vide le guide. */
static void GuideClear(void)
{
    FreeGuide(g_gd, g_ngd); g_gd = NULL; g_ngd = 0; g_gdEnd = 0;
    for (int i = 0; i < g_nch; i++) g_ch[i].gi = -1;
}

/* Lance (ou relance) le chargement du guide si l'option est active. */
static void GuideLoad(void)
{
    if (!C.guide) return;
    wchar_t key[1100]; GuideKey(key, 1100);
    if (wcscmp(key, g_gdKey)) { GuideClear(); wcscpy(g_gdKey, key); }    /* autre source : l'ancien guide ne vaut plus */
    GuideArg *a = (GuideArg *)calloc(1, sizeof *a);
    if (!a) return;
    if (!key[0]) {
        free(a);
        swprintf(g_gdInfo, 200, TR(L"Guide TV : indiquez un guide XMLTV pour cette playlist (⚙ Paramètres › Source)"));
        GuideRefreshUI();
        return;
    }
    a->gen = InterlockedIncrement(&g_gdGen);
    if (!g_ngd) { swprintf(g_gdInfo, 200, TR(L"Guide TV : chargement…")); GuideRefreshUI(); }
    HANDLE t;
    if (key[0] == L'X') { wcscpy(a->xml, GuideXmlSrc()); t = CreateThread(NULL, 0, XmlGuideThread, a, 0, NULL); }
    else { PlaylistHost(a->base, 256); t = CreateThread(NULL, 0, GuideThread, a, 0, NULL); }
    if (t) CloseHandle(t); else free(a);
}

/* Rafraîchissement périodique (toutes les 30 min) : un guide XMLTV n'est retéléchargé que toutes les 6 h. */
static void GuideTimer(void)
{
    if (g_gdXml && g_ngd && GetTickCount64() - g_gdAt < 6ull * 3600 * 1000) return;
    GuideLoad();
}

/* Relie chaque chaîne de la playlist à sa chaîne du guide (Channel.gi). */
static void GuideMap(void)
{
    int linked = 0;
    for (int i = 0; i < g_nch; i++) {
        Channel *c = &g_ch[i];
        c->gi = -1;
        if (!g_ngd) continue;
        if (!g_gdXml) {                         /* SiliconDust : channel-number du m3u = GuideNumber */
            wchar_t key[16];
            if (c->num[0]) wcscpy(key, c->num);
            else {
                int k = 0;
                while (k < 15 && c->name[k] >= L'0' && c->name[k] <= L'9') { key[k] = c->name[k]; k++; }
                key[k] = 0;
            }
            if (key[0]) for (int k = 0; k < g_ngd; k++) if (!wcscmp(g_gd[k].num, key)) { c->gi = k; break; }
        } else {                                /* XMLTV : tvg-id, sinon nom de la chaîne */
            if (c->tvgId[0]) for (int k = 0; k < g_ngd; k++) if (!_stricmp(g_gd[k].id, c->tvgId)) { c->gi = k; break; }
            if (c->gi < 0) {
                wchar_t nk[3][48]; int nn = 0;
                const wchar_t *o = c->orig;
                size_t nl = wcslen(c->num);         /* « 1 TF1 » (lineup HDHomeRun) → « TF1 » */
                if (nl && !wcsncmp(o, c->num, nl) && o[nl] == L' ') o += nl + 1;
                if (c->tvgName[0]) NormKey(c->tvgName, nk[nn++], 48);
                NormKey(o, nk[nn++], 48);
                if (wcscmp(c->name, c->orig)) NormKey(c->name, nk[nn++], 48);
                for (int k = 0; k < g_ngd && c->gi < 0; k++)
                    for (int j = 0; j < 4 && g_gd[k].key[j][0] && c->gi < 0; j++)
                        for (int m = 0; m < nn; m++) if (nk[m][0] && !wcscmp(nk[m], g_gd[k].key[j])) { c->gi = k; break; }
                /* Nom tronqué par le tuner (« TF1 Séries Fil ») : début d'un nom du guide (6 caractères au moins). */
                for (int k = 0; k < g_ngd && c->gi < 0; k++)
                    for (int j = 0; j < 4 && g_gd[k].key[j][0] && c->gi < 0; j++)
                        for (int m = 0; m < nn; m++) {
                            size_t l = wcslen(nk[m]);
                            if (l >= 6 && !wcsncmp(nk[m], g_gd[k].key[j], l)) { c->gi = k; break; }
                        }
            }
        }
        if (c->gi >= 0) linked++;
    }
    if (g_gdXml && g_ngd) {
        wchar_t hm[16]; FmtHM(g_gdEnd, hm);
        SYSTEMTIME d; EpochToLocal(g_gdEnd, &d);
        static const wchar_t *jours[7] = { L"dimanche", L"lundi", L"mardi", L"mercredi", L"jeudi", L"vendredi", L"samedi" };
        swprintf(g_gdInfo, 200, TR(L"Guide XMLTV : %d chaînes de la liste reliées, jusqu'à %ls %u à %ls"),
                 linked, TR(jours[d.wDayOfWeek % 7]), d.wDay, hm);
    }
}

/* Guide reçu : remplace l'ancien et rafraîchit liste, HUD et fenêtre Guide. */
static void OnGuide(WPARAM gen, GuideResult *r)
{
    if ((LONG)gen == g_gdGen && C.guide) {
        if (r->n) {
            GuideClear();
            g_gd = r->ch; g_ngd = r->n; g_gdEnd = r->maxEnd; g_gdXml = r->xml; g_gdAt = GetTickCount64();
            r->ch = NULL;
            wchar_t hm[16]; FmtHM(g_gdEnd, hm);
            SYSTEMTIME d; EpochToLocal(g_gdEnd, &d);
            static const wchar_t *jours[7] = { L"dimanche", L"lundi", L"mardi", L"mercredi", L"jeudi", L"vendredi", L"samedi" };
            swprintf(g_gdInfo, 200, TR(L"Guide TV : %d chaînes, jusqu'à %ls %u à %ls"), g_ngd, TR(jours[d.wDayOfWeek % 7]), d.wDay, hm);
        } else {
            swprintf(g_gdInfo, 200, TR(L"Guide TV indisponible : %ls"), r->err);
        }
        GuideMap();                         /* XMLTV : remplace le message par le nombre de chaînes reliées */
        GuideRefreshUI();
    }
    FreeGuide(r->ch, r->n);
    free(r);
}

/* Chaîne du guide reliée à la chaîne ci de la playlist (GuideMap), ou NULL. */
static const GuideCh *GuideForCh(int ci)
{
    if (ci < 0 || ci >= g_nch || !g_ngd) return NULL;
    int k = g_ch[ci].gi;
    return k >= 0 && k < g_ngd ? &g_gd[k] : NULL;
}

/* Programme en cours à l'instant t (et le suivant). */
static const Prog *ProgAt(const GuideCh *g, long long t, const Prog **next)
{
    if (next) *next = NULL;
    if (!g) return NULL;
    for (int i = 0; i < g->n; i++) {
        if (g->p[i].en > t) {
            if (g->p[i].st <= t) { if (next) *next = (i + 1 < g->n) ? &g->p[i + 1] : NULL; return &g->p[i]; }
            if (next) *next = &g->p[i];
            return NULL;
        }
    }
    return NULL;
}
