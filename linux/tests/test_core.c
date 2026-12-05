/*
 * test_core.c — tests de core.c et json.c (sans GTK, sans réseau).
 *
 *   test_core [guide.json [lineup.m3u]]
 *
 * Les arguments facultatifs permettent de vérifier de vraies données
 * (guide de api.hdhomerun.com, playlist d'un tuner) en plus des cas intégrés.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core.h"
#include "json.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; fprintf(stderr, "%s:%d: échec : %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKS(a, b) do { checks++; const char *x_ = (a), *y_ = (b); \
    if (!x_ || strcmp(x_, y_)) { fails++; fprintf(stderr, "%s:%d: « %s » au lieu de « %s »\n", __FILE__, __LINE__, x_ ? x_ : "(null)", y_); } } while (0)

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    if (b) b[n] = 0;
    fclose(f);
    return b;
}

static void test_json(void)
{
    JVal *v = json_parse(" {\"a\": [1, 2.5, -3e2], \"s\": \"\\u00e9t\\u00E9 \\ud83d\\ude00 \\\"q\\\"\", \"t\": true, \"n\": null, \"o\": {}, \"num\": \"42\"} ");
    CHECK(v != NULL);
    CHECK(json_get(v, "a")->cnt == 3);
    CHECK(json_at(json_get(v, "a"), 2)->n == -300);
    CHECKS(json_str(v, "s"), "\xc3\xa9t\xc3\xa9 \xf0\x9f\x98\x80 \"q\"");
    CHECK(json_num(v, "t", 0) == 1);
    CHECK(json_get(v, "n")->t == J_NULL);
    CHECK(json_get(v, "o")->t == J_OBJ && json_get(v, "o")->cnt == 0);
    CHECK(json_num(v, "num", 0) == 42);
    CHECK(json_num(v, "absent", 7) == 7);
    CHECK(json_str(v, "a") == NULL);
    json_free(v);
    CHECK(json_parse("{\"a\":1,}") == NULL);
    CHECK(json_parse("[1 2]") == NULL);
    CHECK(json_parse("{\"a\":\"x") == NULL);
    CHECK(json_parse("") == NULL);
    JVal *e = json_parse("[]");
    CHECK(e && e->t == J_ARR && e->cnt == 0);
    json_free(e);
}

static void test_playlist(void)
{
    const char *m3u =
        "\xEF\xBB\xBF#EXTM3U\r\n"
        "#EXTINF:-1 channel-id=\"1\" channel-number=\"1\" tvg-name=\"TF1\",1 TF1\r\n"
        "http://192.168.1.90:5004/auto/v1\r\n"
        "\r\n"
        "#EXTINF:-1 tvg-chno=\"5.1\",France 5\n"
        "http://h/auto/v5.1\n"
        "#EXTINF:-1,\n"
        "http://h/auto/v13\n"
        "http://h/stream/radio\n";
    ChannelList l;
    CHECK(playlist_parse(m3u, &l) == 4);
    CHECKS(l.v[0].num, "1");
    CHECKS(l.v[0].name, "TF1");
    CHECKS(l.v[0].url, "http://192.168.1.90:5004/auto/v1");
    CHECKS(l.v[1].num, "5.1");
    CHECKS(l.v[1].name, "France 5");
    CHECKS(l.v[2].num, "13");
    CHECKS(l.v[2].name, "v13");
    CHECKS(l.v[3].num, "");
    CHECKS(l.v[3].name, "radio");
    CHECK(playlist_find_num(&l, "5.1") == 1);
    CHECK(playlist_find_url(&l, "http://h/auto/v13") == 2);
    CHECK(playlist_find_url(&l, "x") == -1);
    playlist_free(&l);
}

static const char *PAGE1 =
    "[{\"GuideNumber\":\"1\",\"GuideName\":\"TF1\",\"Guide\":["
    "{\"StartTime\":1000,\"EndTime\":2000,\"Title\":\"Journal\",\"EpisodeTitle\":\"Ep\",\"EpisodeNumber\":\"S1E2\",\"Synopsis\":\"Infos\"},"
    "{\"StartTime\":2000,\"EndTime\":3000,\"Title\":\"Film\"}]},"
    "{\"GuideNumber\":\"2\",\"GuideName\":\"F2\",\"Guide\":[{\"StartTime\":1500,\"EndTime\":4000,\"Title\":\"Sport\",\"EpisodeNumber\":\"\"}]},"
    "{\"GuideName\":\"sans numéro\",\"Guide\":[]}]";
static const char *PAGE2 =
    "[{\"GuideNumber\":\"1\",\"GuideName\":\"TF1\",\"Guide\":["
    "{\"StartTime\":2000,\"EndTime\":3000,\"Title\":\"Film (doublon)\"},"
    "{\"StartTime\":3000,\"EndTime\":90000,\"Title\":\"Nuit\"}]}]";

typedef struct { int calls; int fail_guide; } FakeNet;

static char *fake_fetch(const char *url, int timeout_ms, char **err, void *ud)
{
    FakeNet *f = ud;
    (void)timeout_ms;
    f->calls++;
    if (strstr(url, "/discover.json")) {
        if (strstr(url, "notuner")) { *err = strdup("refusé"); return NULL; }
        return strdup("{\"DeviceAuth\":\"a b+c\",\"ModelNumber\":\"HDHR5-4DT\"}");
    }
    if (strstr(url, "guide.php")) {
        if (!strstr(url, "DeviceAuth=a%20b%2Bc")) { *err = strdup("auth mal encodée"); return NULL; }
        if (f->fail_guide) { *err = strdup("HTTP 403"); return NULL; }
        if (strstr(url, "&Start=4000")) return strdup(PAGE2);
        if (strstr(url, "&Start=")) return strdup("[]");
        return strdup(PAGE1);
    }
    *err = strdup("?");
    return NULL;
}

static void test_guide(void)
{
    FakeNet f = { 0, 0 };
    Guide g;
    char *err = NULL;
    int r = guide_load("http://t", fake_fetch, &f, 1000, &g, &err);
    CHECK(r == GUIDE_OK);
    CHECK(err == NULL);
    CHECK(g.n == 2);
    const GuideCh *c1 = guide_find(&g, "1");
    CHECK(c1 && c1->n == 3);
    CHECKS(c1->p[0].episode, "Ep (S1E2)");
    CHECKS(c1->p[0].synopsis, "Infos");
    CHECKS(c1->p[1].title, "Film");
    CHECKS(c1->p[2].title, "Nuit");
    CHECK(c1->p[1].episode == NULL);
    CHECK(g.max_end == 90000);
    CHECKS(guide_at(c1, 2500)->title, "Film");
    CHECK(guide_at(c1, 999) == NULL);
    CHECKS(guide_next(c1, 2500)->title, "Nuit");
    const GuideCh *c2 = guide_find(&g, "2");
    CHECK(c2 && c2->p[0].episode == NULL);
    CHECK(guide_find(&g, "9") == NULL);
    CHECK(f.calls == 3);   /* discover + 2 pages : la 2e atteint now + 24 h */
    guide_free(&g);

    f.calls = 0;
    r = guide_load("http://notuner", fake_fetch, &f, 1000, &g, &err);
    CHECK(r == GUIDE_ERR_NO_TUNER);
    CHECKS(err, "http://notuner");
    free(err);
    guide_free(&g);

    f.fail_guide = 1;
    r = guide_load("http://t", fake_fetch, &f, 1000, &g, &err);
    CHECK(r == GUIDE_ERR_SERVICE);
    CHECKS(err, "HTTP 403");
    free(err);
    guide_free(&g);
}

