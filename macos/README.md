# HomeRun Player — macOS

Version macOS native (Swift + AppKit + VLCKit 3.7) du lecteur TV pour tuners HDHomeRun.
macOS 11 Big Sur ou plus récent, Mac Apple Silicon et Intel (appli universelle arm64 + x86_64).

## Fonctions

- **Détection du HDHomeRun** : bouton « Détecter le HDHomeRun » (⚙ Paramètres, sous l'adresse de la playlist).
  Protocole de SiliconDust : paquet UDP sur le port 65001 (type 0x0002, tous appareils, CRC32) envoyé deux fois à
  255.255.255.255 et à l'adresse de diffusion de chaque interface ; chaque réponse (type 0x0003, CRC vérifié) est
  confirmée par `http://IP/discover.json`. Un tuner : adopté (playlist `http://IP/lineup.m3u` rechargée, message
  « HDHomeRun trouvé : nom (IP) ») ; plusieurs : menu de choix ; aucun : message (même réseau, et autorisation
  *Réseau local* dans Réglages Système › Confidentialité et sécurité, macOS 15 et plus récent). Au démarrage, si aucune
  adresse n'a été saisie et que l'adresse par défaut ne répond pas, la détection est lancée sans rien demander et un
  tuner unique est adopté.
- **Lecture** : playlist `http://<ip>/lineup.m3u` (⚙ Paramètres, par défaut `http://192.168.1.90/lineup.m3u`),
  liste des chaînes avec le programme en cours, zapping (◀ ▶, ↑ ↓, Page préc./suiv., numéro au clavier),
  volume (barre, ← →, + −, M = muet), plein écran (F, double-clic, Échap pour sortir ; la barre réapparaît
  quand la souris bouge), reprise de la dernière chaîne, lecture automatique au démarrage (option ⚙ › Interface :
  sinon la chaîne est seulement sélectionnée), synchro audio (⚙ › Lecture, en ms, −10000 à 10000), nouvelle
  tentative automatique si le flux coupe (5 essais, puis message « tous les tuners sont peut-être occupés »).
  Sous chaque chaîne de la liste, une fine barre montre l'avancement de l'émission en cours.
- **Fenêtre** : ▲ Premier plan / ▽ Arrière-plan (bouton, touche A, menu TV ou ⚙ › Interface) ; **bordure fine**
  (B, menu TV, clic droit sur l'image ou ⚙) : fenêtre sans barre de titre, liseré de 2 points, on la déplace en
  glissant l'image ; **▣ Taille** (bouton ou Z = taille suivante, ⌥-clic ou clic droit sur l'image = liste) :
  l'image prend exactement une taille prédéfinie, en pixels de l'écran (`1080p, 720p, 480p, 240p` par défaut, ou
  `1280x720`…, ⚙ › Interface), dans la limite de l'écran (message « limitée par l'écran »).
- **Guide TV** (G) : `discover.json` → `DeviceAuth` → `api.hdhomerun.com/api/guide.php`, pages enchaînées
  avec `&Start=` jusqu'à ~24 h, en **IPv4** (framework Network : en IPv6, que macOS préfère, le service ne reconnaît
  pas le tuner ; si l'IPv4 est injoignable, requête ordinaire) ; une réponse qui n'est pas un guide est affichée
  (« réponse inattendue (N octets) : début… ») ; grille horaire (colonne des chaînes et heures fixes) ; un clic sur une chaîne (colonne de gauche) la lance ;
  une case → détails,
  Regarder, Enregistrer (émission en cours) ou Programmer l'enregistrement (émission à venir). Clavier dans la
  grille : flèches (chaîne, émission précédente / suivante), Page préc./suiv., Entrée = regarder, Espace = détails,
  Début = maintenant, Échap = fermer ; à l'ouverture, la case de la chaîne regardée est choisie.
- **Image** : molette = volume ; Espace = pause / lecture ; I = incrustation (chaîne, programme, heure,
  résolution, volume) ; durée de l'incrustation au zapping et au volume réglable (⚙ › Interface, 0 = aucune) ;
  clic droit = retour au direct, langues, format d'image, désentrelacement, PIP, plein écran.
