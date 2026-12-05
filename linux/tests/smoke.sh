#!/bin/sh
# Essai de bout en bout, sans écran ni vrai tuner (utilisé par .github/workflows/linux.yml) :
# faux HDHomeRun servant un flux .ts de test → l'appli doit charger la playlist, reprendre
# la dernière chaîne et afficher des images ; capture d'écran dans $OUT/smoke.png.
# Puis essai du relais AC-4 (ac4.c) : la chaîne 3 n'a que l'image (aucun son lisible par VLC, comme une
# chaîne ATSC 3.0) → l'appli doit la noter, la relire par ffmpeg (FFMPEG_AC4, défaut : ffmpeg du système)
# via son serveur local et afficher les images du relais ; capture dans $OUT/ac4.png.
# Enfin détection du HDHomeRun (discover.c) : sans adresse choisie, l'adresse par défaut ne répond pas →
# l'appli diffuse la requête UDP 65001, le faux tuner (--udp) répond, sa lineup est adoptée et chargée.
# Pour finir, pause en différé (timeshift.c) : libVLC lit le serveur local, qui copie le flux du tuner dans
# des segments temporaires (~/.cache/homerun-player/timeshift) ; les images doivent s'afficher.
#
#   tests/smoke.sh <binaire> [dossier de sortie]      (nécessite xvfb-run, ffmpeg, python3)
set -eu
BIN=$(realpath "$1")
OUT=${2:-/tmp/hr-smoke}
HERE=$(cd "$(dirname "$0")" && pwd)
PORT=8090
mkdir -p "$OUT"

# flux de test : mire 720×576 (pixels non carrés, comme la TNT SD) + son, piste audio « fra »
ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=720x576:rate=25 -f lavfi -i sine=frequency=440 -t 30 \
  -c:v mpeg2video -b:v 4M -aspect 16:9 -c:a mp2 -metadata:s:a:0 language=fra -f mpegts "$OUT/test.ts"
# « chaîne ATSC 3.0 » : image seule (VLC n'y trouve aucune piste son qu'il sait décoder)
ffmpeg -loglevel error -y -f lavfi -i testsrc2=size=720x576:rate=25 -t 60 \
  -c:v mpeg2video -b:v 4M -aspect 16:9 -f mpegts "$OUT/ac4.ts"

python3 "$HERE/fake_tuner.py" --port $PORT --ts "$OUT/test.ts" --ts-ac4 "$OUT/ac4.ts" --udp > "$OUT/fake_tuner.log" 2>&1 &
FAKE=$!
trap 'kill $FAKE 2>/dev/null || true' EXIT
sleep 1