static void test_tracks(void)
{
    char k[128], b[64];
    track_key("Track 1 - [French]", k, sizeof k);
    CHECKS(k, "french");
    track_key("Piste 3 - [French] - audio description", k, sizeof k);
    CHECKS(k, "french|ad");
    track_key("Track 2 - [qaa]", k, sizeof k);
    CHECKS(k, "qaa");
    track_key("DVB subtitles - [French] Hard of hearing", k, sizeof k);
    CHECKS(k, "french|hoh");
    track_key("Stereo", k, sizeof k);
    CHECKS(k, "stereo");
    CHECK(track_bracket("Track 1 - [ English ]", b, sizeof b) && !strcmp(b, "English"));
    CHECK(!track_bracket("Track 1 - []", b, sizeof b));
    CHECK(track_is_ad("Audiodescription"));
    CHECK(!track_is_hoh("Track 1"));
}

static void test_misc(void)
{
    CHECK(version_cmp("v3.10", "3.9") > 0);
    CHECK(version_cmp("3.7", "v3.7.0") == 0);
    CHECK(version_cmp("3.6.2", "3.7") < 0);
    CHECK(version_cmp("V4", "3.99.1") > 0);

    char b[256];
    CHECK(tuner_base("http://192.168.1.90/lineup.m3u", b, sizeof b) && !strcmp(b, "http://192.168.1.90"));
    CHECK(tuner_base(" http://127.0.0.1:8090/lineup.m3u?x", b, sizeof b) && !strcmp(b, "http://127.0.0.1:8090"));
    CHECK(tuner_base("HTTPS://h", b, sizeof b) && !strcmp(b, "HTTPS://h"));
    CHECK(!tuner_base("/home/x.m3u", b, sizeof b));
    CHECK(!tuner_base("http:///x", b, sizeof b));

    sanitize_name("  a/b:c*  d?\"e\t ", b, sizeof b, 60);
    CHECKS(b, "a b c d e");
    sanitize_name("\xc3\xa9\xc3\xa9\xc3\xa9", b, sizeof b, 5);   /* « ééé » coupé sans casser l'UTF-8 */
    CHECKS(b, "\xc3\xa9\xc3\xa9");

    struct tm tm = { 0 };
    tm.tm_year = 2026 - 1900; tm.tm_mon = 10; tm.tm_mday = 27; tm.tm_hour = 20; tm.tm_min = 5; tm.tm_isdst = -1;
    time_t t = mktime(&tm);
    rec_basename(t, "France 2", "Le journal : 20h", b, sizeof b);
    CHECKS(b, "2026-11-27 20h05 - France 2 - Le journal 20h");
    rec_basename(t, "Arte", "", b, sizeof b);
    CHECKS(b, "2026-11-27 20h05 - Arte");

    fmt_dur(3600, b, sizeof b); CHECKS(b, "1 h");
    fmt_dur(3720, b, sizeof b); CHECKS(b, "1 h 02");
    fmt_dur(300, b, sizeof b); CHECKS(b, "5 min");
    fmt_dur(303, b, sizeof b); CHECKS(b, "5 min 03 s");

    char *e = url_encode("a b/é");
    CHECKS(e, "a%20b%2F%C3%A9");
    free(e);

    CHECK(m3u_attr("#EXTINF:-1 xchannel-number=\"9\" channel-number=\"2\"", "channel-number", b, sizeof b) && !strcmp(b, "2"));
}

