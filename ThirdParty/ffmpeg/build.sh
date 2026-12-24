#!/bin/sh
# Builds the small ffmpeg / ffprobe that the engine ships next to the editor and inside built games
# (it decodes videos and non-WAV sounds). Only what the engine uses is switched on: local files, the common
# audio / video formats, scaling, and raw output. LGPL (no --enable-gpl). FFmpeg's own code is built into the
# programs; the C library is the system's (glibc on Linux, msvcrt on Windows), like any other program - so it
# runs on any Linux / Windows 10+ with nothing installed, and no other LGPL code is copied in.
#
#   sh build.sh linux     -> bin/linux-x64/ffmpeg, ffprobe          (needs gcc, make, nasm)
#   sh build.sh windows   -> bin/windows-x64/ffmpeg.exe, ffprobe.exe (from Linux; needs mingw-w64, nasm)
#
# Source: FFmpeg 7.1.1 (put it in ./src):
#   git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git src
set -e
cd "$(dirname "$0")"
TARGET=${1:-linux}
if [ ! -d src ]; then
    echo "No FFmpeg source in $(pwd)/src - get it with:"
    echo "  git clone --depth 1 --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git src"
    exit 1
fi

COMMON="--disable-everything --disable-autodetect --disable-doc --disable-debug --disable-network
  --disable-shared --enable-static --disable-ffplay --enable-ffmpeg --enable-ffprobe
  --enable-avcodec --enable-avformat --enable-avfilter --enable-swscale --enable-swresample
  --enable-protocol=file,pipe
  --enable-demuxer=wav,aiff,mp3,ogg,flac,aac,mov,matroska,avi,asf,flv,mpegps,mpegts,mpegvideo,gif,h264,hevc,m4v
  --enable-decoder=pcm_u8,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_f32le,pcm_f64le,pcm_alaw,pcm_mulaw,adpcm_ms,adpcm_ima_wav
  --enable-decoder=mp3,mp3float,mp2,aac,aac_latm,vorbis,opus,flac,alac,wmav1,wmav2,ac3
  --enable-decoder=h264,hevc,vp8,vp9,mpeg4,msmpeg4v3,mpeg1video,mpeg2video,theora,gif,mjpeg,flv,wmv1,wmv2,wmv3,vc1,h263,png
  --enable-parser=h264,hevc,aac,aac_latm,mpegaudio,vorbis,opus,flac,vp8,vp9,mpeg4video,mpegvideo,gif,ac3,png,mjpeg
  --enable-filter=scale,vflip,hflip,transpose,rotate,trim,atrim,format,aformat,aresample,null,anull,setpts,asetpts
  --enable-encoder=pcm_s16le,rawvideo,wrapped_avframe
  --enable-muxer=pcm_s16le,rawvideo,null"

if [ "$TARGET" = windows ]; then
    OUT=bin/windows-x64; BUILD=obj-windows
    # -static here only takes in MinGW's small helper libraries (libgcc, winpthreads; permissive licenses) -
    # msvcrt.dll stays Windows' own
    EXTRA="--target-os=mingw32 --arch=x86_64 --enable-cross-compile --cross-prefix=x86_64-w64-mingw32- --extra-ldflags=-static"
else
    OUT=bin/linux-x64; BUILD=obj-linux
    EXTRA=""                                   # glibc from the system (it's on every Linux)
fi
mkdir -p "$BUILD" "$OUT"
cd "$BUILD"
# shellcheck disable=SC2086
../src/configure $COMMON $EXTRA
make -j"$(nproc)"
cd ..
if [ "$TARGET" = windows ]; then
    x86_64-w64-mingw32-strip -o "$OUT/ffmpeg.exe" "$BUILD/ffmpeg.exe"
    x86_64-w64-mingw32-strip -o "$OUT/ffprobe.exe" "$BUILD/ffprobe.exe"
else
    strip -o "$OUT/ffmpeg" "$BUILD/ffmpeg"
    strip -o "$OUT/ffprobe" "$BUILD/ffprobe"
fi
ls -l "$OUT"