export XDG_CONFIG_HOME="$OUT/config"
mkdir -p "$XDG_CONFIG_HOME/homerun-player"
cat > "$XDG_CONFIG_HOME/homerun-player/settings.ini" <<EOF
[main]
playlist_url=http://127.0.0.1:$PORT/lineup.m3u
last_channel=http://127.0.0.1:$PORT/stream/2.ts
check_updates=false
show_guide=false
lang=fr
EOF
# chaînes renommée (2 → « Ma Deux », mise en tête) et masquée (5), clés = hash de l'URL comme sous Windows
key() { python3 -c 'import sys
h = 1469598103934665603
for b in sys.argv[1].encode(): h = ((h ^ b) * 1099511628211) % 2**64
print("%016x" % h)' "$1"; }
K2=$(key "http://127.0.0.1:$PORT/stream/2.ts"); K5=$(key "http://127.0.0.1:$PORT/stream/5.ts")
cat > "$XDG_CONFIG_HOME/homerun-player/channels.ini" <<EOF
[names]
$K2=Ma Deux

[hidden]
$K5=true

[order]
$K2=0
EOF

export HR_DEBUG=1 GSK_RENDERER=cairo GDK_BACKEND=x11 NO_AT_BRIDGE=1
# run <journal> <capture> <secondes>
run() {
  xvfb-run -a -s "-screen 0 1280x800x24" sh -c '
    "$0" > "$1" 2>&1 &
    pid=$!
    sleep "$3"
    ffmpeg -loglevel error -y -f x11grab -video_size 1280x800 -i "$DISPLAY" -frames:v 1 "$2" || true
    if ! kill -0 $pid 2>/dev/null; then wait $pid; echo "l appli s est arretee (code $?)"; exit 3; fi
    kill $pid
    wait $pid || true
  ' "$BIN" "$1" "$2" "$3"
}

run "$OUT/app.log" "$OUT/smoke.png" 15
cat "$OUT/app.log"
grep -q "playlist : 6 chaînes" "$OUT/app.log" || { echo "ÉCHEC : playlist non chargée"; exit 1; }
grep -q "images affichées" "$OUT/app.log" || { echo "ÉCHEC : aucune image affichée"; exit 1; }
grep -q "/stream/2.ts" "$OUT/fake_tuner.log" || { echo "ÉCHEC : dernière chaîne non reprise"; exit 1; }
grep -q "AC-4 : chaîne" "$OUT/app.log" && { echo "ÉCHEC : chaîne avec son lisible notée comme AC-4"; exit 1; }
grep -q "chaînes : 1 renommée(s), 1 masquée(s), 1 avec un ordre ; première : Ma Deux" "$OUT/app.log" ||
  { echo "ÉCHEC : channels.ini (nom, masquage, ordre) non appliqué"; exit 1; }
echo "Essai de lecture réussi."

# ---- relais AC-4
FF=$(command -v "${FFMPEG_AC4:-ffmpeg}")
export HR_AC4_DIR="$OUT/ffmpeg-ac4"
mkdir -p "$HR_AC4_DIR"
ln -sf "$FF" "$HR_AC4_DIR/ffmpeg"
sed -i -e "s#^last_channel=.*#last_channel=http://127.0.0.1:$PORT/stream/3.ts#" "$XDG_CONFIG_HOME/homerun-player/settings.ini"
echo "ac4=true" >> "$XDG_CONFIG_HOME/homerun-player/settings.ini"
: > "$OUT/fake_tuner.log.ac4"
tail -f -n 0 "$OUT/fake_tuner.log" > "$OUT/fake_tuner.log.ac4" &
TAIL=$!
run "$OUT/ac4.log" "$OUT/ac4.png" 25
kill $TAIL 2>/dev/null || true
cat "$OUT/ac4.log"
cat "$OUT/fake_tuner.log.ac4"
grep -q "AC-4 : chaîne « France 3 » notée" "$OUT/ac4.log" || { echo "ÉCHEC AC-4 : chaîne sans son lisible non détectée"; exit 1; }
grep -q "relais AC-4 : connexion de libVLC" "$OUT/ac4.log" || { echo "ÉCHEC AC-4 : libVLC n'a pas lu le relais"; exit 1; }
grep -q "relais AC-4 : ffmpeg lancé" "$OUT/ac4.log" || { echo "ÉCHEC AC-4 : ffmpeg non lancé"; exit 1; }
grep -q "/stream/3.ts pour Lavf" "$OUT/fake_tuner.log.ac4" || { echo "ÉCHEC AC-4 : ffmpeg n'a pas lu le flux du tuner"; exit 1; }
# des images affichées après le passage au relais
awk '/relais AC-4 : connexion de libVLC/{r=1} r && /images affichées/{ok=1} END{exit !ok}' "$OUT/ac4.log" ||
  { echo "ÉCHEC AC-4 : aucune image du relais"; exit 1; }
test -s "$XDG_CONFIG_HOME/homerun-player/ac4.ini" || { echo "ÉCHEC AC-4 : ac4.ini absent"; exit 1; }
echo "Essai du relais AC-4 réussi."

# ---- détection du HDHomeRun au démarrage (aucune adresse saisie, 192.168.1.90 injoignable ici)
unset HR_AC4_DIR
cat > "$XDG_CONFIG_HOME/homerun-player/settings.ini" <<EOF
[main]
check_updates=false
show_guide=false
lang=fr
EOF
: > "$OUT/fake_tuner.log.disc"
tail -f -n 0 "$OUT/fake_tuner.log" > "$OUT/fake_tuner.log.disc" &
TAIL=$!
run "$OUT/disc.log" "$OUT/disc.png" 35
kill $TAIL 2>/dev/null || true
cat "$OUT/disc.log"
cat "$OUT/fake_tuner.log.disc"
grep -q "découverte UDP de .* valide" "$OUT/fake_tuner.log.disc" || { echo "ÉCHEC détection : aucune requête UDP reçue"; exit 1; }
grep -q "HDHomeRun trouvé : Faux HDHomeRun" "$OUT/disc.log" || { echo "ÉCHEC détection : tuner non adopté"; exit 1; }
grep -q "playlist : 6 chaînes (http://.*:$PORT/lineup.m3u)" "$OUT/disc.log" || { echo "ÉCHEC détection : lineup non chargée"; exit 1; }
grep -q "^playlist_user=true" "$XDG_CONFIG_HOME/homerun-player/settings.ini" || { echo "ÉCHEC détection : adresse non enregistrée"; exit 1; }
grep "^playlist_url=" "$XDG_CONFIG_HOME/homerun-player/settings.ini"
echo "Essai de la détection réussi."

# ---- pause en différé : lecture via le serveur local et les segments temporaires
export XDG_CACHE_HOME="$OUT/cache"
cat > "$XDG_CONFIG_HOME/homerun-player/settings.ini" <<EOF
[main]
playlist_url=http://127.0.0.1:$PORT/lineup.m3u
last_channel=http://127.0.0.1:$PORT/stream/2.ts
check_updates=false
show_guide=false
lang=fr
timeshift=true
EOF
: > "$OUT/fake_tuner.log.ts"
tail -f -n 0 "$OUT/fake_tuner.log" > "$OUT/fake_tuner.log.ts" &
TAIL=$!
run "$OUT/ts.log" "$OUT/ts.png" 15
kill $TAIL 2>/dev/null || true
cat "$OUT/ts.log"
cat "$OUT/fake_tuner.log.ts"
ls -la "$XDG_CACHE_HOME/homerun-player/timeshift" || true
grep -q "différé : connexion de libVLC" "$OUT/ts.log" || { echo "ÉCHEC différé : libVLC n'a pas lu le serveur local"; exit 1; }
grep -q "différé : premières données du tuner" "$OUT/ts.log" || { echo "ÉCHEC différé : flux du tuner non copié"; exit 1; }
grep -q "/stream/2.ts pour HomeRunPlayer-Linux" "$OUT/fake_tuner.log.ts" || { echo "ÉCHEC différé : flux non demandé par le serveur local"; exit 1; }
grep -q "images affichées" "$OUT/ts.log" || { echo "ÉCHEC différé : aucune image affichée"; exit 1; }
echo "Essai de la pause en différé réussi."