static void test_real_guide(const char *path)
{
    char *txt = slurp(path);
    CHECK(txt != NULL);
    if (!txt) return;
    JVal *arr = json_parse(txt);
    CHECK(arr && arr->t == J_ARR);
    Guide g = { 0 };
    long long m = guide_merge(&g, arr);
    int progs = 0;
    for (int i = 0; i < g.n; i++) progs += g.ch[i].n;
    printf("guide réel : %d chaînes, %d programmes, fin %lld\n", g.n, progs, m);
    CHECK(g.n > 0 && progs > 0 && m > 0);
    if (g.n) printf("  1re chaîne %s (%s) : %s\n", g.ch[0].num, g.ch[0].name, g.ch[0].n ? g.ch[0].p[0].title : "-");
    guide_free(&g);
    json_free(arr);
    free(txt);
}

/* en-tête tar ustar minimal (nom, taille octale, type, préfixe) */
static void tar_hdr(unsigned char *h, const char *name, const char *prefix, unsigned size, char type)
{
    memset(h, 0, 512);
    strncpy((char *)h, name, 100);
    snprintf((char *)h + 124, 12, "%011o", size);
    h[156] = (unsigned char)type;
    memcpy(h + 257, "ustar", 6);
    if (prefix) strncpy((char *)h + 345, prefix, 155);
}

