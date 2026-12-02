/*
 * ac4.h — son des chaînes ATSC 3.0 (inclus dans vlcmaster.c)
 *
 * Les chaînes ATSC 3.0 (États-Unis) diffusent le son en Dolby AC-4, que VLC 3 ne sait pas décoder :
 * l'image passe, le son reste muet.  Option « Son ATSC 3.0 » (⚙ Paramètres › Moteur) :
 *  - le bouton télécharge ffmpeg-ac4-win64.zip (ffmpeg compilé depuis librempeg, qui contient un
 *    décodeur AC-4 ; workflow .github/workflows/ffmpeg-ac4.yml), vérifie son SHA-256 et installe
 *    ffmpeg.exe dans « ffmpeg-ac4\ » à côté de HomeRunPlayer.ini ;
 *  - une chaîne dont VLC ne trouve aucune piste son lisible (image présente) est notée dans l'INI
 *    ([AC4]) puis relue par un relais : ffmpeg lit le flux du tuner, garde l'image telle quelle et
 *    convertit le son en AC-3 ; un petit serveur HTTP local (127.0.0.1) passe le résultat à libVLC ;
 *  - option désactivée ou ffmpeg absent : message expliquant comment avoir le son.
 * Image principale seulement (pas le PIP) ; la pause en différé n'est pas utilisée sur ces chaînes.
 * ffmpeg tourne dans un « job » Windows : il s'arrête avec l'appli, même en cas de plantage.
 * Journal du dernier relais : %TEMP%\HomeRunPlayer-ffmpeg.log.
 */

#define AC4_ZIP_URL  L"https://github.com/Popov2026/VlcMaster-V2/releases/download/ffmpeg-ac4-1/ffmpeg-ac4-win64.zip"
#define AC4_ZIP_SHA  "2d0bc878bc9f0a4d72a1119da77fc5dd2beac496d97f2a0c41a7ccfce62a3ae4"   /* zip du workflow ffmpeg-ac4.yml (exécution 46739925028) */

static wchar_t  g_acDir[MAX_PATH];           /* dossier de ffmpeg.exe */
static int      g_acOn;                      /* image principale lue par le relais */
static int      g_acBusy;                    /* téléchargement en cours */
static SOCKET   g_acLsn = INVALID_SOCKET;
static int      g_acPort;
static LONG     g_acGen;
static char     g_acSrc[1024];
static HANDLE   g_acJob, g_acProc;           /* processus ffmpeg en cours (g_acCs) */
static CRITICAL_SECTION g_acCs;

