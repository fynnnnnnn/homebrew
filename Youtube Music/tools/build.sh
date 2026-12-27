#!/usr/bin/env bash
# build.sh ps5   -> ytmusic.elf (payload for the console)
# build.sh host  -> build/host/ytmusic-host.exe (the same logic on a PC, without sound, for testing)
set -euo pipefail
cd "$(dirname "$0")/.."
T=/h/Desktop/PS5/HomeBrew/_toolchain
export LLVM_CONFIG=/clang64/bin/llvm-config
O=build/$1; mkdir -p "$O"
WIN_PY=$(ls -d /c/Users/*/AppData/Local/Programs/Python/Python3*/python.exe | head -1)
"$WIN_PY" tools/gen.py
APP=(main web api access account catalog console covers curl_pool decode homeapp json lang netcheck player secret source)
YT=(types http innertube decipher log auth)
INC=(-Isrc -Ibuild/gen -Ivendor/yt)
# the audio worker is reused by the next start as long as its sources are the same
WORKER_ID=-DWORKER_BUILD=0x$(cat vendor/shell/worker.cpp vendor/shell/protocol.hpp | sha256sum | cut -c1-16)ULL
CXXF=("$WORKER_ID" -std=c++20 -O2 -ffunction-sections -fdata-sections -Wall)
pids=()
bg() { "$@" & pids+=($!); }
# vendored <object> <source> <command...>: these rarely change, so only when the source or a header is newer
vendored() { [ "$1" -nt "$2" ] && [ -z "$(find vendor/yt -name '*.h*' -newer "$1" -print -quit)" ] || { shift 2; bg "$@"; }; }
objects() { printf "$O/%s.o\n" "$@"; }
join() { for p in "${pids[@]}"; do wait "$p"; done; pids=(); }

if [ "$1" = ps5 ]; then
  S=$T/sdk1440/bin; CC=$S/prospero-clang; CXX=$S/prospero-clang++
  P=$T/pacbrew/opt/ps5-payload-sdk/target/user/homebrew; F=$T/ffmpeg-ps5
  SH=(-std=c++20 -Os -fPIC -fno-exceptions -fno-rtti -fno-threadsafe-statics -Ivendor/shellui-loader -Ivendor/shell -Ivendor/yt "$WORKER_ID")
  # 1. embed the audio worker that runs inside SceShellUI
  "$CXX" "${SH[@]}" -O2 -Wframe-larger-than=16384 -shared -Wl,-e,elf_main -Wl,-Bsymbolic -Wl,--hash-style=sysv vendor/shell/worker.cpp -lkernel_sys -lSceLibcInternal -o "$O/worker.elf"
  "$WIN_PY" tools/embed.py "$O/worker.elf" worker_blob "$O/worker_blob.c"
  # 2. compile
  bg "$CC" -O2 -fPIC -c "$O/worker_blob.c" -o "$O/worker_blob.o"
  bg "$CC" -O2 -fPIC -Wno-sign-compare -Ivendor/shellui-loader -c vendor/shellui-loader/pt.c -o "$O/pt.o"
  bg "$CC" -O2 -fPIC -Ivendor/shellui-loader -c vendor/shellui-loader/stable_elfldr_bridge.c -o "$O/loader.o"
  bg "$CXX" "${SH[@]}" -c vendor/shellui-loader/stable_shellui_injector.cpp -o "$O/injector.o"
  bg "$CXX" "${SH[@]}" -c vendor/shellui-loader/remote_call.cpp -o "$O/remote_call.o"
  bg "$CXX" "${SH[@]}" -c vendor/shell/host.cpp -o "$O/shell_host.o"
  bg "$CC" -O2 -I"$P/include" -Isrc -c src/console_curl.c -o "$O/console_curl.o"
  vendored "$O/yyjson.o" vendor/yt/third_party/yyjson/yyjson.c "$CC" -O2 -Ivendor/yt -c vendor/yt/third_party/yyjson/yyjson.c -o "$O/yyjson.o"
  bg "$CC" -O2 -c vendor/qrcodegen/qrcodegen.c -o "$O/qrcodegen.o"
  bg "$CC" -O2 -Wall -Isrc -c src/app_dns.c -o "$O/app_dns.o"
  join
  for f in "${APP[@]}" audio_out http_curl; do bg "$CXX" "${CXXF[@]}" "${INC[@]}" -I"$F/include" -I"$P/include" -c "src/$f.cpp" -o "$O/$f.o"; done
  join
  for f in "${YT[@]}"; do vendored "$O/yt_$f.o" "vendor/yt/yt/$f.cpp" "$CXX" "${CXXF[@]}" "${INC[@]}" -c "vendor/yt/yt/$f.cpp" -o "$O/yt_$f.o"; done
  join
  # 3. link
  # console_curl first: its gmtime_r has to be known before the one of the C library is looked for
  "$CXX" $(objects console_curl app_dns yyjson qrcodegen worker_blob pt loader injector remote_call shell_host "${APP[@]}" audio_out http_curl "${YT[@]/#/yt_}") -L"$F/lib" -L"$P/lib" -Wl,--start-group -lavformat -lavcodec -lswresample -lavutil -lcurl -lpsl -lssl -lcrypto -lzstd -lz -liconv -Wl,--end-group \
    -lkernel_sys -lSceLibcInternal -lSceNet -lSceSystemService -lSceAppInstUtil -lc++ -lc++abi -Wl,--wrap=fcntl -Wl,--gc-sections -Wl,--icf=safe -o "$O/ytmusic.elf"
  "$S/prospero-strip" --strip-all "$O/ytmusic.elf"
  cp "$O/ytmusic.elf" ytmusic.elf
  ls -la ytmusic.elf
else
  P=$T/pacbrew/opt/ps5-payload-sdk/target/user/homebrew; F=$T/ffmpeg-host
  mkdir -p "$O/curlinc"; cp -r "$P/include/curl" "$O/curlinc/"
  H=(-include io.h -Dfsync=_commit -DVI_YTM_HOST -DCURL_STATICLIB -Ihost/include -I"$O/curlinc" -I"$F/include")
  for f in "${APP[@]}"; do bg clang++ "${CXXF[@]}" "${H[@]}" "${INC[@]}" -c "src/$f.cpp" -o "$O/$f.o"; done
  for f in curl_shim http_host audio_null; do bg clang++ "${CXXF[@]}" "${H[@]}" "${INC[@]}" -c "host/$f.cpp" -o "$O/$f.o"; done
  join
  for f in "${YT[@]}"; do vendored "$O/yt_$f.o" "vendor/yt/yt/$f.cpp" clang++ "${CXXF[@]}" "${H[@]}" "${INC[@]}" -c "vendor/yt/yt/$f.cpp" -o "$O/yt_$f.o"; done
  vendored "$O/yyjson.o" vendor/yt/third_party/yyjson/yyjson.c clang -O2 -Ivendor/yt -c vendor/yt/third_party/yyjson/yyjson.c -o "$O/yyjson.o"
  bg clang -O2 -c vendor/qrcodegen/qrcodegen.c -o "$O/qrcodegen.o"
  join
  clang++ -static $(objects "${APP[@]}" curl_shim http_host audio_null yyjson qrcodegen "${YT[@]/#/yt_}") -L"$F/lib" -lavformat -lavcodec -lswresample -lavutil -lws2_32 -lbcrypt -o "$O/ytmusic-host.exe"
  ls -la "$O/ytmusic-host.exe"
fi