static void test_tar(void)
{
    static unsigned char t[512 * 8];
    memset(t, 0, sizeof t);
    tar_hdr(t, "./", NULL, 0, '5');                         /* dossier */
    tar_hdr(t + 512, "ffmpeg", NULL, 600, '0');            /* 600 octets → 2 blocs */
    memset(t + 1024, 'F', 600);
    tar_hdr(t + 2048, "SOURCE.txt", ".", 3, '0');          /* préfixe ustar « . » → « ./SOURCE.txt » */
    memcpy(t + 2560, "abc", 3);
    size_t n = 0;
    const unsigned char *f = tar_find(t, sizeof t, "ffmpeg", &n);
    CHECK(f == t + 1024 && n == 600);
    f = tar_find(t, sizeof t, "SOURCE.txt", &n);
    CHECK(f == t + 2560 && n == 3 && !memcmp(f, "abc", 3));
    CHECK(tar_find(t, sizeof t, "LICENSE.txt", &n) == NULL);
    CHECK(tar_find(t, 1536, "ffmpeg", &n) == NULL);       /* archive tronquée */
    CHECK(tar_find(t, 100, "ffmpeg", &n) == NULL);
}

static size_t unhex(const char *h, unsigned char *o)
{
    size_t n = 0;
    for (; h[0] && h[1]; h += 2) { unsigned v; sscanf(h, "%2x", &v); o[n++] = (unsigned char)v; }
    return n;
}

/* Détection HDHomeRun : valeurs de référence calculées avec zlib.crc32 (Python). */
static void test_discover(void)
{
    CHECK(disc_crc32((const unsigned char *)"123456789", 9) == 0xCBF43926ul);
    unsigned char pk[32], ref[32];
    size_t n = disc_packet(pk);
    CHECK(n == 20 && unhex("0002000c0104ffffffff0204ffffffff73cc7d8f", ref) == 20 && !memcmp(pk, ref, 20));
    CHECK(!disc_reply_parse(pk, n, NULL));                                     /* une requête n'est pas une réponse */
    unsigned char r[64];
    size_t rn = unhex("000300220104000000010204102030402a14687474703a2f2f31302e302e302e373a3830393066032111", r);
    int port = 0;
    CHECK(disc_reply_parse(r, rn, &port) && port == 8090);
    CHECK(disc_reply_parse(r, rn, NULL));
    r[rn - 1] ^= 1;                                                            /* CRC faux */
    CHECK(!disc_reply_parse(r, rn, &port));
    r[rn - 1] ^= 1;
    CHECK(!disc_reply_parse(r, rn - 5, &port));                               /* tronquée */
    /* sans balise d'adresse HTTP : port 80 */
    unsigned char m[16] = { 0x00, 0x03, 0x00, 0x06, 0x01, 0x04, 0x00, 0x00, 0x00, 0x01 };
    unsigned long c = disc_crc32(m, 10);
    m[10] = (unsigned char)c; m[11] = (unsigned char)(c >> 8); m[12] = (unsigned char)(c >> 16); m[13] = (unsigned char)(c >> 24);
    CHECK(disc_reply_parse(m, 14, &port) && port == 80);
}

static void test_timefmt(void)
{
    CHECK(timefmt_is_12h("%r"));                 /* en_US : %r = %I:%M:%S %p */
    CHECK(timefmt_is_12h("%I:%M:%S %p"));
    CHECK(timefmt_is_12h("%l:%M %p"));
    CHECK(!timefmt_is_12h("%T"));                /* fr_FR, de_DE */
    CHECK(!timefmt_is_12h("%H:%M:%S"));
    CHECK(!timefmt_is_12h(""));
    CHECK(!timefmt_is_12h(NULL));
    CHECK(datefmt_month_first("%m/%d/%Y"));      /* en_US */
    CHECK(datefmt_month_first("%D"));
    CHECK(!datefmt_month_first("%d/%m/%Y"));     /* fr_FR */
    CHECK(!datefmt_month_first("%d.%m.%Y"));     /* de_DE */
    CHECK(datefmt_month_first("%Y-%m-%d"));      /* ISO : mois avant jour */
    CHECK(!datefmt_month_first("%e %b %Y"));
    char o[16];
    fmt_hm(20, 30, 0, o, sizeof o); CHECKS(o, "20:30");
    fmt_hm(20, 30, 1, o, sizeof o); CHECKS(o, "8:30 PM");
    fmt_hm(0, 5, 1, o, sizeof o);   CHECKS(o, "12:05 AM");
    fmt_hm(12, 0, 1, o, sizeof o);  CHECKS(o, "12:00 PM");
    fmt_hm(7, 9, 0, o, sizeof o);   CHECKS(o, "07:09");
}

