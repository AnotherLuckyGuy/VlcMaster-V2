/*
 * HomeRun Player — lecteur TV pour HDHomeRun (Win32 + libVLC)
 * By Popov ©2026 (anciennement « VLC Master »).
 *
 * ── Vue d'ensemble ─────────────────────────────────────────────────────────
 * Programme Win32 en C, un seul .exe lié statiquement.  La vidéo est dessinée
 * DANS la fenêtre par libVLC (libvlc.dll chargée dynamiquement : il suffit d'un
 * VLC 3.x 64 bits installé), ou par MPC-HC / MPC-BE incrusté (mpc.h).
 *
 * ── Fichiers ───────────────────────────────────────────────────────────────
 *   vlcmaster.c   fenêtre principale, lecture, liste des chaînes, HUD, barre de
 *                 commandes, plein écran / bordure fine / tailles, Paramètres,
 *                 point d'entrée.  Inclut les modules ci-dessous (une seule
 *                 unité de compilation : tout est « static »).
 *   libvlc_dyn.h  signatures libVLC 3.x résolues avec GetProcAddress.
 *   lang.h        TR() : traduction des textes (table lang_table.h, 6 langues).
 *   guide_data.h  guide TV : mini-lecteur JSON, téléchargement (SiliconDust).
 *   guide_ui.h    fenêtre Guide TV (grille horaire).
 *   mpc.h         moteurs MPC-HC / MPC-BE (API /slave) + interface commune Eng*().
 *   timeshift.h   pause en différé : serveur local qui garde le direct en mémoire (option).
 *   ac4.h         son AC-4 des chaînes ATSC 3.0 : relais ffmpeg (téléchargé, vérifié) vers libVLC (option).
 *   sched.h       enregistrements programmés depuis le guide (l'appli doit rester ouverte).
 *   record.h      enregistrement (copie du flux en .ts) + fenêtre Enregistrements.
 *   pip.h         image dans l'image (second lecteur libVLC).
 *   tracks.h      langues audio et sous-titres.
 *   discover.h    bouton « Détecter » : HDHomeRun du réseau local (UDP 65001).
 *   xmltv.h       guide XMLTV au choix (.xml, .gz, .zip), relié aux chaînes par nom.
 *   tuner.h       infos du HDHomeRun, firmware, scan des chaînes.
 *   update.h      vérification des nouvelles versions + bandeau.
 *
 * ── Threads et messages ────────────────────────────────────────────────────
 * L'interface tourne dans le thread principal.  Tout ce qui peut bloquer est
 * fait dans un thread qui renvoie son résultat par PostMessage :
 *   VlcWorker        libVLC (ouvrir / arrêter, image principale et PIP) ;
 *                    événements → WM_APP_VLCEVENT / WM_APP_PIPEVENT
 *   PlaylistThread   playlist M3U                → WM_APP_PLAYLIST
 *   GuideThread      guide TV                    → WM_APP_GUIDE
 *   XmlGuideThread   guide XMLTV                 → WM_APP_GUIDE
 *   RecThread        un par enregistrement       → WM_APP_REC (fin)
 *   TunerInfoThread / ScanThread  tuner          → WM_APP_TUNER / WM_APP_SCAN
 *   UpdThread        nouvelle version            → WM_APP_UPD
 * Les demandes au thread libVLC passent par g_req / g_req2 (section critique +
 * événement) : un zapping rapide ne garde que la dernière chaîne demandée.
 *
 * ── Réglages ───────────────────────────────────────────────────────────────
 * Structure C, lue / écrite dans HomeRunPlayer.ini (UTF-16) à côté de l'exe ou
 * dans %APPDATA%\HomeRunPlayer.  Les chaînes sont repérées par un hachage de leur
 * URL (noms personnalisés, masquage, ordre).
 */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <wininet.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "libvlc_dyn.h"

#define APP_NAME L"HomeRun Player"
#ifndef DEFAULT_PLAYLIST        /* adresse proposée au premier lancement (remplaçable pour les tests) */
#define DEFAULT_PLAYLIST L"http://192.168.1.90/lineup.m3u"
#endif
#ifndef APP_VER                 /* version du player (comparée aux releases GitHub) */
#define APP_VER  L"3.12.1"
#endif
#define INI_NAME L"HomeRunPlayer"

/* ------------------------------------------------------------------ */
/* Identifiants                                                        */
/* ------------------------------------------------------------------ */
enum { WM_APP_VLCREADY = WM_APP + 1, WM_APP_VLCEVENT, WM_APP_PLAYLIST, WM_APP_WORKERDONE, WM_APP_GUIDE, WM_APP_REC, WM_APP_PIPEVENT, WM_APP_TUNER, WM_APP_SCAN, WM_APP_UPD, WM_APP_DISC, WM_APP_AC4DL };
enum { TMR_FS = 1, TMR_DIGITS, TMR_RETRY, TMR_REPLAY, TMR_FORCEQUIT, TMR_FLASH, TMR_SIZE, TMR_HUD, TMR_GUIDE, TMR_MINUTE, TMR_REC, TMR_MPC, TMR_PIPRETRY, TMR_TRACKS, TMR_UPDCHECK, TMR_SCHED, TMR_TS, TMR_AC4 };

enum {
    IDC_HOST = 100, IDC_LIST, IDC_PREV, IDC_NEXT, IDC_PAUSE, IDC_STOP, IDC_VOL,
    IDC_MUTE, IDC_STATUS, IDC_CHANS, IDC_FULL, IDC_SETTINGS, IDC_SIZEBTN, IDC_TOPBTN, IDC_GUIDEBTN, IDC_RECBTN, IDC_RECLIST, IDC_PIPBTN, IDC_LANGBTN,
    IDC_VLCDL, IDC_VLCRETRY,                     /* boutons de la zone vidéo quand VLC est introuvable */
    IDC_GROUP,                                   /* filtre par groupe (group-title) au-dessus de la liste */
    IDC_PLAYLIST,                                /* choix de la playlist mémorisée, au-dessus de la liste */

    IDS_URL = 200, IDS_URLBROWSE, IDS_RELOAD, IDS_CACHE, IDS_CACHESPIN, IDS_HW,
    IDS_DEINT, IDS_ASPECT, IDS_DELAY, IDS_DELAYSPIN, IDS_TOPMOST, IDS_RESUME,
    IDS_AUTOPLAY, IDS_SHOWLIST, IDS_VLCDIR, IDS_VLCBROWSE, IDS_LV, IDS_UP,
    IDS_DOWN, IDS_RENAME, IDS_ORIGNAME, IDS_SHOWALL, IDS_CLOSE,
    IDS_THIN, IDS_THINBAR, IDS_SIZES, IDS_HUD, IDS_HUDSPIN, IDS_GUIDE,
    IDS_RECDIR, IDS_RECBROWSE, IDS_RECMARGIN, IDS_RECMARGINSPIN,
    IDS_ENGINE, IDS_MPCPATH, IDS_MPCBROWSE, IDS_TAB, IDS_LANG, IDS_PIPPOS, IDS_PIPSIZE, IDS_PIPSIZESPIN, IDS_SCAN, IDS_TUNERPAGE, IDS_UPDCHK, IDS_UPDNOW, IDS_TIMESHIFT, IDS_VLCDL, IDS_DETECT,
    IDS_PLSEL, IDS_PLNAME, IDS_EPG, IDS_EPGBROWSE,
    IDS_AC4, IDS_AC4DL, IDS_TIMEFMT,

    IDM_PLAY = 300, IDM_RENAME, IDM_HIDE, IDM_SHOWWEB,
    IDM_ASPECT0 = 400, IDM_DEINT0 = 450,
    IDM_SIZEDEF = 499, IDM_SIZE0 = 500, IDM_THIN = 600, IDM_MINIMIZE, IDM_QUIT, IDM_GUIDE, IDM_TSLIVE,
    IDM_RECEND = 650, IDM_RECINF, IDM_RECCH, IDM_RECDUR0 = 660, IDM_RECSTOP0 = 670,
    IDM_PIPCH = 900, IDM_PIPSWAP, IDM_PIPOFF, IDM_PIPSOUND, IDM_PIPTOGGLE, IDM_PIPSNDMAIN, IDM_PIPSNDPIP, IDM_PIPPOS0 = 910, IDM_PIPSIZE0 = 920,
    IDM_AUD0 = 930, IDM_SPU0 = 970
};

/* ------------------------------------------------------------------ */
/* Options                                                             */
/* ------------------------------------------------------------------ */
typedef struct { const wchar_t *label; const char *val; } Opt;

static const Opt HW_OPTS[] = {
    { L"Automatique",                 "any"     },
    { L"Désactivé (logiciel)",        "none"    },
    { L"Direct3D 11 (D3D11VA)",       "d3d11va" },
    { L"DXVA 2",                      "dxva2"   },
};
static const Opt DEINT_OPTS[] = {
    { L"Désactivé",          NULL      },
    { L"Yadif",              "yadif"   },
    { L"Yadif 2x (fluide)",  "yadif2x" },
    { L"Bob",                "bob"     },
    { L"Linéaire",           "linear"  },
    { L"Mélange",            "blend"   },
    { L"Moyenne",            "mean"    },
    { L"Rejet",              "discard" },
    { L"X",                  "x"       },
    { L"Phosphore",          "phosphor"},
    { L"Film NTSC (IVTC)",   "ivtc"    },
};
static const Opt ASPECT_OPTS[] = {
    { L"Par défaut", NULL      },
    { L"16:9",       "16:9"    },
    { L"4:3",        "4:3"     },
    { L"16:10",      "16:10"   },
    { L"21:9",       "21:9"    },
    { L"2.35:1",     "235:100" },
    { L"5:4",        "5:4"     },
    { L"1:1",        "1:1"     },
};
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* ------------------------------------------------------------------ */
/* Données                                                             */
/* ------------------------------------------------------------------ */
typedef struct {
    wchar_t name[128];      /* nom affiché (renommable)      */
    wchar_t orig[128];      /* nom issu de la playlist       */
    wchar_t num[16];        /* numéro de chaîne (m3u)        */
    char    url[1024];      /* MRL UTF-8                     */
    unsigned long long key; /* hash de l'URL (persistance)   */
    int hidden, order, src;
    wchar_t group[64];      /* group-title de la playlist (pays, thème…), vide si aucun */
    int web;                /* lien de page web (YouTube, Dailymotion, Twitch) : souvent illisible */
    char    tvgId[64];      /* tvg-id de la playlist (identifiant XMLTV)       */
    wchar_t ctry[16];       /* tvg-country (« FR », « FR;BE »…)                 */
    wchar_t tvgName[64];    /* tvg-name de la playlist                         */
    int gi;                 /* index de la chaîne du guide (GuideMap), -1 si aucune */
} Channel;

#define NPL 5               /* playlists mémorisées (Paramètres › Source, menu au-dessus de la liste) */

static struct {
    wchar_t playlist[2048];                  /* playlist active (= plUrl[plCur]) */
    wchar_t plName[NPL][48], plUrl[NPL][2048], plEpg[NPL][1024];   /* nom, adresse, guide XMLTV */
    unsigned long long plLast[NPL]; int plCur;                    /* dernière chaîne de chacune */
    wchar_t plGroup[NPL][64];                                     /* groupe affiché de chacune */
    wchar_t vlcdir[MAX_PATH];
    int caching, hw, deint, aspect, delay, volume, muted;
    int timeshift;                           /* pause en différé (timeshift.h) */
    int ac4;                                 /* son AC-4 des chaînes ATSC 3.0 par ffmpeg (ac4.h) */
    wchar_t group[64]; int showWeb;          /* filtre de la liste : groupe choisi (vide = tous), liens web */
    int topmost, resume, autoplay, showlist;
    int thin, thinHideBar, sizeIdx, hudSecs;
    int guide; RECT guiderc;
    wchar_t recdir[MAX_PATH]; int recMargin; RECT recrc;
    int engine; wchar_t mpcPath[MAX_PATH];
    int lang;
    int timefmt;                             /* format de l'heure : 0 = celui de Windows, 1 = 24 h, 2 = 12 h */
    int pip, pipCorner, pipSize; unsigned long long pipKey;
    wchar_t prefAudio[64], prefSpu[64];      /* langue audio / sous-titres mémorisées */
    int updCheck; wchar_t updSkip[32];        /* mises à jour du player */
    wchar_t sizes[256];
    unsigned long long lastkey;
    RECT mainrc; int mainmax; RECT setrc;
} C;

#include "lang.h"

static HINSTANCE g_hi;
static wchar_t   g_ini[MAX_PATH], g_exedir[MAX_PATH];

static HWND  g_hud;
static HWND  g_main, g_host, g_list, g_status, g_vol, g_tip, g_set;
static HFONT g_font, g_fontBig, g_fontSmall;
static UINT  g_dpi = 96;

static Channel *g_ch;  static int g_nch;
static int     *g_vis; static int g_nvis;
static int      g_cur = -1;
static LONG     g_plGen;

/* état lecture */
static int     g_vlcState;          /* 0 = chargement, 1 = prêt, -1 = échec */
static int     g_workerAlive, g_quitting, g_restart;
static wchar_t g_vlcInfo[512];
static wchar_t g_vlcDirReq[MAX_PATH];
static int     g_playing, g_paused, g_userStopped, g_retries, g_everPlayed;
static int     g_mediaUp, g_failStop;           /* failStop : arrêt demandé après un échec (efface l'image figée) */                      /* le média demandé a commencé à s'ouvrir (arrêt inattendu = panne) */   /* everPlayed : image reçue depuis le zapping */
static wchar_t g_state[96], g_size[48], g_hostMsg[512], g_flash[96];
static DWORD   g_flashUntil;
static int     g_full, g_fsBar; static DWORD g_fsLastNear; static WINDOWPLACEMENT g_wpPrev;
static wchar_t g_digits[8];
static int     g_menuCh = -1;
static RECT    g_sizeMoveRc;
static int     g_fileMode;                     /* lecture d'un enregistrement */
static wchar_t g_file[MAX_PATH], g_fileTitle[256];

/* thread VLC */
static libvlc_instance_t     *g_inst;
static libvlc_media_player_t *g_mp;
static CRITICAL_SECTION       g_cs;
static HANDLE                 g_wake;
static struct { int has, stop, quit, caching; char url[1024]; char hw[16]; } g_req;

/* PIP (pip.h) : second lecteur libVLC et son état */
static libvlc_media_player_t *g_mp2;
static struct { int has, stop, caching; char url[1024]; char hw[16]; } g_req2;
static HWND    g_pip, g_pipVid;
static int     g_pipOn, g_pipCh = -1, g_pipActive, g_pipPlaying, g_pipRetries;
static wchar_t g_pipState[96], g_pipMsg[200];
static HWND    g_banner; static int g_bannerOn;     /* bandeau « nouvelle version » (update.h) */
static int PipHasSound(void) { return g_pipOn && g_pipActive && g_pipCh >= 0; }
static int HudCh(void)       { return PipHasSound() ? g_pipCh : g_cur; }     /* image qui a le son */

/* fenêtre paramètres */
static struct {
    HWND hdr[5], line[5];
    HWND lblUrl, url, urlBr, reload, detect;
    HWND lblPl, plSel, lblPlName, plName, lblEpg, epg, epgBr;      /* playlists mémorisées, guide XMLTV */
    HWND lblCache, cache, cacheSp, lblHw, hw, lblDeint, deint, lblAsp, aspect, lblDelay, delay, delaySp;
    HWND topmost, resume, autoplay, showlist;
    HWND thin, thinbar, lblSizes, sizes, lblHud, hud, hudSp;
    HWND guideChk, guideInfo;
    HWND lblRec, recdir, recBr, lblMargin, margin, marginSp;
    HWND lblVlc, vlcdir, vlcBr, vlcInfo, vlcDl;
    HWND lblEng, engine, lblMpc, mpcPath, mpcBr;
    HWND tab, lblLang, lang, lblTime, timeFmt;
    HWND lblPipPos, pipPos, lblPipSize, pipSize, pipSizeSp;
    HWND tunerInfo, scanBtn, tunerPage, scanInfo;
    HWND updChk, updNow, updInfo;
    HWND timeshift, tsInfo;
    HWND ac4Chk, ac4Dl, ac4Info;                                  /* son ATSC 3.0 (ac4.h) */
    HWND lv, up, down, rename, orig, showall, hint, close;
} U;
static HFONT g_sfont, g_sfontBold;
static UINT  g_sdpi = 96;
static int   g_setInit, g_lvFilling, g_setPage;

static int S(int v)  { return MulDiv(v, (int)g_dpi, 96); }
static int SS(int v) { return MulDiv(v, (int)g_sdpi, 96); }

/* ------------------------------------------------------------------ */
/* Utilitaires                                                         */
/* ------------------------------------------------------------------ */
static void Utf8ToW(const char *s, wchar_t *out, int cap)
{
    UINT cp = CP_UTF8;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (n <= 0) { cp = CP_ACP; n = MultiByteToWideChar(CP_ACP, 0, s, -1, NULL, 0); }
    if (n <= 0) { out[0] = 0; return; }
    wchar_t *tmp = (n <= cap) ? out : (wchar_t *)malloc((size_t)n * sizeof(wchar_t));
    if (!tmp) { out[0] = 0; return; }
    MultiByteToWideChar(cp, 0, s, -1, tmp, n);
    if (tmp != out) { wcsncpy(out, tmp, (size_t)cap - 1); out[cap - 1] = 0; free(tmp); }
}

/* Conversion UTF-16 (Windows) → UTF-8 (libVLC, URL) ; tronque proprement à cap octets. */
static void WToUtf8(const wchar_t *s, char *out, int cap)
{
    if (!WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, NULL, NULL)) out[0] = 0;
}

/* Hachage FNV-1a 64 bits d'une URL : clé stable d'une chaîne dans l'INI (nom, masquage, ordre). */
static unsigned long long Fnv(const char *s)
{
    unsigned long long h = 1469598103934665603ULL;
    while (*s) { h ^= (unsigned char)*s++; h *= 1099511628211ULL; }
    return h;
}

/* Heure « hh:mm » selon le réglage : format de Windows (ex. « 8:30 PM » aux États-Unis, « 20:30 » en
   France), 24 h imposé, ou 12 h imposé (AM / PM). */
static void FmtTimeST(const SYSTEMTIME *s, wchar_t *o, int cap)
{
    if (C.timefmt == 2) {
        unsigned h = s->wHour % 12; if (!h) h = 12;
        swprintf(o, (size_t)cap, L"%u:%02u %ls", h, s->wMinute, s->wHour < 12 ? L"AM" : L"PM");
        return;
    }
    if (C.timefmt == 0 && GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, s, NULL, o, cap) > 0) return;
    swprintf(o, (size_t)cap, L"%02u:%02u", s->wHour, s->wMinute);
}

/* Le format de date de Windows met-il le mois avant le jour (États-Unis : 12/31) ? */
static int MonthFirst(void)
{
    wchar_t f[80] = L"";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SSHORTDATE, f, 80);
    const wchar_t *m = wcschr(f, L'M'), *d = wcschr(f, L'd');
    return m && d && m < d;
}
/* Jour et mois courts dans l'ordre de Windows : « 02/12 » (France) ou « 12/02 » (États-Unis). */
static unsigned DmA(const SYSTEMTIME *s) { return MonthFirst() ? s->wMonth : s->wDay; }
static unsigned DmB(const SYSTEMTIME *s) { return MonthFirst() ? s->wDay : s->wMonth; }

/* Date courte de Windows (ex. « 12/31/2026 », « 31/12/2026 ») suivie de l'heure. */
static void FmtDateTimeST(const SYSTEMTIME *s, wchar_t *o, int cap)
{
    wchar_t d[24], t[16];
    if (GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, s, NULL, d, 24, NULL) <= 0)
        swprintf(d, 24, L"%02u/%02u/%04u", s->wDay, s->wMonth, s->wYear);
    FmtTimeST(s, t, 16);
    swprintf(o, (size_t)cap, L"%ls  %ls", d, t);
}

/* Retire les espaces en début et en fin de chaîne (sur place). */
static void TrimW(wchar_t *s)
{
    wchar_t *p = s; while (*p == L' ' || *p == L'\t' || *p == L'"') p++;
    if (p != s) memmove(s, p, (wcslen(p) + 1) * sizeof(wchar_t));
    size_t n = wcslen(s);
    while (n && (s[n-1] == L' ' || s[n-1] == L'\t' || s[n-1] == L'"')) s[--n] = 0;
    if (n > 3 && s[n-1] == L'\\') s[--n] = 0;   /* « C:\VLC\ » -> « C:\VLC » */
}

/* Police Segoe UI de la taille donnée (en points) pour un DPI donné. */
static HFONT MakeFont(UINT dpi, int pt, int weight)
{
    return CreateFontW(-MulDiv(pt, (int)dpi, 72), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, L"Segoe UI");
}

static BOOL CALLBACK SetFontProc(HWND h, LPARAM f) { SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE); return TRUE; }

/* Crée un contrôle enfant visible (bouton, liste, zone de texte…) avec son identifiant. */
static HWND Mk(HWND parent, const wchar_t *cls, const wchar_t *txt, DWORD style, DWORD ex, int id)
{
    return CreateWindowExW(ex, cls, txt, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                           parent, (HMENU)(INT_PTR)id, g_hi, NULL);
}

/* Boîte « Ouvrir un fichier » ; renvoie 1 et le chemin dans out si l'utilisateur valide. */
static int PickFile(HWND owner, const wchar_t *filter, const wchar_t *title, wchar_t *out, int cap)
{
    OPENFILENAMEW o; memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = owner; o.lpstrFilter = filter;
    o.lpstrFile = out; o.nMaxFile = (DWORD)cap; o.lpstrTitle = title;
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_EXPLORER | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&o);
}

/* ------------------------------------------------------------------ */
/* Configuration (INI UTF-16, portable à côté de l'exe ou %APPDATA%)  */
/* ------------------------------------------------------------------ */
static int TryCreateIni(const wchar_t *path)
{
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
        HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (f == INVALID_HANDLE_VALUE) return 0;
        CloseHandle(f); return 1;
    }
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    static const BYTE bom[2] = { 0xFF, 0xFE };  /* => WritePrivateProfile écrit en Unicode */
    DWORD wr; WriteFile(f, bom, 2, &wr, NULL); CloseHandle(f);
    return 1;
}

/* Choisit le fichier de réglages : HomeRunPlayer.ini à côté de l'exe, sinon dans %APPDATA%. Reprend un
   ancien VlcMaster.ini. */
static void InitIniPath(void)
{
    /* Reprise automatique des réglages de l'ancienne version (VlcMaster.ini). */
    wchar_t old[MAX_PATH];
    swprintf(g_ini, MAX_PATH, L"%ls\\" INI_NAME L".ini", g_exedir);
    swprintf(old, MAX_PATH, L"%ls\\VlcMaster.ini", g_exedir);
    if (GetFileAttributesW(g_ini) == INVALID_FILE_ATTRIBUTES) CopyFileW(old, g_ini, TRUE);
    if (TryCreateIni(g_ini)) return;
    wchar_t app[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH)) {
        wchar_t dir[MAX_PATH]; swprintf(dir, MAX_PATH, L"%ls\\" INI_NAME, app);
        CreateDirectoryW(dir, NULL);
        swprintf(g_ini, MAX_PATH, L"%ls\\" INI_NAME L".ini", dir);
        swprintf(old, MAX_PATH, L"%ls\\VlcMaster\\VlcMaster.ini", app);
        if (GetFileAttributesW(g_ini) == INVALID_FILE_ATTRIBUTES) CopyFileW(old, g_ini, TRUE);
        TryCreateIni(g_ini);
    }
}