- **Langues** (L = menu, V = audio suivant, U = sous-titres suivants) : VF, VO (`qaa`), audiodescription
  (`qad`), sous-titres DVB ; le choix est mémorisé et réappliqué sur les autres chaînes.
- **Enregistrement** (R) : copie du flux en `.ts` « AAAA-MM-JJ HHhMM - Chaîne - Émission.ts », jusqu'à la fin
  de l'émission + marge, 30 min…3 h ou sans limite ; nouvelles tentatives si le flux coupe ; la mise en veille
  est empêchée pendant l'enregistrement. Liste (E) : arrêter, lire avec reprise de la position, lire depuis le
  début, mettre à la corbeille (récupérable), ouvrir le dossier. Dossier par défaut : `~/Movies/HomeRun Player`
  (modifiable dans ⚙). Les enregistrements programmés démarrent 1 min avant si l'appli est ouverte (elle peut être réduite) ;
  tant qu'une programmation attend, la mise en veille automatique est bloquée ; une émission manquée (appli fermée,
  ordinateur en veille) est signalée, au démarrage suivant le cas échéant ; quitter demande confirmation.
- **PIP** (P) : seconde chaîne en encart (2ᵉ tuner) ; cliquer une image lui donne le son ; inverser
  (double-clic sur l'encart), déplacer (4 coins), taille de l'encart 15 à 50 % de la largeur de l'image (clic droit
  sur l'encart ou ⚙ › Interface), coin et taille repris au démarrage ; liseré orange quand l'encart a le son ;
  dans la liste, badges « TV » (image principale) et « PIP », « ♪ » = celle qui a le son. « Fenêtre flottante » : l'image principale passe dans une
  petite fenêtre toujours au-dessus, sur tous les espaces (voir limites).
- **Tuner** (T, ou ⚙ › Tuner HDHomeRun) : nom, modèle, firmware, mise à jour disponible (à installer depuis la
  page du tuner), scan des chaînes (`lineup.post?scan=start`, suivi `lineup_status.json`, arrêt) ; la liste des
  chaînes est rechargée à la fin du scan.
- **Mises à jour** : bandeau si la dernière release GitHub (`Popov2026/VlcMaster-V2`) est plus récente **et**
  contient un `.dmg` ; vérifié au démarrage puis toutes les 12 h ; « Télécharger » ouvre le navigateur,
  « Nouveautés » la page de la release, « Ignorer » masque cette version.
- **Pause en différé** (option, ⚙ › Lecture, désactivée par défaut) : Espace met en pause et garde le direct en
  mémoire ; à la reprise, l'émission continue là où elle s'était arrêtée. Compteur en haut à droite de l'image :
  « En pause · différé −05:12 », puis « Différé −05:12 · Direct ▶ ». Retour au direct : touche D, clic sur le
  compteur, clic droit sur l'image › *Retour au direct*, ⇧⌘D, ou changement de chaîne. Différé limité à 30 min (la
  lecture reprend alors). L'appli lit le flux du tuner en continu et le sert à VLC par un serveur local
  (`127.0.0.1`, `/live/<génération>`), en segments temporaires de 32 Mo dans `$TMPDIR/HomeRunPlayer-timeshift`,
  effacés dès qu'ils sont lus, au retour au direct, au zapping et à la fermeture (et ceux d'une session interrompue
  au démarrage suivant). Un seul tuner utilisé ; chaînes du tuner seulement, pas sur le relais AC-4.
- **Son ATSC 3.0 (AC-4, États-Unis)** : VLCKit 3 ne décode pas le Dolby AC-4 (image sans son). 4 s après le
  début d'une chaîne, si l'image est là sans aucune piste son lisible par VLC, la chaîne est notée AC-4.
  Option ⚙ › *Son ATSC 3.0* : « Télécharger ffmpeg AC-4 et activer » installe `ffmpeg-ac4-macos-universal.zip`
  (pré-release `ffmpeg-ac4-1`, SHA-256 vérifié) dans `~/Library/Application Support/HomeRun Player/ffmpeg-ac4/`.
  Une chaîne AC-4 est alors relue par un relais : ffmpeg lit le flux du tuner, copie l'image, convertit le son
  en AC-3, et un petit serveur HTTP local (`127.0.0.1`, `/ac4/<génération>`) passe le résultat à VLC.
  ffmpeg est arrêté au zapping, à l'arrêt et à la fermeture ; journal : `$TMPDIR/HomeRunPlayer-ffmpeg.log`.
  Image principale seulement (pas l'encart PIP). Sans l'option : message « Son AC-4 (ATSC 3.0) illisible… ».
- **Format de l'heure** (⚙ › Interface) : celui du système (par défaut, réglage 12/24 h de macOS), 24 heures (20:30)
  ou 12 heures (8:30 PM), pour toutes les heures affichées (guide, liste, incrustation, enregistrements,
  programmations) ; dates jour/mois dans l'ordre du système (mois d'abord aux États-Unis).
