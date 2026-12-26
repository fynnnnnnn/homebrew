#!/usr/bin/env bash
# Small static FFmpeg for audio only (Opus/AAC/Vorbis in WebM/MP4/Ogg).
#   build-ffmpeg.sh ps5    for the console
#   build-ffmpeg.sh host   for the test on a PC
set -euo pipefail
T=/h/Desktop/PS5/HomeBrew/_toolchain
S=$T/sdk1440/bin
export LLVM_CONFIG=/clang64/bin/llvm-config
mkdir -p "$T/ffbuild-$1"; cd "$T/ffbuild-$1"
common=(--prefix="$T/ffmpeg-$1" --arch=x86_64 --pkg-config=false --host-cc=clang
  --disable-autodetect --disable-everything --disable-programs --disable-doc --disable-debug
  --disable-avdevice --disable-avfilter --disable-swscale --disable-network --disable-x86asm
  --disable-runtime-cpudetect --disable-shared --enable-static --enable-swresample --enable-small
  --enable-demuxer=matroska,mov,ogg --enable-decoder=opus,aac,vorbis --enable-parser=opus,aac,vorbis)
if [ "$1" = ps5 ]; then
  bash ../ffmpeg-src/ffmpeg-7.1.1/configure "${common[@]}" --enable-cross-compile --target-os=freebsd --enable-pic \
    --cc="$S/prospero-clang" --cxx="$S/prospero-clang++" --ar="$S/prospero-ar" --ranlib="$S/prospero-ranlib" \
    --nm="$S/prospero-nm" --strip="$S/prospero-strip" --extra-cflags="-Os -ffunction-sections -fdata-sections"
else
  bash ../ffmpeg-src/ffmpeg-7.1.1/configure "${common[@]}" --target-os=mingw32 --cc=clang --cxx=clang++ --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib
fi
make -j"${JOBS:-6}"
make install
ls -la "$T/ffmpeg-$1/lib"