/* Lit un entier dans l'INI (valeur par défaut si absent). */
static int IniInt(const wchar_t *sec, const wchar_t *k, int def)
{
    wchar_t b[32];
    GetPrivateProfileStringW(sec, k, L"", b, 32, g_ini);
    return b[0] ? _wtoi(b) : def;
}
/* Écrit un entier dans l'INI. */
static void IniPutInt(const wchar_t *sec, const wchar_t *k, int v)
{
    wchar_t b[32]; swprintf(b, 32, L"%d", v); WritePrivateProfileStringW(sec, k, b, g_ini);
}
/* Lit un rectangle « gauche,haut,droite,bas » (position d'une fenêtre) dans l'INI. */
static void IniRect(const wchar_t *k, RECT *r)
{
    wchar_t b[96]; long a, t, w, h;
    GetPrivateProfileStringW(L"Fenetres", k, L"", b, 96, g_ini);
    if (swscanf(b, L"%ld,%ld,%ld,%ld", &a, &t, &w, &h) == 4) SetRect(r, a, t, w, h);
    else SetRectEmpty(r);
}
/* Écrit un rectangle (position d'une fenêtre) dans l'INI. */
static void IniPutRect(const wchar_t *k, const RECT *r)
{
    wchar_t b[96]; swprintf(b, 96, L"%ld,%ld,%ld,%ld", r->left, r->top, r->right, r->bottom);
    WritePrivateProfileStringW(L"Fenetres", k, b, g_ini);
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Charge tous les réglages (structure C) depuis l'INI, avec bornes et valeurs par défaut. */
static void LoadConfig(void)
{
    GetPrivateProfileStringW(L"General", L"Playlist", DEFAULT_PLAYLIST, C.playlist, 2048, g_ini);
    GetPrivateProfileStringW(L"General", L"VlcDir", L"", C.vlcdir, MAX_PATH, g_ini);
    GetPrivateProfileStringW(L"General", L"CheminMPC", L"", C.mpcPath, MAX_PATH, g_ini);
    C.engine   = Clamp(IniInt(L"Lecture", L"Moteur", 0), 0, 2);
    C.lang     = IniInt(L"Interface", L"Langue", -1);
    C.timefmt  = Clamp(IniInt(L"Interface", L"FormatHeure", 0), 0, 2);
    C.pip       = IniInt(L"Interface", L"PIP", 0) != 0;
    C.updCheck  = IniInt(L"Interface", L"VerifierMAJ", 1) != 0;
    GetPrivateProfileStringW(L"General", L"MajIgnoree", L"", C.updSkip, 32, g_ini);
    GetPrivateProfileStringW(L"Lecture", L"LangueAudio", L"", C.prefAudio, 64, g_ini);
    GetPrivateProfileStringW(L"Lecture", L"SousTitres", L"", C.prefSpu, 64, g_ini);
    C.pipCorner = Clamp(IniInt(L"Interface", L"PIPPosition", 3), 0, 3);
    C.pipSize   = Clamp(IniInt(L"Interface", L"PIPTaille", 30), 15, 50);
    { wchar_t pk[32]; GetPrivateProfileStringW(L"General", L"DernierePIP", L"0", pk, 32, g_ini); C.pipKey = wcstoull(pk, NULL, 16); }
    if (C.lang < 0 || C.lang >= L_COUNT) C.lang = LangFromSystem();
    C.caching  = Clamp(IniInt(L"Lecture", L"Cache", 1000), 0, 20000);
    C.hw       = Clamp(IniInt(L"Lecture", L"Decodage", 0), 0, COUNT(HW_OPTS) - 1);
    C.deint    = Clamp(IniInt(L"Lecture", L"Desentrelacement", 1), 0, COUNT(DEINT_OPTS) - 1);
    C.aspect   = Clamp(IniInt(L"Lecture", L"Format", 0), 0, COUNT(ASPECT_OPTS) - 1);
    C.delay    = Clamp(IniInt(L"Lecture", L"SynchroAudio", 0), -10000, 10000);
    C.volume   = Clamp(IniInt(L"Lecture", L"Volume", 100), 0, 150);
    C.muted    = IniInt(L"Lecture", L"Muet", 0) != 0;
    C.timeshift = IniInt(L"Lecture", L"PauseDifferee", 0) != 0;
    C.ac4       = IniInt(L"Lecture", L"SonAC4", 0) != 0;
    GetPrivateProfileStringW(L"Interface", L"Groupe", L"", C.group, 64, g_ini);
    C.showWeb  = IniInt(L"Interface", L"LiensWeb", 0) != 0;
    C.topmost  = IniInt(L"Interface", L"PremierPlan", 0) != 0;
    C.resume   = IniInt(L"Interface", L"Reprendre", 1) != 0;
    C.autoplay = IniInt(L"Interface", L"LectureAuto", 1) != 0;
    C.showlist = IniInt(L"Interface", L"ListeChaines", 1) != 0;
    C.thin     = IniInt(L"Interface", L"BordureFine", 0) != 0;
    C.thinHideBar = IniInt(L"Interface", L"BarreAutoMasquee", 1) != 0;
    C.sizeIdx  = IniInt(L"Fenetres", L"TailleIdx", -1);
    C.hudSecs  = Clamp(IniInt(L"Interface", L"HudSecondes", 3), 0, 60);
    C.guide    = IniInt(L"Interface", L"GuideTV", 1) != 0;
    IniRect(L"Guide", &C.guiderc);
    GetPrivateProfileStringW(L"Enregistrement", L"Dossier", L"", C.recdir, MAX_PATH, g_ini);
    C.recMargin = Clamp(IniInt(L"Enregistrement", L"MargeFin", 2), 0, 60);
    IniRect(L"Enregistrements", &C.recrc);
    GetPrivateProfileStringW(L"Fenetres", L"Tailles", L"1080p, 720p, 480p, 240p", C.sizes, 256, g_ini);
    C.mainmax  = IniInt(L"Fenetres", L"PrincipaleMax", 0) != 0;
    wchar_t b[32]; GetPrivateProfileStringW(L"General", L"Derniere", L"0", b, 32, g_ini);
    C.lastkey = wcstoull(b, NULL, 16);
    IniRect(L"Principale", &C.mainrc);
    IniRect(L"Parametres2", &C.setrc);

    /* Playlists mémorisées ; un ancien INI (une seule playlist) devient la playlist 1. */
    wchar_t act[8]; GetPrivateProfileStringW(L"Playlists", L"Active", L"", act, 8, g_ini);
    for (int i = 0; i < NPL; i++) {
        wchar_t k[16], v[32];
        swprintf(k, 16, L"Nom%d", i + 1);   GetPrivateProfileStringW(L"Playlists", k, L"", C.plName[i], 48, g_ini);
        swprintf(k, 16, L"Url%d", i + 1);   GetPrivateProfileStringW(L"Playlists", k, L"", C.plUrl[i], 2048, g_ini);
        swprintf(k, 16, L"Guide%d", i + 1); GetPrivateProfileStringW(L"Playlists", k, L"", C.plEpg[i], 1024, g_ini);
        swprintf(k, 16, L"Derniere%d", i + 1); GetPrivateProfileStringW(L"Playlists", k, L"0", v, 32, g_ini);
        C.plLast[i] = wcstoull(v, NULL, 16);
        swprintf(k, 16, L"Groupe%d", i + 1); GetPrivateProfileStringW(L"Playlists", k, L"", C.plGroup[i], 64, g_ini);
    }
    if (!act[0]) { C.plCur = 0; wcscpy(C.plUrl[0], C.playlist); C.plLast[0] = C.lastkey; wcscpy(C.plGroup[0], C.group); }
    else {
        C.plCur = Clamp(_wtoi(act), 0, NPL - 1);
        wcscpy(C.playlist, C.plUrl[C.plCur]);
        C.lastkey = C.plLast[C.plCur];
        wcscpy(C.group, C.plGroup[C.plCur]);
    }
}

/* Enregistre tous les réglages (structure C) dans l'INI. */
static void SaveConfig(void)
{
    WritePrivateProfileStringW(L"General", L"Playlist", C.playlist, g_ini);
    wcscpy(C.plUrl[C.plCur], C.playlist); C.plLast[C.plCur] = C.lastkey; wcscpy(C.plGroup[C.plCur], C.group);
    IniPutInt(L"Playlists", L"Active", C.plCur);
    for (int i = 0; i < NPL; i++) {
        wchar_t k[16], v[32];
        swprintf(k, 16, L"Nom%d", i + 1);   WritePrivateProfileStringW(L"Playlists", k, C.plName[i], g_ini);
        swprintf(k, 16, L"Url%d", i + 1);   WritePrivateProfileStringW(L"Playlists", k, C.plUrl[i], g_ini);
        swprintf(k, 16, L"Guide%d", i + 1); WritePrivateProfileStringW(L"Playlists", k, C.plEpg[i], g_ini);
        swprintf(k, 16, L"Derniere%d", i + 1); swprintf(v, 32, L"%016llx", C.plLast[i]);
        WritePrivateProfileStringW(L"Playlists", k, v, g_ini);
        swprintf(k, 16, L"Groupe%d", i + 1); WritePrivateProfileStringW(L"Playlists", k, C.plGroup[i], g_ini);
    }
    WritePrivateProfileStringW(L"General", L"VlcDir", C.vlcdir, g_ini);
    WritePrivateProfileStringW(L"General", L"CheminMPC", C.mpcPath, g_ini);
    IniPutInt(L"Lecture", L"Moteur", C.engine);
    IniPutInt(L"Interface", L"Langue", C.lang);
    IniPutInt(L"Interface", L"FormatHeure", C.timefmt);
    IniPutInt(L"Interface", L"PIP", C.pip);
    IniPutInt(L"Interface", L"VerifierMAJ", C.updCheck);
    WritePrivateProfileStringW(L"General", L"MajIgnoree", C.updSkip, g_ini);
    WritePrivateProfileStringW(L"Lecture", L"LangueAudio", C.prefAudio, g_ini);
    WritePrivateProfileStringW(L"Lecture", L"SousTitres", C.prefSpu, g_ini);
    IniPutInt(L"Interface", L"PIPPosition", C.pipCorner);
    IniPutInt(L"Interface", L"PIPTaille", C.pipSize);
    { wchar_t pk[32]; swprintf(pk, 32, L"%016llx", C.pipKey); WritePrivateProfileStringW(L"General", L"DernierePIP", pk, g_ini); }
    wchar_t b[32]; swprintf(b, 32, L"%016llx", C.lastkey);
    WritePrivateProfileStringW(L"General", L"Derniere", b, g_ini);
    IniPutInt(L"Lecture", L"Cache", C.caching);
    IniPutInt(L"Lecture", L"Decodage", C.hw);
    IniPutInt(L"Lecture", L"Desentrelacement", C.deint);
    IniPutInt(L"Lecture", L"Format", C.aspect);
    IniPutInt(L"Lecture", L"SynchroAudio", C.delay);
    IniPutInt(L"Lecture", L"Volume", C.volume);
    IniPutInt(L"Lecture", L"Muet", C.muted);
    IniPutInt(L"Lecture", L"PauseDifferee", C.timeshift);
    IniPutInt(L"Lecture", L"SonAC4", C.ac4);
    WritePrivateProfileStringW(L"Interface", L"Groupe", C.group, g_ini);
    IniPutInt(L"Interface", L"LiensWeb", C.showWeb);
    IniPutInt(L"Interface", L"PremierPlan", C.topmost);
    IniPutInt(L"Interface", L"Reprendre", C.resume);
    IniPutInt(L"Interface", L"LectureAuto", C.autoplay);
    IniPutInt(L"Interface", L"ListeChaines", C.showlist);
    IniPutInt(L"Interface", L"BordureFine", C.thin);
    IniPutInt(L"Interface", L"BarreAutoMasquee", C.thinHideBar);
    IniPutInt(L"Fenetres", L"TailleIdx", C.sizeIdx);
    IniPutInt(L"Interface", L"HudSecondes", C.hudSecs);
    IniPutInt(L"Interface", L"GuideTV", C.guide);
    if (!IsRectEmpty(&C.guiderc)) IniPutRect(L"Guide", &C.guiderc);
    WritePrivateProfileStringW(L"Enregistrement", L"Dossier", C.recdir, g_ini);
    IniPutInt(L"Enregistrement", L"MargeFin", C.recMargin);
    if (!IsRectEmpty(&C.recrc)) IniPutRect(L"Enregistrements", &C.recrc);
    WritePrivateProfileStringW(L"Fenetres", L"Tailles", C.sizes, g_ini);
    IniPutInt(L"Fenetres", L"PrincipaleMax", C.mainmax);
    if (!IsRectEmpty(&C.mainrc)) IniPutRect(L"Principale", &C.mainrc);
    if (!IsRectEmpty(&C.setrc))  IniPutRect(L"Parametres2", &C.setrc);
}

/* Noms, masquage et ordre des chaînes, indexés par hash d'URL. */
static int CmpU64(const void *a, const void *b)
{
    unsigned long long x = *(const unsigned long long *)a, y = *(const unsigned long long *)b;
    return x < y ? -1 : x > y;
}

/* Réécrit une section [Noms] / [Masquees] / [Ordre] : les entrées des chaînes de la playlist
   courante sont remplacées par cur (« clé=valeur\0… », fin en end), celles des autres playlists
   mémorisées sont gardées. */
static void MergeSection(const wchar_t *sec, const wchar_t *cur, const wchar_t *end)
{
    unsigned long long *keys = (unsigned long long *)malloc(sizeof *keys * (size_t)(g_nch ? g_nch : 1));
    DWORD cap = 1 << 16, n;
    wchar_t *old = NULL;
    for (;;) {                                   /* section actuelle, agrandie si besoin */
        free(old); old = (wchar_t *)malloc(cap * sizeof(wchar_t));
        if (!old) break;
        n = GetPrivateProfileSectionW(sec, old, cap, g_ini);
        if (n < cap - 2) break;
        cap *= 4;
    }
    size_t curLen = (size_t)(end - cur), oldLen = old ? wcslen(old) : 0;
    wchar_t *out = (wchar_t *)malloc((curLen + cap + 2) * sizeof(wchar_t));
    if (!keys || !old || !out) {
        free(keys); free(old); free(out);
        WritePrivateProfileSectionW(sec, cur, g_ini);
        return;
    }
    (void)oldLen;
    for (int i = 0; i < g_nch; i++) keys[i] = g_ch[i].key;
    qsort(keys, (size_t)g_nch, sizeof *keys, CmpU64);
    wchar_t *o = out;
    for (const wchar_t *p = old; *p; p += wcslen(p) + 1) {
        unsigned long long k = wcstoull(p, NULL, 16);
        if (bsearch(&k, keys, (size_t)g_nch, sizeof *keys, CmpU64)) continue;   /* chaîne de cette playlist */
        size_t l = wcslen(p) + 1; memcpy(o, p, l * sizeof(wchar_t)); o += l;
    }
    memcpy(o, cur, curLen * sizeof(wchar_t)); o += curLen;
    *o = 0;
    WritePrivateProfileSectionW(sec, out, g_ini);
    free(keys); free(old); free(out);
}

static void SaveChannels(void)
{
    if (!g_nch) return;
    size_t cap = (size_t)g_nch * 200 + 16;
    wchar_t *nm = (wchar_t *)calloc(cap, sizeof(wchar_t));
    wchar_t *hd = (wchar_t *)calloc(cap, sizeof(wchar_t));
    wchar_t *od = (wchar_t *)calloc(cap, sizeof(wchar_t));
    if (!nm || !hd || !od) { free(nm); free(hd); free(od); return; }
    wchar_t *pn = nm, *ph = hd, *po = od;
    for (int i = 0; i < g_nch; i++) {
        Channel *c = &g_ch[i];
        if (wcscmp(c->name, c->orig)) pn += swprintf(pn, cap - (size_t)(pn - nm), L"%016llx=%ls", c->key, c->name) + 1;
        if (c->hidden)                ph += swprintf(ph, cap - (size_t)(ph - hd), L"%016llx=1", c->key) + 1;
        po += swprintf(po, cap - (size_t)(po - od), L"%016llx=%d", c->key, i) + 1;
    }
    MergeSection(L"Noms", nm, pn);
    MergeSection(L"Masquees", hd, ph);
    MergeSection(L"Ordre", od, po);
    free(nm); free(hd); free(od);
}

/* ------------------------------------------------------------------ */
/* Playlist M3U                                                        */
/* ------------------------------------------------------------------ */
typedef struct { Channel *ch; int n; wchar_t err[256]; char tvg[1024]; } PlResult;   /* tvg : url-tvg du #EXTM3U */
typedef struct { wchar_t *src; LONG gen; } PlArg;

/* La source ressemble-t-elle à une playlist M3U (extension) plutôt qu'à un flux direct ? */
static int IsM3U(const wchar_t *s)
{
    size_t n = wcscspn(s, L"?#");
    if (n >= 5 && !_wcsnicmp(s + n - 5, L".m3u8", 5)) return 1;
    if (n >= 4 && !_wcsnicmp(s + n - 4, L".m3u", 4)) return 1;
    return 0;
}

/* Télécharge une URL (sans cache) en mémoire ; renvoie un tampon terminé par 0 à libérer, ou NULL et le
   message d'erreur. */
static char *ReadHttpEx(const wchar_t *url, size_t *len, wchar_t *err, size_t maxBytes)
{
    char *buf = NULL; size_t n = 0, cap = 0;
    HINTERNET hi = InternetOpenW(L"HomeRunPlayer/" APP_VER, INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hi) { swprintf(err, 256, TR(L"WinINet indisponible (%lu)"), GetLastError()); return NULL; }
    DWORD to = 5000;
    InternetSetOptionW(hi, INTERNET_OPTION_CONNECT_TIMEOUT, &to, sizeof to);
    InternetSetOptionW(hi, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, sizeof to);
    HINTERNET hu = InternetOpenUrlW(hi, url, NULL, 0,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
    if (!hu) {
        swprintf(err, 256, TR(L"serveur injoignable (erreur %lu)"), GetLastError());
        InternetCloseHandle(hi); return NULL;
    }
    DWORD code = 0, sz = sizeof code;
    if (HttpQueryInfoW(hu, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &sz, NULL) && code >= 400) {
        swprintf(err, 256, TR(L"réponse HTTP %lu"), code);
        InternetCloseHandle(hu); InternetCloseHandle(hi); return NULL;
    }
    for (;;) {
        if (cap - n < 16384) {
            if (cap >= maxBytes) break;
            cap = cap ? cap * 2 : 65536;
            char *nb = (char *)realloc(buf, cap + 1);
            if (!nb) break;
            buf = nb;
        }
        DWORD rd = 0;
        if (!InternetReadFile(hu, buf + n, (DWORD)(cap - n), &rd) || !rd) break;
        n += rd;
    }
    InternetCloseHandle(hu); InternetCloseHandle(hi);
    if (buf) buf[n] = 0;
    *len = n;
    return buf;
}

static char *ReadHttp(const wchar_t *url, size_t *len, wchar_t *err) { return ReadHttpEx(url, len, err, 8u << 20); }

/* Lit un fichier local en mémoire (playlist ou guide sur disque), au plus maxBytes octets. */
static char *ReadLocalEx(const wchar_t *path, size_t *len, wchar_t *err, size_t maxBytes)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { swprintf(err, 256, TR(L"Fichier introuvable : %ls"), path); return NULL; }
    LARGE_INTEGER sz; GetFileSizeEx(f, &sz);
    DWORD n = (DWORD)(sz.QuadPart > (LONGLONG)maxBytes ? (LONGLONG)maxBytes : sz.QuadPart), rd = 0;
    char *buf = (char *)malloc((size_t)n + 1);
    if (buf && ReadFile(f, buf, n, &rd, NULL)) buf[rd] = 0; else if (buf) buf[0] = 0;
    CloseHandle(f);
    *len = rd;
    return buf;
}
static char *ReadLocal(const wchar_t *path, size_t *len, wchar_t *err) { return ReadLocalEx(path, len, err, 8u << 20); }

/* Ajoute une chaîne au résultat de l'analyse de la playlist (tableau agrandi au besoin). */
/* Lien vers une page de site vidéo (pas un flux) : libVLC ne sait généralement pas le lire. */
static int IsWebLink(const char *url)
{
    static const char *hosts[] = { "youtube.com", "youtu.be", "dailymotion.com", "dai.ly", "twitch.tv" };
    char low[256]; int i = 0;
    for (; url[i] && i < 255; i++) low[i] = (char)tolower((unsigned char)url[i]);
    low[i] = 0;
    for (int k = 0; k < (int)(sizeof hosts / sizeof hosts[0]); k++) if (strstr(low, hosts[k])) return 1;
    return 0;
}

static void AddCh(PlResult *r, int *cap, const char *name, const char *num, const char *url, const char *group,
                  const char *tvgId, const char *tvgName, const char *ctry)
{
    if (r->n >= *cap) {
        int nc = *cap ? *cap * 2 : 64;
        Channel *nb = (Channel *)realloc(r->ch, (size_t)nc * sizeof(Channel));
        if (!nb) return;
        r->ch = nb; *cap = nc;
    }
    Channel *c = &r->ch[r->n];
    memset(c, 0, sizeof *c);
    strncpy(c->url, url, sizeof c->url - 1);
    Utf8ToW(name && *name ? name : url, c->orig, 128);
    wcscpy(c->name, c->orig);
    Utf8ToW(num ? num : "", c->num, 16);
    Utf8ToW(group ? group : "", c->group, 64);
    c->web = IsWebLink(url);
    strncpy(c->tvgId, tvgId ? tvgId : "", sizeof c->tvgId - 1);
    Utf8ToW(tvgName ? tvgName : "", c->tvgName, 64);
    Utf8ToW(ctry ? ctry : "", c->ctry, 16);
    c->gi = -1;
    c->key = Fnv(c->url);
    c->src = r->n;
    c->order = -1;
    r->n++;
}

/* Extrait la valeur d'un attribut d'une ligne #EXTINF (ex. tvg-chno="5"). */
static void AttrVal(const char *line, const char *attr, char *out, int cap)
{
    out[0] = 0;
    const char *p = strstr(line, attr);
    if (!p) return;
    p += strlen(attr);
    int i = 0;
    while (*p && *p != '"' && i < cap - 1) out[i++] = *p++;
    out[i] = 0;
}

/* Pays de l'utilisateur (réglages régionaux de Windows), code ISO à deux lettres (« FR »). */
static void UserCountry(wchar_t *cc, int cap)
{
    if (!GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SISO3166CTRYNAME, cc, cap)) cc[0] = 0;
}

/* Guide annoncé par la playlist (url-tvg / x-tvg-url) : une adresse, ou une liste séparée par des virgules
   (Free-TV en annonce une par pays).  Dans une liste, on prend celle du pays de l'utilisateur
   (« …_FR1.xml.gz »), sinon aucune : un guide d'un autre pays ne servirait à rien. */
static void PickTvg(const char *lst, char *out, size_t cap)
{
    out[0] = 0;
    if (!strchr(lst, ',')) { snprintf(out, cap, "%s", lst); return; }
    wchar_t wc[8]; UserCountry(wc, 8);
    char cc[8]; WToUtf8(wc, cc, sizeof cc);
    if (!cc[0]) return;
    const char *p = lst;
    while (*p) {
        while (*p == ' ' || *p == ',') p++;
        const char *e = p; while (*e && *e != ',') e++;
        const char *q = e; while (q > p && q[-1] == ' ') q--;
        for (const char *t = p; t + 3 <= q; t++)
            if ((*t == '_' || *t == '-' || *t == '/') && !_strnicmp(t + 1, cc, 2) && !isalpha((unsigned char)t[3])) {
                snprintf(out, cap, "%.*s", (int)(q - p), p);
                return;
            }
        p = e;
    }
}

/* Analyse une playlist M3U : nom, numéro et URL de chaque chaîne. */
static void ParseM3U(char *buf, PlResult *r)
{
    int cap = 0;
    char name[512] = "", num[16] = "", grp[128] = "", tid[64] = "", tnm[128] = "", cty[32] = "";
    char *p = buf;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p) {
        char *e = p; while (*e && *e != '\n' && *e != '\r') e++;
        char save = *e; *e = 0;
        char *l = p; while (*l == ' ' || *l == '\t') l++;
        size_t ln = strlen(l); while (ln && (l[ln-1] == ' ' || l[ln-1] == '\t')) l[--ln] = 0;
        if (!_strnicmp(l, "#EXTM3U", 7) && !r->tvg[0]) {     /* guide XMLTV annoncé par la playlist */
            char *lst = (char *)malloc(32768);
            if (lst) {
                AttrVal(l, "url-tvg=\"", lst, 32768);
                if (!lst[0]) AttrVal(l, "x-tvg-url=\"", lst, 32768);
                PickTvg(lst, r->tvg, sizeof r->tvg);
                free(lst);
            }
        } else if (!_strnicmp(l, "#EXTINF", 7)) {
            AttrVal(l, "tvg-id=\"", tid, sizeof tid);
            AttrVal(l, "tvg-name=\"", tnm, sizeof tnm);
            AttrVal(l, "tvg-country=\"", cty, sizeof cty);
            AttrVal(l, "channel-number=\"", num, sizeof num);
            if (!num[0]) AttrVal(l, "tvg-chno=\"", num, sizeof num);
            AttrVal(l, "group-title=\"", grp, sizeof grp);
            int q = 0; const char *c = l + 7; name[0] = 0;
            for (; *c; c++) { if (*c == '"') q = !q; else if (*c == ',' && !q) break; }
            if (*c == ',') { c++; while (*c == ' ') c++; strncpy(name, c, sizeof name - 1); name[sizeof name - 1] = 0; }
        } else if (*l && *l != '#') {
            AddCh(r, &cap, name, num, l, grp, tid, tnm, cty);
            name[0] = 0; num[0] = 0; grp[0] = 0; tid[0] = 0; tnm[0] = 0; cty[0] = 0;
        }
        *e = save;
        p = e; while (*p == '\n' || *p == '\r') p++;
    }
}

/* Thread : télécharge ou lit la playlist puis l'analyse ; résultat envoyé par WM_APP_PLAYLIST. */
static DWORD WINAPI PlaylistThread(LPVOID pv)
{
    PlArg *a = (PlArg *)pv;
    PlResult *r = (PlResult *)calloc(1, sizeof *r);
    if (!r) { free(a->src); free(a); return 0; }
    if (IsM3U(a->src)) {
        size_t len = 0;
        char *buf = wcsstr(a->src, L"://") ? ReadHttp(a->src, &len, r->err) : ReadLocal(a->src, &len, r->err);
        if (buf) {
            ParseM3U(buf, r);
            if (!r->n) swprintf(r->err, 256, TR(L"La playlist ne contient aucune chaîne"));
            free(buf);
        }
    } else {
        /* Flux direct (URL ou fichier vidéo) : une seule « chaîne ». */
        char u[1024]; WToUtf8(a->src, u, sizeof u);
        const wchar_t *base = wcsrchr(a->src, L'/'); const wchar_t *b2 = wcsrchr(a->src, L'\\');
        if (b2 > base) base = b2;
        char nm[256]; WToUtf8(base && base[1] ? base + 1 : a->src, nm, sizeof nm);
        int cap = 0; AddCh(r, &cap, nm, "", u, "", "", "", "");
    }
    PostMessageW(g_main, WM_APP_PLAYLIST, (WPARAM)a->gen, (LPARAM)r);
    free(a->src); free(a);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Thread libVLC : chargement, puis file de commandes (zap coalescé)  */
/* ------------------------------------------------------------------ */
#include "guide_data.h"

/* Rappel libVLC (thread de libVLC) : transmet l'événement à la fenêtre principale par message (image
   principale ou PIP selon ud). */
static void VlcEvent(const vlc_event_t *e, void *ud)
{
    static int lastBuf[2] = { -1, -1 };
    int k = ud != NULL;                  /* 0 = image principale, 1 = PIP */
    LPARAM l = 0;
    if (e->type == EV_Buffering) {
        int b = (int)e->u.buffering.new_cache;
        if (b == lastBuf[k]) return;
        lastBuf[k] = b; l = b;
    } else lastBuf[k] = -1;
    PostMessageW(g_main, k ? WM_APP_PIPEVENT : WM_APP_VLCEVENT, (WPARAM)e->type, l);
}

/* Essaie de charger libvlc.dll depuis un dossier ; mémorise le dossier retenu. */
static HMODULE TryVlcDir(const wchar_t *dir, DWORD *err)
{
    if (!dir || !dir[0]) return NULL;
    wchar_t p[MAX_PATH * 2];
    size_t n = wcslen(dir);
    swprintf(p, MAX_PATH * 2, L"%ls%lslibvlc.dll", dir, (n && dir[n-1] == L'\\') ? L"" : L"\\");
    if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) return NULL;
    HMODULE h = LoadLibraryExW(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!h) *err = GetLastError();
    else wcsncpy(g_vlcDirReq, dir, MAX_PATH - 1);
    return h;
}

/* Cherche libVLC : dossier choisi, registre, dossier de l'exe, Program Files ; message clair en cas
   d'échec. */
static HMODULE LoadVlc(void)
{
    DWORD err = 0; HMODULE h;
    wchar_t dir[MAX_PATH]; DWORD sz;
    if ((h = TryVlcDir(g_vlcDirReq, &err))) return h;
    sz = sizeof dir;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\VideoLAN\\VLC", L"InstallDir",
                     RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, NULL, dir, &sz) == ERROR_SUCCESS
        && (h = TryVlcDir(dir, &err))) return h;
    if ((h = TryVlcDir(g_exedir, &err))) return h;
    swprintf(dir, MAX_PATH, L"%ls\\vlc", g_exedir);
    if ((h = TryVlcDir(dir, &err))) return h;
    if (GetEnvironmentVariableW(L"ProgramFiles", dir, MAX_PATH)) {
        wcscat(dir, L"\\VideoLAN\\VLC");
        if ((h = TryVlcDir(dir, &err))) return h;
    }
    if (GetEnvironmentVariableW(L"ProgramFiles(x86)", dir, MAX_PATH)) {
        wcscat(dir, L"\\VideoLAN\\VLC");
        if ((h = TryVlcDir(dir, &err))) return h;
    }
    if (err == ERROR_BAD_EXE_FORMAT)
        swprintf(g_vlcInfo, 512, TR(L"Le VLC trouvé est en 32 bits.\nInstallez VLC 3.x 64 bits, puis indiquez son dossier dans ⚙ Paramètres."));
    else if (err)
        swprintf(g_vlcInfo, 512, TR(L"libvlc.dll trouvée mais impossible à charger (erreur %lu)."), err);
    else
        swprintf(g_vlcInfo, 512, TR(L"VLC introuvable.\nInstallez VLC 3.x 64 bits ou indiquez son dossier dans ⚙ Paramètres."));
    return NULL;
}

/* Ouvre une URL ou un fichier dans un lecteur libVLC avec les options de cache et de décodage. */
static void VlcOpen(libvlc_media_player_t *mp, const char *url, int caching, const char *hw, int pip)
{
    libvlc_media_t *m = strstr(url, "://") ? p_libvlc_media_new_location(g_inst, url)
                                           : p_libvlc_media_new_path(g_inst, url);
    if (!m) { PostMessageW(g_main, pip ? WM_APP_PIPEVENT : WM_APP_VLCEVENT, EV_Error, 0); return; }
    char opt[64];
    snprintf(opt, sizeof opt, ":network-caching=%d", caching); p_libvlc_media_add_option(m, opt);
    snprintf(opt, sizeof opt, ":live-caching=%d", caching);    p_libvlc_media_add_option(m, opt);
    snprintf(opt, sizeof opt, ":avcodec-hw=%s", hw);           p_libvlc_media_add_option(m, opt);
    p_libvlc_media_player_set_media(mp, m);
    p_libvlc_media_release(m);
    p_libvlc_media_player_play(mp);
}

/* Thread libVLC : charge la bibliothèque, crée les deux lecteurs (image principale et PIP), puis exécute
   les demandes de lecture / arrêt (les zappings rapides sont regroupés). */