static void test_iptv(void)
{
    const char *m3u =
        "#EXTM3U x-tvg-url=\"https://g.example/epg_DE1.xml.gz,https://g.example/epg_FR1.xml.gz\"\n"
        "#EXTINF:-1 tvg-id=\"TF1.fr\" tvg-country=\"FR\" group-title=\"France\",TF1\n"
        "http://a.example/tf1.m3u8\n"
        "#EXTINF:-1 tvg-name=\"ZDF\" tvg-country=\"DE;AT\" group-title=\"Germany, Austria\",ZDF, HD\n"
        "http://a.example/zdf.m3u8\n"
        "#EXTINF:-1 group-title=\"France\",Chaîne YouTube\n"
        "https://www.youtube.com/watch?v=xyz\n"
        "#EXTINF:-1,Sans groupe\n"
        "http://a.example/x.ts\n";
    ChannelList l;
    CHECK(playlist_parse(m3u, &l) == 4);
    CHECKS(l.v[0].group, "France");
    CHECKS(l.v[0].tvg_id, "TF1.fr");
    CHECKS(l.v[1].name, "ZDF, HD");                       /* virgule du nom gardée, celle du groupe ignorée */
    CHECKS(l.v[1].group, "Germany, Austria");
    CHECKS(l.v[1].country, "DE;AT");
    CHECK(!l.v[0].web && l.v[2].web && !l.v[3].web);
    CHECKS(l.v[3].group, "");
    char t[256];
    pick_tvg(l.tvg_list, "FR", t, sizeof t); CHECKS(t, "https://g.example/epg_FR1.xml.gz");
    pick_tvg(l.tvg_list, "IT", t, sizeof t); CHECKS(t, "");
    pick_tvg(" https://one.example/g.xml ", "IT", t, sizeof t); CHECKS(t, "https://one.example/g.xml");
    const char **k; int *cnt;
    int n = playlist_groups(&l, 0, &k, &cnt);              /* YouTube masqué */
    CHECK(n == 3 && !strcmp(k[0], "France") && cnt[0] == 1 && !strcmp(k[2], GRP_NONE) && cnt[2] == 1);
    free(k); free(cnt);
    n = playlist_groups(&l, 1, &k, &cnt);                  /* YouTube affiché */
    CHECK(n == 3 && cnt[0] == 2);
    free(k); free(cnt);
    CHECKS(group_for_country(&l, 0, "AT"), "Germany, Austria");
    CHECKS(group_for_country(&l, 0, "fr"), "France");
    CHECK(group_for_country(&l, 0, "IT") == NULL);
    playlist_free(&l);
    /* lineup HDHomeRun : aucun groupe, donc pas de filtre */
    CHECK(playlist_parse("#EXTM3U\n#EXTINF:-1 channel-number=\"1\",1 TF1\nhttp://h/auto/v1\n"
                         "#EXTINF:-1 channel-number=\"2\",2 F2\nhttp://h/auto/v2\n", &l) == 2);
    CHECK(playlist_groups(&l, 0, &k, NULL) == 0 && k == NULL);
    CHECKS(l.tvg_list, "");
    playlist_free(&l);
    CHECK(is_web_link("https://YOUTU.BE/abc") && is_web_link("http://dai.ly/x") && !is_web_link("http://192.168.1.90:5004/auto/v1"));
}

#include "xmltv_data.h"

