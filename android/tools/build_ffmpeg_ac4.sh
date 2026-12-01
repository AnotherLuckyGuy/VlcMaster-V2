#!/usr/bin/env bash
# Compile le programme ffmpeg de librempeg (décodeur AC-4) pour Android, une ABI.
#
#   build_ffmpeg_ac4.sh <abi> <dossier source librempeg> <dossier de sortie>
#   abi : arm64-v8a | armeabi-v7a | x86_64 | x86
#   NDK : $ANDROID_NDK_HOME (ou $ANDROID_NDK_LATEST_HOME sur les machines GitHub)
#
# Sortie : <sortie>/libffmpeg_ac4.so — l'exécutable ffmpeg, renommé en « lib….so » pour être
# rangé dans jniLibs/<abi>/ : Android l'installe dans nativeLibraryDir, seul endroit d'où une
# appli peut lancer un programme (Android 10+).  Plus configure-options.txt.
#
# Mêmes options que .github/workflows/ffmpeg-ac4.yml (version Windows).  Licence : AGPL v3+.
set -euo pipefail

ABI=$1; SRC=$(cd "$2" && pwd); mkdir -p "$3"; OUT=$(cd "$3" && pwd)
NDK=${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-}}
[ -d "$NDK" ] || { echo "NDK introuvable (ANDROID_NDK_HOME)"; exit 1; }
TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64
API=21

case "$ABI" in
  arm64-v8a)   T=aarch64-linux-android;    ARCH="--arch=aarch64 --cpu=armv8-a" ;;
  armeabi-v7a) T=armv7a-linux-androideabi; ARCH="--arch=arm --cpu=armv7-a --enable-neon" ;;
  x86_64)      T=x86_64-linux-android;     ARCH="--arch=x86_64" ;;   # assembleur nasm (librempeg ne se lie pas sans)
  # x86 32 bits : nasm aussi ; le workflow vérifie l'absence de relocations de texte (refusées par Android)
  x86)         T=i686-linux-android;       ARCH="--arch=x86 --cpu=i686 --disable-inline-asm" ;;
  *) echo "ABI inconnue : $ABI"; exit 1 ;;
esac
CC=$TC/bin/${T}${API}-clang

OPTS="--target-os=android --enable-cross-compile $ARCH --cc=$CC --cxx=${CC}++ \
  --ar=$TC/bin/llvm-ar --nm=$TC/bin/llvm-nm --ranlib=$TC/bin/llvm-ranlib --strip=$TC/bin/llvm-strip \
  --enable-pic --enable-pthreads --enable-static --disable-shared --disable-debug --disable-doc \
  --enable-gpl --enable-version3 --enable-agpl \
  --disable-autodetect --disable-everything --enable-ffmpeg --disable-ffplay --disable-ffprobe \
  --enable-network --enable-protocol=http,tcp,file,pipe \
  --enable-demuxer=mpegts --enable-muxer=mpegts \
  --enable-parser=ac4,ac3,aac,aac_latm,hevc,h264,mpegvideo,mpegaudio \
  --enable-decoder=ac4,ac3,eac3,aac,aac_latm,mp2,mp3 --enable-encoder=ac3 \
  --enable-filter=abuffer,abuffersink,buffer,buffersink,aresample,aformat,anull,null,format \
  --extra-ldflags=-Wl,-z,max-page-size=16384"

B=$(mktemp -d)
cd "$B"
"$SRC/configure" $OPTS | tee configure.log
grep -A2 '^Programs:' configure.log | grep -q ffmpeg || { echo 'ffmpeg non activé'; exit 1; }
grep -q '^#define CONFIG_AC4_DECODER 1' config_components.h 2>/dev/null || grep -q '^#define CONFIG_AC4_DECODER 1' config.h \
  || { echo 'décodeur AC-4 absent'; exit 1; }
make -j"$(nproc)" ffmpeg
"$TC/bin/llvm-strip" ffmpeg

cp ffmpeg "$OUT/libffmpeg_ac4.so"
echo "$OPTS" | sed "s#$NDK#\$NDK#g" | tr -s ' ' > "$OUT/configure-options.txt"
ls -l "$OUT"