- **Playlists IPTV** (fichier ou adresse M3U) : menu des groupes (`group-title`) au-dessus de la liste, montré
  dès qu'il y a au moins deux groupes dont un nommé ; choix mémorisé par playlist, et au premier chargement
  le groupe des chaînes du pays de l'utilisateur (`tvg-country`). Les liens YouTube, Dailymotion et Twitch
  (rarement lisibles) sont masqués ; clic droit sur la liste pour les afficher. Une chaîne IPTV qui n'a jamais
  montré d'image n'est pas relancée en boucle : message « Cette chaîne ne répond pas… ».
- **5 playlists mémorisées** (⚙ Paramètres : menu *Playlist*, champ *Nom*) : le tuner, une ou plusieurs listes IPTV…
  Chacune garde son nom, son adresse, son guide TV et sa dernière chaîne. On passe de l'une à l'autre par le menu
  au-dessus de la liste des chaînes (affiché dès qu'il y en a deux), par **⌘1 … ⌘5** ou par Télévision › Playlists.
- **Chaînes à son goût** (⚙ › *Chaînes…*, comme l'onglet « Chaînes » de Windows) : toutes les chaînes avec une case
  (décochée = masquée de la liste, du zapping et des groupes), ▲ Monter / ▼ Descendre (⌥↑ / ⌥↓), Renommer (F2),
  Nom d'origine, Tout afficher ; double-clic = regarder. Aussi au clic droit sur la liste : *Renommer…*, *Masquer
  de la liste*. Clé = hash FNV-1a de l'adresse du flux (comme Windows et Linux), donc valable pour les 5 playlists :
  modifier une playlist garde les réglages des autres. Le guide reste relié par le nom d'origine.
- **Guide TV XMLTV** (un par playlist) : adresse http(s) ou fichier `.xml`, `.xml.gz` ou `.zip` (bouton *Choisir…*),
  décompressé par le système (framework Compression). Sans adresse : le guide annoncé par la playlist
  (`#EXTM3U url-tvg` / `x-tvg-url`, celui du pays si elle en annonce plusieurs), sinon le guide SiliconDust du tuner.
  Chaînes reliées par `tvg-id`, sinon par leur nom (sans accents ni ponctuation, « HD » ignoré, « + » = « plus »),
  sinon par le début d'un nom du guide (6 caractères au moins, noms tronqués par le tuner). Programmes de 6 h avant
  à 4 jours après maintenant, guide retéléchargé au plus toutes les 6 h ; le nombre de chaînes reliées s'affiche à
  côté de la case *Guide TV* et dans la fenêtre Guide.
- **6 langues** (fr, en, es, de, it, pt) : langue du système, ou forcée dans ⚙ (au prochain démarrage).
  Textes générés par `tools/gen_strings.py` (table reprise de `src/lang_table.h`, comme la version Android).

Raccourcis avec ⌘ dans le menu « Télévision » (⌘1 … ⌘5 playlists, ⌘G guide, ⌘E enregistrements, ⌘R enregistrer, ⌘L langue,
⌃⌘F plein écran, ⌥⌘P fenêtre flottante, ⇧⌘T tuner, ⇧⌘R recharger la playlist, ⌘, paramètres).

## Fichiers

| Fichier | Rôle | Équivalent Windows |
|---|---|---|
| `Sources/Core/*.swift` | cœur sans interface : HTTP, playlist, guide, tuner/scan, mises à jour, noms de fichiers, pistes | `guide_data.h`, `tuner.h`, `update.h`, `record.h`, `tracks.h` |
| `Sources/App/MainWindow.swift` | lecture, liste, zapping, volume, PIP, bandeau, clavier | `vlcmaster.c`, `pip.h` |
| `Sources/App/GuideWindow.swift` | grille du guide | `guide_ui.h` |
| `Sources/App/ChannelsWindow.swift` | renommer, masquer, réordonner les chaînes (`ChannelPrefs` dans `Playlist.swift`) | onglet Chaînes de `vlcmaster.c` |
| `Sources/Core/Xmltv.swift`, `Sources/Core/PlaylistSlots.swift` | guide XMLTV (gzip/zip, analyse, liaison des chaînes), 5 playlists mémorisées | `xmltv.h`, `guide_data.h` |
| `Sources/App/Recorder.swift` | enregistrements et programmation | `record.h`, `sched.h` |
| `Sources/App/RecordingsWindow.swift` | liste et lecteur des enregistrements | `record.h` |
| `Sources/Core/Timeshift.swift` | pause en différé : serveur local, segments, compteur | `timeshift.h` |
| `Sources/Core/Discover.swift` | détection des HDHomeRun (UDP 65001, CRC32, discover.json) | `discover.h` |
| `Sources/Core/Ac4.swift`, `Sources/App/Ac4Support.swift` | son AC-4 : détection, installation du zip, relais local ffmpeg, option | `ac4.h` |
| `Sources/App/TunerWindow.swift`, `SettingsWindow.swift`, `TracksMenu.swift`, `TVPlayer.swift`, `AppDelegate.swift`, `L10n.swift` | tuner, paramètres, langues, lecteur VLCKit, menus, textes et réglages | |
| `Resources/*.lproj/Localizable.strings` | textes (générés) | `lang_table.h` |
| `project.yml` | projet Xcode (XcodeGen) | `build.bat` |
| `Package.swift`, `Tests/` | tests du cœur (`swift test`) | |
| `tools/` | `fetch_vlckit.sh`, `make_icon.sh`, `gen_strings.py`, `fake_tuner.py` | |

## Compiler

**GitHub Actions** : `.github/workflows/macos.yml` (runner `macos-15`) lance les tests du cœur contre le faux
tuner, compile l'appli universelle et publie l'artefact `HomeRunPlayer-macos` (`HomeRunPlayer-<version>-macos.dmg`).
Lancement manuel possible (« Run workflow ») avec un numéro de version. Quand une release est publiée
sur GitHub, le workflow compile avec la version du tag et joint le `.dmg` à cette release
(`gh release upload --clobber`) ; il ne crée jamais de release lui-même.

**Sur un Mac** (Xcode 15+ et `brew install xcodegen`), depuis `macos/` :

```bash
./build.sh            # ou ./build.sh 3.7
```

Le script télécharge VLCKit 3.7.3 (archive officielle VideoLAN, SHA-256 vérifié) dans `Vendor/`, crée l'icône
depuis `res/app.ico`, génère `HomeRunPlayer.xcodeproj`, compile avec `xcodebuild`, signe ad hoc et crée
`dist/HomeRunPlayer-<version>-macos.dmg`. Pour travailler dans Xcode : `tools/fetch_vlckit.sh && xcodegen generate`,
puis ouvrir `HomeRunPlayer.xcodeproj`.

Après modification de la table des textes : `python3 tools/gen_strings.py`.

### ffmpeg AC-4

`.github/workflows/ffmpeg-ac4-macos.yml` compile ffmpeg depuis [librempeg](https://github.com/librempeg/librempeg)
(commit fixé `d921505c`, décodeur AC-4) pour arm64 et x86_64, réunis par `lipo`, signé ad hoc. Mêmes options que
la version Windows (`--enable-gpl --enable-version3 --enable-agpl`, `--disable-everything` puis http/tcp/file/pipe,
mpegts, décodeurs ac4/ac3/eac3/aac/mp2/mp3, encodeur ac3), sans dépendance autre que libSystem. Vérifications :
décodeur `ac4` présent (x86_64 lancé par Rosetta), conversion test (h264 + aac → image copiée + ac3), test du relais
de l'appli (`swift test --filter Ac4Tests` avec ce ffmpeg). Artefact `ffmpeg-ac4-macos-universal` (zip : `ffmpeg`,
`LICENSE.txt` AGPL v3, `SOURCE.txt`) et son SHA-256, inscrit dans `Ac4.zipSHA` (`Sources/Core/Ac4.swift`) : zip de
l'exécution 46781864630, SHA-256 `18b514e78459bb0aad466f39563f5ce9d43c483054751f2271da43ad4ce51e7d`.

Publication (avec accord) : « Run workflow » avec `publish` coché **et** `from_run` = numéro de l'exécution dont le
SHA-256 est inscrit dans l'appli : le zip de cette exécution est joint à la pré-release `ffmpeg-ac4-1` sans recompiler
(une nouvelle compilation donnerait une autre empreinte).

## Installer

Ouvrir le `.dmg` et glisser *HomeRun Player* dans *Applications*. L'appli n'est **pas signée par Apple**
(signature ad hoc seulement) : au premier lancement, macOS la bloque. Ouvrir alors
*Réglages Système › Confidentialité et sécurité* › « Ouvrir quand même » (macOS 15), ou clic droit › Ouvrir
(macOS 14 et avant). En Terminal : `xattr -dr com.apple.quarantine "/Applications/HomeRun Player.app"`.
macOS demande aussi l'accès au **réseau local** (nécessaire pour joindre le tuner).

## Tests

- `swift test` : playlist M3U, fusion des pages du guide, comparaison de versions, noms de fichiers,
  clés de pistes. Avec `FAKE_TUNER=http://127.0.0.1:8090` (faux tuner lancé par
  `python3 tools/fake_tuner.py 8090`) : infos du tuner, scan complet, arrêt du scan, guide paginé.
  Le test refuse toute adresse autre que `127.0.0.1` / `localhost` : jamais de scan sur un vrai tuner.
- Détection (`DiscoverTests`) : paquet et CRC32 (valeurs de référence de zlib), analyse des réponses (bonne, CRC faux,
  requête, tronquée), échange UDP avec un faux tuner sur `127.0.0.1` (réponse en double comptée une fois).
- Son AC-4 (`Ac4Tests`) : détection par codecs, installation d'un zip (SHA-256 bon et mauvais), relais local avec un
  faux ffmpeg (flux servi, ancienne génération refusée, ffmpeg arrêté au zapping et à l'arrêt) ; avec le vrai ffmpeg
  AC-4 dans `ffmpeg-ac4-macos.yml` (`FFMPEG_AC4`, `AC4_SRC`) : flux MPEG-TS relayé, son converti en AC-3.
- `tools/fake_tuner.py` est une copie de celui de la version Android, avec en plus `/fake_guide.php`
  (imitation du service guide).

## Limites et points non vérifiés

Développé **sans Mac** : seule la CI compile et teste. Rien n'a été lancé sur un vrai Mac.

- Non testés (aucun Mac) : l'interface elle-même, la lecture VLCKit (image, son, décodage matériel
  VideoToolbox, désentrelacement), le plein écran, le clavier, le PIP, la fenêtre flottante, la lecture des
  enregistrements et la reprise, la mise en veille empêchée, la demande d'accès au réseau local,
  l'installation du `.dmg` non signé.
- Testé en CI (après le premier push) : compilation universelle, logique du cœur, logique du scan et du guide
  contre le faux tuner. Scan réel volontairement jamais lancé.
- **PIP système** : VLCKit 3 ne permet pas le PIP natif de macOS (AVKit) ; remplacé par une fenêtre
  flottante toujours au-dessus. Le PIP natif demanderait VLCKit 4 (encore en alpha).
- Son AC-4 : aucun vrai flux AC-4 testé (pas de tuner ATSC 3.0) ; la détection sur VLCKit et le relais dans
  l'appli n'ont pas tourné sur un Mac. Un enregistrement d'une chaîne AC-4 garde le son AC-4 d'origine (muet à la
  relecture). Si l'appli plante, ffmpeg s'arrête de lui-même à sa prochaine écriture (sortie fermée).
- Enregistrements programmés : seulement si l'appli est ouverte (pas d'agent en arrière-plan).
- La mise à jour du firmware du tuner se fait depuis sa page web (bouton « Page du tuner »), comme sous Android.
- Appli non signée/notarisée par Apple : avertissement Gatekeeper au premier lancement.