static void check_xml_guide(const char *what, char *x)
{
    Guide g;
    long long now = xmltv_time("20261203203000 +0100");
    CHECK(now == 1796326200LL);
    int n = xmltv_parse(x, now, &g);
    printf("  XMLTV (%s) : %d chaînes\n", what, n);
    CHECK(n == 3 && g.xml == 1);
    if (n != 3) { guide_free(&g); return; }
    CHECKS(g.ch[0].id, "TF1.fr");
    CHECKS(g.ch[0].key[0], "tf1");
    CHECKS(g.ch[1].key[0], "canalplus");
    CHECKS(g.ch[1].key[1], "canalplus");
    CHECKS(g.ch[2].key[0], "tf1seriesfilms");
    CHECK(g.ch[0].n == 2);                                  /* chevauchement retiré, programme de 2020 ignoré */
    CHECKS(g.ch[0].p[0].title, "Journal & météo");
    CHECKS(g.ch[0].p[0].episode, "Edition (S02E05)");
    CHECKS(g.ch[0].p[0].synopsis, "Les <infos>");
    CHECKS(g.ch[0].p[1].title, "Film");
    CHECK(g.max_end == xmltv_time("20261203223000 +0100"));
    const Prog *p = guide_at(&g.ch[0], now);
    CHECK(p && !strcmp(p->title, "Journal & météo"));
    ChannelList l;
    CHECK(playlist_parse("#EXTM3U\n"
                         "#EXTINF:-1 channel-number=\"1\",1 TF1\nhttp://h/auto/v1\n"
                         "#EXTINF:-1,Canal+ HD\nhttp://h/x\n"
                         "#EXTINF:-1 tvg-id=\"c+.FR\",Autre nom\nhttp://h/y\n"
                         "#EXTINF:-1 channel-number=\"16\",16 TF1 Séries Fil\nhttp://h/auto/v16\n"
                         "#EXTINF:-1,France 2\nhttp://h/z\n", &l) == 5);
    CHECK(guide_link(&l, &g) == 4);
    CHECK(l.v[0].gi == 0 && l.v[1].gi == 1 && l.v[2].gi == 1 && l.v[3].gi == 2 && l.v[4].gi == -1);
    playlist_free(&l);
    guide_free(&g);
}

static void test_xmltv(void)
{
    char k[48];
    norm_key("Ça c'est l'Équipe 4K", k, sizeof k); CHECKS(k, "cacestlequipe");
    norm_key("ARTE  FHD", k, sizeof k); CHECKS(k, "arte");
    norm_key("HD", k, sizeof k); CHECKS(k, "hd");                 /* nom réduit au suffixe : gardé */
    norm_key("Straße", k, sizeof k); CHECKS(k, "strasse");
    CHECK(xmltv_time("20261203200000") == 1796328000LL);
    CHECK(xmltv_time("202612032000 -0500") == 1796346000LL);       /* secondes absentes, fuseau négatif */
    CHECK(xmltv_time("2026xx") == 0);

    size_t n;
    int err;
    char *x = xml_unpack((const char *)XML_RAW, sizeof XML_RAW - 1, &n, &err);
    CHECK(x && n == sizeof XML_RAW - 1 && !err);
    if (x) { check_xml_guide("brut", x); free(x); }
    x = xml_unpack((const char *)XML_GZ, sizeof XML_GZ, &n, &err);
    CHECK(x && n == sizeof XML_RAW - 1);
    if (x) { CHECK(!memcmp(x, XML_RAW, n)); check_xml_guide(".gz", x); free(x); }
    x = xml_unpack((const char *)XML_ZIP, sizeof XML_ZIP, &n, &err);
    CHECK(x && n == sizeof XML_RAW - 1);                           /* guide.xml choisi, pas readme.txt */
    if (x) { CHECK(!memcmp(x, XML_RAW, n)); check_xml_guide(".zip", x); free(x); }
    /* archive tronquée */
    x = xml_unpack((const char *)XML_GZ, sizeof XML_GZ / 2, &n, &err);
    CHECK(!x && (err == XMLTV_ERR_DAMAGED || err == XMLTV_ERR_TOOBIG));
    free(x);
    /* SiliconDust : par numéro (ou chiffres en tête du nom) */
    Guide g = { 0 };
    g.ch = calloc(2, sizeof *g.ch);
    g.n = g.cap = 2;
    g.ch[0].num = strdup("2");
    g.ch[1].num = strdup("5.1");
    ChannelList l;
    CHECK(playlist_parse("#EXTM3U\n#EXTINF:-1,2 France 2\nhttp://h/auto/v2\n"
                         "#EXTINF:-1 channel-number=\"5.1\",5.1 France 5\nhttp://h/auto/v5.1\n", &l) == 2);
    CHECK(guide_link(&l, &g) == 2 && l.v[0].gi == 0 && l.v[1].gi == 1);
    playlist_free(&l);
    guide_free(&g);
}

