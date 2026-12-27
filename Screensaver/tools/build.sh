#!/usr/bin/env bash
# build.sh          -> build/screensaver.elf for the PS5, with the helper for SceShellUI inside
# build.sh soak     -> build/soak.elf: shows each theme, then ten quick rounds
# build.sh soak 6   -> the same, only the theme with this number
# build.sh trace    -> build/trace.elf: the menu writes its speed and the keys it gets into the log
# build.sh tools    -> build/{minutes,readlog,klog,space,status,tile}.elf, see tools/
# Uses the toolchain and the ShellUI loader of YT Music.
set -euo pipefail
cd "$(dirname "$0")/.."
export LLVM_CONFIG=/clang64/bin/llvm-config
S=$(cd ../_toolchain/sdk1440/bin && pwd); CC=$S/prospero-clang; CXX=$S/prospero-clang++
Y="../Youtube Music"; L="$Y/vendor/shellui-loader"; N=screensaver; case "${1:-}" in soak|trace) N=$1;; esac; O=build/ps5$N; mkdir -p "$O"
if [ "${1:-}" = tools ]; then
  for t in minutes readlog klog space; do "$CC" -O2 -Wall tools/$t.c -o build/$t.elf & done
  "$CXX" -std=c++20 -O2 -Wall -Isrc tools/status.cpp -lkernel_sys -lSceSystemService -o build/status.elf &
  "$CXX" -std=c++20 -O2 -Wall tools/tile.cpp -o build/tile.elf &
  for j in $(jobs -p); do wait "$j"; done
  ls -la build/{minutes,readlog,klog,space,status,tile}.elf; exit
fi
tools/assets.sh
WIN_PY=$(ls -d /c/Users/*/AppData/Local/Programs/Python/Python3*/python.exe | head -1)
ID=-DHELPER_BUILD=0x$(cat src/helper.cpp src/helper.h src/pad.h src/scene.h | sha256sum | cut -c1-8)u
SH=(-std=c++20 -Os -fPIC -fno-exceptions -fno-rtti -fno-threadsafe-statics "-I$L" "$ID")
APP=(-std=c++20 -O2 -ffunction-sections -fdata-sections -Wall -Wextra "-I$L" -Isrc "$ID")
if [ $N = soak ]; then "$WIN_PY" tools/assets.py soak; APP+=(-DSOAK); [ -z "${2:-}" ] || APP+=("-DONLY=$2"); fi
[ $N != trace ] || APP+=(-DTRACE)
LIBS=(-lkernel_sys -lSceLibcInternal -lSceNet -lSceSystemService -lSceAppInstUtil -lc++ -lc++abi -Wl,--gc-sections -Wl,--icf=safe)
"$CXX" "${SH[@]}" -O2 -Wall -Wextra -Wframe-larger-than=16384 -shared -Wl,-e,elf_main -Wl,-Bsymbolic -Wl,--hash-style=sysv src/helper.cpp -lkernel_sys -lSceLibcInternal -o "$O/helper.elf"
"$WIN_PY" "$Y/tools/embed.py" "$O/helper.elf" helper_blob "$O/helper_blob.c"
"$CC" -O2 -fPIC -c "$O/helper_blob.c" -o "$O/helper_blob.o" &
"$CC" -O2 -fPIC -Wno-sign-compare "-I$L" -c "$L/pt.c" -o "$O/pt.o" &
"$CC" -O2 -fPIC "-I$L" -c "$L/stable_elfldr_bridge.c" -o "$O/loader.o" &
"$CXX" "${SH[@]}" -c "$L/stable_shellui_injector.cpp" -o "$O/injector.o" &
"$CXX" "${SH[@]}" -c "$L/remote_call.cpp" -o "$O/remote_call.o" &
"$CXX" "${APP[@]}" -c src/main.cpp -o "$O/main.o" &
"$CXX" "${APP[@]}" -c src/menu.cpp -o "$O/menu.o" &
"$CXX" "${APP[@]}" -c src/own.cpp -o "$O/own.o" &
"$CXX" "${APP[@]}" -c build/assets.cpp -o "$O/assets.o" &
EXTRA=()
if [ $N = soak ]; then "$CXX" "${APP[@]}" -c build/soak/assets.cpp -o "$O/soak.o" & EXTRA=("$O/soak.o"); fi
for j in $(jobs -p); do wait "$j"; done
"$CXX" "$O"/{helper_blob,pt,loader,injector,remote_call,main,menu,own,assets}.o "${EXTRA[@]}" "${LIBS[@]}" -o build/$N.elf
"$S/prospero-strip" --strip-all build/$N.elf
ls -la build/$N.elf