static int Ac4Installed(void)
{
    wchar_t p[MAX_PATH]; swprintf(p, MAX_PATH, L"%ls\\ffmpeg.exe", g_acDir);
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

/* Chaînes repérées comme AC-4 (clé de l'URL), gardées dans l'INI. */
static int Ac4Known(unsigned long long key)
{
    wchar_t k[24]; swprintf(k, 24, L"%016llx", key);
    return GetPrivateProfileIntW(L"AC4", k, 0, g_ini) != 0;
}
static void Ac4Remember(unsigned long long key)
{
    wchar_t k[24]; swprintf(k, 24, L"%016llx", key);
    WritePrivateProfileStringW(L"AC4", k, L"1", g_ini);
}

/* Arrête le ffmpeg en cours (zapping, arrêt, fermeture). */
static void Ac4Kill(void)
{
    EnterCriticalSection(&g_acCs);
    if (g_acProc) { TerminateProcess(g_acProc, 0); CloseHandle(g_acProc); g_acProc = NULL; }
    LeaveCriticalSection(&g_acCs);
}

static void Ac4Stop(void)
{
    if (!g_acOn) return;
    g_acOn = 0;
    InterlockedIncrement(&g_acGen);
    Ac4Kill();
}

/* Lance ffmpeg sur src ; renvoie l'extrémité de lecture de sa sortie (MPEG-TS), ou NULL. */
static HANDLE Ac4Spawn(const char *src)
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 1 << 20)) return NULL;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    wchar_t log[MAX_PATH]; GetTempPathW(MAX_PATH, log); wcscat(log, L"HomeRunPlayer-ffmpeg.log");
    HANDLE lg = CreateFileW(log, GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, NULL);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    wchar_t wsrc[1024]; Utf8ToW(src, wsrc, 1024);
    wchar_t cmd[2048];
    swprintf(cmd, 2048, L"\"%ls\\ffmpeg.exe\" -hide_banner -nostdin -loglevel warning -fflags +genpts+discardcorrupt "
             L"-probesize 5000000 -analyzeduration 3000000 -i \"%ls\" -map 0:v:0? -map 0:a? "
             L"-c:v copy -c:a ac3 -b:a 384k -f mpegts pipe:1", g_acDir, wsrc);
    STARTUPINFOW si; memset(&si, 0, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = lg != INVALID_HANDLE_VALUE ? lg : nul;
    PROCESS_INFORMATION pi;
    BOOL ok = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, g_acDir, &si, &pi);
    CloseHandle(wr);
    if (lg != INVALID_HANDLE_VALUE) CloseHandle(lg);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { CloseHandle(rd); return NULL; }
    if (g_acJob) AssignProcessToJobObject(g_acJob, pi.hProcess);
    ResumeThread(pi.hThread); CloseHandle(pi.hThread);
    EnterCriticalSection(&g_acCs);
    if (g_acProc) { TerminateProcess(g_acProc, 0); CloseHandle(g_acProc); }
    g_acProc = pi.hProcess;
    LeaveCriticalSection(&g_acCs);
    return rd;
}

/* Une connexion de libVLC : « GET /ac4/<gen> », puis le flux converti jusqu'à la fin ou au zapping. */
static DWORD WINAPI Ac4Client(LPVOID pv)
{
    SOCKET s = (SOCKET)(UINT_PTR)pv;
    char req[1024]; int n = 0, r;
    while (n < (int)sizeof req - 1 && (r = recv(s, req + n, (int)sizeof req - 1 - n, 0)) > 0) {
        n += r; req[n] = 0;
        if (strstr(req, "\r\n\r\n")) break;
    }
    req[n] = 0;
    long gen = -1;
    if (sscanf(req, "GET /ac4/%ld", &gen) != 1 || gen != g_acGen) {
        static const char nf[] = "HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n";
        send(s, nf, (int)sizeof nf - 1, 0); closesocket(s); return 0;
    }
    char src[1024];
    EnterCriticalSection(&g_acCs); memcpy(src, g_acSrc, sizeof src); LeaveCriticalSection(&g_acCs);
    HANDLE out = Ac4Spawn(src);
    if (!out) {
        static const char er[] = "HTTP/1.0 503 Service Unavailable\r\nContent-Length: 0\r\n\r\n";
        send(s, er, (int)sizeof er - 1, 0); closesocket(s); return 0;
    }
    static const char ok[] = "HTTP/1.0 200 OK\r\nContent-Type: video/mp2t\r\nCache-Control: no-cache\r\n\r\n";
    if (send(s, ok, (int)sizeof ok - 1, 0) > 0) {
        char *buf = (char *)malloc(188 * 1024);
        DWORD rd;
        while (buf && gen == g_acGen && ReadFile(out, buf, 188 * 1024, &rd, NULL) && rd) {
            DWORD k = 0;
            while (k < rd) { int sn = send(s, buf + k, (int)(rd - k), 0); if (sn <= 0) break; k += (DWORD)sn; }
            if (k < rd) break;
        }
        free(buf);
    }
    CloseHandle(out);
    if (gen == g_acGen) Ac4Kill();
    closesocket(s);
    return 0;
}

static DWORD WINAPI Ac4Server(LPVOID pv)
{
    (void)pv;
    for (;;) {
        SOCKET c = accept(g_acLsn, NULL, NULL);
        if (c == INVALID_SOCKET) break;
        HANDLE t = CreateThread(NULL, 0, Ac4Client, (LPVOID)(UINT_PTR)c, 0, NULL);
        if (t) CloseHandle(t); else closesocket(c);
    }
    return 0;
}

