/*
 * core.h — logique sans interface ni réseau (testée par tests/test_core.c) :
 * playlist M3U, guide TV, clés de pistes, versions, noms de fichiers.
 *
 * Équivalents : Net.kt / Guide.kt / Tracks.kt / Updater.kt (Android),
 * vlcmaster.c / guide_data.h / tracks.h / update.h (Windows).
 */
#ifndef HR_CORE_H
#define HR_CORE_H

#include <stddef.h>
#include <time.h>

#include "json.h"

/* ---- Playlist ---------------------------------------------------------- */
typedef struct {
    char *num, *name, *url;
    char *group;          /* group-title (pays, thème…), "" si aucun */
    char *tvg_id, *tvg_name, *country;   /* tvg-id, tvg-name, tvg-country (« FR », « FR;BE »…) */
    int web;              /* lien de page web (YouTube, Dailymotion, Twitch) : souvent illisible par libVLC */
    int gi;               /* chaîne du guide reliée (guide_link), -1 si aucune */
    char *orig;           /* nom donné par la playlist (name peut être renommé par l'utilisateur) */
    int hidden;           /* masquée de la liste (⚙ Paramètres › Chaînes, clic droit › Masquer) */
    int order, src;       /* ordre choisi par l'utilisateur (-1 = aucun), position dans la playlist */
} Channel;
typedef struct {
    Channel *v; int n;
    char *tvg_list;       /* guide(s) XMLTV annoncé(s) par #EXTM3U url-tvg / x-tvg-url (liste brute), "" si aucun */
} ChannelList;

/* Analyse lineup.m3u (texte UTF-8) ; renvoie le nombre de chaînes. */
int playlist_parse(const char *text, ChannelList *out);
void playlist_free(ChannelList *l);
/* Index de la chaîne d'adresse url (-1 si absente). */
int playlist_find_url(const ChannelList *l, const char *url);
/* Index de la chaîne de numéro num (-1 si absente). */
int playlist_find_num(const ChannelList *l, const char *num);

/* ---- Playlists IPTV : liens web, groupes, pays -------------------------- */
int is_web_link(const char *url);                 /* youtube.com, youtu.be, dailymotion.com, dai.ly, twitch.tv */
/* Guide parmi une liste url-tvg « a,b,c » : seule adresse, sinon celle du pays cc (« …_FR1.xml.gz »), sinon "". */
void pick_tvg(const char *lst, const char *cc, char *out, size_t cap);
#define GRP_NONE "\x01"                           /* clé des chaînes sans groupe */
int ch_listed(const Channel *c, int show_web);    /* dans la liste (hors filtre de groupe) ?  Pas si masquée. */
/* ---- Chaînes renommées, masquées, réordonnées (comme Windows : clés = hash de l'URL) ---- */
unsigned long long url_key(const char *url);      /* FNV-1a 64 bits de l'URL (« %016llx » dans channels.ini) */
void ch_set_name(Channel *c, const char *name);   /* nouveau nom (espaces retirés) ; vide = nom d'origine */
int ch_renamed(const Channel *c);                 /* nom différent de celui de la playlist ? */
void playlist_apply_order(ChannelList *l);        /* tri : ordre choisi, sinon ordre de la playlist (stable) */
const char *ch_group_key(const Channel *c);        /* group-title, ou GRP_NONE */
/* Groupes de la playlist (ordre d'apparition), parmi les chaînes listées ; 0 groupe (pas de filtre) s'il y en a
   moins de 2 ou aucun nommé.  keys : tableau de pointeurs vers les group-title (ou GRP_NONE), à libérer (free). */
int playlist_groups(const ChannelList *l, int show_web, const char ***keys, int **counts);
/* Premier chargement : groupe des chaînes du pays cc (tvg-country), ou NULL. */
const char *group_for_country(const ChannelList *l, int show_web, const char *cc);

/* ---- Guide TV ---------------------------------------------------------- */
typedef struct { long long start, end; char *title, *episode, *synopsis; } Prog;
typedef struct {
    char *num, *name;
    char *id;             /* XMLTV : identifiant (NULL pour SiliconDust) */
    char key[4][48];      /* XMLTV : noms normalisés (norm_key) */
    Prog *p; int n, cap;
} GuideCh;
typedef struct { GuideCh *ch; int n, cap; long long max_end; int xml; } Guide;   /* xml : guide XMLTV */

/* Fonction de téléchargement (bloquante) : texte alloué (free) ou NULL + *err (free). */
typedef char *(*FetchFn)(const char *url, int timeout_ms, char **err, void *ud);

enum { GUIDE_OK, GUIDE_ERR_NO_TUNER, GUIDE_ERR_SERVICE, GUIDE_ERR_EMPTY };

/* discover.json → DeviceAuth → api.hdhomerun.com/api/guide.php, pages &Start= jusqu'à
   now + 24 h.  base = « http://hôte[:port] ».  Renvoie GUIDE_xxx ; *err éventuel (free). */
int guide_load(const char *base, FetchFn fetch, void *ud, long long now, Guide *out, char **err);
/* Ajoute une page (tableau JSON du service guide) ; renvoie la fin la plus tardive. */
long long guide_merge(Guide *g, const JVal *arr);
void guide_free(Guide *g);
const GuideCh *guide_find(const Guide *g, const char *num);
const Prog *guide_at(const GuideCh *c, long long t);     /* programme en cours à t */
const Prog *guide_next(const GuideCh *c, long long t);   /* premier programme commençant après t */