static DWORD WINAPI VlcWorker(LPVOID unused)
{
    (void)unused;
    HMODULE h = LoadVlc();
    if (h && !VlcBind(h)) {
        swprintf(g_vlcInfo, 512, TR(L"Version de libVLC incompatible (VLC 3.x 64 bits requis)."));
        FreeLibrary(h); h = NULL;
    }
    if (h) {
        const char *args[] = {
            "--no-video-title-show", "--no-snapshot-preview", "--no-stats",
            "--no-sub-autodetect-file", "--drop-late-frames", "--skip-frames", "--quiet",
            "--reset-plugins-cache"
        };
        /* Sans plugins.dat (VLC portable), le scan des ~400 plugins prend
           10-20 s : on demande à libVLC d'écrire le cache une fois pour toutes. */
        wchar_t cache[MAX_PATH * 2];
        swprintf(cache, MAX_PATH * 2, L"%ls\\plugins\\plugins.dat", g_vlcDirReq);
        int argc = COUNT(args) - (GetFileAttributesW(cache) != INVALID_FILE_ATTRIBUTES);
        g_inst = p_libvlc_new(argc, args);
        if (!g_inst) {
            const char *m = p_libvlc_errmsg();
            wchar_t w[256]; Utf8ToW(m ? m : "?", w, 256);
            swprintf(g_vlcInfo, 512, TR(L"Échec d'initialisation de libVLC : %ls"), w);
        } else if (!(g_mp = p_libvlc_media_player_new(g_inst))) {
            swprintf(g_vlcInfo, 512, TR(L"Impossible de créer le lecteur libVLC."));
            p_libvlc_release(g_inst); g_inst = NULL;
        }
    }
    if (!g_mp) {
        if (h) FreeLibrary(h);
        PostMessageW(g_main, WM_APP_VLCREADY, 0, 0);
        return 0;
    }

    p_libvlc_media_player_set_hwnd(g_mp, g_host);
    /* Sortie audio DirectSound : volume et muet propres à chaque lecteur.  Avec la sortie
       par défaut (WASAPI), ils s'appliquent à la session audio de tout le programme : le
       PIP et l'image principale se coupaient ou se rétablissaient ensemble. */
    p_libvlc_audio_output_set(g_mp, "directsound");
    p_libvlc_video_set_mouse_input(g_mp, 0);   /* clics / touches => notre fenêtre */
    p_libvlc_video_set_key_input(g_mp, 0);
    libvlc_event_manager_t *em = p_libvlc_media_player_event_manager(g_mp);
    static const int evs[] = { EV_Opening, EV_Buffering, EV_Playing, EV_Paused, EV_Stopped, EV_EndReached, EV_Error, EV_Vout };
    for (int i = 0; i < COUNT(evs); i++) p_libvlc_event_attach(em, evs[i], VlcEvent, NULL);
    if (g_pipVid && (g_mp2 = p_libvlc_media_player_new(g_inst))) {      /* lecteur du PIP */
        p_libvlc_media_player_set_hwnd(g_mp2, g_pipVid);
        p_libvlc_audio_output_set(g_mp2, "directsound");
        p_libvlc_video_set_mouse_input(g_mp2, 0);
        p_libvlc_video_set_key_input(g_mp2, 0);
        libvlc_event_manager_t *em2 = p_libvlc_media_player_event_manager(g_mp2);
        for (int i = 0; i < COUNT(evs); i++) p_libvlc_event_attach(em2, evs[i], VlcEvent, (void *)1);
    }
    {
        wchar_t v[96]; Utf8ToW(p_libvlc_get_version(), v, 96);
        swprintf(g_vlcInfo, 512, TR(L"libVLC %ls\n%ls"), v, g_vlcDirReq);
    }
    PostMessageW(g_main, WM_APP_VLCREADY, 1, 0);

    for (;;) {
        WaitForSingleObject(g_wake, INFINITE);
        EnterCriticalSection(&g_cs);
        int quit = g_req.quit, has = g_req.has, stop = g_req.stop, caching = g_req.caching;
        char url[1024], hw[16];
        memcpy(url, g_req.url, sizeof url); memcpy(hw, g_req.hw, sizeof hw);
        g_req.has = 0;
        int has2 = g_req2.has, stop2 = g_req2.stop, caching2 = g_req2.caching;
        char url2[1024], hw2[16];
        memcpy(url2, g_req2.url, sizeof url2); memcpy(hw2, g_req2.hw, sizeof hw2);
        g_req2.has = 0;
        LeaveCriticalSection(&g_cs);
        if (quit) break;
        if (has) {
            if (stop) p_libvlc_media_player_stop(g_mp);
            else VlcOpen(g_mp, url, caching, hw, 0);
        }
        if (has2 && g_mp2) {
            if (stop2) p_libvlc_media_player_stop(g_mp2);
            else VlcOpen(g_mp2, url2, caching2, hw2, 1);
        }
    }
    if (g_mp2) { p_libvlc_media_player_stop(g_mp2); p_libvlc_media_player_release(g_mp2); g_mp2 = NULL; }
    p_libvlc_media_player_stop(g_mp);
    p_libvlc_media_player_release(g_mp); g_mp = NULL;
    p_libvlc_release(g_inst); g_inst = NULL;
    PostMessageW(g_main, WM_APP_WORKERDONE, 0, 0);
    return 0;
}

/* Lance le thread libVLC (une seule fois). */
static void StartVlc(void)
{
    if (g_workerAlive || g_vlcState == 1) return;
    g_vlcState = 0;
    wcsncpy(g_vlcDirReq, C.vlcdir, MAX_PATH - 1);
    swprintf(g_vlcInfo, 512, TR(L"Chargement de libVLC…"));
    HANDLE t = CreateThread(NULL, 0, VlcWorker, NULL, 0, NULL);
    if (t) { g_workerAlive = 1; CloseHandle(t); }
}

/* ------------------------------------------------------------------ */
/* Lecture                                                             */
/* ------------------------------------------------------------------ */
static void UpdateStatus(void);
static void ShowHud(void);
static void SettingsSync(void);
static void FillLV(void);
static int  RecCount(void);
static void BarTexts(void);
static int  g_compact;                          /* barre en libellés courts */
static int  RecForCh(int ch);
static void RecRowsUpdate(void);
static void FmtDur(long long s, wchar_t *o, int cap);
static HWND g_rw;                               /* fenêtre Enregistrements (record.h) */
static void PlayActive(int ch);
static void PipResume(void);
static void PipOff(void);
static void TunerRefresh(void);

/* ------------------------------------------------------------------ */
/* VLC absent : boutons « Télécharger VLC » et « Réessayer »          */
/* ------------------------------------------------------------------ */
#define VLC_DL_URL L"https://www.videolan.org/vlc/download-windows.html"
static HWND g_vlcDlBtn, g_vlcRetryBtn;
static int  g_engine;                      /* moteur effectif, 0 = VLC (défini dans mpc.h) */
static int  g_hostTextTop = -1;            /* haut du message quand les boutons sont affichés */

/* Page officielle de téléchargement de VLC pour Windows (64 bits par défaut). */
static void OpenVlcDownload(HWND owner) { ShellExecuteW(owner, L"open", VLC_DL_URL, NULL, NULL, SW_SHOWNORMAL); }