/* Démarre le serveur local au premier besoin ; 0 si impossible. */
static int Ac4ServerUp(void)
{
    if (g_acLsn != INVALID_SOCKET) return 1;
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    SOCKET l = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (l == INVALID_SOCKET) return 0;
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = 0;
    int al = sizeof a;
    if (bind(l, (struct sockaddr *)&a, sizeof a) || listen(l, 4) || getsockname(l, (struct sockaddr *)&a, &al)) {
        closesocket(l); return 0;
    }
    g_acPort = ntohs(a.sin_port);
    g_acLsn = l;
    HANDLE t = CreateThread(NULL, 0, Ac4Server, NULL, 0, NULL);
    if (t) CloseHandle(t);
    return 1;
}

/* Cette chaîne passe-t-elle par le relais ?  Si oui, out reçoit l'adresse locale à donner à libVLC. */
static int Ac4PlayUrl(const Channel *c, char *out, size_t cap)
{
    if (!C.ac4 || g_engine || !Ac4Installed() || !Ac4Known(c->key) || !Ac4ServerUp()) { Ac4Stop(); return 0; }
    EnterCriticalSection(&g_acCs); snprintf(g_acSrc, sizeof g_acSrc, "%s", c->url); LeaveCriticalSection(&g_acCs);
    long gen = InterlockedIncrement(&g_acGen);
    Ac4Kill();
    g_acOn = 1;
    snprintf(out, cap, "http://127.0.0.1:%d/ac4/%ld", g_acPort, gen);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Détection : image sans aucune piste son que VLC sait décoder        */
/* ------------------------------------------------------------------ */
static int Ac4AudioCodecOk(uint32_t f)
{
    static const char *ok[] = { "mp4a", "a52 ", "eac3", "mpga", "mp3 ", "mp2 ", "lpcm", "araw", "dts ", "opus",
                                "vorb", "flac", "alac", "mlp ", "trhd", "s16l", "s16b", "f32l" };
    char s[5]; memcpy(s, &f, 4); s[4] = 0;
    for (int i = 0; i < (int)(sizeof ok / sizeof ok[0]); i++) if (!memcmp(s, ok[i], 4)) return 1;
    return 0;
}

/* Appelée quelques secondes après le début de la lecture d'une chaîne (TMR_AC4). */
static void Ac4Check(void)
{
    KillTimer(g_main, TMR_AC4);
    if (g_acOn || g_fileMode || g_engine || g_vlcState != 1 || !g_playing || g_cur < 0 || g_cur >= g_nch) return;
    libvlc_media_t *m = p_libvlc_media_player_get_media(g_mp);
    if (!m) return;
    libvlc_media_track_t **tr = NULL;
    unsigned n = p_libvlc_media_tracks_get(m, &tr);
    int video = 0, audioOk = 0;
    for (unsigned i = 0; i < n; i++) {
        if (tr[i]->i_type == 1) video++;
        else if (tr[i]->i_type == 0 && Ac4AudioCodecOk(tr[i]->i_codec)) audioOk++;
    }
    if (tr) p_libvlc_media_tracks_release(tr, n);
    p_libvlc_media_release(m);
    if (!video || audioOk) return;
    Ac4Remember(g_ch[g_cur].key);
    if (C.ac4 && Ac4Installed()) { Flash(TR(L"Son AC-4 : conversion par ffmpeg…")); RequestPlayCur(); }
    else {
        wcsncpy(g_flash, TR(L"Son AC-4 (ATSC 3.0) illisible par VLC : voir ⚙ Paramètres › Moteur"), 95);
        g_flash[95] = 0;
        g_flashUntil = GetTickCount() + 8000;
        SetTimer(g_main, TMR_FLASH, 8100, NULL);
        UpdateStatus(); ShowHud();
    }
}

/* ------------------------------------------------------------------ */
/* Téléchargement de ffmpeg-ac4-win64.zip                              */
/* ------------------------------------------------------------------ */
typedef struct { wchar_t err[256]; size_t size; } Ac4DlResult;

static int Sha256Hex(const void *data, size_t len, char *hex)
{
    BCRYPT_ALG_HANDLE alg;
    unsigned char h[32];
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0)) return 0;
    BCRYPT_HASH_HANDLE hh;
    int ok = !BCryptCreateHash(alg, &hh, NULL, 0, NULL, 0, 0);
    if (ok) {
        ok = !BCryptHashData(hh, (PUCHAR)data, (ULONG)len, 0) && !BCryptFinishHash(hh, h, 32, 0);
        BCryptDestroyHash(hh);
    }
    BCryptCloseAlgorithmProvider(alg, 0);
    if (ok) for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", h[i]);
    return ok;
}