/* ---- Guide XMLTV (xmltv.c) ---------------------------------------------- */
enum { XMLTV_ERR_TOOBIG = 1, XMLTV_ERR_NOMEM, XMLTV_ERR_DAMAGED, XMLTV_ERR_EMPTY_ZIP, XMLTV_ERR_METHOD };
long long inflate_raw(const unsigned char *in, size_t inlen, unsigned char *out, size_t outlen);
/* Contenu XML d'un tampon : brut, .gz ou .zip (premier .xml de l'archive) ; copie malloc terminée par 0,
   ou NULL et *err = XMLTV_ERR_…. */
char *xml_unpack(const char *buf, size_t len, size_t *outlen, int *err);
long long xmltv_time(const char *s);                     /* « 20261203200000 +0100 » → secondes UTC, 0 si illisible */
/* Clé de comparaison d'un nom : minuscules, sans accents ni ponctuation, « + » → « plus », suffixe HD/FHD/UHD/4K/SD
   retiré (« TF1 HD » = « tf1 », « Canal+ » = « canalplus »). */
void norm_key(const char *s, char *out, size_t cap);
/* Analyse un document XMLTV (modifiable) : programmes de now − 6 h à now + 4 jours ; nombre de chaînes gardées. */
int xmltv_parse(char *x, long long now, Guide *out);
/* Relie chaque chaîne de la playlist au guide (Channel.gi) : SiliconDust par numéro ; XMLTV par tvg-id, puis nom
   normalisé, puis début de nom (6 caractères au moins).  Renvoie le nombre de chaînes reliées. */
int guide_link(ChannelList *l, const Guide *g);

/* ---- Pistes audio / sous-titres ---------------------------------------- */
/* « Track 1 - [French] » → « French » (copie dans out ; 0 si pas de crochets). */
int track_bracket(const char *raw, char *out, size_t cap);
int track_is_ad(const char *raw);    /* audiodescription */
int track_is_hoh(const char *raw);   /* malentendants */
/* Clé mémorisée : langue en minuscules + « |ad » / « |hoh ». */
void track_key(const char *raw, char *out, size_t cap);

/* ---- Divers ------------------------------------------------------------ */
/* « v3.10.2 » comparé à « 3.9 » : <0, 0, >0. */
int version_cmp(const char *a, const char *b);
/* Adresse du tuner (« http://hôte[:port] ») d'après l'adresse de la playlist ; 0 si invalide. */
int tuner_base(const char *playlist_url, char *out, size_t cap);
/* Remplace les caractères interdits dans un nom de fichier, réduit les espaces, coupe à maxlen octets (UTF-8 respecté). */
void sanitize_name(const char *in, char *out, size_t cap, size_t maxlen);
/* « AAAA-MM-JJ HHhMM - Chaîne - Émission » (sans extension). */
void rec_basename(time_t t, const char *channel, const char *title, char *out, size_t cap);
/* Chemin libre « dir/base.ts », sinon « dir/base (2).ts »… (malloc). */
char *rec_unique_path(const char *dir, const char *base);
/* Durée : « 1 h », « 1 h 02 », « 5 min », « 5 min 03 s ». */
void fmt_dur(long long sec, char *out, size_t cap);
/* Encodage %XX pour une URL (malloc). */
char *url_encode(const char *s);
/* Lit le contenu entre les crochets/guillemets d'un attribut M3U (key="…"), copie dans out. */
int m3u_attr(const char *line, const char *key, char *out, size_t cap);
/* Fichier ordinaire « name » (« ./name » accepté) d'une archive tar : début de son contenu dans tar,
   taille dans *n ; NULL si absent ou archive tronquée. */
const unsigned char *tar_find(const unsigned char *tar, size_t len, const char *name, size_t *n);

/* ---- Détection des HDHomeRun (UDP 65001, protocole SiliconDust) --------- */
unsigned long disc_crc32(const unsigned char *p, size_t n);       /* CRC-32 (0xEDB88320), comme zlib */
/* Paquet « qui est là ? » (type 0x0002, tous appareils) dans b (≥ 20 octets) ; renvoie sa taille. */
size_t disc_packet(unsigned char *b);
/* Réponse d'un HDHomeRun (type 0x0003, CRC correct) ?  *http_port : port de sa balise d'adresse HTTP (0x2A),
   80 sinon.  Renvoie 1 si valide. */
int disc_reply_parse(const unsigned char *b, size_t n, int *http_port);

/* ---- Format de l'heure ---------------------------------------------------- */
/* Format d'heure de la locale (nl_langinfo(T_FMT)) en 12 h (%I, %l, %r) ? */
int timefmt_is_12h(const char *t_fmt);
/* Format de date de la locale (nl_langinfo(D_FMT)) avec le mois avant le jour (États-Unis) ? */
int datefmt_month_first(const char *d_fmt);
/* « 20:30 » ou « 8:30 PM ». */
void fmt_hm(int h, int m, int twelve, char *out, size_t cap);

/* ---- Tailles prédéfinies de l'image (touche T) ---------------------------- */
typedef struct { char label[24]; int w, h; } SizePreset;
/* « 1080p, 720p, 1280x720 » (virgule, point-virgule ou espace ; « × » accepté) : 1080p = 1920×1080 (16:9,
   largeur paire).  Tailles hors 64…8192 ignorées.  Renvoie le nombre de tailles (≤ max). */
int parse_sizes(const char *s, SizePreset *out, int max);

#endif