/* Place (ou cache) les boutons sous le message, au centre de la zone vidéo. */
static void HostButtonsLayout(void)
{
    if (!g_host || !g_vlcDlBtn) return;
    int show = g_vlcState == -1 && !g_engine;
    g_hostTextTop = -1;
    if (!show) { ShowWindow(g_vlcDlBtn, SW_HIDE); ShowWindow(g_vlcRetryBtn, SW_HIDE); return; }
    RECT rc; GetClientRect(g_host, &rc);
    HDC dc = GetDC(g_host); HGDIOBJ of = SelectObject(dc, g_fontBig);
    RECT c = rc; InflateRect(&c, -S(24), 0);
    DrawTextW(dc, g_hostMsg, -1, &c, DT_CENTER | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
    SelectObject(dc, of); ReleaseDC(g_host, dc);
    int th = c.bottom - c.top, bh = S(36), gap = S(22), w1 = S(250), w2 = S(150), sp = S(12);
    int top = (rc.bottom - (th + gap + bh)) / 2; if (top < S(8)) top = S(8);
    g_hostTextTop = top;
    int bx = (rc.right - (w1 + sp + w2)) / 2, by = top + th + gap;
    SetWindowPos(g_vlcDlBtn, HWND_TOP, bx, by, w1, bh, SWP_SHOWWINDOW | SWP_NOACTIVATE);
    SetWindowPos(g_vlcRetryBtn, HWND_TOP, bx + w1 + sp, by, w2, bh, SWP_SHOWWINDOW | SWP_NOACTIVATE);
}

/* Texte affiché au centre de la zone vidéo quand rien n'est lu. */
static void SetHostMsg(const wchar_t *m)
{
    if (m != g_hostMsg) { wcsncpy(g_hostMsg, m, 511); g_hostMsg[511] = 0; }
    HostButtonsLayout();
    if (g_host) InvalidateRect(g_host, NULL, FALSE);
}

/* VLC introuvable : message + boutons. */
static void ShowVlcMissing(void)
{
    wchar_t t[512];
    swprintf(t, 512, L"%ls\n\n%ls", g_vlcInfo,
             TR(L"HomeRun Player utilise VLC (gratuit) pour afficher l'image. Téléchargez-le et installez-le, puis revenez ici : il sera détecté automatiquement."));
    SetHostMsg(t);
}

static void StartVlc(void);
/* Nouvel essai de chargement de libVLC (après l'installation de VLC). */
static void RetryVlc(int quiet)
{
    if (g_vlcState != -1 || g_workerAlive || g_engine) return;
    StartVlc();
    if (!quiet) SetHostMsg(TR(L"Chargement de libVLC…"));
}

/* Message éphémère (1,5 s) dans la barre d'état et le HUD. */
static void Flash(const wchar_t *t)
{
    wcsncpy(g_flash, t, 95); g_flash[95] = 0;
    g_flashUntil = GetTickCount() + 1500;
    SetTimer(g_main, TMR_FLASH, 1600, NULL);
    UpdateStatus();
    ShowHud();
}

static void SetState(const wchar_t *s) { wcsncpy(g_state, s, 95); g_state[95] = 0; UpdateStatus(); }

static void OnVlcEvent(int type, int val);
static BOOL CALLBACK DisableProc(HWND h, LPARAM l);
#include "mpc.h"
#include "timeshift.h"
static void RequestPlayCur(void);
#include "ac4.h"

/* Demande la lecture de la chaîne courante (ou de l'enregistrement en lecture) au moteur actif. */
static void RequestPlayCur(void)
{
    g_mediaUp = 0;                       /* l'arrêt de l'ancien média qui va suivre est voulu */
    if (!g_fileMode && (g_cur < 0 || g_cur >= g_nch)) return;
    if (g_vlcState != 1) { SetState(g_vlcState == 0 ? TR(L"En attente du lecteur…") : TR(L"Lecteur indisponible")); return; }
    if (g_engine) {
        TsReset();
        wchar_t u[1024];
        if (g_fileMode) wcsncpy(u, g_file, 1023), u[1023] = 0;
        else Utf8ToW(g_ch[g_cur].url, u, 1024);
        MpcOpen(u);
        return;
    }
    char url[1024];
    if (g_fileMode) { TsReset(); Ac4Stop(); WToUtf8(g_file, url, sizeof url); }
    else if (Ac4PlayUrl(&g_ch[g_cur], url, sizeof url)) TsReset();     /* son AC-4 : relais ffmpeg */
    else TsPlayUrl(g_ch[g_cur].url, url, sizeof url);      /* direct, ou via le différé */
    EnterCriticalSection(&g_cs);
    g_req.has = 1; g_req.stop = 0; g_req.caching = C.caching;
    memcpy(g_req.url, url, sizeof g_req.url);
    strncpy(g_req.hw, HW_OPTS[C.hw].val, sizeof g_req.hw - 1);
    LeaveCriticalSection(&g_cs);
    SetEvent(g_wake);
}

/* Applique format d'image et désentrelacement aux lecteurs libVLC. */
static void ApplyVideoOpts(void)
{
    if (g_vlcState != 1 || g_engine) return;
    p_libvlc_video_set_aspect_ratio(g_mp, ASPECT_OPTS[C.aspect].val);
    p_libvlc_video_set_deinterlace(g_mp, DEINT_OPTS[C.deint].val);
    if (g_mp2) {
        p_libvlc_video_set_aspect_ratio(g_mp2, ASPECT_OPTS[C.aspect].val);
        p_libvlc_video_set_deinterlace(g_mp2, DEINT_OPTS[C.deint].val);
    }
}

/* Applique volume, muet et synchro audio ; une seule image (principale ou PIP) a le son. */
static void ApplyAudio(void)
{
    if (g_vlcState == 1 && g_engine) MpcAudio();
    else if (g_vlcState == 1) {
        int pipSnd = PipHasSound() && g_mp2;     /* une seule image a le son */
        p_libvlc_audio_set_volume(g_mp, C.volume);
        p_libvlc_audio_set_mute(g_mp, C.muted || pipSnd);
        p_libvlc_audio_set_delay(g_mp, (int64_t)C.delay * 1000);
        if (g_mp2) {
            p_libvlc_audio_set_volume(g_mp2, C.volume);
            p_libvlc_audio_set_mute(g_mp2, C.muted || !pipSnd);
            p_libvlc_audio_set_delay(g_mp2, (int64_t)C.delay * 1000);
        }
    }
    SendMessageW(g_vol, TBM_SETPOS, TRUE, C.volume);
    BarTexts();
}

/* Règle le volume (0-150 %) et l'affiche. */
static void SetVolume(int v)
{
    C.volume = Clamp(v, 0, 150); C.muted = 0;
    ApplyAudio();
    wchar_t t[48]; swprintf(t, 48, TR(L"Volume %d %%"), C.volume); Flash(t);
}

/* Coupe / rétablit le son. */
static void ToggleMute(void)
{
    C.muted = !C.muted; ApplyAudio();
    Flash(C.muted ? TR(L"Son coupé") : TR(L"Son rétabli"));
}

/* Pause / reprise ; relance la lecture si elle était arrêtée. */
static void TogglePause(void)
{
    if (g_vlcState != 1) return;
    if (!g_playing && !g_paused) { g_userStopped = 0; RequestPlayCur(); return; }
    TsOnPause(!g_paused);            /* différé : début / fin de la pause */
    EngSetPause(!g_paused);
}

/* Arrête la lecture de l'image principale (à la demande de l'utilisateur). */
static void StopPlayback(void)
{
    g_userStopped = 1; g_mediaUp = 0;
    KillTimer(g_main, TMR_RETRY);
    TsReset();
    Ac4Stop();
    if (g_vlcState != 1) return;
    if (g_engine) { MpcSend(CMD_STOP, NULL); MpcShow(0); OnVlcEvent(EV_Stopped, 0); return; }
    EnterCriticalSection(&g_cs); g_req.has = 1; g_req.stop = 1; LeaveCriticalSection(&g_cs);
    SetEvent(g_wake);
}

/* Joue la chaîne i dans l'image principale : sélection dans la liste, message d'attente, demande au
   moteur, HUD. */
static void PlayChannel(int i)
{
    if (i < 0 || i >= g_nch) return;
    g_cur = i; g_retries = 0; g_userStopped = 0; g_fileMode = 0; g_everPlayed = 0; g_mediaUp = 0; g_failStop = 0;
    KillTimer(g_main, TMR_RETRY);
    C.lastkey = g_ch[i].key;
    for (int v = 0; v < g_nvis; v++)
        if (g_vis[v] == (PipHasSound() ? g_pipCh : i)) { SendMessageW(g_list, LB_SETCURSEL, (WPARAM)v, 0); break; }
    wchar_t m[256]; swprintf(m, 256, TR(L"Ouverture de « %ls »…"), g_ch[i].name);
    if (g_vlcState == -1 && !g_engine) ShowVlcMissing(); else SetHostMsg(g_vlcState == -1 ? g_vlcInfo : m);
    g_size[0] = 0;
    SetState(TR(L"Ouverture…"));
    RequestPlayCur();
    ShowHud();
}

/* Position d'une chaîne dans la liste visible (chaînes non masquées), -1 si absente. */
static int VisPos(int ch)
{
    for (int v = 0; v < g_nvis; v++) if (g_vis[v] == ch) return v;
    return -1;
}

/* Chaîne précédente / suivante (step = -1 / +1) dans l'image qui a le son. */
static void Zap(int step)
{
    if (!g_nvis) return;
    int p = VisPos(HudCh());            /* l'image qui a le son */
    p = (p < 0) ? (step > 0 ? 0 : g_nvis - 1) : ((p + step) % g_nvis + g_nvis) % g_nvis;
    PlayActive(g_vis[p]);
}

/* ------------------------------------------------------------------ */
/* Liste des chaînes                                                   */
/* ------------------------------------------------------------------ */
/* Filtre par groupe : les playlists IPTV (group-title="France"…) peuvent compter des milliers de
   chaînes.  Un menu au-dessus de la liste choisit le groupe affiché ; il n'apparaît que si la playlist
   a au moins deux groupes (jamais avec la lineup d'un HDHomeRun).  Les liens YouTube / Dailymotion /
   Twitch (pages web, souvent illisibles par libVLC) sont masqués, sauf demande (clic droit sur la liste). */
#define GRP_NONE L"\x01"                          /* clé des chaînes sans groupe */
static void LayoutMain(void);
static HWND g_grpCombo;
static wchar_t (*g_grp)[64]; static int g_ngrp, g_nweb;

static const wchar_t *ChGroup(const Channel *c) { return c->group[0] ? c->group : GRP_NONE; }
static int ChListed(const Channel *c) { return !c->hidden && (C.showWeb || !c->web); }   /* hors filtre de groupe */

/* Groupes de la playlist (ordre d'apparition) ; le groupe mémorisé est oublié s'il n'existe pas ici. */
static void BuildGroups(void)
{
    free(g_grp); g_grp = NULL; g_ngrp = 0; g_nweb = 0;
    if (g_nch) g_grp = (wchar_t (*)[64])malloc(sizeof *g_grp * (size_t)g_nch);
    int named = 0;
    for (int i = 0; g_grp && i < g_nch; i++) {
        if (g_ch[i].web) g_nweb++;
        const wchar_t *k = ChGroup(&g_ch[i]);
        if (g_ch[i].group[0]) named = 1;
        int j = 0; while (j < g_ngrp && wcscmp(g_grp[j], k)) j++;
        if (j == g_ngrp) wcscpy(g_grp[g_ngrp++], k);
    }
    if (!named || g_ngrp < 2) g_ngrp = 0;             /* pas de groupes : pas de filtre */
    int found = 0;
    for (int j = 0; j < g_ngrp; j++) if (!wcscmp(g_grp[j], C.group)) found = 1;
    if (!g_ngrp || found || !wcscmp(C.group, L"*")) return;
    /* Premier chargement (ou groupe disparu) : le groupe des chaînes du pays de l'utilisateur (tvg-country),
       plutôt que « Toutes les chaînes » qui commence souvent par un autre pays. */
    C.group[0] = 0;
    wchar_t cc[8]; UserCountry(cc, 8);
    if (!cc[0]) return;
    for (int i = 0; i < g_nch; i++) {
        const wchar_t *t = g_ch[i].ctry;
        if (!ChListed(&g_ch[i]) || !g_ch[i].group[0]) continue;
        for (; *t; t++)
            if ((t == g_ch[i].ctry || t[-1] == L';' || t[-1] == L',' || t[-1] == L' ') && !_wcsnicmp(t, cc, 2) && !iswalpha(t[2])) {
                wcscpy(C.group, g_ch[i].group);
                return;
            }
    }
}

/* Le filtre de groupe s'applique-t-il ? */
static int GroupFilterOn(void) { return g_ngrp && C.group[0] && wcscmp(C.group, L"*"); }

static void RebuildVisible(void)
{
    free(g_vis); g_vis = (int *)malloc(sizeof(int) * (size_t)(g_nch + 1)); g_nvis = 0;
    if (!g_vis) return;
    for (int i = 0; i < g_nch; i++)
        if (ChListed(&g_ch[i]) && (!GroupFilterOn() || !wcscmp(ChGroup(&g_ch[i]), C.group))) g_vis[g_nvis++] = i;
}

/* Remplit le menu des groupes (« Toutes les chaînes (2190) », « France (33) »…) et le montre ou le cache. */
static void FillGroupCombo(void)
{
    if (!g_grpCombo) return;
    SendMessageW(g_grpCombo, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_grpCombo, CB_RESETCONTENT, 0, 0);
    int sel = 0;
    if (g_ngrp) {
        int *cnt = (int *)calloc((size_t)g_ngrp, sizeof(int)), all = 0;
        for (int i = 0; cnt && i < g_nch; i++) {
            if (!ChListed(&g_ch[i])) continue;
            all++;
            const wchar_t *k = ChGroup(&g_ch[i]);
            for (int j = 0; j < g_ngrp; j++) if (!wcscmp(g_grp[j], k)) { cnt[j]++; break; }
        }
        wchar_t t[160];
        swprintf(t, 160, TR(L"Toutes les chaînes (%d)"), all);
        SendMessageW(g_grpCombo, CB_ADDSTRING, 0, (LPARAM)t);
        for (int j = 0; j < g_ngrp; j++) {
            swprintf(t, 160, L"%ls (%d)", wcscmp(g_grp[j], GRP_NONE) ? g_grp[j] : TR(L"Sans groupe"), cnt ? cnt[j] : 0);
            SendMessageW(g_grpCombo, CB_ADDSTRING, 0, (LPARAM)t);
            if (!wcscmp(g_grp[j], C.group)) sel = j + 1;
        }
        free(cnt);
    }
    SendMessageW(g_grpCombo, CB_SETCURSEL, (WPARAM)sel, 0);
    SendMessageW(g_grpCombo, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_grpCombo, NULL, TRUE);
}

/* Libellé « numéro   nom » d'une chaîne de la liste. */
static void ChannelLabel(int v, wchar_t *t, int cap)
{
    const Channel *c = &g_ch[g_vis[v]];
    wchar_t num[16];
    if (c->num[0]) wcscpy(num, c->num); else swprintf(num, 16, L"%d", v + 1);
    size_t n = wcslen(num);
    if (!wcsncmp(c->name, num, n) && (c->name[n] == L' ' || c->name[n] == 0)) swprintf(t, cap, L"%ls", c->name);
    else swprintf(t, cap, L"%ls   %ls", num, c->name);
}

/* Liste dessinée : numéro aligné en gris, nom, surlignage de la chaîne en cours. */
static void DrawChannelItem(const DRAWITEMSTRUCT *d)
{
    HDC dc = d->hDC; RECT rc = d->rcItem;
    int sel = (d->itemState & ODS_SELECTED) != 0;
    HBRUSH bg = CreateSolidBrush(sel ? RGB(0, 103, 192) : GetSysColor(COLOR_WINDOW));
    FillRect(dc, &rc, bg); DeleteObject(bg);
    if ((int)d->itemID < 0 || (int)d->itemID >= g_nvis) return;
    const Channel *c = &g_ch[g_vis[d->itemID]];
    wchar_t num[16];
    if (c->num[0]) wcscpy(num, c->num); else swprintf(num, 16, L"%u", d->itemID + 1);
    const wchar_t *name = c->name;
    size_t n = wcslen(num);
    if (!wcsncmp(name, num, n) && name[n] == L' ') { name += n; while (*name == L' ') name++; }
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, g_font);
    long long now = NowEpoch();
    const Prog *pr = ProgAt(GuideForCh(g_vis[d->itemID]), now, NULL);
    RECT r1 = rc; r1.left += S(6); r1.right = r1.left + S(30);
    RECT r2 = rc; r2.left = r1.right + S(12); r2.right -= S(6);
    if (pr) { r1.bottom = r2.bottom = rc.top + (rc.bottom - rc.top) * 11 / 20; }
    SetTextColor(dc, sel ? RGB(200, 225, 255) : RGB(120, 120, 128));
    DrawTextW(dc, num, -1, &r1, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (RecForCh(g_vis[d->itemID]) >= 0) {   /* témoin d'enregistrement */
        int dd = S(10), cx = r2.right - dd, cy = (r2.top + r2.bottom) / 2;
        HBRUSH rb = CreateSolidBrush(RGB(235, 40, 40)); HGDIOBJ ob = SelectObject(dc, rb);
        HGDIOBJ op = SelectObject(dc, GetStockObject(sel ? WHITE_PEN : NULL_PEN));
        Ellipse(dc, cx - dd / 2, cy - dd / 2, cx + dd / 2 + 1, cy + dd / 2 + 1);
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(rb);
        r2.right -= dd + S(8);
    }
    if (g_pipOn) {   /* PIP actif : badges « TV » (image principale) et « PIP », ♪ = a le son */
        int chn = g_vis[d->itemID];
        const wchar_t *bt = NULL; COLORREF bc = 0;
        if (chn == g_pipCh) { bt = L"PIP"; bc = RGB(235, 130, 20); }
        else if (chn == g_cur && !g_fileMode) { bt = TR(L"TV"); bc = RGB(0, 110, 205); }
        if (bt) {
            HGDIOBJ of2 = SelectObject(dc, g_fontSmall);
            wchar_t lab[24]; swprintf(lab, 24, L"%ls%ls", chn == HudCh() ? L"\u266A " : L"", bt);
            SIZE ts; GetTextExtentPoint32W(dc, lab, (int)wcslen(lab), &ts);
            int cy = (r2.top + r2.bottom) / 2;
            RECT bx = { r2.right - ts.cx - S(12), cy - S(9), r2.right, cy + S(9) };
            int inv = sel && chn != g_pipCh;          /* badge bleu sur fond bleu : inversé */
            HBRUSH bb = CreateSolidBrush(inv ? RGB(255, 255, 255) : bc); HGDIOBJ ob = SelectObject(dc, bb);
            HGDIOBJ op = SelectObject(dc, GetStockObject(sel ? WHITE_PEN : NULL_PEN));
            RoundRect(dc, bx.left, bx.top, bx.right, bx.bottom, S(8), S(8));
            SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(bb);
            SetTextColor(dc, inv ? bc : RGB(255, 255, 255));
            DrawTextW(dc, lab, -1, &bx, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of2);
            r2.right = bx.left - S(6);
        }
    }
    SetTextColor(dc, sel ? RGB(255, 255, 255) : GetSysColor(COLOR_WINDOWTEXT));
    DrawTextW(dc, name, -1, &r2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (pr) {   /* programme en cours + avancement */
        RECT r3 = { r2.left, r2.bottom - S(2), r2.right, rc.bottom - S(6) };
        SelectObject(dc, g_fontSmall);
        SetTextColor(dc, sel ? RGB(205, 225, 250) : RGB(105, 108, 118));
        DrawTextW(dc, pr->title ? pr->title : L"", -1, &r3, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        int w = r2.right - r2.left, px = r2.left + (int)((long long)w * (now - pr->st) / (pr->en - pr->st));
        RECT tb = { r2.left, rc.bottom - S(4), r2.right, rc.bottom - S(2) };
        HBRUSH b1 = CreateSolidBrush(sel ? RGB(40, 125, 205) : RGB(225, 227, 232)); FillRect(dc, &tb, b1); DeleteObject(b1);
        tb.right = px;
        HBRUSH b2 = CreateSolidBrush(sel ? RGB(255, 255, 255) : RGB(0, 120, 215)); FillRect(dc, &tb, b2); DeleteObject(b2);
    }
    SelectObject(dc, of);
    if (d->itemState & ODS_FOCUS) { RECT f = rc; InflateRect(&f, -1, -1); DrawFocusRect(dc, &f); }
}

/* Remplit la liste des chaînes de la fenêtre principale. */
static void FillMainList(void)
{
    SendMessageW(g_list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    for (int v = 0; v < g_nvis; v++) {
        wchar_t t[200]; ChannelLabel(v, t, 200);
        SendMessageW(g_list, LB_ADDSTRING, 0, (LPARAM)t);
    }
    int p = VisPos(g_cur);
    SendMessageW(g_list, LB_SETCURSEL, (WPARAM)p, 0);
    SendMessageW(g_list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_list, NULL, TRUE);
}

/* Après modification des chaînes (ordre, masquage, noms) : liste reconstruite et, si save, réglages
   enregistrés. */
static void ChannelsChanged(int save)
{
    RebuildVisible();
    FillMainList();
    FillGroupCombo();                       /* nombres de chaînes par groupe */
    if (save) SaveChannels();
    UpdateStatus();
}

/* Tri des chaînes : ordre choisi par l'utilisateur, sinon ordre de la playlist. */
static int CmpCh(const void *a, const void *b)
{
    const Channel *x = (const Channel *)a, *y = (const Channel *)b;
    int ka = x->order >= 0 ? x->order : 1000000 + x->src;
    int kb = y->order >= 0 ? y->order : 1000000 + y->src;
    return ka < kb ? -1 : ka > kb;
}

/* Lance le chargement de la playlist en arrière-plan. */
static void LoadPlaylist(void)
{
    LONG gen = InterlockedIncrement(&g_plGen);
    TrimW(C.playlist);
    if (!C.playlist[0]) {
        free(g_ch); g_ch = NULL; g_nch = 0; g_cur = -1;
        ChannelsChanged(0);
        SetHostMsg(TR(L"Aucune playlist.\nIndiquez l'adresse de votre lineup.m3u dans ⚙ Paramètres."));
        if (g_set) FillLV();
        g_plTvg[0] = 0;
        return;
    }
    PlArg *a = (PlArg *)malloc(sizeof *a);
    if (!a) return;
    a->src = _wcsdup(C.playlist); a->gen = gen;
    SetState(TR(L"Chargement de la playlist…"));
    HANDLE t = CreateThread(NULL, 0, PlaylistThread, a, 0, NULL);
    if (t) CloseHandle(t); else { free(a->src); free(a); }
}

/* ------------------------------------------------------------------ */
/* Playlists mémorisées (NPL) : menu au-dessus de la liste, Ctrl+1…5,  */
/* et Paramètres › Source.  Chacune garde son guide XMLTV et sa        */
/* dernière chaîne.                                                    */
/* ------------------------------------------------------------------ */
static HWND g_plCombo;
static void SettingsSync(void);

static const wchar_t *PlUrl(int i) { return i == C.plCur ? C.playlist : C.plUrl[i]; }

/* Nombre de playlists renseignées. */
static int PlCount(void)
{
    int n = 0;
    for (int i = 0; i < NPL; i++) if (PlUrl(i)[0]) n++;
    return n;
}

/* Libellé d'une playlist : « 2 · nom », à défaut l'hôte de son adresse ou le nom du fichier. */
static void PlLabel(int i, wchar_t *o, int cap)
{
    const wchar_t *u = PlUrl(i), *s;
    if (C.plName[i][0]) swprintf(o, (size_t)cap, L"%d · %ls", i + 1, C.plName[i]);
    else if (!u[0]) swprintf(o, (size_t)cap, L"%d · %ls", i + 1, TR(L"(vide)"));
    else if ((s = wcsstr(u, L"://"))) { s += 3; swprintf(o, (size_t)cap, L"%d · %.*ls", i + 1, (int)wcscspn(s, L"/:?#"), s); }
    else { const wchar_t *b = wcsrchr(u, L'\\'); swprintf(o, (size_t)cap, L"%d · %ls", i + 1, b ? b + 1 : u); }
}

/* Remplit le menu des playlists de la fenêtre principale (montré s'il y en a au moins deux). */
static void PlFillCombo(void)
{
    if (!g_plCombo) return;
    SendMessageW(g_plCombo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < NPL; i++) {
        if (!PlUrl(i)[0] && i != C.plCur) continue;
        wchar_t t[128]; PlLabel(i, t, 128);
        int k = (int)SendMessageW(g_plCombo, CB_ADDSTRING, 0, (LPARAM)t);
        SendMessageW(g_plCombo, CB_SETITEMDATA, (WPARAM)k, i);
        if (i == C.plCur) SendMessageW(g_plCombo, CB_SETCURSEL, (WPARAM)k, 0);
    }
}

/* Passe à la playlist i : sa liste de chaînes, son guide et sa dernière chaîne. */
static void PlSwitch(int i)
{
    if (i < 0 || i >= NPL || i == C.plCur) return;
    wcscpy(C.plUrl[C.plCur], C.playlist); C.plLast[C.plCur] = C.lastkey; wcscpy(C.plGroup[C.plCur], C.group);
    C.plCur = i;
    wcscpy(C.playlist, C.plUrl[i]); C.lastkey = C.plLast[i]; wcscpy(C.group, C.plGroup[i]);
    g_plTvg[0] = 0;
    if (g_pipOn) PipOff();                  /* les chaînes de l'autre playlist ne sont plus dans la liste */
    StopPlayback();
    g_cur = -1;
    LoadPlaylist();
    GuideLoad();
    SaveConfig();
    PlFillCombo();
    LayoutMain();
    if (g_set) SettingsSync();
    wchar_t t[128]; PlLabel(i, t, 128); Flash(t);
}

/* Playlist reçue : noms / masquage / ordre de l'INI appliqués, chaîne reprise, PIP et infos du tuner mis à
   jour. */
static void DiscStartAuto(void);
static int g_discAutoTried;            /* détection au démarrage déjà tentée */

static void OnPlaylist(WPARAM gen, PlResult *r)
{
    if ((LONG)gen != g_plGen) { free(r->ch); free(r); return; }
    unsigned long long curKey = (g_cur >= 0 && g_cur < g_nch) ? g_ch[g_cur].key : 0;
    unsigned long long pipKey = (g_pipCh >= 0 && g_pipCh < g_nch) ? g_ch[g_pipCh].key : 0;
    free(g_ch); g_ch = r->ch; g_nch = r->n; g_cur = -1; g_pipCh = -1;

    for (int i = 0; i < g_nch; i++) {
        Channel *c = &g_ch[i];
        wchar_t k[24]; swprintf(k, 24, L"%016llx", c->key);
        wchar_t nm[128];
        GetPrivateProfileStringW(L"Noms", k, L"", nm, 128, g_ini);
        if (nm[0]) wcscpy(c->name, nm);
        c->hidden = IniInt(L"Masquees", k, 0) != 0;
        c->order  = IniInt(L"Ordre", k, -1);
    }
    if (g_nch > 1) qsort(g_ch, (size_t)g_nch, sizeof(Channel), CmpCh);
    BuildGroups();
    RebuildVisible();
    FillGroupCombo();
    LayoutMain();                           /* menu des groupes affiché ou non */

    if (curKey) for (int i = 0; i < g_nch; i++) if (g_ch[i].key == curKey) { g_cur = i; break; }
    if (pipKey) for (int i = 0; i < g_nch; i++) if (g_ch[i].key == pipKey) { g_pipCh = i; break; }
    if (g_pipOn && g_pipCh < 0) PipOff();
    FillMainList();
    if (g_set) FillLV();

    /* Guide : la playlist peut annoncer son propre guide XMLTV (url-tvg). */
    Utf8ToW(r->tvg, g_plTvg, 1024);
    { wchar_t k[1100]; GuideKey(k, 1100);
      if (C.guide && wcscmp(k, g_gdKey)) GuideLoad(); else { GuideMap(); GuideRefreshUI(); } }

    if (r->err[0]) {
        SetState(r->err);
        wchar_t m[400]; swprintf(m, 400, TR(L"%ls\n\nVérifiez l'adresse de la playlist dans ⚙ Paramètres."), r->err);
        SetHostMsg(m);
        /* adresse par défaut injoignable (premier lancement) : on cherche le HDHomeRun du réseau */
        if (!g_discAutoTried && !wcscmp(C.playlist, DEFAULT_PLAYLIST)) { g_discAutoTried = 1; DiscStartAuto(); }
    } else if (g_cur < 0) {
        int pick = -1;
        if (C.resume && C.lastkey)
            for (int i = 0; i < g_nch; i++) if (g_ch[i].key == C.lastkey && VisPos(i) >= 0) { pick = i; break; }
        if (pick < 0 && g_nvis) pick = g_vis[0];
        wchar_t t[64]; swprintf(t, 64, TR(L"%d chaînes"), g_nch); SetState(t);
        if (pick >= 0 && C.autoplay) PlayChannel(pick);
        else {
            g_cur = pick; g_userStopped = 1; FillMainList();
            SetHostMsg(TR(L"Choisissez une chaîne dans la liste\n(ou ← → pour zapper)."));
        }
        if (g_vlcState == 1) PipResume();
        TunerRefresh();                         /* modèle, firmware, mise à jour disponible */
    }
    free(r);
}

/* ------------------------------------------------------------------ */
/* Plein écran                                                         */
/* ------------------------------------------------------------------ */
static void LayoutMain(void);

/* Style de la fenêtre principale selon le mode (normal / bordure fine / plein écran). */
static DWORD MainStyle(void)
{
    DWORD base = WS_CLIPCHILDREN | (IsWindowVisible(g_main) ? WS_VISIBLE : 0);
    if (g_full) return base | WS_POPUP;
    if (C.thin) return base | WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    return base | WS_OVERLAPPEDWINDOW;
}

static int ThinFrame(void) { return C.thin && !g_full; }
static int ThinB(void)     { return ThinFrame() ? S(2) : 0; }       /* liseré visible */
static int AutoBar(void)   { return g_full || (C.thin && C.thinHideBar); }

/* Active le minuteur qui fait apparaître la barre au survol (plein écran, bordure fine). */
static void UpdateAutoBar(void)
{
    if (AutoBar()) SetTimer(g_main, TMR_FS, 200, NULL);
    else { KillTimer(g_main, TMR_FS); g_fsBar = 0; }
}

/* Coins arrondis Windows 11 aussi en bordure fine (sans effet ailleurs). */
static void ApplyCorners(void)
{
    typedef HRESULT (WINAPI *DwmSetAttr)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetAttr fn; static int tried;
    if (!tried) {
        tried = 1;
        HMODULE m = LoadLibraryW(L"dwmapi.dll");
        if (m) fn = (DwmSetAttr)(void (*)(void))GetProcAddress(m, "DwmSetWindowAttribute");
    }
    if (!fn) return;
    DWORD pref = g_full ? 1 /* DWMWCP_DONOTROUND */ : 2 /* DWMWCP_ROUND */;
    fn(g_main, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &pref, sizeof pref);
}

/* Passe en plein écran (sur l'écran de la fenêtre) ou revient à la fenêtre. */
static void SetFullscreen(int on)
{
    if (on == g_full) return;
    if (on) {
        g_wpPrev.length = sizeof g_wpPrev;
        GetWindowPlacement(g_main, &g_wpPrev);
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi);
        g_full = 1; g_fsBar = 0;
        SetWindowLongW(g_main, GWL_STYLE, (LONG)MainStyle());
        SetWindowPos(g_main, NULL, mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        g_full = 0;
        SetWindowLongW(g_main, GWL_STYLE, (LONG)MainStyle());
        SetWindowPlacement(g_main, &g_wpPrev);
        SetWindowPos(g_main, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    ApplyCorners();
    UpdateAutoBar();
    BarTexts();
    LayoutMain();
    SetFocus(g_main);
}

/* Bascule bordure fine : la zone cliente (donc l'image) garde sa place à l'écran. */
static void SetThin(int on)
{
    on = !!on;
    if (on == C.thin) return;
    if (g_full) { C.thin = on; SettingsSync(); return; }   /* appliqué en sortant du plein écran */
    if (IsZoomed(g_main)) ShowWindow(g_main, SW_RESTORE);
    RECT r; GetClientRect(g_main, &r);
    MapWindowPoints(g_main, NULL, (POINT *)&r, 2);
    C.thin = on;
    DWORD st = MainStyle();
    SetWindowLongW(g_main, GWL_STYLE, (LONG)st);
    if (!on) AdjustWindowRectExForDpi(&r, st, FALSE, (DWORD)GetWindowLongW(g_main, GWL_EXSTYLE), g_dpi);
    SetWindowPos(g_main, NULL, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    ApplyCorners();
    UpdateAutoBar();
    LayoutMain();
    SettingsSync();
    Flash(on ? TR(L"Bordure fine  (B pour revenir)") : TR(L"Fenêtre normale"));
}

/* ---- Tailles prédéfinies : « 1080p » = image 1920×1080, ou « 1280x720 » ---- */
typedef struct { wchar_t label[24]; int w, h; } SizePreset;

/* Analyse les tailles prédéfinies du bouton Taille (« 1080p, 720p, 1280x720… »). */
static int ParseSizes(SizePreset *out, int max)
{
    wchar_t buf[256]; wcsncpy(buf, C.sizes, 255); buf[255] = 0;
    int n = 0; wchar_t *ctx = NULL;
    for (wchar_t *t = wcstok(buf, L",; \t", &ctx); t && n < max; t = wcstok(NULL, L",; \t", &ctx)) {
        for (wchar_t *q = t; *q; q++) if (*q == L'\u00D7' || *q == L'X') *q = L'x';
        int w = 0, h = 0;
        size_t len = wcslen(t);
        if (len > 1 && (t[len-1] == L'p' || t[len-1] == L'P')) {
            h = _wtoi(t);
            w = ((h * 16) / 9 + 1) & ~1;        /* 16:9, largeur paire */
        } else if (swscanf(t, L"%dx%d", &w, &h) != 2) continue;
        if (w < 64 || h < 64 || w > 8192 || h > 8192) continue;
        if (len > 1 && (t[len-1] == L'p' || t[len-1] == L'P')) swprintf(out[n].label, 24, L"%dp", h);
        else swprintf(out[n].label, 24, L"%d\u00D7%d", w, h);
        out[n].w = w; out[n].h = h; n++;
    }
    return n;
}

/* Met à jour le libellé du bouton Taille. */
static void UpdateSizeButton(void)
{
    BarTexts();
}

/* Change le texte d'un bouton seulement s'il est différent (évite le scintillement). */
static void SetBtnText(int id, const wchar_t *t)
{
    wchar_t cur[64]; GetDlgItemTextW(g_main, id, cur, 64);
    if (wcscmp(cur, t)) SetDlgItemTextW(g_main, id, t);
}

/* Libellés des boutons de la barre, complets ou courts (fenêtre étroite). */
static void BarTexts(void)
{
    if (!g_main) return;
    int k = g_compact;
    SizePreset ps[16]; int n = ParseSizes(ps, 16);
    wchar_t sz[40];
    if (C.sizeIdx >= 0 && C.sizeIdx < n) swprintf(sz, 40, k ? L"%ls" : L"\u25A3  %ls", ps[C.sizeIdx].label);
    else wcscpy(sz, k ? L"\u25A3" : TR(L"\u25A3  Taille"));
    int rec = RecForCh(g_cur) >= 0;
    SetBtnText(IDC_PREV, k ? L"\u25C0" : TR(L"\u25C0  CH\u2212"));
    SetBtnText(IDC_NEXT, k ? L"\u25B6" : TR(L"CH+  \u25B6"));
    SetBtnText(IDC_PAUSE, g_paused ? (k ? L"\u25BA" : TR(L"Lecture")) : (k ? L"\u2016" : TR(L"Pause")));
    SetBtnText(IDC_STOP, k ? L"\u25A0" : TR(L"Stop"));
    SetBtnText(IDC_RECBTN, rec ? (k ? TR(L"\u25A0 REC") : TR(L"\u25A0  Arrêter l'enreg.")) : (k ? TR(L"\u25CF REC") : TR(L"\u25CF  Enregistrer")));
    SetBtnText(IDC_MUTE, C.muted ? (k ? TR(L"Son") : TR(L"Rétablir")) : TR(L"Muet"));
    SetBtnText(IDC_SETTINGS, k ? L"\u2699" : TR(L"\u2699  Paramètres"));
    SetBtnText(IDC_FULL, k ? L"\u26F6" : (g_full ? TR(L"Fenêtre") : TR(L"Plein écran")));
    SetBtnText(IDC_SIZEBTN, sz);
    SetBtnText(IDC_TOPBTN, C.topmost ? (k ? L"\u25B2" : TR(L"\u25B2  Premier plan")) : (k ? L"\u25BD" : TR(L"\u25BD  Arrière-plan")));
    SetBtnText(IDC_GUIDEBTN, k ? L"\u2637" : TR(L"\u2637  Guide"));
    SetBtnText(IDC_LANGBTN, k ? L"\u266B" : TR(L"\u266B  Langue"));
    SetBtnText(IDC_PIPBTN, k ? L"\u25F2" : TR(L"\u25F2  PIP"));
    SetBtnText(IDC_RECLIST, k ? L"\u25A4" : TR(L"\u25A4  Enregistrements"));
    SetBtnText(IDC_CHANS, k ? L"\u2630" : TR(L"\u2630  Chaînes"));
}

/* Redimensionne la fenêtre pour que l'image ait exactement la taille prédéfinie choisie. */
static void ApplySizePreset(int idx)
{
    SizePreset ps[16]; int n = ParseSizes(ps, 16);
    if (!n) { Flash(TR(L"Aucune taille définie (\u2699 Paramètres)")); return; }
    if (idx < 0 || idx >= n) idx = 0;
    if (g_full) SetFullscreen(0);
    if (IsZoomed(g_main) || IsIconic(g_main)) ShowWindow(g_main, SW_RESTORE);

    /* Taille cliente = image demandée + liste + barre (si fixe) + liseré. */
    int b = ThinB();
    int listW = C.showlist ? S(240) : 0;
    int barH = AutoBar() ? 0 : S(46);
    RECT r = { 0, 0, ps[idx].w + listW + 2 * b, ps[idx].h + barH + 2 * b };
    DWORD st = (DWORD)GetWindowLongW(g_main, GWL_STYLE);
    if (!C.thin) AdjustWindowRectExForDpi(&r, st, FALSE, (DWORD)GetWindowLongW(g_main, GWL_EXSTYLE), g_dpi);
    int w = r.right - r.left, h = r.bottom - r.top;

    /* Centrée sur la position actuelle, contenue dans l'écran de travail. */
    RECT cur; GetWindowRect(g_main, &cur);
    MONITORINFO mi = { sizeof mi };
    GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork;
    int clipped = 0;
    if (w > wa.right - wa.left) { w = wa.right - wa.left; clipped = 1; }
    if (h > wa.bottom - wa.top) { h = wa.bottom - wa.top; clipped = 1; }
    int x = (cur.left + cur.right - w) / 2, y = (cur.top + cur.bottom - h) / 2;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;
    if (x + w > wa.right) x = wa.right - w;
    if (y + h > wa.bottom) y = wa.bottom - h;
    SetWindowPos(g_main, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);

    C.sizeIdx = idx;
    UpdateSizeButton();
    wchar_t t[96];
    swprintf(t, 96, clipped ? TR(L"Image %d\u00D7%d : limitée par l'écran") : TR(L"Image %d\u00D7%d"), ps[idx].w, ps[idx].h);
    Flash(t);
}

/* Menu de la flèche du bouton Taille. */
static void ShowSizeMenu(int x, int y, UINT align)
{
    SizePreset ps[16]; int n = ParseSizes(ps, 16);
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < n; i++) {
        wchar_t t[64]; swprintf(t, 64, L"%ls\t%d\u00D7%d", ps[i].label, ps[i].w, ps[i].h);
        AppendMenuW(m, MF_STRING | (C.sizeIdx == i ? MF_CHECKED : 0), IDM_SIZE0 + i, t);
    }
    if (n) AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_SIZEDEF, TR(L"Définir les tailles…"));
    TrackPopupMenu(m, TPM_RIGHTBUTTON | align, x, y, 0, g_main, NULL);
    DestroyMenu(m);
}

/* Minuteur : montre / cache la barre de commandes selon la position de la souris. */
static void FsTick(void)
{
    POINT pt; RECT rc;
    GetCursorPos(&pt); GetWindowRect(g_main, &rc);
    int near_ = PtInRect(&rc, pt) && pt.y >= rc.bottom - S(70);
    DWORD now = GetTickCount();
    if (near_) {
        g_fsLastNear = now;
        if (!g_fsBar) { g_fsBar = 1; LayoutMain(); }
    } else if (g_fsBar && now - g_fsLastNear > 2500) {
        g_fsBar = 0; LayoutMain();
    }
}

/* ------------------------------------------------------------------ */
/* Fenêtre principale                                                  */
/* ------------------------------------------------------------------ */
typedef struct { int id; const wchar_t *txt; const wchar_t *tip; int w, prio, right, sw; } BarItem;   /* sw : largeur compacte */
static const BarItem BAR[] = {
    { IDC_PREV,     L"◀  CH−",      L"Chaîne précédente  (←)",               78, 0, 0, 40 },
    { IDC_NEXT,     L"CH+  ▶",      L"Chaîne suivante  (→)",                 78, 0, 0, 40 },
    { IDC_PAUSE,    L"Pause",        L"Pause / lecture  (Espace)",            72, 1, 0, 40 },
    { IDC_STOP,     L"Stop",         L"Arrêter la lecture  (S)",              60, 4, 0, 40 },
    { IDC_RECBTN,   L"\u25CF  Enregistrer", L"Enregistrer la chaîne jusqu'à la fin de l'émission  (R) · flèche : durée, arrêt", 128, 1, 0, 72 },
    { IDC_VOL,      NULL,            L"Volume  (↑ ↓ ou molette sur l'image)", 130, 3, 0, 80 },
    { IDC_MUTE,     L"Muet",         L"Couper / rétablir le son  (M)",        76, 2, 0, 56 },
    { IDC_STATUS,   NULL,            NULL,                                     90, 6, 0, 0 },
    { IDC_SETTINGS, L"⚙  Paramètres", L"Paramètres  (P)",                     118, 0, 1, 40 },
    { IDC_FULL,     L"Plein écran",  L"Plein écran  (F, double-clic, Échap)",  100, 2, 1, 40 },
    { IDC_SIZEBTN,     L"\u25A3  Taille", L"Taille prédéfinie de l'image  (T = suivante, flèche = choisir)", 108, 1, 1, 78 },
    { IDC_TOPBTN,   L"\u25BD  Arrière-plan", L"Toujours au premier plan / fenêtre normale  (A)", 122, 4, 1, 40 },
    { IDC_GUIDEBTN, L"\u2637  Guide", L"Guide TV  (G)", 90, 3, 1, 40 },
    { IDC_LANGBTN,  L"\u266B  Langue", L"Langue audio et sous-titres  (V : piste audio suivante, U : sous-titres)", 100, 3, 1, 40 },
    { IDC_PIPBTN,   L"\u25F2  PIP", L"Image dans l'image : seconde chaîne (X) · clic sur une image = son de cette image, double-clic sur l'encart = inverser (W)", 76, 3, 1, 40 },
    { IDC_RECLIST,  L"\u25A4  Enregistrements", L"Liste des enregistrements  (E)", 150, 3, 1, 40 },
    { IDC_CHANS,    L"☰  Chaînes",   L"Afficher / masquer la liste  (L)",      98, 5, 1, 40 },
};

/* Mise en page de la fenêtre principale : bandeau, image, liste, barre de commandes (libellés courts ou
   boutons masqués si la place manque). */
static void LayoutMain(void)
{
    RECT rc; GetClientRect(g_main, &rc);
    int b = ThinB();                       /* liseré de la bordure fine */
    int W = rc.right - 2 * b, H = rc.bottom - 2 * b;
    int showBar = !AutoBar() || g_fsBar;
    int barH = showBar ? S(46) : 0;
    int listW = (C.showlist && !g_full) ? S(240) : 0;
    if (listW > W / 2) listW = W / 2;

    int banH = (g_bannerOn && !g_full) ? S(38) : 0;     /* bandeau de mise à jour */

    HDWP d = BeginDeferWindowPos(24);
    if (g_banner) d = DeferWindowPos(d, g_banner, NULL, b, b, W, banH, SWP_NOZORDER | SWP_NOACTIVATE | (banH ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    d = DeferWindowPos(d, g_host, NULL, b, b + banH, W - listW, H - barH - banH, SWP_NOZORDER | SWP_NOACTIVATE);
    int plH = (listW && PlCount() >= 2) ? S(32) : 0;   /* menu des playlists au-dessus de la liste */
    if (g_plCombo) d = DeferWindowPos(d, g_plCombo, NULL, b + W - listW + S(4), b + banH + S(3), listW - S(8), S(300),
                                      SWP_NOZORDER | SWP_NOACTIVATE | (plH ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    int grpH = (listW && g_ngrp) ? S(32) : 0;           /* menu des groupes au-dessus de la liste */
    if (g_grpCombo) d = DeferWindowPos(d, g_grpCombo, NULL, b + W - listW + S(4), b + banH + plH + S(3), listW - S(8), S(400),
                                       SWP_NOZORDER | SWP_NOACTIVATE | (grpH ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    grpH += plH;
    d = DeferWindowPos(d, g_list, NULL, b + W - listW, b + banH + grpH, listW, H - barH - banH - grpH,
                       SWP_NOZORDER | SWP_NOACTIVATE | (listW ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));

    /* Barre : on masque les éléments les moins prioritaires si la place manque. */
    /* Place insuffisante : d'abord masquer l'accessoire (état, liste, stop…),
       puis passer en libellés courts, enfin masquer les moins prioritaires. */
    int pad = S(8), gap = S(6), avail = W - 2 * pad, level = 0, cmp = 1;
    {
        static const int tryLv[] = { 6, 5, 4, 5, 4, 3, 2, 1, 0 };
        static const int tryCp[] = { 0, 0, 0, 1, 1, 1, 1, 1, 1 };
        for (int t = 0; t < COUNT(tryLv); t++) {
            int tot = 0;
            for (int i = 0; i < COUNT(BAR); i++) {
                if (BAR[i].prio > tryLv[t] || (tryCp[t] && BAR[i].id == IDC_STATUS)) continue;
                tot += S(tryCp[t] ? BAR[i].sw : BAR[i].w) + gap;
            }
            level = tryLv[t]; cmp = tryCp[t];
            if (tot - gap <= avail) break;
        }
    }
    if (cmp != g_compact) { g_compact = cmp; BarTexts(); }
#define BW(i) S(g_compact ? BAR[i].sw : BAR[i].w)
    int bh = S(30), by = b + H - barH + (barH - bh) / 2;
    int xl = b + pad, xr = b + W - pad;
    for (int i = 0; i < COUNT(BAR); i++) {
        if (BAR[i].id == IDC_STATUS || BAR[i].right) continue;
        HWND h = GetDlgItem(g_main, BAR[i].id);
        int vis = showBar && BAR[i].prio <= level;
        d = DeferWindowPos(d, h, NULL, xl, by, BW(i), bh,
                           SWP_NOZORDER | SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        if (vis) xl += BW(i) + gap;
    }
    for (int i = 0; i < COUNT(BAR); i++) {
        if (!BAR[i].right) continue;
        HWND h = GetDlgItem(g_main, BAR[i].id);
        int vis = showBar && BAR[i].prio <= level;
        if (vis) xr -= BW(i);
        d = DeferWindowPos(d, h, NULL, xr, by, BW(i), bh,
                           SWP_NOZORDER | SWP_NOACTIVATE | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
        if (vis) xr -= gap;
    }
#undef BW
    int sv = showBar && level >= 6 && !g_compact;
    d = DeferWindowPos(d, g_status, NULL, xl + S(6), by, xr - xl - S(6), bh,
                       SWP_NOZORDER | SWP_NOACTIVATE | (sv ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    EndDeferWindowPos(d);
    InvalidateRect(g_main, NULL, TRUE);
}

/* Met à jour la barre d'état, les boutons et le titre de la fenêtre. */
static void UpdateStatus(void)
{
    if (!g_status) return;
    wchar_t t[512];
    if (GetTickCount() < g_flashUntil) { SetWindowTextW(g_status, g_flash); return; }
    int nrec = RecCount();
    wchar_t rec[48] = L"";
    if (nrec == 1) wcscpy(rec, TR(L"\u25CF REC   ·   "));
    else if (nrec > 1) swprintf(rec, 48, TR(L"\u25CF REC \u00D7%d   ·   "), nrec);
    if (g_digits[0]) swprintf(t, 512, TR(L"Chaîne n° %ls_"), g_digits);
    else if (g_fileMode) {
        wchar_t pos[48] = L"";
        if (g_vlcState == 1 && g_playing) {
            wchar_t a[24], b[24];
            FmtDur(EngTime() / 1000, a, 24);
            FmtDur(EngLength() / 1000, b, 24);
            swprintf(pos, 48, L"   ·   %ls / %ls", a, b);
        }
        swprintf(t, 512, L"%ls\u25B6 %ls   ·   %ls%ls", rec, g_fileTitle, g_state, pos);
    }
    else if (g_cur >= 0)
    {
        const Prog *pr = ProgAt(GuideForCh(g_cur), NowEpoch(), NULL);
        wchar_t ts[48], tsx[56] = L"";
        if (TsStatusText(ts, 48)) swprintf(tsx, 56, L"   ·   %ls", ts);   /* différé */
        swprintf(t, 512, L"%ls%ls   ·   %ls%ls%ls%ls%ls%ls", rec, g_ch[g_cur].name, g_state, tsx, g_size[0] ? L"   ·   " : L"", g_size,
                 pr && pr->title ? L"   ·   " : L"", pr && pr->title ? pr->title : L"");
    }
    else swprintf(t, 512, L"%ls%ls", rec, g_state);
    if (g_pipOn && g_pipCh >= 0 && g_pipCh < g_nch && !g_digits[0]) {
        size_t n = wcslen(t);
        swprintf(t + n, 512 - n, TR(L"   ·   \u25F2 PIP : %ls%ls"), g_ch[g_pipCh].name, PipHasSound() ? L"  \u266A" : L"");
    }
    SetWindowTextW(g_status, t);
    BarTexts();

    wchar_t title[400];
    if (g_fileMode) swprintf(title, 400, L"%ls — %ls", g_fileTitle, APP_NAME);
    else if (g_cur >= 0) swprintf(title, 400, L"%ls — %ls", g_ch[g_cur].name, APP_NAME);
    else wcscpy(title, APP_NAME);
    SetWindowTextW(g_main, title);
    if (g_hud && IsWindowVisible(g_hud)) InvalidateRect(g_hud, NULL, FALSE);
}

/* Applique « toujours au premier plan » et l'état du bouton. */
static void ApplyTopmost(void)
{
    SetWindowPos(g_main, C.topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    HWND b = GetDlgItem(g_main, IDC_TOPBTN);
    Button_SetCheck(b, C.topmost ? BST_CHECKED : BST_UNCHECKED);
    BarTexts();
}

/* Bouton / touche A : premier plan ou fenêtre normale. */
static void SetTopmost(int on)
{
    C.topmost = !!on;
    ApplyTopmost();
    SettingsSync();
    Flash(C.topmost ? TR(L"Toujours au premier plan") : TR(L"Fenêtre normale (arrière-plan possible)"));
}

/* Polices de la fenêtre principale pour le DPI de l'écran. */
static void ApplyMainFonts(void)
{
    if (g_font) DeleteObject(g_font);
    if (g_fontBig) DeleteObject(g_fontBig);
    g_font = MakeFont(g_dpi, 10, FW_NORMAL);
    g_fontBig = MakeFont(g_dpi, 13, FW_NORMAL);
    EnumChildWindows(g_main, SetFontProc, (LPARAM)g_font);
    if (g_fontSmall) DeleteObject(g_fontSmall);
    g_fontSmall = MakeFont(g_dpi, 8, FW_NORMAL);
    SendMessageW(g_list, LB_SETITEMHEIGHT, 0, S(42));
    if (g_gw) GuideFonts();
}

static BOOL CALLBACK DisableProc(HWND h, LPARAM l) { (void)l; EnableWindow(h, FALSE); return TRUE; }

/* Chaîne d'une playlist IPTV (pas un tuner HDHomeRun) qui n'a encore donné aucune image : flux sans doute
   mort ou géo-bloqué (libVLC a déjà attendu ~25 s) : pas de nouvelle tentative, message tout de suite. */
static int DeadIptv(void)
{
    return !g_everPlayed && g_cur >= 0 && g_cur < g_nch && !strstr(g_ch[g_cur].url, ":5004/auto/");
}

/* Événement du lecteur (libVLC ou MPC) pour l'image principale : état, nouvelle tentative en cas de
   coupure, langue mémorisée. */
static void OnVlcEvent(int type, int val)
{
    switch (type) {
    case EV_Opening:   g_playing = 0; g_paused = 0; g_mediaUp = 1; SetState(TR(L"Ouverture…")); break;
    case EV_Buffering:
        g_mediaUp = 1;
        if (!g_playing) { wchar_t t[48]; swprintf(t, 48, TR(L"Mise en mémoire %d %%"), val); SetState(t); }
        if (!g_playing && g_pipOn) ApplyAudio();   /* PIP ouvert : une seule image a le son, dès le départ */
        break;
    case EV_Playing:
        g_playing = 1; g_paused = 0; g_retries = 0; g_everPlayed = 1;
        ApplyAudio(); ApplyVideoOpts();
        EnumChildWindows(g_host, DisableProc, 0);
        SetState(TR(L"En lecture"));
        SetTimer(g_main, TMR_SIZE, 800, NULL);
        if (!PipHasSound()) SetTimer(g_main, TMR_TRACKS, 1500, NULL);   /* langue mémorisée */
        if (!g_acOn && !g_fileMode) SetTimer(g_main, TMR_AC4, 4000, NULL); /* son AC-4 (ATSC 3.0) ? */
        if (g_rw) RecRowsUpdate();
        break;
    case EV_Vout: {
        EnumChildWindows(g_host, DisableProc, 0);
        unsigned w = 0, h = 0;
        if (EngVideoSize(&w, &h) == 0 && w) swprintf(g_size, 48, L"%u×%u", w, h);
        ApplyVideoOpts();
        UpdateStatus();
        break; }
    case EV_Paused:  g_paused = 1; SetState(TR(L"En pause")); if (g_rw) RecRowsUpdate(); break;
    case EV_Stopped:
        if (g_failStop) { g_failStop = 0; g_playing = 0; g_paused = 0; g_size[0] = 0; UpdateStatus(); break; }
        /* Arrêt que personne n'a demandé (flux IPTV injoignable : libVLC abandonne au bout de ~25 s sans
           signaler d'erreur) : traité comme une erreur, donc nouvelle tentative puis message. */
        if (g_mediaUp && !g_userStopped && !g_fileMode && !g_engine && g_cur >= 0) {
            g_mediaUp = 0; g_size[0] = 0;
            OnVlcEvent(EV_Error, 0);
            break;
        }
        g_playing = 0; g_paused = 0; g_size[0] = 0;
        SetState(TR(L"Arrêté"));
        if (g_userStopped) SetHostMsg(TR(L"Lecture arrêtée.\nEspace ou double-clic sur une chaîne pour reprendre."));
        break;
    case EV_EndReached:
    case EV_Error:
        g_playing = 0; g_paused = 0;
        if (g_fileMode && type == EV_EndReached) {
            SetState(TR(L"Fin de l'enregistrement"));
            SetHostMsg(TR(L"Fin de l'enregistrement.\nEspace pour le revoir, ou choisissez une chaîne."));
        } else if (!g_userStopped && !g_fileMode && g_cur >= 0 && g_retries < (DeadIptv() ? 0 : 5)) {
            wchar_t t[96]; swprintf(t, 96, TR(L"%ls — nouvelle tentative…"), type == EV_Error ? TR(L"Erreur de lecture") : TR(L"Flux interrompu"));
            SetState(t); SetHostMsg(t);
            SetTimer(g_main, TMR_RETRY, 1500u * (unsigned)(g_retries + 1), NULL);
        } else {
            SetState(type == EV_Error ? TR(L"Erreur de lecture") : TR(L"Fin du flux"));
            if (!g_engine && g_vlcState == 1 && !g_fileMode) {     /* lecteur arrêté : plus d'image figée sous le message */
                g_failStop = 1; g_mediaUp = 0;
                EnterCriticalSection(&g_cs); g_req.has = 1; g_req.stop = 1; LeaveCriticalSection(&g_cs);
                SetEvent(g_wake);
            }
            if (DeadIptv())
                SetHostMsg(TR(L"Cette chaîne ne répond pas : son flux est peut-être arrêté ou réservé à un autre pays.\nChoisissez une autre chaîne."));
            else SetHostMsg(TR(L"Impossible de lire cette chaîne.\nVérifiez le tuner / la playlist, ou augmentez le cache dans ⚙ Paramètres."));
        }
        break;
    }
}

#include "guide_ui.h"
#include "sched.h"
#include "record.h"
#include "pip.h"
#include "tracks.h"
#include "tuner.h"
#include "discover.h"
#include "update.h"

static void OpenSettings(int editCh);

/* ------------------------------------------------------------------ */
/* HUD : incrustation (chaîne, état, heure, volume) au-dessus de l'image */
/* ------------------------------------------------------------------ */
static HFONT g_hudBig, g_hudSmall;
static UINT  g_hudDpi;

/* Polices du HUD (recréées si le DPI change). */
static void HudFonts(void)
{
    if (g_hudBig && g_hudDpi == g_dpi) return;
    if (g_hudBig) DeleteObject(g_hudBig);
    if (g_hudSmall) DeleteObject(g_hudSmall);
    g_hudBig = MakeFont(g_dpi, 17, FW_SEMIBOLD);
    g_hudSmall = MakeFont(g_dpi, 10, FW_NORMAL);
    g_hudDpi = g_dpi;
}

/* Cache le HUD. */
static void HideHud(void)
{
    if (!g_hud) return;
    KillTimer(g_main, TMR_HUD);
    ShowWindow(g_hud, SW_HIDE);
}

/* Place le HUD en haut à gauche de la zone vidéo (suit fenêtre, plein écran, bordure fine). */
static void HudPlace(void)
{
    if (!g_hud) return;
    if (!IsWindowVisible(g_main) || IsIconic(g_main) || !IsWindowVisible(g_host)) { ShowWindow(g_hud, SW_HIDE); return; }
    RECT r; GetWindowRect(g_host, &r);
    int m = S(16), w = S(480), hh = ((g_fileMode && !PipHasSound()) || GuideForCh(HudCh())) ? S(158) : S(108);
    if (w > r.right - r.left - 2 * m) w = r.right - r.left - 2 * m;
    if (w < S(180) || hh > r.bottom - r.top - 2 * m) { ShowWindow(g_hud, SW_HIDE); return; }
    SetWindowRgn(g_hud, CreateRoundRectRgn(0, 0, w + 1, hh + 1, S(18), S(18)), FALSE);
    SetWindowPos(g_hud, HWND_TOP, r.left + m, r.top + m, w, hh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_hud, NULL, FALSE);
}

/* Montre le HUD pendant la durée réglée. */
static void ShowHud(void)
{
    if (!g_hud || g_quitting) return;
    if (C.hudSecs <= 0) { HideHud(); return; }
    HudFonts();
    HudPlace();
    SetTimer(g_main, TMR_HUD, (UINT)C.hudSecs * 1000u, NULL);
}

/* Dessin du HUD : chaîne, programme en cours / suivant (ou position d'un enregistrement), état, volume,
   témoin REC. */
static void HudPaint(HDC dc, int W, int H)
{
    HBRUSH bg = CreateSolidBrush(RGB(16, 17, 22));
    RECT rc = { 0, 0, W, H }; FillRect(dc, &rc, bg); DeleteObject(bg);
    HBRUSH ac = CreateSolidBrush(PipHasSound() ? RGB(255, 150, 30) : RGB(0, 120, 215));
    RECT a = { 0, 0, S(6), H }; FillRect(dc, &a, ac); DeleteObject(ac);
    SetBkMode(dc, TRANSPARENT);
    int x = S(22), right = W - S(18), y = S(10);

    /* Ligne 1 : numéro + nom de la chaîne, heure à droite */
    wchar_t num[16] = L"", clk[16];
    const wchar_t *name = TR(L"Aucune chaîne");
    int hc = HudCh();
    if (g_fileMode && !PipHasSound()) { wcscpy(num, L"\u25B6"); name = g_fileTitle; }
    else if (hc >= 0 && hc < g_nch) {
        const Channel *c = &g_ch[hc];
        int v = VisPos(hc);
        if (c->num[0]) wcscpy(num, c->num); else swprintf(num, 16, L"%d", v + 1);
        name = c->name;
        size_t n = wcslen(num);
        if (!wcsncmp(name, num, n) && name[n] == L' ') { name += n; while (*name == L' ') name++; }
    }
    SYSTEMTIME st; GetLocalTime(&st); FmtTimeST(&st, clk, 16);
    SelectObject(dc, g_hudSmall);
    RECT ck = { x, y + S(6), right, y + S(30) };
    SetTextColor(dc, RGB(150, 150, 160));
    DrawTextW(dc, clk, -1, &ck, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    SIZE cs; GetTextExtentPoint32W(dc, clk, (int)wcslen(clk), &cs);
    if (RecCount()) {   /* témoin REC à gauche de l'heure */
        const wchar_t *rt = TR(L"\u25CF REC");
        SIZE rs; GetTextExtentPoint32W(dc, rt, (int)wcslen(rt), &rs);
        RECT rr = { right - cs.cx - S(14) - rs.cx, y + S(6), right - cs.cx - S(14), y + S(30) };
        SetTextColor(dc, RGB(255, 70, 70));
        DrawTextW(dc, rt, -1, &rr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        cs.cx += rs.cx + S(14);
    }
    SelectObject(dc, g_hudBig);
    RECT t = { x, y, right - cs.cx - S(12), y + S(34) };
    if (num[0]) {
        SetTextColor(dc, RGB(64, 170, 255));
        DrawTextW(dc, num, -1, &t, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
        SIZE ns; GetTextExtentPoint32W(dc, num, (int)wcslen(num), &ns);
        t.left += ns.cx + S(14);
    }
    SetTextColor(dc, RGB(245, 245, 250));
    DrawTextW(dc, name, -1, &t, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    /* Guide : programme en cours (avec avancement) et suivant */
    y += S(38);
    {
        const Prog *nx = NULL, *pr = ProgAt(GuideForCh(hc), NowEpoch(), &nx);
        if (g_fileMode && !PipHasSound()) {   /* enregistrement : position */
            long long len = EngLength();
            long long tt = EngTime();
            wchar_t a[24], b[24], l1[80];
            FmtDur(tt < 0 ? 0 : tt / 1000, a, 24); FmtDur(len < 0 ? 0 : len / 1000, b, 24);
            swprintf(l1, 80, TR(L"Enregistrement   %ls / %ls"), a, b);
            SelectObject(dc, g_hudSmall);
            SetTextColor(dc, RGB(240, 240, 246));
            RECT g1 = { x, y, right, y + S(20) };
            DrawTextW(dc, l1, -1, &g1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            int px = len > 0 ? x + (int)((long long)(right - x) * tt / len) : x;
            HBRUSH tb = CreateSolidBrush(RGB(58, 60, 70)); RECT r0 = { x, y + S(24), right, y + S(30) }; FillRect(dc, &r0, tb); DeleteObject(tb);
            HBRUSH fb = CreateSolidBrush(RGB(255, 80, 80)); RECT r1 = { x, y + S(24), px, y + S(30) }; FillRect(dc, &r1, fb); DeleteObject(fb);
            SetTextColor(dc, RGB(150, 152, 165));
            RECT g2 = { x, y + S(32), right, y + S(48) };
            DrawTextW(dc, TR(L"\u2190 / \u2192 : reculer 10 s / avancer 30 s"), -1, &g2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            y += S(50);
        } else if (GuideForCh(hc)) {
            wchar_t a[16], b[16], l1[200], l2b[200];
            if (pr) { FmtHM(pr->st, a); FmtHM(pr->en, b); swprintf(l1, 200, L"%ls – %ls   %ls", a, b, pr->title ? pr->title : L""); }
            else wcscpy(l1, TR(L"Programme inconnu"));
            SelectObject(dc, g_hudSmall);
            SetTextColor(dc, RGB(240, 240, 246));
            RECT g1 = { x, y, right, y + S(20) };
            DrawTextW(dc, l1, -1, &g1, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            if (pr) {
                long long now = NowEpoch();
                int bx1 = right, px = x + (int)((long long)(bx1 - x) * (now - pr->st) / (pr->en - pr->st));
                HBRUSH tb = CreateSolidBrush(RGB(58, 60, 70)); RECT r0 = { x, y + S(22), bx1, y + S(25) }; FillRect(dc, &r0, tb); DeleteObject(tb);
                HBRUSH fb = CreateSolidBrush(RGB(64, 170, 255)); RECT r1 = { x, y + S(22), px, y + S(25) }; FillRect(dc, &r1, fb); DeleteObject(fb);
            }
            if (nx) { FmtHM(nx->st, a); swprintf(l2b, 200, TR(L"Ensuite  %ls   %ls"), a, nx->title ? nx->title : L""); }
            else wcscpy(l2b, L"");
            SetTextColor(dc, RGB(150, 152, 165));
            RECT g2 = { x, y + S(28), right, y + S(48) };
            DrawTextW(dc, l2b, -1, &g2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            y += S(50);
        }
    }

    /* Ligne : message éphémère, sinon état · résolution */
    wchar_t l2[160];
    if (GetTickCount() < g_flashUntil) wcsncpy(l2, g_flash, 159), l2[159] = 0;
    else if (PipHasSound()) swprintf(l2, 160, L"\u25F2 PIP   \u266A   ·   %ls", g_pipState);
    else swprintf(l2, 160, L"%ls%ls%ls", g_state, g_size[0] ? L"   ·   " : L"", g_size);
    SelectObject(dc, g_hudSmall);
    SetTextColor(dc, RGB(190, 190, 200));
    RECT t2 = { x, y, right, y + S(22) };
    DrawTextW(dc, l2, -1, &t2, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    /* Ligne 3 : volume (barre 0-150 %, repère à 100 %) */
    y += S(28);
    const wchar_t *lbl = C.muted ? TR(L"Muet") : TR(L"Volume");
    wchar_t pct[16]; swprintf(pct, 16, L"%d %%", C.volume);
    SetTextColor(dc, C.muted ? RGB(255, 95, 95) : RGB(190, 190, 200));
    RECT l3 = { x, y - S(2), x + S(70), y + S(18) };
    DrawTextW(dc, lbl, -1, &l3, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    RECT p3 = { right - S(60), y - S(2), right, y + S(18) };
    DrawTextW(dc, pct, -1, &p3, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    int bx0 = x + S(72), bx1 = right - S(68), by = y + S(4), bh = S(8);
    if (bx1 > bx0) {
        HBRUSH tr = CreateSolidBrush(RGB(58, 60, 70));
        RECT bar = { bx0, by, bx1, by + bh }; FillRect(dc, &bar, tr); DeleteObject(tr);
        int fill = bx0 + (bx1 - bx0) * C.volume / 150;
        HBRUSH fb = CreateSolidBrush(C.muted ? RGB(110, 110, 118) : (C.volume > 100 ? RGB(255, 170, 40) : RGB(0, 140, 255)));
        RECT f = { bx0, by, fill, by + bh }; FillRect(dc, &f, fb); DeleteObject(fb);
        int mark = bx0 + (bx1 - bx0) * 100 / 150;
        HBRUSH mb = CreateSolidBrush(RGB(220, 220, 230));
        RECT mk = { mark, by - S(3), mark + S(2), by + bh + S(3) }; FillRect(dc, &mk, mb); DeleteObject(mb);
    }
}

/* Fenêtre du HUD : transparente aux clics, dessinée hors écran puis copiée. */
static LRESULT CALLBACK HudProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HDC md = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(md, bm);
        HGDIOBJ of = SelectObject(md, g_hudSmall);
        HudPaint(md, rc.right, rc.bottom);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, md, 0, 0, SRCCOPY);
        SelectObject(md, of); SelectObject(md, ob);
        DeleteObject(bm); DeleteDC(md);
        EndPaint(h, &ps);
        return 0; }
    }
    return DefWindowProcW(h, msg, w, l);
}

/* Menu du clic droit sur l'image. */
static void ShowVideoMenu(int x, int y)
{
    HMENU m = CreatePopupMenu(), a = CreatePopupMenu(), dm = CreatePopupMenu();
    PipSoundItems(m);                       /* PIP ouvert : choix de la source du son en premier */
    AppendMenuW(m, MF_STRING | (g_paused ? MF_CHECKED : 0), IDC_PAUSE, TR(L"Pause\tEspace"));
    if (g_tsOn && (g_tsPauseAt || TsDelayMs() >= 1000)) AppendMenuW(m, MF_STRING, IDM_TSLIVE, TR(L"Retour au direct\tD"));
    AppendMenuW(m, MF_STRING, IDC_STOP, TR(L"Stop\tS"));
    AppendMenuW(m, MF_STRING | (C.muted ? MF_CHECKED : 0), IDC_MUTE, TR(L"Muet\tM"));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_full ? MF_CHECKED : 0), IDC_FULL, TR(L"Plein écran\tF"));
    AppendMenuW(m, MF_STRING | (C.showlist ? MF_CHECKED : 0), IDC_CHANS, TR(L"Liste des chaînes\tL"));
    for (int i = 0; i < COUNT(ASPECT_OPTS); i++)
        AppendMenuW(a, MF_STRING | (C.aspect == i ? MF_CHECKED : 0), IDM_ASPECT0 + i, TR(ASPECT_OPTS[i].label));
    for (int i = 0; i < COUNT(DEINT_OPTS); i++)
        AppendMenuW(dm, MF_STRING | (C.deint == i ? MF_CHECKED : 0), IDM_DEINT0 + i, TR(DEINT_OPTS[i].label));
    AppendMenuW(m, MF_POPUP | (g_engine ? MF_GRAYED : 0), (UINT_PTR)a, TR(L"Format d'image"));
    AppendMenuW(m, MF_POPUP | (g_engine ? MF_GRAYED : 0), (UINT_PTR)dm, TR(L"Désentrelacement"));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_GUIDE, TR(L"Guide TV…\tG"));
    AppendMenuW(m, MF_STRING | (g_cur < 0 ? MF_GRAYED : 0), IDC_RECBTN, RecForCh(g_cur) >= 0 ? TR(L"Arrêter l'enregistrement\tR") : TR(L"Enregistrer cette chaîne\tR"));
    AppendMenuW(m, MF_STRING, IDC_RECLIST, TR(L"Enregistrements…\tE"));
    { HMENU tm = CreatePopupMenu(); TracksMenuFill(tm); AppendMenuW(m, MF_POPUP, (UINT_PTR)tm, TR(L"Langue et sous-titres")); }
    AppendMenuW(m, MF_STRING | (g_pipOn ? MF_CHECKED : 0) | (g_engine != ENG_VLC ? MF_GRAYED : 0), IDM_PIPTOGGLE, TR(L"Image dans l'image (PIP)\tX"));
    if (g_pipOn) AppendMenuW(m, MF_STRING | (g_fileMode ? MF_GRAYED : 0), IDM_PIPSWAP, TR(L"Inverser avec l'image principale\tW"));
    AppendMenuW(m, MF_STRING | (C.thin ? MF_CHECKED : 0), IDM_THIN, TR(L"Bordure fine\tB"));
    {
        HMENU sz = CreatePopupMenu();
        SizePreset ps[16]; int n = ParseSizes(ps, 16);
        for (int i = 0; i < n; i++) {
            wchar_t t[64]; swprintf(t, 64, L"%ls\t%d\u00D7%d", ps[i].label, ps[i].w, ps[i].h);
            AppendMenuW(sz, MF_STRING | (C.sizeIdx == i ? MF_CHECKED : 0), IDM_SIZE0 + i, t);
        }
        if (n) AppendMenuW(sz, MF_SEPARATOR, 0, NULL);
        AppendMenuW(sz, MF_STRING, IDM_SIZEDEF, TR(L"Définir les tailles…"));
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sz, TR(L"Taille de l'image"));
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDC_SETTINGS, TR(L"⚙  Paramètres…\tP"));
    if (C.thin && !g_full) {
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, IDM_MINIMIZE, TR(L"Réduire"));
        AppendMenuW(m, MF_STRING, IDM_QUIT, TR(L"Quitter\tAlt+F4"));
    }
    TrackPopupMenu(m, TPM_RIGHTBUTTON, x, y, 0, g_main, NULL);
    DestroyMenu(m);
}

static POINT g_dragPt; static int g_dragArm;

/* En bordure fine, les 6 px du bord appartiennent à la fenêtre principale (poignées). */
static int NearMainEdge(LPARAM l)
{
    if (!ThinFrame()) return 0;
    POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    RECT r; GetWindowRect(g_main, &r);
    int g = S(6);
    return p.x < r.left + g || p.x >= r.right - g || p.y < r.top + g || p.y >= r.bottom - g;
}

/* Sous-classe de la liste : en bordure fine, laisse les bords à la fenêtre principale (redimensionnement). */
static LRESULT CALLBACK ListSubProc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (msg == WM_NCHITTEST && NearMainEdge(l)) return HTTRANSPARENT;
    return DefSubclassProc(h, msg, w, l);
}

/* Zone vidéo : message d'attente, clic (son de l'image principale, déplacement en bordure fine), double-
   clic, menu, molette. */
static LRESULT CALLBACK HostProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        if (!g_playing) {
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(165, 165, 170));
            HGDIOBJ of = SelectObject(dc, g_fontBig);
            RECT t = rc; InflateRect(&t, -S(24), 0);
            RECT c = t; DrawTextW(dc, g_hostMsg, -1, &c, DT_CENTER | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
            t.top = g_hostTextTop >= 0 ? g_hostTextTop : (rc.bottom - (c.bottom - c.top)) / 2;   /* boutons VLC dessous */
            t.bottom = t.top + (c.bottom - c.top);
            DrawTextW(dc, g_hostMsg, -1, &t, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
            SelectObject(dc, of);
        }
        EndPaint(h, &ps);
        return 0; }
    case WM_NCHITTEST:
        if (NearMainEdge(l)) return HTTRANSPARENT;   /* redimensionnement par la fenêtre principale */
        break;
    case WM_LBUTTONDOWN:
        SetFocus(g_main);
        if (g_pipOn) PipSetActive(0);              /* clic sur l'image principale : son principal */
        if (ThinFrame()) { g_dragPt.x = GET_X_LPARAM(l); g_dragPt.y = GET_Y_LPARAM(l); g_dragArm = 1; SetCapture(h); }
        return 0;
    case WM_MOUSEMOVE:
        if (g_dragArm && (w & MK_LBUTTON)) {
            int dx = GET_X_LPARAM(l) - g_dragPt.x, dy = GET_Y_LPARAM(l) - g_dragPt.y;
            if (abs(dx) > GetSystemMetrics(SM_CXDRAG) || abs(dy) > GetSystemMetrics(SM_CYDRAG)) {
                g_dragArm = 0; ReleaseCapture();
                SendMessageW(g_main, WM_SYSCOMMAND, SC_MOVE | HTCAPTION, 0);   /* glisser = déplacer */
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_dragArm) { g_dragArm = 0; ReleaseCapture(); }
        return 0;
    case WM_LBUTTONDBLCLK: SetFullscreen(!g_full); return 0;
    case WM_RBUTTONUP: { POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ClientToScreen(h, &p); ShowVideoMenu(p.x, p.y); return 0; }
    case WM_MOUSEWHEEL: SetVolume(C.volume + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? 5 : -5)); return 0;
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); if (g_mpcWnd) MpcFit(); if (g_pipOn) PipPlace(); HostButtonsLayout(); return 0;
    case WM_COMMAND:
        if (LOWORD(w) == IDC_VLCDL) { OpenVlcDownload(g_main); return 0; }
        if (LOWORD(w) == IDC_VLCRETRY) { RetryVlc(0); return 0; }
        break;
    }
    return DefWindowProcW(h, msg, w, l);
}

/* Valide le numéro de chaîne saisi au clavier. */
static void CommitDigits(void)
{
    KillTimer(g_main, TMR_DIGITS);
    if (!g_digits[0]) return;
    int target = -1;
    for (int v = 0; v < g_nvis; v++) if (!wcscmp(g_ch[g_vis[v]].num, g_digits)) { target = g_vis[v]; break; }
    if (target < 0) { int n = _wtoi(g_digits); if (n >= 1 && n <= g_nvis) target = g_vis[n - 1]; }
    g_digits[0] = 0;
    if (target >= 0) PlayActive(target); else UpdateStatus();
}

/* Raccourcis clavier de la fenêtre principale ; renvoie 1 si la touche est traitée. */
static int HandleKey(WPARAM vk)
{
    if (GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0 && vk >= '1' && vk < '1' + NPL) {   /* Ctrl+1…5 : playlist */
        if (PlUrl((int)(vk - '1'))[0]) PlSwitch((int)(vk - '1'));
        return 1;
    }
    if (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0) return 0;
    if ((vk >= '0' && vk <= '9') || (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)) {
        size_t n = wcslen(g_digits);
        if (n < 5) { g_digits[n] = (wchar_t)(L'0' + (vk >= VK_NUMPAD0 ? vk - VK_NUMPAD0 : vk - '0')); g_digits[n+1] = 0; }
        SetTimer(g_main, TMR_DIGITS, 1300, NULL);
        UpdateStatus();
        return 1;
    }
    switch (vk) {
    case VK_LEFT:  if (g_fileMode && !PipHasSound()) SeekRel(-10000); else Zap(-1); return 1;
    case VK_RIGHT: if (g_fileMode && !PipHasSound()) SeekRel(30000); else Zap(1); return 1;
    case 'X': PipToggle(); return 1;
    case 'V': TrackCycle(0); return 1;
    case 'U': TrackCycle(1); return 1;
    case 'W': PipSwap(); return 1;
    case VK_TAB: if (g_pipOn) { PipSetActive(!g_pipActive); return 1; } return 0;
    case VK_PRIOR: Zap(-1); return 1;
    case VK_NEXT:  Zap(1);  return 1;
    case 'R': RecToggleCur(); return 1;
    case 'E': OpenRecordings(); return 1;
    case VK_UP:    SetVolume(C.volume + 5); return 1;
    case VK_DOWN:  SetVolume(C.volume - 5); return 1;
    case VK_SPACE: TogglePause(); return 1;
    case VK_RETURN: if (g_digits[0]) { CommitDigits(); return 1; } return 0;
    case 'F': case VK_F11: SetFullscreen(!g_full); return 1;
    case VK_ESCAPE: if (g_full) { SetFullscreen(0); return 1; } return 0;
    case 'M': ToggleMute(); return 1;
    case 'S': StopPlayback(); return 1;
    case 'L': C.showlist = !C.showlist; LayoutMain(); SettingsSync(); return 1;
    case 'P': case VK_F2: OpenSettings(-1); return 1;
    case 'B': SetThin(!C.thin); return 1;
    case 'A': SetTopmost(!C.topmost); return 1;
    case 'I': ShowHud(); return 1;
    case 'D': TsLive(); return 1;
    case 'G': OpenGuide(); return 1;
    case 'T': { SizePreset ps[16]; int n = ParseSizes(ps, 16); if (n) ApplySizePreset((C.sizeIdx + 1) % n); return 1; }
    }
    return 0;
}

/* Procédure de la fenêtre principale : création, mise en page, commandes, minuteurs et messages des
   threads. */
static LRESULT CALLBACK MainProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE: {
        g_main = h;
        g_dpi = GetDpiForWindow(h);
        g_host = CreateWindowExW(0, L"VlcMasterVideo", NULL, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                                 0, 0, 10, 10, h, (HMENU)(INT_PTR)IDC_HOST, g_hi, NULL);
        g_vlcDlBtn    = Mk(g_host, WC_BUTTONW, TR(L"Télécharger VLC (gratuit)"), BS_PUSHBUTTON, 0, IDC_VLCDL);
        g_vlcRetryBtn = Mk(g_host, WC_BUTTONW, TR(L"Réessayer"), BS_PUSHBUTTON, 0, IDC_VLCRETRY);
        ShowWindow(g_vlcDlBtn, SW_HIDE); ShowWindow(g_vlcRetryBtn, SW_HIDE);
        g_list = Mk(h, WC_LISTBOXW, NULL, LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP, 0, IDC_LIST);
        SetWindowTheme(g_list, L"Explorer", NULL);
        g_grpCombo = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL, 0, IDC_GROUP);
        ShowWindow(g_grpCombo, SW_HIDE);
        g_plCombo = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL, 0, IDC_PLAYLIST);
        ShowWindow(g_plCombo, SW_HIDE);
        PlFillCombo();
        SetWindowSubclass(g_list, ListSubProc, 1, 0);
        g_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                0, 0, 0, 0, h, NULL, g_hi, NULL);
        for (int i = 0; i < COUNT(BAR); i++) {
            HWND c;
            if (BAR[i].id == IDC_VOL) {
                c = g_vol = Mk(h, TRACKBAR_CLASSW, NULL, TBS_HORZ | TBS_NOTICKS | TBS_BOTH | WS_TABSTOP, 0, IDC_VOL);
                SendMessageW(c, TBM_SETRANGE, TRUE, MAKELPARAM(0, 150));
                SendMessageW(c, TBM_SETPAGESIZE, 0, 10);
            } else if (BAR[i].id == IDC_STATUS) {
                c = g_status = Mk(h, WC_STATICW, L"", SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, 0, IDC_STATUS);
            } else {
                c = Mk(h, WC_BUTTONW, TR(BAR[i].txt), ((BAR[i].id == IDC_SIZEBTN || BAR[i].id == IDC_RECBTN) ? BS_SPLITBUTTON : (BAR[i].id == IDC_TOPBTN || BAR[i].id == IDC_PIPBTN) ? (BS_AUTOCHECKBOX | BS_PUSHLIKE) : BS_PUSHBUTTON) | WS_TABSTOP, 0, BAR[i].id);
            }
            if (BAR[i].tip) {
                TTTOOLINFOW ti; memset(&ti, 0, sizeof ti);
                ti.cbSize = sizeof ti; ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
                ti.hwnd = h; ti.uId = (UINT_PTR)c; ti.lpszText = (LPWSTR)TR(BAR[i].tip);
                SendMessageW(g_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
            }
        }
        ApplyMainFonts();
        SetHostMsg(TR(L"Chargement…"));
        ApplyAudio();
        return 0; }

    case WM_SIZE:
        if (w != SIZE_MINIMIZED) LayoutMain();
        PipPlace();
        if (g_hud && IsWindowVisible(g_hud)) HudPlace();
        if (w == SIZE_MINIMIZED) HideHud();
        TsBadgeUpdate();
        return 0;
    case WM_MOVE:
        if (g_pipOn) PipPlace();
        if (g_hud && IsWindowVisible(g_hud)) HudPlace();
        TsBadgeUpdate();
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)l;
        mm->ptMinTrackSize.x = S(200); mm->ptMinTrackSize.y = S(120);
        return 0; }

    case WM_ERASEBKGND: {
        HDC dc = (HDC)w; RECT rc; GetClientRect(h, &rc);
        FillRect(dc, &rc, GetSysColorBrush(COLOR_BTNFACE));
        int b = ThinB();
        if (b) {
            HBRUSH br = CreateSolidBrush(GetActiveWindow() == h ? RGB(0, 103, 192) : RGB(90, 90, 96));
            RECT e;
            SetRect(&e, 0, 0, rc.right, b);                 FillRect(dc, &e, br);
            SetRect(&e, 0, rc.bottom - b, rc.right, rc.bottom); FillRect(dc, &e, br);
            SetRect(&e, 0, 0, b, rc.bottom);                FillRect(dc, &e, br);
            SetRect(&e, rc.right - b, 0, rc.right, rc.bottom);  FillRect(dc, &e, br);
            DeleteObject(br);
        }
        return 1; }

    case WM_ACTIVATE:
        if (ThinFrame()) InvalidateRect(h, NULL, TRUE);   /* couleur du liseré */
        if (LOWORD(w) != WA_INACTIVE) RetryVlc(1);         /* retour dans l'appli après avoir installé VLC */
        break;

    case WM_NCHITTEST:
        if (ThinFrame()) {
            POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            RECT r; GetWindowRect(h, &r);
            int g = S(6), c = S(16);
            int L = p.x < r.left + g, R = p.x >= r.right - g, T = p.y < r.top + g, B = p.y >= r.bottom - g;
            int Lc = p.x < r.left + c, Rc = p.x >= r.right - c, Tc = p.y < r.top + c, Bc = p.y >= r.bottom - c;
            if ((T && Lc) || (L && Tc)) return HTTOPLEFT;
            if ((T && Rc) || (R && Tc)) return HTTOPRIGHT;
            if ((B && Lc) || (L && Bc)) return HTBOTTOMLEFT;
            if ((B && Rc) || (R && Bc)) return HTBOTTOMRIGHT;
            if (L) return HTLEFT;
            if (R) return HTRIGHT;
            if (T) return HTTOP;
            if (B) return HTBOTTOM;
            return HTCAPTION;          /* fond de la barre : déplacer la fenêtre */
        }
        break;

    case WM_NCLBUTTONDBLCLK:
        if (ThinFrame() && w == HTCAPTION) { SetFullscreen(1); return 0; }
        break;

    case WM_ENTERSIZEMOVE: GetWindowRect(h, &g_sizeMoveRc); return 0;
    case WM_EXITSIZEMOVE: {
        RECT r; GetWindowRect(h, &r);
        if (r.right - r.left != g_sizeMoveRc.right - g_sizeMoveRc.left
            || r.bottom - r.top != g_sizeMoveRc.bottom - g_sizeMoveRc.top) {
            C.sizeIdx = -1; UpdateSizeButton();       /* taille libre */
        }
        return 0; }

    case WM_NOTIFY: {
        NMHDR *nh = (NMHDR *)l;
        if (nh->idFrom == IDC_SIZEBTN && nh->code == BCN_DROPDOWN) {
            RECT r; GetWindowRect(nh->hwndFrom, &r);
            ShowSizeMenu(r.right, r.top, TPM_RIGHTALIGN | TPM_BOTTOMALIGN);
            return 0;
        }
        if (nh->idFrom == IDC_RECBTN && nh->code == BCN_DROPDOWN) {
            RECT r; GetWindowRect(nh->hwndFrom, &r);
            ShowRecMenu(r.left, r.top, TPM_LEFTALIGN | TPM_BOTTOMALIGN);
            return 0;
        }
        break; }

    case WM_DPICHANGED: {
        g_dpi = HIWORD(w);
        ApplyMainFonts();
        RECT *r = (RECT *)l;
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        LayoutMain();
        return 0; }

    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id == IDC_LIST) {
            if (HIWORD(w) == LBN_SELCHANGE) {
                int s = (int)SendMessageW(g_list, LB_GETCURSEL, 0, 0);
                if (s >= 0 && s < g_nvis && (g_vis[s] != HudCh() || (g_fileMode && !PipHasSound()))) PlayActive(g_vis[s]);
            }
            return 0;
        }
        if (id >= IDM_ASPECT0 && id < IDM_ASPECT0 + COUNT(ASPECT_OPTS)) {
            C.aspect = id - IDM_ASPECT0; ApplyVideoOpts(); SettingsSync(); Flash(TR(ASPECT_OPTS[C.aspect].label)); return 0;
        }
        if (id >= IDM_SIZE0 && id < IDM_SIZE0 + 16) { ApplySizePreset(id - IDM_SIZE0); return 0; }
        if (RecCommand(id)) return 0;
        if (PipCommand(id)) return 0;
        if (TracksCommand(id)) return 0;
        if (id >= IDM_DEINT0 && id < IDM_DEINT0 + COUNT(DEINT_OPTS)) {
            C.deint = id - IDM_DEINT0; ApplyVideoOpts(); SettingsSync(); return 0;
        }
        switch (id) {
        case IDC_PREV: Zap(-1); break;
        case IDC_NEXT: Zap(1); break;
        case IDC_PAUSE: TogglePause(); break;
        case IDC_STOP: StopPlayback(); break;
        case IDC_MUTE: ToggleMute(); break;
        case IDC_FULL: SetFullscreen(!g_full); break;
        case IDC_CHANS: C.showlist = !C.showlist; LayoutMain(); SettingsSync(); break;
        case IDC_SETTINGS: OpenSettings(-1); break;
        case IDC_SIZEBTN: { SizePreset ps[16]; int n = ParseSizes(ps, 16);
                         if (n) ApplySizePreset((C.sizeIdx + 1) % n); else OpenSettings(-2); break; }
        case IDM_SIZEDEF: OpenSettings(-2); break;
        case IDM_THIN: SetThin(!C.thin); break;
        case IDC_GUIDEBTN: case IDM_GUIDE: OpenGuide(); break;
        case IDM_TSLIVE: TsLive(); break;
        case IDC_RECBTN: RecToggleCur(); break;
        case IDC_RECLIST: OpenRecordings(); break;
        case IDC_PIPBTN: PipToggle(); break;
        case IDC_LANGBTN: { RECT r; GetWindowRect(GetDlgItem(h, IDC_LANGBTN), &r);
                            ShowTracksMenu(r.right, r.top, TPM_RIGHTALIGN | TPM_BOTTOMALIGN); break; }
        case IDC_TOPBTN: SetTopmost(Button_GetCheck(GetDlgItem(h, IDC_TOPBTN)) == BST_CHECKED); break;
        case IDM_MINIMIZE: ShowWindow(h, SW_MINIMIZE); break;
        case IDM_QUIT: PostMessageW(h, WM_CLOSE, 0, 0); break;
        case IDM_PLAY: PlayChannel(g_menuCh); break;
        case IDM_RENAME: OpenSettings(g_menuCh); break;
        case IDM_HIDE:
            if (g_menuCh >= 0 && g_menuCh < g_nch) { g_ch[g_menuCh].hidden = 1; ChannelsChanged(1); if (g_set) FillLV(); }
            break;
        case IDM_SHOWWEB: C.showWeb = !C.showWeb; ChannelsChanged(0); break;
        case IDC_GROUP:                         /* groupe choisi : la liste n'affiche que ses chaînes */
            if (HIWORD(w) == CBN_SELCHANGE) {
                int s = (int)SendMessageW(g_grpCombo, CB_GETCURSEL, 0, 0);
                if (s <= 0 || s > g_ngrp) wcscpy(C.group, L"*"); else wcscpy(C.group, g_grp[s - 1]);
                RebuildVisible(); FillMainList(); UpdateStatus();
                if (VisPos(g_cur) >= 0) SendMessageW(g_list, LB_SETTOPINDEX, (WPARAM)VisPos(g_cur), 0);
            } else if (HIWORD(w) == CBN_CLOSEUP) SetFocus(g_main);   /* les touches reviennent au lecteur */
            break;
        case IDC_PLAYLIST:                      /* autre playlist mémorisée */
            if (HIWORD(w) == CBN_SELCHANGE) {
                int s = (int)SendMessageW(g_plCombo, CB_GETCURSEL, 0, 0);
                if (s >= 0) PlSwitch((int)SendMessageW(g_plCombo, CB_GETITEMDATA, (WPARAM)s, 0));
            } else if (HIWORD(w) == CBN_CLOSEUP) SetFocus(g_main);
            break;
        }
        return 0; }

    case WM_MEASUREITEM:
        if (w == IDC_LIST) { ((MEASUREITEMSTRUCT *)l)->itemHeight = (UINT)S(42); return TRUE; }
        break;
    case WM_DRAWITEM:
        if (w == IDC_LIST) { DrawChannelItem((DRAWITEMSTRUCT *)l); return TRUE; }
        break;

    case WM_CONTEXTMENU:
        if ((HWND)w == g_list) {
            POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) }, c = p;
            ScreenToClient(g_list, &c);
            DWORD r = (DWORD)SendMessageW(g_list, LB_ITEMFROMPOINT, 0, MAKELPARAM(c.x, c.y));
            if (HIWORD(r) || LOWORD(r) >= (DWORD)g_nvis) return 0;
            g_menuCh = g_vis[LOWORD(r)];
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING | MF_DEFAULT, IDM_PLAY, TR(L"Regarder"));
            AppendMenuW(m, MF_STRING | (RecForCh(g_menuCh) >= 0 ? MF_GRAYED : 0), IDM_RECCH, TR(L"\u25CF  Enregistrer (jusqu'à la fin de l'émission)"));
            AppendMenuW(m, MF_STRING | (g_engine != ENG_VLC ? MF_GRAYED : 0), IDM_PIPCH, TR(L"\u25F2  Regarder en PIP"));
            AppendMenuW(m, MF_STRING, IDM_RENAME, TR(L"Renommer…"));
            AppendMenuW(m, MF_STRING, IDM_HIDE, TR(L"Masquer de la liste"));
            if (g_nweb) {                       /* playlist IPTV avec des liens de sites vidéo */
                AppendMenuW(m, MF_SEPARATOR, 0, NULL);
                AppendMenuW(m, MF_STRING | (C.showWeb ? MF_CHECKED : 0), IDM_SHOWWEB, TR(L"Afficher les liens YouTube, Dailymotion et Twitch (souvent illisibles)"));
            }
            TrackPopupMenu(m, TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
            DestroyMenu(m);
            return 0;
        }
        break;

    case WM_HSCROLL:
        if ((HWND)l == g_vol) {
            int v = (int)SendMessageW(g_vol, TBM_GETPOS, 0, 0);
            if (v != C.volume || C.muted) SetVolume(v);
        }
        return 0;

    case WM_TIMER:
        switch (w) {
        case TMR_FS: FsTick(); break;
        case TMR_DIGITS: CommitDigits(); break;
        case TMR_RETRY: KillTimer(h, TMR_RETRY); g_retries++; g_mediaUp = 0; RequestPlayCur(); break;
        case TMR_FLASH: KillTimer(h, TMR_FLASH); UpdateStatus(); break;
        case TMR_HUD: HideHud(); break;
        case TMR_GUIDE: GuideTimer(); break;
        case TMR_REC: RecTick(); break;
        case TMR_MPC: MpcTick(); break;
        case TMR_SCHED: SchedTick(); break;
        case TMR_TS: TsTick(); break;
        case TMR_AC4: Ac4Check(); break;
        case TMR_UPDCHECK:
            SetTimer(h, TMR_UPDCHECK, 12u * 3600u * 1000u, NULL);   /* puis toutes les 12 h */
            if (C.updCheck) UpdCheck(0);
            break;
        case TMR_TRACKS: KillTimer(h, TMR_TRACKS); TracksApplyPref(); break;
        case TMR_PIPRETRY: KillTimer(h, TMR_PIPRETRY); if (g_pipOn) PipRequest(0); break;
        case TMR_MINUTE:   /* avancement des programmes */
            InvalidateRect(g_list, NULL, FALSE);
            if (g_grid) InvalidateRect(g_grid, NULL, FALSE);
            UpdateStatus();
            if (g_fileMode && g_hud && IsWindowVisible(g_hud)) InvalidateRect(g_hud, NULL, FALSE);
            break;
        case TMR_SIZE: {
            static int tries;
            unsigned vw = 0, vh = 0;
            if (g_vlcState == 1 && g_playing && EngVideoSize(&vw, &vh) == 0 && vw) {
                swprintf(g_size, 48, L"%u×%u", vw, vh); UpdateStatus();
                KillTimer(h, TMR_SIZE); tries = 0;
            } else if (!g_playing || ++tries > 15) { KillTimer(h, TMR_SIZE); tries = 0; }
            break; }
        case TMR_FORCEQUIT: KillTimer(h, TMR_FORCEQUIT); DestroyWindow(h); break;
        }
        return 0;

    case WM_APP_VLCREADY:
        if (w) {
            g_vlcState = 1;
            HostButtonsLayout();                       /* VLC trouvé : plus de boutons */
            ApplyAudio(); ApplyVideoOpts();
            if (g_quitting) break;
            if (g_cur >= 0 && !g_userStopped) PlayChannel(g_cur);     /* pas si lecture automatique désactivée */
            else if (!g_nch) SetHostMsg(g_hostMsg);
            PipResume();
        } else {
            g_vlcState = -1; g_workerAlive = 0;
            if (g_quitting) { DestroyWindow(h); return 0; }
            ShowVlcMissing();                          /* message + Télécharger VLC / Réessayer */
            SetState(TR(L"VLC indisponible"));
        }
        SettingsSync();
        return 0;

    case WM_APP_VLCEVENT: OnVlcEvent((int)w, (int)l); return 0;
    case WM_APP_GUIDE: OnGuide(w, (GuideResult *)l); return 0;
    case WM_APP_REC: RecFinished((int)w); return 0;
    case WM_APP_PIPEVENT: OnPipEvent((int)w, (int)l); return 0;
    case WM_APP_TUNER: OnTuner((TunerInfo *)l); return 0;
    case WM_APP_UPD: OnUpd((UpdInfo *)l); return 0;
    case WM_APP_DISC: OnDisc((DiscResult *)l); return 0;
    case WM_APP_AC4DL: OnAc4Dl((Ac4DlResult *)l); return 0;
    case WM_APP_SCAN: OnScan(w, l); return 0;
    case WM_COPYDATA:
        if (g_engine && l) { MpcOnCopyData((const COPYDATASTRUCT *)l); return TRUE; }
        break;
    case WM_APP_PLAYLIST: OnPlaylist(w, (PlResult *)l); return 0;
    case WM_APP_WORKERDONE:
        g_workerAlive = 0;
        if (g_quitting) DestroyWindow(h);
        return 0;

    case WM_CLOSE: {
        if (g_nsch) {   /* programmations en attente : rien ne se fera si l'appli est fermée */
            wchar_t q[400];
            swprintf(q, 400, TR(L"%d enregistrement(s) programmé(s) ne se feront que si HomeRun Player est ouvert à l'heure prévue.\n\nQuitter quand même ? (les programmations sont gardées pour le prochain lancement)"), g_nsch);
            if (MessageBoxW(h, q, APP_NAME, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return 0;
        }
        int nrec = RecCount();
        if (nrec) {
            wchar_t q[200];
            swprintf(q, 200, TR(L"%d enregistrement%ls en cours.\n\nQuitter quand même ? (les fichiers déjà enregistrés sont conservés)"),
                     nrec, nrec > 1 ? TR(L"s") : L"");
            if (MessageBoxW(h, q, APP_NAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return 0;
        }
        WINDOWPLACEMENT wp = { sizeof wp };
        if (g_full) wp = g_wpPrev; else GetWindowPlacement(h, &wp);
        C.mainrc = wp.rcNormalPosition; C.mainmax = (wp.showCmd == SW_SHOWMAXIMIZED);
        if (g_set) DestroyWindow(g_set);
        if (g_gw) DestroyWindow(g_gw);
        if (g_rw) DestroyWindow(g_rw);
        if (g_pip) ShowWindow(g_pip, SW_HIDE);
        SaveConfig();
        g_quitting = 1;
        RecStopAll();
        if (g_engine) { KillTimer(h, TMR_MPC); MpcQuit(); }
        HideHud();
        ShowWindow(h, SW_HIDE);
        if (g_workerAlive) {
            EnterCriticalSection(&g_cs); g_req.quit = 1; LeaveCriticalSection(&g_cs);
            SetEvent(g_wake);
            SetTimer(h, TMR_FORCEQUIT, 5000, NULL);
        } else DestroyWindow(h);
        return 0; }

    case WM_DESTROY:
        TsShutdown();      /* différé : segments temporaires effacés */
        Ac4Shutdown();     /* relais AC-4 : ffmpeg arrêté */
        if (g_restart) {   /* changement de moteur : relance */
            wchar_t exe[MAX_PATH]; STARTUPINFOW si; PROCESS_INFORMATION pi;
            memset(&si, 0, sizeof si); si.cb = sizeof si;
            GetModuleFileNameW(NULL, exe, MAX_PATH);
            if (CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

/* ------------------------------------------------------------------ */
/* Fenêtre Paramètres (redimensionnable, mise en page adaptative)     */
/* ------------------------------------------------------------------ */
static int LayoutSettings(int W, int H, BOOL apply)
{
    /* Un onglet par rubrique : la fenêtre reste compacte (tient sur un écran 1080p
       même à 150 %) ; seul l'onglet affiché est positionné visible. */
    int m = SS(12), g = SS(8), rh = SS(26), lh = SS(19), hh = SS(24), sp = SS(6);
    int tabH = SS(30), x = m + SS(6), y0 = m + tabH + SS(14);
    int lw = W - 2 * x; if (lw > SS(680)) lw = SS(680);
    int labw = SS(170), cw = lw - labw - g, y = y0, need = 0, pg = 0;
    HDWP d = apply ? BeginDeferWindowPos(80) : NULL;
#define P(hw, X, Y, WW, HH) do { if (apply) d = DeferWindowPos(d, (hw), NULL, (X), (Y), (WW), (HH), SWP_NOZORDER | SWP_NOACTIVATE \
        | (pg == g_setPage || pg < 0 ? SWP_SHOWWINDOW : SWP_HIDEWINDOW)); if ((Y) + (HH) > need && (HH) < SS(200)) need = (Y) + (HH); } while (0)
#define HDR(i) do { P(U.hdr[i], x, y, lw, hh); P(U.line[i], x, y + hh, lw, 2); y += hh + SS(10); } while (0)
#define PAGE(n) do { pg = (n); y = y0; } while (0)
#define ROW(lbl, ctl, cwid, combo) do { P(lbl, x, y + (rh - lh) / 2, labw, lh); \
        P(ctl, x + labw + g, y, (cwid), (combo) ? rh + SS(200) : rh); y += rh + sp; } while (0)

    pg = -1;
    P(U.tab, m, m, W - 2 * m, tabH);

    PAGE(0);                                          /* Source et enregistrements */
    HDR(0);
    { int cw1 = SS(230), lw2 = SS(60);
      P(U.lblPl, x, y + (rh - lh) / 2, labw - SS(70), lh);
      P(U.plSel, x + labw - SS(70) + g, y, cw1, rh + SS(200));
      int nx = x + labw - SS(70) + g + cw1 + SS(14);
      P(U.lblPlName, nx, y + (rh - lh) / 2, lw2, lh);
      P(U.plName, nx + lw2 + g, y, x + lw - (nx + lw2 + g), rh); }
    y += rh + SS(10);
    P(U.lblUrl, x, y, lw, lh); y += lh + SS(4);
    { int bw = SS(34), rw = SS(110);
      P(U.url, x, y, lw - bw - rw - 2 * sp, rh);
      P(U.urlBr, x + lw - bw - rw - sp, y, bw, rh);
      P(U.reload, x + lw - rw, y, rw, rh); }
    y += rh + SS(6);
    P(U.detect, x, y, SS(230), rh); y += rh + SS(10);     /* recherche des HDHomeRun du réseau */
    P(U.lblEpg, x, y, lw, lh); y += lh + SS(4);           /* guide XMLTV de cette playlist */
    P(U.epg, x, y, lw - SS(34) - sp, rh);
    P(U.epgBr, x + lw - SS(34), y, SS(34), rh); y += rh + SS(6);
    P(U.guideChk, x, y, SS(190), rh);
    P(U.guideInfo, x + SS(196), y + (rh - lh) / 2, lw - SS(196), lh);
    y += rh + SS(14);
    P(U.lblRec, x, y, lw, lh); y += lh + SS(4);
    P(U.recdir, x, y, lw - SS(34) - sp, rh);
    P(U.recBr, x + lw - SS(34), y, SS(34), rh); y += rh + SS(8);
    P(U.lblMargin, x, y + (rh - lh) / 2, labw + SS(110), lh);
    P(U.margin, x + labw + SS(110) + g, y, SS(90), rh); y += rh + SS(16);
    P(U.tunerInfo, x, y, lw, lh * 2 + SS(2)); y += lh * 2 + SS(10);       /* HDHomeRun : modèle, firmware */
    P(U.scanBtn, x, y, SS(230), rh);
    P(U.tunerPage, x + SS(238), y, SS(170), rh); y += rh + SS(6);
    P(U.scanInfo, x, y, lw, lh); y += lh;

    PAGE(1);                                          /* Lecture */
    HDR(1);
    ROW(U.lblCache, U.cache, SS(110), 0);
    ROW(U.lblHw, U.hw, cw, 1);
    ROW(U.lblDeint, U.deint, cw, 1);
    ROW(U.lblAsp, U.aspect, cw, 1);
    ROW(U.lblDelay, U.delay, SS(110), 0);
    y += SS(10);
    P(U.timeshift, x, y, lw, rh); y += rh + SS(2);
    P(U.tsInfo, x + SS(18), y, lw - SS(18), lh * 3 + SS(4)); y += lh * 3 + SS(4);

    PAGE(2);                                          /* Interface */
    HDR(2);
    ROW(U.lblLang, U.lang, SS(220), 1);
    ROW(U.lblTime, U.timeFmt, SS(220), 1);
    y += SS(4);
    P(U.topmost, x, y, lw, rh);  y += rh;
    P(U.resume, x, y, lw, rh);   y += rh;
    P(U.autoplay, x, y, lw, rh); y += rh;
    P(U.showlist, x, y, lw, rh); y += rh;
    P(U.thin, x, y, lw, rh);     y += rh;
    P(U.thinbar, x, y, lw, rh);  y += rh + SS(6);
    P(U.lblSizes, x, y + (rh - lh) / 2, labw + SS(110), lh);
    P(U.sizes, x + labw + SS(110) + g, y, lw - labw - SS(110) - g, rh); y += rh + sp;
    P(U.lblHud, x, y + (rh - lh) / 2, labw + SS(110), lh);
    P(U.hud, x + labw + SS(110) + g, y, SS(90), rh); y += rh + SS(10);
    ROW(U.lblPipPos, U.pipPos, SS(220), 1);
    P(U.lblPipSize, x, y + (rh - lh) / 2, labw + SS(110), lh);
    P(U.pipSize, x + labw + SS(110) + g, y, SS(90), rh); y += rh + SS(14);
    P(U.updChk, x, y, lw, rh); y += rh + SS(4);
    P(U.updNow, x, y, SS(200), rh);
    P(U.updInfo, x + SS(208), y + (rh - lh) / 2, lw - SS(208), lh); y += rh;

    PAGE(3);                                          /* Moteur de lecture */
    HDR(3);
    ROW(U.lblEng, U.engine, cw, 1);
    y += SS(4);
    P(U.lblVlc, x, y, lw, lh); y += lh + SS(4);
    P(U.vlcdir, x, y, lw - SS(34) - sp, rh);
    P(U.vlcBr, x + lw - SS(34), y, SS(34), rh); y += rh + SS(8);
    P(U.lblMpc, x, y, lw, lh); y += lh + SS(4);
    P(U.mpcPath, x, y, lw - SS(34) - sp, rh);
    P(U.mpcBr, x + lw - SS(34), y, SS(34), rh); y += rh + SS(8);
    P(U.vlcInfo, x, y, lw, lh * 3); y += lh * 3 + SS(6);
    P(U.vlcDl, x, y, SS(250), rh); y += rh + SS(16);
    P(U.ac4Chk, x, y, lw, rh); y += rh + SS(4);                      /* son ATSC 3.0 (AC-4) */
    P(U.ac4Info, x, y, lw, lh * 3 + SS(2)); y += lh * 3 + SS(8);
    P(U.ac4Dl, x, y, SS(300), rh); y += rh;

    int closeY = H - m - rh;
    PAGE(4);                                          /* Chaînes : toute la largeur */
    { int cx = m + SS(6), cwd = W - 2 * cx;
      P(U.hdr[4], cx, y, cwd, hh); P(U.line[4], cx, y + hh, cwd, 2); y += hh + SS(10);
      int btnY = closeY - SS(12) - rh;
      int lvH = btnY - g - y; if (lvH < SS(80)) lvH = SS(80);
      if (apply) d = DeferWindowPos(d, U.lv, NULL, cx, y, cwd, lvH, SWP_NOZORDER | SWP_NOACTIVATE | (g_setPage == 4 ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
      if (y + SS(120) > need) need = y + SS(120);
      HWND bt[5] = { U.up, U.down, U.rename, U.orig, U.showall };
      int bw = (cwd - 4 * sp) / 5;
      for (int i = 0; i < 5; i++) {
          if (apply) d = DeferWindowPos(d, bt[i], NULL, cx + i * (bw + sp), btnY, bw, rh, SWP_NOZORDER | SWP_NOACTIVATE | (g_setPage == 4 ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
      }
      need += g + rh + SS(12); }

    pg = -1;
    if (apply) {
        d = DeferWindowPos(d, U.close, NULL, W - m - SS(120), closeY, SS(120), rh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        d = DeferWindowPos(d, U.hint, NULL, m, closeY + (rh - lh) / 2, W - 2 * m - SS(130), lh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        EndDeferWindowPos(d);
        HWND spins[5][2] = { { U.cacheSp, U.cache }, { U.delaySp, U.delay }, { U.hudSp, U.hud }, { U.marginSp, U.margin }, { U.pipSizeSp, U.pipSize } };
        int spg[5] = { 1, 1, 2, 0, 2 };
        for (int i = 0; i < 5; i++) {
            SendMessageW(spins[i][0], UDM_SETBUDDY, (WPARAM)spins[i][1], 0);
            ShowWindow(spins[i][0], spg[i] == g_setPage ? SW_SHOWNA : SW_HIDE);
        }
        ListView_SetColumnWidth(U.lv, 2, LVSCW_AUTOSIZE_USEHEADER);
    }
#undef P
#undef HDR
#undef PAGE
#undef ROW
    return need + SS(16) + rh + m;     /* hauteur minimale du contenu */
}

/* Affiche l'onglet pg de la fenêtre Paramètres. */
static void SettingsPage(int pg)
{
    if (pg < 0 || pg > 4 || !g_set) return;
    g_setPage = pg;
    TabCtrl_SetCurSel(U.tab, pg);
    RECT rc; GetClientRect(g_set, &rc);
    LayoutSettings(rc.right, rc.bottom, TRUE);
    InvalidateRect(g_set, NULL, TRUE);
}

/* Remplit la liste des chaînes de l'onglet Chaînes (Paramètres). */
static void FillLV(void)
{
    if (!g_set) return;
    g_lvFilling = 1;
    int sel = ListView_GetNextItem(U.lv, -1, LVNI_SELECTED);
    SendMessageW(U.lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(U.lv);
    for (int i = 0; i < g_nch; i++) {
        LVITEMW it; memset(&it, 0, sizeof it);
        it.mask = LVIF_TEXT; it.iItem = i; it.pszText = g_ch[i].name;
        ListView_InsertItem(U.lv, &it);
        wchar_t n[16]; if (g_ch[i].num[0]) wcscpy(n, g_ch[i].num); else swprintf(n, 16, L"%d", i + 1);
        ListView_SetItemText(U.lv, i, 1, n);
        wchar_t u[1024]; Utf8ToW(g_ch[i].url, u, 1024);
        ListView_SetItemText(U.lv, i, 2, u);
        ListView_SetCheckState(U.lv, i, !g_ch[i].hidden);
    }
    if (sel >= 0 && sel < g_nch) ListView_SetItemState(U.lv, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    SendMessageW(U.lv, WM_SETREDRAW, TRUE, 0);
    g_lvFilling = 0;
    wchar_t t[96]; swprintf(t, 96, TR(L"Chaînes  (%d, dont %d visibles)"), g_nch, g_nvis);
    SetWindowTextW(U.hdr[4], t);
}

/* Recopie les réglages courants dans les contrôles de la fenêtre Paramètres. */
static void SettingsSync(void)
{
    if (!g_set) return;
    g_setInit = 1;
    wchar_t cur[2048]; GetWindowTextW(U.url, cur, 2048);
    if (wcscmp(cur, C.playlist)) SetWindowTextW(U.url, C.playlist);
    SendMessageW(U.plSel, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < NPL; i++) { wchar_t t[128]; PlLabel(i, t, 128); SendMessageW(U.plSel, CB_ADDSTRING, 0, (LPARAM)t); }
    SendMessageW(U.plSel, CB_SETCURSEL, (WPARAM)C.plCur, 0);
    GetWindowTextW(U.plName, cur, 48);
    if (wcscmp(cur, C.plName[C.plCur])) SetWindowTextW(U.plName, C.plName[C.plCur]);
    GetWindowTextW(U.epg, cur, 1024);
    if (wcscmp(cur, C.plEpg[C.plCur])) SetWindowTextW(U.epg, C.plEpg[C.plCur]);
    SendMessageW(U.cacheSp, UDM_SETPOS32, 0, C.caching);
    SendMessageW(U.delaySp, UDM_SETPOS32, 0, C.delay);
    SendMessageW(U.hw, CB_SETCURSEL, (WPARAM)C.hw, 0);
    SendMessageW(U.deint, CB_SETCURSEL, (WPARAM)C.deint, 0);
    SendMessageW(U.aspect, CB_SETCURSEL, (WPARAM)C.aspect, 0);
    Button_SetCheck(U.topmost, C.topmost ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(U.resume, C.resume ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(U.autoplay, C.autoplay ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(U.timeshift, C.timeshift ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(U.showlist, C.showlist ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(U.thin, C.thin ? BST_CHECKED : BST_UNCHECKED);
    Button_SetCheck(U.thinbar, C.thinHideBar ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(U.thinbar, C.thin);
    SendMessageW(U.hudSp, UDM_SETPOS32, 0, C.hudSecs);
    Button_SetCheck(U.guideChk, C.guide ? BST_CHECKED : BST_UNCHECKED);
    SetWindowTextW(U.guideInfo, g_gdInfo);
    SendMessageW(U.marginSp, UDM_SETPOS32, 0, C.recMargin);
    GetWindowTextW(U.recdir, cur, MAX_PATH);
    if (wcscmp(cur, C.recdir)) SetWindowTextW(U.recdir, C.recdir);
    GetWindowTextW(U.sizes, cur, 256);
    if (wcscmp(cur, C.sizes)) SetWindowTextW(U.sizes, C.sizes);
    GetWindowTextW(U.vlcdir, cur, MAX_PATH);
    if (wcscmp(cur, C.vlcdir)) SetWindowTextW(U.vlcdir, C.vlcdir);
    SetWindowTextW(U.vlcInfo, g_vlcInfo);
    Ac4SettingsInfo();
    SendMessageW(U.engine, CB_SETCURSEL, (WPARAM)C.engine, 0);
    SendMessageW(U.lang, CB_SETCURSEL, (WPARAM)C.lang, 0);
    SendMessageW(U.timeFmt, CB_SETCURSEL, (WPARAM)C.timefmt, 0);
    Button_SetCheck(U.updChk, C.updCheck ? BST_CHECKED : BST_UNCHECKED);
    UpdSettingsInfo();
    SendMessageW(U.pipPos, CB_SETCURSEL, (WPARAM)C.pipCorner, 0);
    SendMessageW(U.pipSizeSp, UDM_SETPOS32, 0, C.pipSize);
    GetWindowTextW(U.mpcPath, cur, MAX_PATH);
    if (wcscmp(cur, C.mpcPath)) SetWindowTextW(U.mpcPath, C.mpcPath);
    {
        wchar_t det[MAX_PATH] = L"", keep[MAX_PATH];
        wcscpy(keep, C.mpcPath); C.mpcPath[0] = 0;
        if (C.engine) MpcFind(C.engine, det);
        wcscpy(C.mpcPath, keep);
        SendMessageW(U.mpcPath, EM_SETCUEBANNER, TRUE, (LPARAM)(det[0] ? det : C.engine ? TR(L"non trouvé") : L""));
        int v = C.engine == ENG_VLC;
        HWND vo[] = { U.cache, U.cacheSp, U.hw, U.deint, U.aspect, U.vlcdir, U.vlcBr, U.timeshift };
        for (int i = 0; i < (int)(sizeof vo / sizeof vo[0]); i++) EnableWindow(vo[i], v);
        EnableWindow(U.mpcPath, !v); EnableWindow(U.mpcBr, !v);
        if (C.engine != g_engine) {
            wchar_t t[600]; swprintf(t, 600, TR(L"%ls\n\u2192 « %ls » sera utilisé au prochain démarrage."), g_vlcInfo, TR(ENG_NAMES[C.engine]));
            SetWindowTextW(U.vlcInfo, t);
        }
    }
    g_setInit = 0;
}

/* Polices de la fenêtre Paramètres pour son DPI. */
static void ApplySettingsFonts(void)
{
    if (g_sfont) DeleteObject(g_sfont);
    if (g_sfontBold) DeleteObject(g_sfontBold);
    g_sfont = MakeFont(g_sdpi, 10, FW_NORMAL);
    g_sfontBold = MakeFont(g_sdpi, 11, FW_SEMIBOLD);
    EnumChildWindows(g_set, SetFontProc, (LPARAM)g_sfont);
    for (int i = 0; i < 5; i++) SendMessageW(U.hdr[i], WM_SETFONT, (WPARAM)g_sfontBold, TRUE);
    SendMessageW(U.tab, WM_SETFONT, (WPARAM)g_sfont, TRUE);
    ListView_SetColumnWidth(U.lv, 0, SS(220));
    ListView_SetColumnWidth(U.lv, 1, SS(56));
}

/* Crée tous les contrôles de la fenêtre Paramètres (tous onglets). */
static void CreateSettingsControls(HWND h)
{
    static const wchar_t *hdrs[5] = { L"Source et enregistrements", L"Lecture", L"Interface", L"Moteur de lecture", L"Chaînes" };
    static const wchar_t *tabs[5] = { L"Source", L"Lecture", L"Interface", L"Moteur", L"Chaînes" };
    U.tab = Mk(h, WC_TABCONTROLW, NULL, WS_TABSTOP | TCS_FOCUSNEVER, 0, IDS_TAB);
    for (int i = 0; i < 5; i++) {
        TCITEMW ti; memset(&ti, 0, sizeof ti); ti.mask = TCIF_TEXT; ti.pszText = (LPWSTR)TR(tabs[i]);
        TabCtrl_InsertItem(U.tab, i, &ti);
    }
    U.lblLang = Mk(h, WC_STATICW, TR(L"Langue / Language"), SS_LEFT, 0, -1);
    U.lang    = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_LANG);
    for (int i = 0; i < L_COUNT; i++) SendMessageW(U.lang, CB_ADDSTRING, 0, (LPARAM)LANG_NAMES[i]);
    U.lblTime = Mk(h, WC_STATICW, TR(L"Format de l'heure"), SS_LEFT, 0, -1);
    U.timeFmt = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_TIMEFMT);
    { static const wchar_t *tf[3] = { L"Celui de Windows (automatique)", L"24 heures (20:30)", L"12 heures (8:30 PM)" };
      for (int i = 0; i < 3; i++) SendMessageW(U.timeFmt, CB_ADDSTRING, 0, (LPARAM)TR(tf[i])); }
    for (int i = 0; i < 5; i++) {
        U.hdr[i]  = Mk(h, WC_STATICW, TR(hdrs[i]), SS_LEFT | SS_NOPREFIX, 0, -1);
        U.line[i] = Mk(h, WC_STATICW, L"", SS_ETCHEDHORZ, 0, -1);
    }
    U.lblUrl = Mk(h, WC_STATICW, TR(L"Playlist M3U, flux ou fichier (ex. http://192.168.1.90/lineup.m3u) :"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.url    = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_URL);
    U.urlBr  = Mk(h, WC_BUTTONW, L"…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_URLBROWSE);
    U.reload = Mk(h, WC_BUTTONW, TR(L"Recharger"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_RELOAD);
    U.detect = Mk(h, WC_BUTTONW, TR(L"Détecter le HDHomeRun"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_DETECT);
    U.lblPl     = Mk(h, WC_STATICW, TR(L"Playlist :"), SS_LEFT | SS_NOPREFIX, 0, -1);
    U.plSel     = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_PLSEL);
    U.lblPlName = Mk(h, WC_STATICW, TR(L"Nom :"), SS_LEFT | SS_NOPREFIX, 0, -1);
    U.plName    = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_PLNAME);
    SendMessageW(U.plName, EM_SETLIMITTEXT, 40, 0);
    U.lblEpg = Mk(h, WC_STATICW, TR(L"Guide TV XMLTV de cette playlist (adresse ou fichier .xml, .xml.gz, .zip ; vide = guide du HDHomeRun) :"),
                  SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.epg    = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_EPG);
    U.epgBr  = Mk(h, WC_BUTTONW, L"…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_EPGBROWSE);

    U.lblCache = Mk(h, WC_STATICW, TR(L"Cache réseau (ms)"), SS_LEFT, 0, -1);
    U.cache    = Mk(h, WC_EDITW, L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_CACHE);
    U.cacheSp  = Mk(h, UPDOWN_CLASSW, NULL, UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, IDS_CACHESPIN);
    SendMessageW(U.cacheSp, UDM_SETBUDDY, (WPARAM)U.cache, 0);
    SendMessageW(U.cacheSp, UDM_SETRANGE32, 0, 20000);
    { UDACCEL ac[2] = { { 0, 100 }, { 2, 500 } }; SendMessageW(U.cacheSp, UDM_SETACCEL, 2, (LPARAM)ac); }

    U.lblHw = Mk(h, WC_STATICW, TR(L"Décodage matériel"), SS_LEFT, 0, -1);
    U.hw    = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_HW);
    for (int i = 0; i < COUNT(HW_OPTS); i++) SendMessageW(U.hw, CB_ADDSTRING, 0, (LPARAM)TR(HW_OPTS[i].label));
    U.lblDeint = Mk(h, WC_STATICW, TR(L"Désentrelacement"), SS_LEFT, 0, -1);
    U.deint    = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_DEINT);
    for (int i = 0; i < COUNT(DEINT_OPTS); i++) SendMessageW(U.deint, CB_ADDSTRING, 0, (LPARAM)TR(DEINT_OPTS[i].label));
    U.lblAsp = Mk(h, WC_STATICW, TR(L"Format d'image"), SS_LEFT, 0, -1);
    U.aspect = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_ASPECT);
    for (int i = 0; i < COUNT(ASPECT_OPTS); i++) SendMessageW(U.aspect, CB_ADDSTRING, 0, (LPARAM)TR(ASPECT_OPTS[i].label));
    U.lblDelay = Mk(h, WC_STATICW, TR(L"Synchro audio (ms)"), SS_LEFT, 0, -1);
    U.delay    = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_DELAY);
    U.delaySp  = Mk(h, UPDOWN_CLASSW, NULL, UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, IDS_DELAYSPIN);
    SendMessageW(U.delaySp, UDM_SETBUDDY, (WPARAM)U.delay, 0);
    SendMessageW(U.delaySp, UDM_SETRANGE32, (WPARAM)-10000, 10000);
    { UDACCEL ac[2] = { { 0, 50 }, { 2, 250 } }; SendMessageW(U.delaySp, UDM_SETACCEL, 2, (LPARAM)ac); }

    U.topmost  = Mk(h, WC_BUTTONW, TR(L"Toujours au premier plan"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_TOPMOST);
    U.resume   = Mk(h, WC_BUTTONW, TR(L"Reprendre la dernière chaîne au démarrage"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_RESUME);
    U.autoplay = Mk(h, WC_BUTTONW, TR(L"Lancer la lecture automatiquement"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_AUTOPLAY);
    U.showlist = Mk(h, WC_BUTTONW, TR(L"Afficher la liste des chaînes à côté de l'image"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_SHOWLIST);
    U.thin     = Mk(h, WC_BUTTONW, TR(L"Bordure fine : fenêtre sans barre de titre  (B)"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_THIN);
    U.thinbar  = Mk(h, WC_BUTTONW, TR(L"En bordure fine, barre de commandes masquée (survol du bas)"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_THINBAR);
    U.lblSizes = Mk(h, WC_STATICW, TR(L"Tailles du bouton « Taille » (image) :"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.sizes    = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_SIZES);
    U.lblHud   = Mk(h, WC_STATICW, TR(L"Incrustation HUD (secondes, 0 = aucune) :"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.hud      = Mk(h, WC_EDITW, L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_HUD);
    U.guideChk = Mk(h, WC_BUTTONW, TR(L"Guide TV"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_GUIDE);
    U.guideInfo = Mk(h, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.lblRec   = Mk(h, WC_STATICW, TR(L"Dossier des enregistrements (vide = Vidéos\\" APP_NAME L") :"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.recdir   = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_RECDIR);
    { wchar_t def[MAX_PATH], keep = C.recdir[0]; C.recdir[0] = 0; RecDir(def); C.recdir[0] = keep;
      SendMessageW(U.recdir, EM_SETCUEBANNER, TRUE, (LPARAM)def); }
    U.recBr    = Mk(h, WC_BUTTONW, L"…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_RECBROWSE);
    U.lblMargin = Mk(h, WC_STATICW, TR(L"Marge après la fin de l'émission (min) :"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.margin   = Mk(h, WC_EDITW, L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_RECMARGIN);
    U.marginSp = Mk(h, UPDOWN_CLASSW, NULL, UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, IDS_RECMARGINSPIN);
    SendMessageW(U.marginSp, UDM_SETBUDDY, (WPARAM)U.margin, 0);
    SendMessageW(U.marginSp, UDM_SETRANGE32, 0, 60);
    U.tunerInfo = Mk(h, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, 0, -1);
    U.scanBtn   = Mk(h, WC_BUTTONW, L"", BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_SCAN);
    U.tunerPage = Mk(h, WC_BUTTONW, TR(L"Page du tuner…"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_TUNERPAGE);
    U.scanInfo  = Mk(h, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.hudSp    = Mk(h, UPDOWN_CLASSW, NULL, UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, IDS_HUDSPIN);
    SendMessageW(U.hudSp, UDM_SETBUDDY, (WPARAM)U.hud, 0);
    SendMessageW(U.hudSp, UDM_SETRANGE32, 0, 60);

    U.lblPipPos  = Mk(h, WC_STATICW, TR(L"Position du PIP"), SS_LEFT, 0, -1);
    U.pipPos     = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_PIPPOS);
    for (int i = 0; i < 4; i++) SendMessageW(U.pipPos, CB_ADDSTRING, 0, (LPARAM)TR(PIP_POS_NAMES[i]));
    U.lblPipSize = Mk(h, WC_STATICW, TR(L"Taille du PIP (% de la largeur de l'image) :"), SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.pipSize    = Mk(h, WC_EDITW, L"", ES_NUMBER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_PIPSIZE);
    U.pipSizeSp  = Mk(h, UPDOWN_CLASSW, NULL, UDS_SETBUDDYINT | UDS_ALIGNRIGHT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, IDS_PIPSIZESPIN);
    SendMessageW(U.pipSizeSp, UDM_SETBUDDY, (WPARAM)U.pipSize, 0);
    SendMessageW(U.pipSizeSp, UDM_SETRANGE32, 15, 50);
    U.updChk  = Mk(h, WC_BUTTONW, TR(L"Vérifier au démarrage si une nouvelle version de HomeRun Player est disponible"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_UPDCHK);
    U.updNow  = Mk(h, WC_BUTTONW, TR(L"Vérifier maintenant"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_UPDNOW);
    U.updInfo = Mk(h, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 0, -1);
    U.timeshift = Mk(h, WC_BUTTONW, TR(L"Pause en différé : la pause garde le direct en mémoire (30 min au plus)"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_TIMESHIFT);
    U.tsInfo    = Mk(h, WC_STATICW, TR(L"À la reprise, l'émission continue là où vous l'aviez arrêtée. Un compteur indique le retard sur le direct ; touche D ou clic sur le compteur : retour au direct. Mémoire dans un fichier temporaire, effacé au fur et à mesure. Moteur VLC seulement."), SS_LEFT | SS_NOPREFIX, 0, -1);
    U.lblVlc  = Mk(h, WC_STATICW, TR(L"Dossier de VLC 64 bits (vide = détection automatique) :"), SS_LEFT | SS_ENDELLIPSIS, 0, -1);
    U.vlcdir  = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_VLCDIR);
    U.vlcBr   = Mk(h, WC_BUTTONW, L"…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_VLCBROWSE);
    U.vlcDl   = Mk(h, WC_BUTTONW, TR(L"Télécharger VLC (gratuit)…"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_VLCDL);
    U.ac4Chk  = Mk(h, WC_BUTTONW, TR(L"Son des chaînes ATSC 3.0 (AC-4, États-Unis) : conversion par ffmpeg"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDS_AC4);
    U.ac4Info = Mk(h, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, 0, -1);
    U.ac4Dl   = Mk(h, WC_BUTTONW, TR(L"Télécharger ffmpeg AC-4 et activer"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_AC4DL);
    U.vlcInfo = Mk(h, WC_STATICW, L"", SS_LEFT | SS_NOPREFIX, 0, -1);
    U.lblEng  = Mk(h, WC_STATICW, TR(L"Moteur"), SS_LEFT, 0, -1);
    U.engine  = Mk(h, WC_COMBOBOXW, NULL, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, IDS_ENGINE);
    for (int i = 0; i < ENG_COUNT; i++) SendMessageW(U.engine, CB_ADDSTRING, 0, (LPARAM)TR(ENG_NAMES[i]));
    U.lblMpc  = Mk(h, WC_STATICW, TR(L"Exécutable MPC-HC / MPC-BE (vide = détection automatique) :"), SS_LEFT | SS_ENDELLIPSIS, 0, -1);
    U.mpcPath = Mk(h, WC_EDITW, L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, IDS_MPCPATH);
    U.mpcBr   = Mk(h, WC_BUTTONW, L"…", BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_MPCBROWSE);

    U.lv = Mk(h, WC_LISTVIEWW, NULL, LVS_REPORT | LVS_SHOWSELALWAYS | LVS_SINGLESEL | LVS_EDITLABELS | WS_TABSTOP,
              WS_EX_CLIENTEDGE, IDS_LV);
    SetWindowTheme(U.lv, L"Explorer", NULL);
    ListView_SetExtendedListViewStyle(U.lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP | LVS_EX_LABELTIP);
    { LVCOLUMNW c; memset(&c, 0, sizeof c); c.mask = LVCF_TEXT | LVCF_WIDTH;
      c.cx = 220; c.pszText = (LPWSTR)TR(L"Nom (affiché si coché)"); ListView_InsertColumn(U.lv, 0, &c);
      c.cx = 56;  c.pszText = (LPWSTR)TR(L"N°");       ListView_InsertColumn(U.lv, 1, &c);
      c.cx = 300; c.pszText = (LPWSTR)TR(L"Adresse");  ListView_InsertColumn(U.lv, 2, &c); }
    U.up      = Mk(h, WC_BUTTONW, TR(L"▲ Monter"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_UP);
    U.down    = Mk(h, WC_BUTTONW, TR(L"▼ Descendre"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_DOWN);
    U.rename  = Mk(h, WC_BUTTONW, TR(L"Renommer (F2)"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_RENAME);
    U.orig    = Mk(h, WC_BUTTONW, TR(L"Nom d'origine"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_ORIGNAME);
    U.showall = Mk(h, WC_BUTTONW, TR(L"Tout afficher"), BS_PUSHBUTTON | WS_TABSTOP, 0, IDS_SHOWALL);
    U.hint    = Mk(h, WC_STATICW, TR(L"Réglages appliqués immédiatement · double-clic sur une chaîne pour la regarder"),
                   SS_LEFT | SS_ENDELLIPSIS | SS_NOPREFIX, 0, -1);
    U.close   = Mk(h, WC_BUTTONW, TR(L"Fermer"), BS_DEFPUSHBUTTON | WS_TABSTOP, 0, IDS_CLOSE);
}

static int LvSel(void) { return ListView_GetNextItem(U.lv, -1, LVNI_SELECTED); }

/* Sélectionne et rend visible une ligne de la liste des chaînes (Paramètres). */
static void LvSelect(int i)
{
    ListView_SetItemState(U.lv, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_SetItemState(U.lv, i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(U.lv, i, FALSE);
}

/* Monte / descend la chaîne sélectionnée (Paramètres). */
static void MoveChannel(int dir)
{
    int s = LvSel(), t = s + dir;
    if (s < 0 || t < 0 || t >= g_nch) return;
    Channel tmp = g_ch[s]; g_ch[s] = g_ch[t]; g_ch[t] = tmp;
    if (g_cur == s) g_cur = t; else if (g_cur == t) g_cur = s;
    if (g_pipCh == s) g_pipCh = t; else if (g_pipCh == t) g_pipCh = s;
    ChannelsChanged(1);
    FillLV();
    LvSelect(t);
    SetFocus(U.lv);
}

static void ReplaySoon(void) { if (g_cur >= 0) SetTimer(g_set, TMR_REPLAY, 700, NULL); }

/* Notifications de la fenêtre Paramètres : onglets, cases à cocher, renommage, double-clic. */
static LRESULT SettingsNotify(NMHDR *nh)
{
    if (nh->idFrom == IDS_TAB && nh->code == TCN_SELCHANGE) { SettingsPage(TabCtrl_GetCurSel(U.tab)); return 0; }
    if (nh->idFrom != IDS_LV) return 0;
    switch (nh->code) {
    case LVN_ITEMCHANGED: {
        NMLISTVIEW *n = (NMLISTVIEW *)nh;
        if (g_lvFilling || n->iItem < 0 || n->iItem >= g_nch || !(n->uChanged & LVIF_STATE)) break;
        if ((n->uNewState ^ n->uOldState) & LVIS_STATEIMAGEMASK) {
            int checked = ((n->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2;
            if (g_ch[n->iItem].hidden == !checked) break;
            g_ch[n->iItem].hidden = !checked;
            ChannelsChanged(1);
            wchar_t t[96]; swprintf(t, 96, TR(L"Chaînes  (%d, dont %d visibles)"), g_nch, g_nvis);
            SetWindowTextW(U.hdr[4], t);
        }
        break; }
    case LVN_ENDLABELEDITW: {
        NMLVDISPINFOW *di = (NMLVDISPINFOW *)nh;
        int i = di->item.iItem;
        if (!di->item.pszText || i < 0 || i >= g_nch) return FALSE;
        wchar_t nm[128]; wcsncpy(nm, di->item.pszText, 127); nm[127] = 0; TrimW(nm);
        if (!nm[0]) wcscpy(nm, g_ch[i].orig);
        wcscpy(g_ch[i].name, nm);
        ListView_SetItemText(U.lv, i, 0, g_ch[i].name);
        ChannelsChanged(1);
        return FALSE; }
    case LVN_ITEMACTIVATE: {
        NMITEMACTIVATE *a = (NMITEMACTIVATE *)nh;
        if (a->iItem >= 0 && a->iItem < g_nch) PlayChannel(a->iItem);
        break; }
    case LVN_KEYDOWN: {
        NMLVKEYDOWN *k = (NMLVKEYDOWN *)nh;
        int s = LvSel();
        if (k->wVKey == VK_F2 && s >= 0) ListView_EditLabel(U.lv, s);
        else if (k->wVKey == VK_UP && GetKeyState(VK_MENU) < 0) MoveChannel(-1);
        else if (k->wVKey == VK_DOWN && GetKeyState(VK_MENU) < 0) MoveChannel(1);
        break; }
    }
    return 0;
}

/* Commandes de la fenêtre Paramètres (chaque réglage est appliqué immédiatement). */
static void SettingsCommand(HWND h, int id, int code)
{
    switch (id) {
    case IDOK:
        if (GetFocus() == U.url) SettingsCommand(h, IDS_RELOAD, BN_CLICKED);
        else if (GetFocus() == U.epg) SettingsCommand(h, IDS_EPG, EN_KILLFOCUS);
        else if (GetFocus() == U.plName) SettingsCommand(h, IDS_PLNAME, EN_KILLFOCUS);
        else if (GetFocus() == U.vlcdir) SettingsCommand(h, IDS_VLCDIR, EN_KILLFOCUS);
        else if (GetFocus() == U.recdir) SettingsCommand(h, IDS_RECDIR, EN_KILLFOCUS);
        else if (GetFocus() == U.mpcPath) SettingsCommand(h, IDS_MPCPATH, EN_KILLFOCUS);
        break;
    case IDCANCEL: case IDS_CLOSE: DestroyWindow(h); break;

    case IDS_RELOAD:
        GetWindowTextW(U.url, C.playlist, 2048);
        GetWindowTextW(U.epg, C.plEpg[C.plCur], 1024); TrimW(C.plEpg[C.plCur]);
        g_cur = -1;
        LoadPlaylist();
        GuideLoad();
        SaveConfig();
        PlFillCombo(); LayoutMain(); SettingsSync();
        break;
    case IDS_DETECT: DiscStart(); break;
    case IDS_PLSEL:
        if (code == CBN_SELCHANGE) PlSwitch((int)SendMessageW(U.plSel, CB_GETCURSEL, 0, 0));
        break;
    case IDS_PLNAME:
        if (code == EN_CHANGE && !g_setInit) GetWindowTextW(U.plName, C.plName[C.plCur], 48);
        else if (code == EN_KILLFOCUS) { TrimW(C.plName[C.plCur]); SaveConfig(); PlFillCombo(); SettingsSync(); }
        break;
    case IDS_EPG:
        if (code == EN_KILLFOCUS) {
            wchar_t b[1024]; GetWindowTextW(U.epg, b, 1024); TrimW(b);
            if (wcscmp(b, C.plEpg[C.plCur])) { wcscpy(C.plEpg[C.plCur], b); SaveConfig(); GuideLoad(); }
        }
        break;
    case IDS_EPGBROWSE: {
        wchar_t f[MAX_PATH] = L"";
        if (PickFile(h, L"Guides XMLTV (*.xml;*.gz;*.zip)\0*.xml;*.gz;*.zip\0Tous les fichiers\0*.*\0",
                     TR(L"Choisir un guide TV XMLTV"), f, MAX_PATH)) {
            SetWindowTextW(U.epg, f);
            SettingsCommand(h, IDS_EPG, EN_KILLFOCUS);
        }
        break; }
    case IDS_URLBROWSE: {
        wchar_t f[MAX_PATH] = L"";
        if (PickFile(h, L"Playlists (*.m3u;*.m3u8)\0*.m3u;*.m3u8\0Vidéos\0*.ts;*.mkv;*.mp4;*.avi;*.mpg\0Tous les fichiers\0*.*\0",
                     TR(L"Choisir une playlist ou un fichier"), f, MAX_PATH)) {
            SetWindowTextW(U.url, f);
            SettingsCommand(h, IDS_RELOAD, BN_CLICKED);
        }
        break; }

    case IDS_CACHE:
        if (code == EN_CHANGE && !g_setInit) {
            wchar_t b[16]; GetWindowTextW(U.cache, b, 16);
            C.caching = Clamp(_wtoi(b), 0, 20000);
            ReplaySoon();
        }
        break;
    case IDS_DELAY:
        if (code == EN_CHANGE && !g_setInit) {
            wchar_t b[16]; GetWindowTextW(U.delay, b, 16);
            C.delay = Clamp(_wtoi(b), -10000, 10000);
            if (g_vlcState == 1 && g_engine) MpcAudio();
            else if (g_vlcState == 1) p_libvlc_audio_set_delay(g_mp, (int64_t)C.delay * 1000);
        }
        break;
    case IDS_HW:
        if (code == CBN_SELCHANGE) { C.hw = (int)SendMessageW(U.hw, CB_GETCURSEL, 0, 0); ReplaySoon(); }
        break;
    case IDS_DEINT:
        if (code == CBN_SELCHANGE) { C.deint = (int)SendMessageW(U.deint, CB_GETCURSEL, 0, 0); ApplyVideoOpts(); }
        break;
    case IDS_ASPECT:
        if (code == CBN_SELCHANGE) { C.aspect = (int)SendMessageW(U.aspect, CB_GETCURSEL, 0, 0); ApplyVideoOpts(); }
        break;

    case IDS_TOPMOST:  C.topmost  = Button_GetCheck(U.topmost) == BST_CHECKED; ApplyTopmost(); break;
    case IDS_RESUME:   C.resume   = Button_GetCheck(U.resume) == BST_CHECKED; break;
    case IDS_AUTOPLAY: C.autoplay = Button_GetCheck(U.autoplay) == BST_CHECKED; break;
    case IDS_VLCDL: OpenVlcDownload(g_set); break;
    case IDS_AC4:
        if (Button_GetCheck(U.ac4Chk) == BST_CHECKED && !Ac4Installed()) { Button_SetCheck(U.ac4Chk, BST_UNCHECKED); Ac4Download(); break; }
        C.ac4 = Button_GetCheck(U.ac4Chk) == BST_CHECKED; SaveConfig();
        if (!g_fileMode && g_cur >= 0 && g_cur < g_nch && Ac4Known(g_ch[g_cur].key) && (g_playing || g_paused)) RequestPlayCur();
        Ac4SettingsInfo();
        break;
    case IDS_AC4DL: Ac4Download(); break;
    case IDS_TIMESHIFT:
        C.timeshift = Button_GetCheck(U.timeshift) == BST_CHECKED;
        /* Chaîne en cours : on la rouvre tout de suite par le bon chemin (direct ou différé). */
        if (!g_fileMode && !g_engine && g_cur >= 0 && (g_playing || g_paused) && C.timeshift != g_tsOn) RequestPlayCur();
        break;
    case IDS_SHOWLIST: C.showlist = Button_GetCheck(U.showlist) == BST_CHECKED; LayoutMain(); break;
    case IDS_GUIDE:
        C.guide = Button_GetCheck(U.guideChk) == BST_CHECKED;
        if (C.guide) GuideLoad();
        else { GuideClear(); swprintf(g_gdInfo, 200, TR(L"Guide TV désactivé")); GuideRefreshUI(); }
        break;
    case IDS_HUD:
        if (code == EN_CHANGE && !g_setInit) {
            wchar_t b[16]; GetWindowTextW(U.hud, b, 16);
            C.hudSecs = Clamp(_wtoi(b), 0, 60);
            ShowHud();
        }
        break;
    case IDS_THIN:     SetThin(Button_GetCheck(U.thin) == BST_CHECKED); break;
    case IDS_THINBAR:
        C.thinHideBar = Button_GetCheck(U.thinbar) == BST_CHECKED;
        UpdateAutoBar(); LayoutMain();
        break;
    case IDS_SIZES:
        if (code == EN_CHANGE && !g_setInit) {
            GetWindowTextW(U.sizes, C.sizes, 256);
            SizePreset ps[16];
            if (C.sizeIdx >= ParseSizes(ps, 16)) C.sizeIdx = -1;
            UpdateSizeButton();
        }
        break;

    case IDS_VLCDIR:
        if (code == EN_KILLFOCUS) {
            wchar_t b[MAX_PATH]; GetWindowTextW(U.vlcdir, b, MAX_PATH); TrimW(b);
            if (wcscmp(b, C.vlcdir)) {
                wcscpy(C.vlcdir, b); SaveConfig();
                if (g_engine != ENG_VLC) SettingsSync();
                else if (g_vlcState == -1) { StartVlc(); SetHostMsg(TR(L"Chargement de libVLC…")); }
                else { wchar_t t[600]; swprintf(t, 600, TR(L"%ls\n→ redémarrez l'application pour utiliser le nouveau dossier."), g_vlcInfo); SetWindowTextW(U.vlcInfo, t); }
            }
        }
        break;
    case IDS_VLCBROWSE: {
        wchar_t f[MAX_PATH] = L"libvlc.dll";
        if (PickFile(h, L"libvlc.dll\0libvlc.dll\0", TR(L"Sélectionner libvlc.dll (dossier de VLC 64 bits)"), f, MAX_PATH)) {
            wchar_t *s = wcsrchr(f, L'\\'); if (s) *s = 0;
            SetWindowTextW(U.vlcdir, f);
            SettingsCommand(h, IDS_VLCDIR, EN_KILLFOCUS);
        }
        break; }

    case IDS_RECDIR:
        if (code == EN_KILLFOCUS) {
            wchar_t b[MAX_PATH]; GetWindowTextW(U.recdir, b, MAX_PATH); TrimW(b);
            size_t L = wcslen(b); while (L > 3 && b[L - 1] == L'\\') b[--L] = 0;
            if (wcscmp(b, C.recdir)) { wcscpy(C.recdir, b); SaveConfig(); if (g_rw) RecFill(); }
        }
        break;
    case IDS_RECBROWSE: {
        BROWSEINFOW bi; memset(&bi, 0, sizeof bi);
        bi.hwndOwner = h; bi.lpszTitle = TR(L"Dossier des enregistrements");
        bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
        PIDLIST_ABSOLUTE pl = SHBrowseForFolderW(&bi);
        if (pl) {
            wchar_t f[MAX_PATH];
            if (SHGetPathFromIDListW(pl, f)) { SetWindowTextW(U.recdir, f); SettingsCommand(h, IDS_RECDIR, EN_KILLFOCUS); }
            CoTaskMemFree(pl);
        }
        break; }
    case IDS_RECMARGIN:
        if (code == EN_CHANGE && !g_setInit) {
            wchar_t b[16]; GetWindowTextW(U.margin, b, 16);
            C.recMargin = Clamp(_wtoi(b), 0, 60);
        }
        break;
    case IDS_SCAN: ScanStart(h); break;
    case IDS_UPDCHK:
        C.updCheck = Button_GetCheck(U.updChk) == BST_CHECKED;
        if (!C.updCheck) BannerShow(0);
        SaveConfig();
        break;
    case IDS_UPDNOW: UpdCheck(1); break;
    case IDS_TUNERPAGE: TunerOpenPage(); break;
    case IDS_PIPPOS:
        if (code == CBN_SELCHANGE) { C.pipCorner = Clamp((int)SendMessageW(U.pipPos, CB_GETCURSEL, 0, 0), 0, 3); PipPlace(); }
        break;
    case IDS_PIPSIZE:
        if (code == EN_CHANGE && !g_setInit) {
            wchar_t b[16]; GetWindowTextW(U.pipSize, b, 16);
            int v = _wtoi(b);
            if (v >= 15 && v <= 50) { C.pipSize = v; PipPlace(); }
        }
        break;
    case IDS_TIMEFMT:
        if (code == CBN_SELCHANGE) {
            int tf = (int)SendMessageW(U.timeFmt, CB_GETCURSEL, 0, 0);
            if (tf < 0 || tf > 2 || tf == C.timefmt) break;
            C.timefmt = tf; SaveConfig();
            GuideRefreshUI();                     /* liste, guide, HUD, barre d'état */
            if (g_rw) RecRowsUpdate();
            UpdateStatus();
        }
        break;
    case IDS_LANG:
        if (code == CBN_SELCHANGE) {
            int lg = (int)SendMessageW(U.lang, CB_GETCURSEL, 0, 0);
            if (lg < 0 || lg >= L_COUNT || lg == C.lang) break;
            C.lang = lg; SaveConfig();
            if (lg != g_lang) {
                /* question posée dans la langue choisie */
                int keep = g_lang; g_lang = lg;
                wchar_t q[300];
                swprintf(q, 300, L"%ls\n\n%ls", TR(L"La langue sera appliquée au prochain démarrage."), TR(L"Redémarrer l'application maintenant ?"));
                int yes = MessageBoxW(h, q, APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES;
                g_lang = keep;
                if (yes) { g_restart = 1; PostMessageW(g_main, WM_CLOSE, 0, 0); }
            }
        }
        break;
    case IDS_ENGINE:
        if (code == CBN_SELCHANGE) {
            int e = (int)SendMessageW(U.engine, CB_GETCURSEL, 0, 0);
            if (e < 0 || e >= ENG_COUNT || e == C.engine) break;
            C.engine = e; SaveConfig(); SettingsSync();
            if (e != g_engine) {
                wchar_t q[300];
                swprintf(q, 300, TR(L"Le moteur « %ls » sera utilisé au prochain démarrage.\n\nRedémarrer l'application maintenant ?"), TR(ENG_NAMES[e]));
                if (MessageBoxW(h, q, APP_NAME, MB_YESNO | MB_ICONQUESTION) == IDYES) { g_restart = 1; PostMessageW(g_main, WM_CLOSE, 0, 0); }
            }
        }
        break;
    case IDS_MPCPATH:
        if (code == EN_KILLFOCUS) {
            wchar_t b[MAX_PATH]; GetWindowTextW(U.mpcPath, b, MAX_PATH); TrimW(b);
            if (b[0] == L'"') { memmove(b, b + 1, wcslen(b) * sizeof(wchar_t)); size_t L = wcslen(b); if (L && b[L - 1] == L'"') b[L - 1] = 0; }
            if (wcscmp(b, C.mpcPath)) { wcscpy(C.mpcPath, b); SaveConfig(); SettingsSync(); }
        }
        break;
    case IDS_MPCBROWSE: {
        wchar_t f[MAX_PATH] = L"";
        if (PickFile(h, L"MPC-HC / MPC-BE (mpc-*.exe)\0mpc-*.exe\0Programmes (*.exe)\0*.exe\0", TR(L"Sélectionner mpc-hc64.exe ou mpc-be64.exe"), f, MAX_PATH)) {
            SetWindowTextW(U.mpcPath, f);
            SettingsCommand(h, IDS_MPCPATH, EN_KILLFOCUS);
        }
        break; }
    case IDS_UP:   MoveChannel(-1); break;
    case IDS_DOWN: MoveChannel(1); break;
    case IDS_RENAME: { int s = LvSel(); if (s >= 0) { SetFocus(U.lv); ListView_EditLabel(U.lv, s); } break; }
    case IDS_ORIGNAME: {
        int s = LvSel();
        if (s >= 0) { wcscpy(g_ch[s].name, g_ch[s].orig); ListView_SetItemText(U.lv, s, 0, g_ch[s].name); ChannelsChanged(1); }
        break; }
    case IDS_SHOWALL:
        for (int i = 0; i < g_nch; i++) g_ch[i].hidden = 0;
        ChannelsChanged(1); FillLV();
        break;
    }
}

/* Procédure de la fenêtre Paramètres. */
static LRESULT CALLBACK SettingsProc(HWND h, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_CREATE:
        g_set = h;
        g_sdpi = GetDpiForWindow(h);
        CreateSettingsControls(h);
        ApplySettingsFonts();
        SettingsSync();
        FillLV();
        TunerUI();
        TunerRefresh();
        return 0;
    case WM_SIZE:
        if (w != SIZE_MINIMIZED) LayoutSettings(LOWORD(l), HIWORD(l), TRUE);
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)l;
        RECT rc; GetClientRect(h, &rc);
        RECT r = { 0, 0, SS(560), LayoutSettings(rc.right ? rc.right : SS(760), rc.bottom, FALSE) };
        AdjustWindowRectEx(&r, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongW(h, GWL_EXSTYLE));
        mm->ptMinTrackSize.x = r.right - r.left; mm->ptMinTrackSize.y = r.bottom - r.top;
        return 0; }
    case WM_DPICHANGED: {
        g_sdpi = HIWORD(w);
        ApplySettingsFonts();
        RECT *r = (RECT *)l;
        SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0; }
    case WM_CTLCOLORSTATIC:
        if ((HWND)l == U.tunerInfo && g_tuner.ok && g_tuner.upgrade[0]) {   /* mise à jour disponible */
            SetTextColor((HDC)w, RGB(200, 100, 0));
            SetBkColor((HDC)w, GetSysColor(COLOR_BTNFACE));
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        for (int i = 0; i < 5; i++) if ((HWND)l == U.hdr[i]) {
            SetTextColor((HDC)w, RGB(0, 95, 184));
            SetBkColor((HDC)w, GetSysColor(COLOR_BTNFACE));
            return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        }
        break;
    case WM_COMMAND: SettingsCommand(h, LOWORD(w), HIWORD(w)); return 0;
    case WM_NOTIFY:  return SettingsNotify((NMHDR *)l);
    case WM_TIMER:
        if (w == TMR_REPLAY) { KillTimer(h, TMR_REPLAY); if (g_cur >= 0 && !g_userStopped) RequestPlayCur(); }
        return 0;
    case WM_DESTROY: {
        WINDOWPLACEMENT wp = { sizeof wp };
        GetWindowPlacement(h, &wp);
        C.setrc = wp.rcNormalPosition;
        GetWindowTextW(U.vlcdir, C.vlcdir, MAX_PATH); TrimW(C.vlcdir);
        SettingsCommand(h, IDS_RECDIR, EN_KILLFOCUS);
        SaveConfig();
        g_set = NULL;
        if (g_main && !g_quitting) SetFocus(g_main);
        return 0; }
    }
    return DefWindowProcW(h, msg, w, l);
}

/* Le rectangle est-il visible sur un écran (pour restaurer une position mémorisée) ? */
static int RectOnScreen(const RECT *r)
{
    return !IsRectEmpty(r) && r->right - r->left > 200 && r->bottom - r->top > 150
        && MonitorFromRect(r, MONITOR_DEFAULTTONULL) != NULL;
}

/* Ouvre (ou ramène) la fenêtre Paramètres, ajustée à l'écran ; editCh ≥ 0 : renommer cette chaîne, -2 :
   tailles. */
static void OpenSettings(int editCh)
{
    if (!g_set) {
        CreateWindowExW(0, L"VlcMasterSettings", TR(L"Paramètres — " APP_NAME),
                        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100,
                        g_main, NULL, g_hi, NULL);
        if (!g_set) return;
        WINDOWPLACEMENT wp = { sizeof wp };
        GetWindowPlacement(g_set, &wp);
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTONEAREST), &mi);
        RECT wa = mi.rcWork;
        if (RectOnScreen(&C.setrc)) wp.rcNormalPosition = C.setrc;
        else {
            RECT mr; GetWindowRect(g_main, &mr);
            int w = SS(780), hh = SS(600);
            int x = (mr.left + mr.right - w) / 2, y = (mr.top + mr.bottom - hh) / 2;
            SetRect(&wp.rcNormalPosition, x, y, x + w, y + hh);
        }
        /* jamais plus grande que l'écran (zone de travail, hors barre des tâches) */
        RECT *r = &wp.rcNormalPosition;
        int w = r->right - r->left, hh = r->bottom - r->top;
        if (w > wa.right - wa.left) w = wa.right - wa.left;
        if (hh > wa.bottom - wa.top) hh = wa.bottom - wa.top;
        if (r->left < wa.left) r->left = wa.left;
        if (r->top < wa.top) r->top = wa.top;
        if (r->left + w > wa.right) r->left = wa.right - w;
        if (r->top + hh > wa.bottom) r->top = wa.bottom - hh;
        r->right = r->left + w; r->bottom = r->top + hh;
        wp.showCmd = SW_SHOWNORMAL;
        SetWindowPlacement(g_set, &wp);
    } else {
        if (IsIconic(g_set)) ShowWindow(g_set, SW_RESTORE);
        SetForegroundWindow(g_set);
    }
    if (editCh == -2) { SettingsPage(2); SetFocus(U.sizes); SendMessageW(U.sizes, EM_SETSEL, 0, -1); }
    if (editCh >= 0 && editCh < g_nch) {
        SettingsPage(4);
        LvSelect(editCh);
        SetFocus(U.lv);
        ListView_EditLabel(U.lv, editCh);
    }
}

/* ------------------------------------------------------------------ */
/* Point d'entrée                                                      */
/* ------------------------------------------------------------------ */
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE prev, PWSTR cmd, int show)
{
    (void)prev;
    g_hi = hi;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    GetModuleFileNameW(NULL, g_exedir, MAX_PATH);
    { wchar_t *s = wcsrchr(g_exedir, L'\\'); if (s) *s = 0; }
    InitIniPath();
    LoadConfig();
    g_lang = C.lang;
    wcscpy(g_gdInfo, TR(L"Guide TV : en attente"));

    /* Argument facultatif : playlist ou flux à ouvrir. */
    if (cmd && *cmd) {
        wchar_t a[2048]; wcsncpy(a, cmd, 2047); a[2047] = 0; TrimW(a);
        if (a[0]) wcscpy(C.playlist, a);
    }

    /* Contrôles communs v6 (thèmes) : manifeste embarqué en ressource n° 2. */
    {
        ACTCTXW ac; memset(&ac, 0, sizeof ac);
        ac.cbSize = sizeof ac; ac.hModule = hi;
        ac.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID;
        ac.lpResourceName = MAKEINTRESOURCEW(2);
        HANDLE ctx = CreateActCtxW(&ac);
        ULONG_PTR cookie;
        if (ctx != INVALID_HANDLE_VALUE) ActivateActCtx(ctx, &cookie);
    }
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES | ICC_BAR_CLASSES | ICC_LISTVIEW_CLASSES | ICC_UPDOWN_CLASS | ICC_TAB_CLASSES };
    InitCommonControlsEx(&icc);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);   /* sélecteur de dossier */
    InitializeCriticalSection(&g_cs);
    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);

    HICON ico = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    HICON icoSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    if (!ico) ico = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);

    WNDCLASSEXW wc; memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc; wc.hInstance = hi; wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); wc.hIcon = ico;
    wc.hIconSm = icoSm;
    wc.lpfnWndProc = MainProc; wc.lpszClassName = L"VlcMasterMain";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);
    wc.lpfnWndProc = HostProc; wc.lpszClassName = L"VlcMasterVideo"; wc.style = CS_DBLCLKS;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);
    GuideRegister(hi, ico);
    RecRegister(hi, ico);
    PipRegister(hi);
    BannerRegister(hi);
    wc.lpfnWndProc = HudProc; wc.lpszClassName = L"VlcMasterHud"; wc.style = 0;
    wc.hbrBackground = NULL; wc.hIcon = NULL;
    RegisterClassExW(&wc);
    wc.hIcon = ico;
    wc.lpfnWndProc = SettingsProc; wc.lpszClassName = L"VlcMasterSettings"; wc.style = 0;
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    UINT sdpi = GetDpiForSystem();
    HWND h = CreateWindowExW(0, L"VlcMasterMain", APP_NAME, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(1120, (int)sdpi, 96), MulDiv(700, (int)sdpi, 96),
                             NULL, NULL, hi, NULL);
    if (!h) return 1;
    g_hud = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                            L"VlcMasterHud", NULL, WS_POPUP, 0, 0, 10, 10, h, NULL, hi, NULL);
    if (g_hud) SetLayeredWindowAttributes(g_hud, 0, 225, LWA_ALPHA);
    PipCreate(h);                     /* avant libVLC : le second lecteur y dessine */
    BannerCreate(h);
    TsCreate(h);                      /* pastille du différé */
    Ac4Init();                        /* son AC-4 : dossier de ffmpeg, job */
    SchedLoad();
    SetTimer(h, TMR_SCHED, 15000, NULL);      /* enregistrements programmés */
    SetTimer(h, TMR_UPDCHECK, 4000, NULL);   /* nouvelle version ? (si activé) */
    ApplyTopmost();

    if (C.thin) { SetWindowLongW(h, GWL_STYLE, (LONG)MainStyle()); SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
    ApplyCorners();
    UpdateAutoBar();
    UpdateSizeButton();
    if (RectOnScreen(&C.mainrc)) {
        WINDOWPLACEMENT wp = { sizeof wp };
        GetWindowPlacement(h, &wp);
        wp.rcNormalPosition = C.mainrc;
        wp.showCmd = C.mainmax ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        SetWindowPlacement(h, &wp);
    } else ShowWindow(h, show);
    UpdateWindow(h);

    g_engine = C.engine;
    EngStart();
    LoadPlaylist();
    GuideLoad();
    SetTimer(h, TMR_GUIDE, 30 * 60 * 1000, NULL);
    SetTimer(h, TMR_MINUTE, 30 * 1000, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && g_main && GetAncestor(msg.hwnd, GA_ROOT) == g_main
            && HandleKey(msg.wParam)) continue;
        if (msg.message == WM_MOUSEWHEEL && g_main && GetAncestor(msg.hwnd, GA_ROOT) == g_main) {
            POINT pt = { GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam) };
            HWND u = WindowFromPoint(pt);
            if (u == g_host || IsChild(g_host, u) || (g_pip && (u == g_pip || IsChild(g_pip, u)))) {
                SetVolume(C.volume + (GET_WHEEL_DELTA_WPARAM(msg.wParam) > 0 ? 5 : -5));
                continue;
            }
        }
        if (g_set && msg.message == WM_KEYDOWN && GetKeyState(VK_CONTROL) < 0 && GetAncestor(msg.hwnd, GA_ROOT) == g_set
            && (msg.wParam == VK_TAB || msg.wParam == VK_NEXT || msg.wParam == VK_PRIOR)) {   /* onglet suivant / précédent */
            int back = msg.wParam == VK_PRIOR || (msg.wParam == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            SettingsPage((g_setPage + (back ? 4 : 1)) % 5);
            continue;
        }
        if (g_set && IsDialogMessageW(g_set, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