/* Contenu du fichier « name » d'une archive zip (alloué), ou NULL. */
static char *ZipGet(const unsigned char *b, size_t len, const char *name, size_t *outlen)
{
    if (len < 22) return NULL;
    size_t e = len - 22, stop = len > 65557 ? len - 65557 : 0;
    while (e > stop && Le32(b + e) != 0x06054b50) e--;
    if (Le32(b + e) != 0x06054b50) return NULL;
    unsigned nent = Le16(b + e + 10);
    size_t cd = Le32(b + e + 16), nl0 = strlen(name);
    for (unsigned i = 0; i < nent && cd + 46 <= len; i++) {
        const unsigned char *c = b + cd;
        if (Le32(c) != 0x02014b50) break;
        unsigned nl = Le16(c + 28), xl = Le16(c + 30), cl = Le16(c + 32);
        if (nl == nl0 && cd + 46 + nl <= len && !_strnicmp((const char *)c + 46, name, nl)) {
            unsigned meth = Le16(c + 10);
            size_t csz = Le32(c + 20), usz = Le32(c + 24), loc = Le32(c + 42);
            if (loc + 30 > len || Le32(b + loc) != 0x04034b50) return NULL;
            size_t data = loc + 30 + Le16(b + loc + 26) + Le16(b + loc + 28);
            if (data + csz > len || usz > ((size_t)256 << 20)) return NULL;
            char *o = (char *)malloc(usz + 1);
            if (!o) return NULL;
            if (meth == 0 && csz == usz) memcpy(o, b + data, usz);
            else if (meth != 8 || Inflate(b + data, csz, (unsigned char *)o, usz) != (long long)usz) { free(o); return NULL; }
            *outlen = usz;
            return o;
        }
        cd += 46 + nl + xl + cl;
    }
    return NULL;
}

static int WriteAll(const wchar_t *path, const void *p, size_t n)
{
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0; BOOL ok = WriteFile(f, p, (DWORD)n, &w, NULL) && w == n;
    CloseHandle(f);
    return ok;
}

static DWORD WINAPI Ac4DlThread(LPVOID pv)
{
    (void)pv;
    Ac4DlResult *r = (Ac4DlResult *)calloc(1, sizeof *r);
    if (!r) return 0;
    size_t len = 0;
    char *buf = ReadHttpEx(AC4_ZIP_URL, &len, r->err, (size_t)128 << 20);
    if (buf) {
        char hex[65] = "";
        if (!AC4_ZIP_SHA[0] || !Sha256Hex(buf, len, hex) || _stricmp(hex, AC4_ZIP_SHA))
            swprintf(r->err, 256, TR(L"fichier téléchargé non conforme (empreinte SHA-256 différente)"));
        else {
            static const char *files[3] = { "ffmpeg.exe", "LICENSE.txt", "SOURCE.txt" };
            CreateDirectoryW(g_acDir, NULL);
            for (int i = 0; i < 3 && !r->err[0]; i++) {
                size_t n = 0;
                char *f = ZipGet((const unsigned char *)buf, len, files[i], &n);
                wchar_t p[MAX_PATH], wn[32]; Utf8ToW(files[i], wn, 32);
                swprintf(p, MAX_PATH, L"%ls\\%ls.part", g_acDir, wn);
                if (!f || !WriteAll(p, f, n)) swprintf(r->err, 256, TR(L"impossible d'installer %ls dans %ls"), wn, g_acDir);
                else {
                    wchar_t q[MAX_PATH]; swprintf(q, MAX_PATH, L"%ls\\%ls", g_acDir, wn);
                    if (!MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING)) swprintf(r->err, 256, TR(L"impossible d'installer %ls dans %ls"), wn, g_acDir);
                    if (!i) r->size = n;
                }
                free(f);
            }
        }
        free(buf);
    }
    PostMessageW(g_main, WM_APP_AC4DL, 0, (LPARAM)r);
    return 0;
}