static void test_sizes(void)
{
    SizePreset ps[8];
    int n = parse_sizes("1080p, 720p;1280x720  640\xC3\x97" "480,bad,10x10, 800X600x, 2160P", ps, 8);
    CHECK(n == 5);
    CHECK(ps[0].w == 1920 && ps[0].h == 1080);
    CHECKS(ps[0].label, "1080p");
    CHECK(ps[1].w == 1280 && ps[1].h == 720);
    CHECK(ps[2].w == 1280 && ps[2].h == 720);
    CHECKS(ps[2].label, "1280\xC3\x97" "720");
    CHECK(ps[3].w == 640 && ps[3].h == 480);
    CHECK(ps[4].w == 3840 && ps[4].h == 2160);
    CHECK(parse_sizes("", ps, 8) == 0);
    CHECK(parse_sizes(NULL, ps, 8) == 0);
    CHECK(parse_sizes("1080p, 720p, 480p", ps, 2) == 2);
    CHECK(parse_sizes("480p", ps, 8) == 1 && ps[0].w == 854);
}

static void test_channel_prefs(void)
{
    CHECK(url_key("") == 1469598103934665603ULL);
    CHECK(url_key("a") == 0x44bd8ad473cd9906ULL);   /* même base que Fnv() de Windows (1469598103934665603, pas la base FNV standard) */
    const char *m3u = "#EXTM3U\n#EXTINF:-1,2 France 2\nhttp://t/2\n#EXTINF:-1,3 France 3\nhttp://t/3\n"
                      "#EXTINF:-1,5 France 5\nhttp://t/5\n#EXTINF:-1,6 M6\nhttp://t/6\n";
    ChannelList l;
    CHECK(playlist_parse(m3u, &l) == 4);
    CHECKS(l.v[0].orig, "2 France 2");
    CHECK(l.v[3].src == 3 && l.v[3].order == -1 && !l.v[3].hidden);
    ch_set_name(&l.v[1], "  Ma Trois  ");
    CHECKS(l.v[1].name, "Ma Trois");
    CHECK(ch_renamed(&l.v[1]) && !ch_renamed(&l.v[0]));
    ch_set_name(&l.v[1], "   ");
    CHECKS(l.v[1].name, "3 France 3");
    CHECK(!ch_renamed(&l.v[1]));
    l.v[1].hidden = 1;
    CHECK(!ch_listed(&l.v[1], 1) && ch_listed(&l.v[0], 0));
    l.v[3].order = 0;                     /* M6 en tête, France 5 en deuxième, les autres dans l'ordre */
    l.v[2].order = 1;
    playlist_apply_order(&l);
    CHECKS(l.v[0].url, "http://t/6");
    CHECKS(l.v[1].url, "http://t/5");
    CHECKS(l.v[2].url, "http://t/2");
    CHECKS(l.v[3].url, "http://t/3");
    playlist_free(&l);
}

static void test_real_m3u(const char *path)
{
    char *txt = slurp(path);
    CHECK(txt != NULL);
    if (!txt) return;
    ChannelList l;
    int n = playlist_parse(txt, &l);
    printf("playlist réelle : %d chaînes\n", n);
    CHECK(n > 0);
    for (int i = 0; i < l.n && i < 4; i++) printf("  %s | %s | %s\n", l.v[i].num, l.v[i].name, l.v[i].url);
    for (int i = 0; i < l.n; i++) CHECK(l.v[i].num[0] && l.v[i].name[0] && !strncmp(l.v[i].url, "http", 4));
    playlist_free(&l);
    free(txt);
}

int main(int argc, char **argv)
{
    test_json();
    test_playlist();
    test_guide();
    test_tracks();
    test_misc();
    test_tar();
    test_discover();
    test_timefmt();
    test_iptv();
    test_xmltv();
    test_sizes();
    test_channel_prefs();
    if (argc > 1) test_real_guide(argv[1]);
    if (argc > 2) test_real_m3u(argv[2]);
    printf("%d vérifications, %d échec(s)\n", checks, fails);
    return fails ? 1 : 0;
}
