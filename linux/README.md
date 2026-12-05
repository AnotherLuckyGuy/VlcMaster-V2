# HomeRun Player — Linux

Version Linux native (C + GTK 4 + libVLC 3) du lecteur TV pour tuners HDHomeRun.
Fonctionne sous X11 et Wayland (l'image de libVLC est rendue en mémoire puis affichée par GTK).
Les fonctions et les textes reprennent la version Windows (`src/`) et la version Android (branche `android`).

## Fonctions

- **Lecture** : playlist `http://<ip>/lineup.m3u` (⚙ Paramètres, défaut `http://192.168.1.90/lineup.m3u` ;
  un fichier `.m3u` local est aussi accepté), liste des chaînes avec programme en cours, zapping
  (◀ ▶, ← →, Page ↑/↓, chiffres), volume (barre, ↑ ↓, molette, M = muet), plein écran (F11, double-clic),
  pause (Espace), stop (S : « Lecture arrêtée », Espace ou double-clic pour reprendre), reprise de la dernière
  chaîne et lecture automatique au démarrage (sinon la première de la liste ; option « Lancer la lecture
  automatiquement »), nouvelle tentative automatique si le flux coupe (délai croissant, 12 essais),
  synchro audio en ms (⚙ › Lecture).
- **Playlists IPTV** : attributs `group-title`, `tvg-id`, `tvg-name`, `tvg-country` ; menu des groupes au-dessus
  de la liste (premier choix : le groupe du pays de l'utilisateur), liens YouTube / Dailymotion / Twitch masqués
  sauf option (clic droit sur la liste › « ✓ »), flux mort signalé au lieu de réessayer sans fin.
- **Chaînes à son goût** (⚙ Paramètres › Chaînes, comme l'onglet « Chaînes » de Windows) : toutes les chaînes
  avec une case (décochée = masquée de la liste), ▲ Monter / ▼ Descendre (Alt+↑/↓), Renommer (F2), Nom d'origine,
  Tout afficher ; double-clic = regarder.  Aussi au clic droit sur la liste : Renommer…, Masquer de la liste.
  Enregistré dans `~/.config/homerun-player/channels.ini` ([names] [hidden] [order]), clé = hash FNV-1a de
  l'adresse du flux comme [Noms] [Masquees] [Ordre] de Windows ; le guide reste relié par le nom d'origine.
- **5 playlists mémorisées** (⚙ › Lecture, nom libre ; Ctrl+1…5, aussi sur clavier AZERTY) avec, pour chacune,
  un **guide XMLTV** facultatif (adresse ou fichier, `.xml`, `.gz` ou `.zip`), relu toutes les 6 h ; les chaînes
  sont reliées au guide par `tvg-id`, puis par le nom (accents et majuscules ignorés).
- **Pause en différé** (option, ⚙ › Lecture) : pendant la pause, le flux continue d'être copié dans des segments
  temporaires (`~/.cache/homerun-player/timeshift`, 32 Mo chacun) ; Espace reprend là où l'émission s'était
  arrêtée, D ou le badge du différé en haut à droite revient au direct.
- **Fenêtre** : L = afficher / masquer la liste des chaînes, H = masquer toute l'interface, B = bordure fine
  (fenêtre sans barre de titre), T = taille prédéfinie suivante de l'image (« 1080p, 720p, 480p, 240p » par
  défaut, ⚙ › Interface ; aussi au clic droit sur l'image) : la fenêtre est redimensionnée pour que l'image ait
  exactement cette taille, sans dépasser l'écran.  HUD (I) affiché 3 s à chaque chaîne, durée réglable (0 = jamais).
- **Détection du HDHomeRun** : ⚙ Paramètres › « Détecter le HDHomeRun » diffuse la requête de découverte de
  SiliconDust (UDP, port 65001) vers 255.255.255.255 et l'adresse de diffusion de chaque carte réseau, deux fois,
  puis confirme chaque réponse par `http://IP/discover.json`.  Un tuner : sa `lineup.m3u` devient la playlist
  (rechargée) ; plusieurs : choix dans un menu ; aucun : message (même réseau ; pare-feu : laisser entrer l'UDP
  venant du port 65001, ex. `sudo ufw allow proto udp from any port 65001` ou
  `sudo firewall-cmd --add-source-port=65001/udp`).  Au démarrage, si aucune adresse n'a jamais été saisie et que
  l'adresse par défaut ne répond pas, la détection est lancée sans rien demander et un tuner seul est adopté.
- **Guide TV** (G) : `discover.json` → `DeviceAuth` → `api.hdhomerun.com/api/guide.php`, pages `&Start=`
  jusqu'à ~24 h ; grille horaire (souris ou flèches), colonne des chaînes et heures fixes ;
  une case → détails, Regarder, Enregistrer (émission en cours), Programmer.  Actualisé toutes les 3 h.
  Heures au format du système, 24 h ou 12 h (⚙ › Interface).
- **Enregistrements programmés** : clic droit (ou R) sur une émission à venir du guide › « Programmer
  l'enregistrement » ; case encadrée de rouge.  Démarre 1 min avant, s'arrête à la fin + la marge ; liste et
  annulation en haut de la fenêtre Enregistrements (`~/.config/homerun-player/schedules.ini`).  L'appli doit
  rester ouverte : la mise en veille automatique est bloquée tant qu'une programmation attend, et la fermeture
  demande confirmation ; une émission ratée est signalée.
- **Langues** (bouton ♫, V = audio suivant, U = sous-titres) : VF, VO (qaa), audiodescription (qad), sous-titres DVB ;
  le choix est mémorisé et réappliqué sur les autres chaînes.
- **Enregistrement** (R) : copie du flux en `.ts` « AAAA-MM-JJ HHhMM - Chaîne - Émission.ts », jusqu'à la fin
  de l'émission + marge, 30 min…3 h ou sans limite. Liste (E) : arrêter, lire avec reprise de la position,
  lire depuis le début, supprimer (mis à la Corbeille), ouvrir le dossier (par défaut `~/Vidéos/HomeRun`).
- **PIP** (X) : seconde chaîne en encart ; clic sur l'encart (ou Tab) = son de l'encart ; W = échanger les images ;
  déplacer, fermer ; taille 15…50 % de la largeur de l'image (⚙ › Interface).
- **Tuner** (⚙ › Tuner HDHomeRun) : nom, modèle, firmware, mise à jour disponible (elle s'installe
  depuis la page du tuner, bouton « Page du tuner »), scan des chaînes (`lineup.post?scan=start`, suivi
  `lineup_status.json`, arrêt) ; la playlist est relue à la fin.
- **Mises à jour** : bandeau si la dernière release GitHub (`Popov2026/VlcMaster-V2`) est plus récente et
  contient un paquet Linux (`.deb`, `.AppImage` ou `*linux*.tar.gz`) ; « ✕ » = ne plus signaler cette version.
- **Son des chaînes ATSC 3.0 (AC-4, États-Unis)** : VLC 3 ne décode pas le Dolby AC-4 (image sans son).
  ⚙ Paramètres › Lecture › « Son des chaînes ATSC 3.0 » : le bouton télécharge `ffmpeg-ac4-linux-x86_64.tar.gz`
  (ffmpeg statique compilé depuis [librempeg](https://github.com/librempeg/librempeg), qui contient un décodeur AC-4,
  licence AGPL v3+) depuis la pré-release `ffmpeg-ac4-1`, vérifie son SHA-256 (constante de `src/ac4.c`) et
  l'installe dans `~/.local/share/homerun-player/ffmpeg-ac4/`.  4 s après le début d'une chaîne, si VLC voit
  l'image mais aucune piste son qu'il sait décoder, la chaîne est notée (`~/.config/homerun-player/ac4.ini`) puis
  relue par un relais : ffmpeg lit le flux du tuner, copie l'image et convertit le son en AC-3, servi à libVLC
  par un petit serveur HTTP local (127.0.0.1).  Sans l'option ou sans ffmpeg : message « Son AC-4 (ATSC 3.0)
  illisible par VLC ».  Image principale seulement (pas l'encart PIP) ; les enregistrements gardent le flux
  d'origine.  ffmpeg s'arrête au zapping et avec l'appli ; journal : `$XDG_RUNTIME_DIR/HomeRunPlayer-ffmpeg.log`.
- **6 langues** (fr, en, es, de, it, pt), langue du système par défaut, ⚙ › Langue.

Réglages : `~/.config/homerun-player/settings.ini` (positions de lecture des enregistrements : `positions.ini`).

## Raccourcis

Les mêmes que sous Windows (`?` ou F1 les affiche) :

| Touche | Action |
|---|---|
| ← / → (ou Page préc./suiv.) | Chaîne précédente / suivante |
| 0-9 | Aller à la chaîne n° (validation auto ou Entrée) · Retour arrière : chaîne d'avant |
| ↑ / ↓, molette sur l'image | Volume |
| Espace | Pause / lecture (avec la pause en différé : l'émission reprend là où elle s'était arrêtée) |
| D | Retour au direct (pause en différé) |
| S | Stop |
| Ctrl+1 … Ctrl+5 | Playlist mémorisée 1 à 5 |
| M | Muet |
| F, F11, double-clic | Plein écran · Échap : quitter le plein écran |
| L | Afficher / masquer la liste des chaînes |
| H | Masquer / afficher toute l'interface (Linux) |
| P, F2 | Paramètres |
| I | Afficher le HUD |
| V · U | Piste audio suivante · sous-titres suivants |
| X · W · Tab | PIP oui / non · échanger PIP et image principale · donner le son à l'autre image |
| G | Guide TV (dans le guide : R = programmer / déprogrammer l'émission choisie) |
| R · E | Enregistrer · fenêtre Enregistrements |
| B | Bordure fine / fenêtre normale |
| T | Taille prédéfinie suivante |
| Clic droit sur l'image | Menu (retour au direct, stop, bordure fine, tailles…) |
| Clic droit sur une chaîne | Regarder / enregistrer / encart / renommer / masquer |
| F2 · Alt+↑ / Alt+↓ | Dans ⚙ Paramètres › Chaînes : renommer · monter / descendre la chaîne choisie |

Différences avec Windows : pas de touche A (premier plan) — GTK 4 ne permet pas de garder une fenêtre au-dessus
des autres (sous GNOME : Alt+Espace › « Toujours au premier plan ») ; pas de moteur MPC-HC / MPC-BE ni de
bouton « Télécharger VLC » (libVLC vient des paquets de la distribution).

## Compiler

Debian 13 / Ubuntu 24.04 ou plus récent (GTK ≥ 4.14) :

```sh
sudo apt install meson ninja-build gcc pkg-config libgtk-4-dev libvlc-dev libcurl4-openssl-dev vlc-plugin-base
cd linux
meson setup build
meson compile -C build
meson test -C build          # tests du cœur (playlist, guide, JSON, pistes, noms de fichiers)
./build/homerun-player
```

Fedora : `gtk4-devel vlc-devel libcurl-devel` (VLC depuis RPM Fusion). Arch : `gtk4 vlc curl meson`.

Paquets : `sh packaging/make_dist.sh <version> build dist` → `HomeRunPlayer-<version>-linux-<arch>.tar.gz`
(avec `install.sh`, installe dans `~/.local` par défaut) et `HomeRunPlayer-<version>-linux-<arch>.deb`.

Les textes sont générés par `python3 tools/gen_strings.py` (→ `src/strings_ids.h`, `src/strings_gen.h`) ;
modifier la table du script, pas les fichiers générés.

## Installer

```sh
sudo apt install ./HomeRunPlayer-3.7-linux-amd64.deb
```

ou, depuis l'archive : `tar xzf HomeRunPlayer-3.7-linux-x86_64.tar.gz && ./HomeRunPlayer-3.7-linux-x86_64/install.sh`
(dépendances : `libgtk-4-1 libvlc5 vlc-plugin-base libcurl4t64`).

## Tests

- `tests/test_core.c` (`meson test`) : JSON, playlist M3U, guide paginé (faux réseau), clés de pistes,
  versions, noms de fichiers. Accepte en option un vrai `guide.json` et une vraie `lineup.m3u`.
- `tests/fake_tuner.py` : faux HDHomeRun local (mêmes adresses que `android/tools/fake_tuner.py`, scan
  simulé ~20 s). `--ts fichier.ts` sert un flux de test pour chaque chaîne ; `--real http://192.168.1.90:5004/auto`
  renvoie vers le vrai tuner (lecture seule). Playlist : `http://127.0.0.1:8090/lineup.m3u`.
  **Ne jamais lancer de scan sur le vrai tuner pour tester.**
- `tests/smoke.sh <binaire>` : essai de bout en bout sous Xvfb (faux tuner + flux de test généré par ffmpeg) :
  playlist chargée, dernière chaîne reprise, images affichées, capture d'écran.
  Puis essai du relais AC-4 : la chaîne 3 (image seule, comme une chaîne ATSC 3.0 pour VLC) doit être notée,
  relue par ffmpeg (`FFMPEG_AC4`, sinon celui du système) et ses images affichées.
  Enfin détection : sans adresse saisie, la requête UDP doit atteindre le faux tuner (`--udp`), dont la
  lineup est adoptée et chargée.
- `HR_DEBUG=1 ./build/homerun-player` : messages de diagnostic (événements libVLC, taille de l'image, relais AC-4).
  `HR_AC4_DIR=<dossier>` : autre dossier pour le ffmpeg AC-4 (essais).

GitHub Actions : `.github/workflows/linux.yml` (ubuntu-24.04) compile, lance les tests et l'essai sous Xvfb,
construit le `.tar.gz` et le `.deb`, vérifie l'installation du `.deb` et publie l'artefact `HomeRunPlayer-linux`
(+ `smoke-test` : journaux et capture d'écran). Quand une release est publiée sur GitHub, le même workflow
y joint le `.tar.gz` et le `.deb` (il ne crée jamais de release lui-même).

`.github/workflows/ffmpeg-ac4-linux.yml` compile ffmpeg AC-4 (librempeg au commit figé, conteneur Alpine, binaire
entièrement statique), vérifie qu'il a le décodeur `ac4` et qu'il fait la conversion de l'appli (flux HTTP → image
copiée + son AC-3 sur la sortie standard), produit `ffmpeg-ac4-linux-x86_64.tar.gz` (ffmpeg, LICENSE.txt,
SOURCE.txt) et son SHA-256, puis essaie l'appli avec ce ffmpeg (`tests/smoke.sh`).  Lancement manuel avec
`publish` : l'archive est jointe à la pré-release `ffmpeg-ac4-1`.  L'archive publiée doit être celle dont
l'empreinte est dans `src/ac4.c` (`AC4_PKG_SHA`) : sinon l'appli la refuse ; après une nouvelle compilation,
mettre la constante à jour.

## Organisation

| Fichier | Rôle | Windows / Android |
|---|---|---|
| `src/main.c` | fenêtre principale, lecture, zapping, PIP, HUD, clavier | `vlcmaster.c`, `pip.h` / `MainActivity.kt` |
| `src/video.c` | image libVLC (vmem RV32) → `GdkMemoryTexture`, format d'image | — |
| `src/core.c`, `src/json.c` | playlist, guide, pistes, versions, noms de fichiers (sans GTK) | `guide_data.h` / `Net.kt`, `Guide.kt` |
| `src/net.c` | HTTP (libcurl), travaux en arrière-plan | WinINet / `Net.kt` |
| `src/tracks.c` | langues audio / sous-titres | `tracks.h` / `Tracks.kt` |
| `src/guide_ui.c` | grille du guide | `guide_ui.h` / `GuideActivity.kt` |
| `src/rec.c` | enregistrement, liste, lecteur | `record.h` / `RecordService.kt`… |
| `src/tuner_ui.c` | tuner, firmware, scan | `tuner.h` / `TunerActivity.kt` |
| `src/settings_ui.c`, `src/config.c` | Paramètres | `SettingsActivity.kt` |
| `src/update.c` | bandeau de nouvelle version | `update.h` / `Updater.kt` |
| `src/i18n.c`, `tools/gen_strings.py` | 6 langues | `lang.h`, `lang_table.h` / `gen_strings.py` |
| `src/discover.c` | détection des HDHomeRun (UDP 65001) ; paquet et CRC dans `core.c` | `discover.h` / — |
| `src/ac4.c` | son AC-4 (ATSC 3.0) : détection, relais ffmpeg, téléchargement | `ac4.h` / — |
| `src/xmltv.c` | guide XMLTV (`.xml`, `.gz`, `.zip`), lien avec les chaînes (sans GTK) | `xmltv.h` / — |
| `src/timeshift.c` | pause en différé : serveur local, segments temporaires | `timeshift.h` / — |
| `src/sched.c` | enregistrements programmés depuis le guide | `sched.h` / — |

## Reste à faire / non vérifié

- Développé sous Windows sans WSL : l'interface GTK est compilée et essayée uniquement en intégration
  continue (Xvfb, flux de test : playlist chargée, dernière chaîne reprise, images affichées). Pas encore
  essayée sur un vrai bureau Linux ni avec le vrai HDHomeRun (le cœur — playlist, guide — a été vérifié sur
  les vraies données du tuner).
- Pas d'AppImage (GTK 4 + libVLC et ses plugins à embarquer) : `.deb` et `.tar.gz` utilisant les paquets du système.
- Décodage matériel : avec le rendu en mémoire, VA-API n'est utilisé que si libVLC sait recopier l'image ;
  sinon décodage logiciel. Désactiver « Décodage matériel » si l'image est verte ou saccadée.
- Enregistrements (programmés ou non) : ils s'arrêtent si l'appli est fermée (confirmation demandée).
- Pas de télécommande infrarouge / LIRC ; touches multimédia : lecture / pause et stop seulement.
- Bordure fine et tailles prédéfinies : dépendent du gestionnaire de fenêtres (sous Wayland, la position n'est
  pas choisie par l'appli) ; non essayées sur un vrai bureau.
- Son AC-4 : relais essayé en intégration continue seulement (chaîne sans son lisible simulée) ; aucune vraie
  chaîne ATSC 3.0 n'a pu être essayée.  ffmpeg AC-4 fourni pour x86_64 uniquement.