static void Ac4SettingsInfo(void);

/* Bouton « Télécharger ffmpeg AC-4 et activer ». */
static void Ac4Download(void)
{
    if (g_acBusy) return;
    g_acBusy = 1;
    Ac4SettingsInfo();
    HANDLE t = CreateThread(NULL, 0, Ac4DlThread, NULL, 0, NULL);
    if (t) CloseHandle(t); else { g_acBusy = 0; Ac4SettingsInfo(); }
}

static void OnAc4Dl(Ac4DlResult *r)
{
    g_acBusy = 0;
    if (!r->err[0]) {
        C.ac4 = 1; SaveConfig();
        /* chaîne AC-4 en cours : elle reprend tout de suite avec le son */
        if (!g_fileMode && g_cur >= 0 && g_cur < g_nch && Ac4Known(g_ch[g_cur].key) && (g_playing || g_paused)) RequestPlayCur();
    } else {
        wchar_t m[400]; swprintf(m, 400, TR(L"Téléchargement de ffmpeg AC-4 impossible : %ls"), r->err);
        MessageBoxW(g_set ? g_set : g_main, m, APP_NAME, MB_ICONWARNING);
    }
    Ac4SettingsInfo();
    free(r);
}

/* Prépare le dossier et le « job » (ffmpeg arrêté avec l'appli). */
static void Ac4Init(void)
{
    InitializeCriticalSection(&g_acCs);
    wcscpy(g_acDir, g_ini);
    wchar_t *s = wcsrchr(g_acDir, L'\\');
    if (s) wcscpy(s + 1, L"ffmpeg-ac4"); else wcscpy(g_acDir, L"ffmpeg-ac4");
    g_acJob = CreateJobObjectW(NULL, NULL);
    if (g_acJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION li; memset(&li, 0, sizeof li);
        li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(g_acJob, JobObjectExtendedLimitInformation, &li, sizeof li);
    }
}

static void Ac4Shutdown(void)
{
    InterlockedIncrement(&g_acGen);
    Ac4Kill();
    if (g_acLsn != INVALID_SOCKET) { closesocket(g_acLsn); g_acLsn = INVALID_SOCKET; }
}

/* État de l'option dans ⚙ Paramètres › Moteur. */
static void Ac4SettingsInfo(void)
{
    if (!g_set || !U.ac4Chk) return;
    int inst = Ac4Installed();
    Button_SetCheck(U.ac4Chk, C.ac4 && inst ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(U.ac4Dl, !g_acBusy);
    SetWindowTextW(U.ac4Dl, inst ? TR(L"Retélécharger ffmpeg AC-4") : TR(L"Télécharger ffmpeg AC-4 et activer"));
    wchar_t t[600];
    if (g_acBusy) swprintf(t, 600, TR(L"Téléchargement de ffmpeg AC-4…"));
    else if (inst) swprintf(t, 600, TR(L"ffmpeg AC-4 installé. Une chaîne dont VLC ne lit pas le son passe par ffmpeg, qui convertit le son en AC-3."));
    else swprintf(t, 600, TR(L"VLC ne décode pas le son AC-4 des chaînes ATSC 3.0 (muettes). Le bouton installe ffmpeg (librempeg, licence AGPL), qui convertit ce son en AC-3."));
    SetWindowTextW(U.ac4Info, t);
}
